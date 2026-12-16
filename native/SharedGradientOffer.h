#pragma once
#include <utility>

// An invitation is display-only. The existing editor keeps the active preview
// transaction and keyboard focus until the shared host is verified end to end.
class SharedGradientOffer {
    static constexpr wchar_t className[]=L"PhotoshopSharedGradientOffer";
    static constexpr UINT_PTR ownerTimer=1;
    HWND hwnd=nullptr;
    HWND owner=nullptr,workspace=nullptr;
    RECT workspaceBounds{};
    DWORD ownerPid=0;
    LPARAM epoch=0;
    std::string channel;
    Json pending;
    HostWindowRenderer graphics;
    bool pointerOutside=false,dismissed=false,dpiChanged=false;
    GradientPanel panel;

    static LRESULT CALLBACK dispatch(HWND candidate,UINT message,WPARAM key,LPARAM param) {
        if(message==WM_NCCREATE){
            const auto* create=reinterpret_cast<const CREATESTRUCTW*>(param);
            SetWindowLongPtrW(candidate,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* self=reinterpret_cast<SharedGradientOffer*>(GetWindowLongPtrW(candidate,GWLP_USERDATA));
        if(!self)return DefWindowProcW(candidate,message,key,param);
        switch(message){
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_LBUTTONDOWN:
            if(self->pointerOutside && self->current() &&
               self->panel.invitationHit({short(LOWORD(param)),short(HIWORD(param))},true,GetTickCount64())==2 &&
               SendMessageW(window,WM_APP+37,2,self->epoch))self->dismissed=true;
            return 0;
        case WM_SETCURSOR:
            if(LOWORD(param)==HTCLIENT){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
            break;
        case WM_CLOSE:
            self->dismissed=true;ShowWindow(candidate,SW_HIDE);return 0;
        case WM_DPICHANGED:
            self->dpiChanged=true;ShowWindow(candidate,SW_HIDE);return 0;
        case WM_PAINT:{
            PAINTSTRUCT paint{};BeginPaint(candidate,&paint);EndPaint(candidate,&paint);return 0;
        }
        }
        return DefWindowProcW(candidate,message,key,param);
    }

    HWND foregroundWorkspace() const {
        const HWND active=GetForegroundWindow();
        return GradientNavigation::windowClass(active,L"OWL.DocumentWindow")?active:owner;
    }

    bool workspaceForeground() const {
        const HWND foreground=GetForegroundWindow();
        if(foreground==window)return true;
        DWORD pid=0;
        GetWindowThreadProcessId(foreground,&pid);
        if(!ownerPid || pid!=ownerPid)return false;
        const HWND root=GetAncestor(foreground,GA_ROOT);
        return root==owner || ((GradientNavigation::windowClass(root,L"OWL.DocumentWindow") ||
            GradientNavigation::windowClass(root,L"OWL.Dock")) && GetAncestor(root,GA_ROOTOWNER)==owner);
    }

    bool current() const {
        DWORD pid=0;
        GetWindowThreadProcessId(owner,&pid);
        return !gradientWindow && epoch>0 && ownerPid && pid==ownerPid &&
            GradientNavigation::windowClass(owner,L"Photoshop") && GetWindow(window,GW_OWNER)==owner &&
            !IsIconic(owner) && IsWindowVisible(owner) && IsWindowEnabled(owner) &&
            channel==(shapeEditor.channel?"stroke":"fill") &&
            workspaceForeground() && SendMessageW(window,WM_APP+36,0,epoch);
    }

    void fallback() {
        if(current())send("gradient.offer.fallback",{{"channel",channel}});
        close();
    }

public:
    void close() {
        graphics.close();
        if(hwnd){
            KillTimer(hwnd,ownerTimer);
            DestroyWindow(hwnd);
            UnregisterClassW(className,GetModuleHandleW(nullptr));
        }
        hwnd=owner=workspace=nullptr;ownerPid=0;epoch=0;
        panel=GradientPanel{};
        pointerOutside=dismissed=dpiChanged=false;
    }

    void invalidateGraphics() {
        if(hwnd)fallback();
    }

    void queueOffer(const Json& event) {
        pending=event;
    }

private:
    void offer(const Json& event) {
        close();
        epoch=event.value("epoch",LPARAM(-1));
        owner=reinterpret_cast<HWND>(event.value("owner",uintptr_t(0)));
        GetWindowThreadProcessId(owner,&ownerPid);
        channel=event.value("channel","fill")=="stroke"?"stroke":"fill";
        if(!current()){close();return;}
        workspace=foregroundWorkspace();
        const float workspaceScale=ImGui_ImplWin32_GetDpiScaleForHwnd(workspace);
        if(!device || !context || fontDirty || rendererDirty || fabsf(workspaceScale-scale)>.01f ||
           !GetWindowRect(workspace,&workspaceBounds)){
            fallback();return;
        }
        const UINT dpi=std::lround(96*workspaceScale);
        const RECT frame=gradientOfferFrame(workspace,dpi);
        const HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSW windowClass{};
        windowClass.lpfnWndProc=dispatch;windowClass.hInstance=instance;windowClass.lpszClassName=className;
        if(!RegisterClassW(&windowClass)){fallback();return;}
        hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_NOREDIRECTIONBITMAP,
            className,L"",WS_POPUP,frame.left,frame.top,frame.right-frame.left,frame.bottom-frame.top,
            window,nullptr,instance,this);
        if(!hwnd){UnregisterClassW(className,instance);fallback();return;}
        RECT client{};
        if(fabsf(ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd)-scale)>.01f || !GetClientRect(hwnd,&client)){
            fallback();return;
        }
        const RECT rail=GradientPanel::dockTimeline(client,dpi,true);
        HRGN region=CreateRectRgnIndirect(&rail);
        if(!region || !SetWindowRgn(hwnd,region,FALSE)){
            if(region)DeleteObject(region);
            fallback();return;
        }
        const auto flags=ImGuiConfigFlags_NoMouse|ImGuiConfigFlags_NoMouseCursorChange;
        if(!graphics.open(hwnd,hostSurface,context,flags)){
            fallback();return;
        }
        panel.setInvitation(event);
        panel.offeredPaint=event.value("paint",Json());
        if(panel.offeredPaint.is_object() && !panel.offeredPaint.contains("opacity_stops"))
            panel.offeredPaint["opacity_stops"]=Json::array();
        const auto frameResult=graphics.render([this]{panel.draw(false,true,true,true);},DXGI_PRESENT_DO_NOT_WAIT);
        if(frameResult.presented!=S_OK || !current() || !SetTimer(hwnd,ownerTimer,80,nullptr)){
            fallback();return;
        }
        graphics.setOpacity(1.f);
        if(!SetWindowPos(hwnd,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW)){
            fallback();return;
        }
        POINT cursor{};
        pointerOutside=GetCursorPos(&cursor) && WindowFromPoint(cursor)!=hwnd;
        std::cerr<<"Shared gradient invitation shown: epoch="<<epoch<<", hwnd="<<hwnd<<'\n';
    }

public:
    void poll() {
        if(!pending.is_null()){
            Json event=std::exchange(pending,Json());
            try {offer(event);}
            catch(const std::exception& error) {
                std::cerr<<"Shared gradient invitation could not open: "<<error.what()<<'\n';
                fallback();
            }
        }
        if(!hwnd)return;
        if(dismissed || !current()){close();return;}
        RECT bounds{};
        if(dpiChanged || FAILED(device->GetDeviceRemovedReason()) ||
           !GetWindowRect(workspace,&bounds) || !EqualRect(&workspaceBounds,&bounds)){
            fallback();return;
        }
        POINT cursor{};
        if(!GetCursorPos(&cursor))return;
        if(WindowFromPoint(cursor)!=hwnd){pointerOutside=true;panel.pendingInvitation=-1;return;}
        if(!pointerOutside || ((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000))return;
        ScreenToClient(hwnd,&cursor);
        const int route=panel.invitationHit(cursor,false,GetTickCount64());
        if(route<0)return;
        const LPARAM accepted=epoch;
        close();
        SendMessageW(window,WM_APP+37,route,accepted);
    }
};

static SharedGradientOffer sharedGradientOffer;
