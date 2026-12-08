#pragma once

#include <string_view>
#include <utility>

// A Map renderer can be attached to any HWND whose Photoshop/session identity
// the caller already verified. It never owns the backend draft transaction.
class SharedGradientMapDock {
public:
    struct Binding {
        HWND hwnd=nullptr,owner=nullptr;
        DWORD ownerPid=0;
        LPARAM epoch=0;
        std::uint64_t generation=0;
        std::string session;
    };
    using Events=std::function<void(const Binding&,const Json&)>;

private:
    friend struct SharedGradientMapDockTrial;
    static constexpr wchar_t className[]=L"PhotoshopSharedGradientMapDock";
    static constexpr wchar_t readyProperty[]=L"PhotoshopMenu.SharedGradientMap.ReadyGeneration.v1";
    Binding binding;
    HostWindowRenderer graphics;
    GradientPanel panel;
    Events events;
    bool registered=false,closeRequested=false,invalidated=false,ready=false,armed=false;

    static LRESULT CALLBACK windowProcedure(HWND hwnd,UINT message,WPARAM key,LPARAM value) {
        if(message==WM_NCCREATE){
            const auto* create=reinterpret_cast<const CREATESTRUCTW*>(value);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* dock=reinterpret_cast<SharedGradientMapDock*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(!dock || dock->binding.hwnd!=hwnd)return DefWindowProcW(hwnd,message,key,value);
        switch(message){
        case WM_CLOSE:
            if(dock->armed)dock->closeRequested=true;
            else dock->invalidated=true;
            return 0;
        case WM_NCHITTEST:
            if(!dock->armed)return HTTRANSPARENT;
            break;
        case WM_MOUSEACTIVATE:
            if(!dock->armed)return MA_NOACTIVATEANDEAT;
            break;
        case WM_KEYDOWN:
            if(dock->armed && key==VK_ESCAPE && !dock->graphics.wantsTextInput()){
                dock->closeRequested=true;
                return 0;
            }
            break;
        case WM_DPICHANGED:
            dock->invalidated=true;
            return 0;
        case WM_NCDESTROY:
            dock->invalidated=true;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
            break;
        case WM_PAINT:{
            PAINTSTRUCT paint{};
            BeginPaint(hwnd,&paint);EndPaint(hwnd,&paint);
            return 0;
        }
        default:break;
        }
        if(dock->armed && dock->current()){
            const auto handled=dock->graphics.windowMessage(hwnd,message,key,value);
            if(handled)return handled;
        }
        return DefWindowProcW(hwnd,message,key,value);
    }

    bool ownsHwnd() const {
        return binding.hwnd && IsWindow(binding.hwnd) &&
            GetWindowLongPtrW(binding.hwnd,GWLP_USERDATA)==reinterpret_cast<LONG_PTR>(this);
    }

    bool current() const {
        DWORD pid=0;
        GetWindowThreadProcessId(binding.owner,&pid);
        return !invalidated && binding.ownerPid && pid==binding.ownerPid && ownsHwnd() &&
            GetWindow(binding.hwnd,GW_OWNER)==binding.owner;
    }

    bool clipToPanels() {
        RECT client{};
        if(!GetClientRect(binding.hwnd,&client))return false;
        const auto actualScale=ImGui_ImplWin32_GetDpiScaleForHwnd(binding.hwnd);
        if(std::abs(actualScale-scale)>.01f)return false;
        const UINT dpi=std::lround(96*actualScale);
        const RECT rail=GradientPanel::dockTimeline(client,dpi);
        const RECT picker=GradientPanel::dockPicker(client,dpi);
        const HRGN region=CreateRectRgnIndirect(&rail);
        const HRGN pickerRegion=CreateRectRgnIndirect(&picker);
        const bool combined=region && pickerRegion && CombineRgn(region,region,pickerRegion,RGN_OR)!=ERROR;
        if(pickerRegion)DeleteObject(pickerRegion);
        const bool clipped=combined && SetWindowRgn(binding.hwnd,region,FALSE);
        if(!clipped && region)DeleteObject(region);
        return clipped;
    }

public:
    ~SharedGradientMapDock(){close();}

    static bool validSession(std::string_view session) {
        return session.size()==32 && std::all_of(session.begin(),session.end(),
            [](char c){return (c>='0' && c<='9') || (c>='a' && c<='f');});
    }

    bool open(HWND owner,LPARAM epoch,std::string_view session,const Json& initial,RECT frame,
              const HostWindowSurface& primary,ID3D11DeviceContext* context,Events dispatch) {
        const auto generation=GradientMapDraft::generation(initial);
        if(binding.hwnd || !dispatch || epoch<=0 || !generation || !validSession(session) || !IsWindowEnabled(owner) ||
           !initial.contains("type") || initial["type"]!="gradient.open" ||
           !initial.contains("phase") || initial["phase"]!="editing" ||
           !GradientMapDraft::valid(initial.value("draft",Json())) ||
           !GradientMapDraft::valid(initial.value("base",Json())) ||
           frame.right<=frame.left || frame.bottom<=frame.top)return false;

        DWORD ownerPid=0;
        GetWindowThreadProcessId(owner,&ownerPid);
        if(!ownerPid)return false;
        const auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.hInstance=instance;wc.lpszClassName=className;wc.lpfnWndProc=windowProcedure;
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc))return false;
        registered=true;
        const auto hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP,
            className,L"",WS_POPUP,frame.left,frame.top,frame.right-frame.left,frame.bottom-frame.top,
            owner,nullptr,instance,this);
        binding={hwnd,owner,ownerPid,epoch,generation,std::string(session)};
        if(!current() || !clipToPanels() ||
           !graphics.open(hwnd,primary,context,ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NoMouseCursorChange)){
            close();return false;
        }
        events=std::move(dispatch);
        panel.mapEventSink=[this](const Json& event){
            if(current() && ready && event.value("map_generation",std::uint64_t{})==binding.generation)
                events(binding,event);
        };
        panel.open({{"draft",initial.at("draft")},{"base",initial.at("base")},{"phase","editing"},
            {"map_mode",true},{"map_generation",generation}});
        return true;
    }

    HostWindowRenderer::Frame paint(bool blockInput) {
        if(!current()){close();return {};}
        if(std::exchange(closeRequested,false))panel.finish(false);
        const bool inputBlocked=blockInput || !IsWindowVisible(binding.hwnd) || GetForegroundWindow()!=binding.hwnd;
        const auto result=graphics.render([&]{
            panel.draw(false,inputBlocked,false,false,binding.hwnd);
        });
        if(!ready && SUCCEEDED(result.presented) && result.vertices>0){
            const auto value=reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(binding.generation));
            ready=SetPropW(binding.hwnd,readyProperty,value)!=FALSE;
            if(!ready){close();return {};}
        }
        return result;
    }

    bool show() {
        if(!current() || !ready ||
           !SetPropW(binding.hwnd,GradientNavigation::ownerProperty,binding.owner))return false;
        graphics.setOpacity(1.f);
        return SetWindowPos(binding.hwnd,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW) &&
            IsWindowVisible(binding.hwnd);
    }

    void hide() {
        if(!ownsHwnd() || !IsWindowVisible(binding.hwnd))return;
        if(GetCapture()==binding.hwnd)ReleaseCapture();
        panel.flush(true);
        ShowWindow(binding.hwnd,SW_HIDE);
    }

    void arm() {armed=true;}

    bool matches(const Binding& expected) const {
        return ready && current() && expected.hwnd==binding.hwnd && expected.owner==binding.owner &&
            expected.ownerPid==binding.ownerPid && expected.epoch==binding.epoch &&
            expected.generation==binding.generation && expected.session==binding.session;
    }

    bool requestClose(const Binding& expected) {
        if(!matches(expected) || panel.terminal || closeRequested)return false;
        closeRequested=true;
        return true;
    }

    bool receive(const Binding& expected,const Json& state) {
        if(!matches(expected) ||
           !state.is_object() || !state.contains("type") || state["type"]!="gradient.state" ||
           !panel.acceptsState(state) || !state.contains("phase") || !state["phase"].is_string() ||
           (state.contains("ack") && !state["ack"].is_boolean()) ||
           (state.contains("message") && !state["message"].is_string()))return false;
        const auto phase=state["phase"].get<std::string>();
        if((phase=="editing" && panel.terminal) ||
           (phase!="editing" && phase!="applying" && phase!="error" && phase!="closing" && phase!="closed"))return false;
        panel.receive({{"phase",phase},{"ack",state.value("ack",false)},
            {"message",state.value("message","")},{"live",false}});
        if(phase=="closed" || phase=="closing")close();
        return true;
    }

    void close() {
        graphics.close();
        if(ownsHwnd()){
            if(GetCapture()==binding.hwnd)ReleaseCapture();
            RemovePropW(binding.hwnd,GradientNavigation::ownerProperty);
            RemovePropW(binding.hwnd,readyProperty);
            DestroyWindow(binding.hwnd);
        }
        if(registered)UnregisterClassW(className,GetModuleHandleW(nullptr));
        binding={};
        events={};panel=GradientPanel{};
        registered=closeRequested=invalidated=ready=armed=false;
    }

    const Binding& identity() const {return binding;}
};
