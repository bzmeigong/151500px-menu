#pragma once

// Owned tool windows stay outside the Layers row and never activate the menu.
class LayerMovePanel {
    inline static HWND owner=nullptr, capsule=nullptr, choices=nullptr, line=nullptr;
    inline static GradientLayerTint locator;
    inline static RECT row{};
    inline static POINT fallback{};
    inline static Json targets=Json::array();
    inline static std::wstring caption, reasons[2];
    inline static HFONT font=nullptr;
    inline static int epoch=0,hover=-1,pressed=-1,pixels=0,height=0;
    inline static ULONGLONG pressedAt=0;
    inline static bool allowed[2]={},target=false,submitted=false;
    static constexpr wchar_t name[]=L"PhotoshopMenuLayerMove";
    static std::wstring wide(const std::string& s){
        const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
        std::wstring result(size,L' ');
        if(size)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),result.data(),size);
        return result;
    }
    static bool foreground(){
        return IsWindow(owner) && IsWindowEnabled(owner) && GetAncestor(GetForegroundWindow(),GA_ROOTOWNER)==owner;
    }
    static COLORREF color(ImGuiCol slot){return ImGui::ColorConvertFloat4ToU32(ImGui::GetStyleColorVec4(slot))&0xffffff;}
    static void fill(HDC dc,RECT r,COLORREF ink){
        SetDCBrushColor(dc,ink);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    static HWND make(bool transparent){
        return CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|(transparent?WS_EX_TRANSPARENT|WS_EX_LAYERED:0),
            name,L"",WS_POPUP,0,0,1,1,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    }
    static void place(HWND hwnd,int x,int y,int w,int h){
        RECT old{};GetWindowRect(hwnd,&old);
        if(IsWindowVisible(hwnd) && old.left==x && old.top==y && old.right-x==w && old.bottom-y==h)return;
        SetWindowPos(hwnd,HWND_TOP,x,y,w,h,SWP_SHOWWINDOW|SWP_NOACTIVATE);
    }
    static void resetInteraction(){
        pressed=hover=-1;
        pressedAt=0;
        const HWND capture=GetCapture();
        if(capture && (capture==choices || capture==capsule))ReleaseCapture();
    }
    static void hide(){
        resetInteraction();
        for(auto hwnd:{capsule,choices,line})if(hwnd)ShowWindow(hwnd,SW_HIDE);
    }
    static bool preserveChoiceAnchor(bool reanchor,bool visible,RECT placed,POINT cursor,bool overChoices,bool captured){
        return !reanchor && visible && (captured || (overChoices && PtInRect(&placed,cursor)));
    }
    static void layout(bool reanchor=false){
        if(!foreground() || submitted){hide();return;}
        RECT bounds{},panel{};GetWindowRect(owner,&bounds);
        HMONITOR monitor=MonitorFromPoint(fallback,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if(GetMonitorInfoW(monitor,&info)){
            RECT clipped{};
            if(IntersectRect(&clipped,&bounds,&info.rcWork))bounds=clipped;
        }
        const float scale=ImGui_ImplWin32_GetDpiScaleForHwnd(owner);
        const int dpi=int(std::lround(96*scale));
        const int gap=std::max(1,int(MenuControls::PanelStyle::padding(scale)));
        const int textPx=MulDiv(int(std::lround(menuFontEms[menuFontIndex(MenuTextRole::Control)])),dpi,96);
        if(!font || textPx!=pixels){
            if(font)DeleteObject(font);
            font=createMenuTipFont(textPx);pixels=textPx;
        }
        const auto display=hover>=0 && !allowed[hover]?reasons[hover]:caption;
        HDC dc=GetDC(capsule);auto old=SelectObject(dc,font);
        SIZE size{},button{};GetTextExtentPoint32W(dc,display.c_str(),int(display.size()),&size);
        GetTextExtentPoint32W(dc,L"↓ 下方",4,&button);SelectObject(dc,old);ReleaseDC(capsule,dc);
        height=std::max(int(std::ceil(menuControlHeight*scale)),int(size.cy)+2*gap);
        const int capWidth=std::min(int(bounds.right-bounds.left),int(size.cx)+3*gap+height);
        if(capWidth<=0 || bounds.bottom<=bounds.top){hide();return;}
        place(capsule,bounds.left+gap,bounds.top+height+gap,std::min(capWidth,std::max(1,int(bounds.right-bounds.left)-gap)),height);
        if(!target){ShowWindow(choices,SW_HIDE);ShowWindow(line,SW_HIDE);return;}
        row=targets.size()==1?locator.row(owner,uiTheme,false,panel):RECT{};
        const int width=button.cx+4*gap;
        int x=fallback.x+2*gap,y=fallback.y+2*gap;
        if(!IsRectEmpty(&row)){
            x=panel.left-width-gap;y=(row.top+row.bottom)/2-height;
            if(x<bounds.left)x=panel.right+gap;
            if(x+width>bounds.right && panel.left-width-gap<bounds.left){
                row={};x=fallback.x+2*gap;y=fallback.y+2*gap;
            }
        }
        x=std::clamp(x,int(bounds.left),std::max(int(bounds.left),int(bounds.right)-width));
        y=std::clamp(y,int(bounds.top),std::max(int(bounds.top),int(bounds.bottom)-2*height));
        RECT placed{},withinWorkspace{};POINT cursor{};
        const bool visible=IsWindowVisible(choices) && GetWindowRect(choices,&placed) && IntersectRect(&withinWorkspace,&bounds,&placed);
        if(!visible && GetCapture()==choices)resetInteraction();
        const bool overChoices=visible && GetCursorPos(&cursor) && WindowFromPoint(cursor)==choices;
        // A row sample can become available between mouse down and mouse up.
        // Keep the visible hit area in place while drawing the current row cue.
        if(!preserveChoiceAnchor(reanchor,visible,placed,cursor,overChoices,GetCapture()==choices))
            place(choices,x,y,width,2*height);
        if(hover>=0 && allowed[hover] && !IsRectEmpty(&row)){
            const int thick=std::max(1,int(std::lround(2*scale)));
            place(line,row.left,hover?row.bottom-thick:row.top,row.right-row.left,thick);
        }else ShowWindow(line,SW_HIDE);
    }
    static int hit(HWND hwnd,POINT point){
        RECT bounds{};GetClientRect(hwnd,&bounds);
        if(!PtInRect(&bounds,point))return -1;
        if(hwnd==capsule)return point.x>=bounds.right-height?2:-1;
        return hwnd==choices?(point.y<bounds.bottom/2?0:1):-1;
    }
    static void hoverAt(int next){
        if(next==hover)return;
        hover=next;layout();InvalidateRect(choices,nullptr,FALSE);InvalidateRect(capsule,nullptr,FALSE);
    }
    static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        const POINT p={short(LOWORD(lp)),short(HIWORD(lp))};
        switch(msg){
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_NCHITTEST:if(hwnd==line)return HTTRANSPARENT;break;
        case WM_TIMER:layout();return 0;
        case WM_MOUSEMOVE:
            if(hwnd==choices){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);hoverAt(hit(hwnd,p));}
            return 0;
        case WM_MOUSELEAVE:if(hwnd==choices)hoverAt(-1);return 0;
        case WM_LBUTTONDOWN:
            if(foreground() && !submitted){
                pressedAt=0;
                pressed=hit(hwnd,p);
                if(pressed>=0){SetCapture(hwnd);if(hwnd==choices && GetCapture()==hwnd)pressedAt=GetTickCount64();}
            }
            return 0;
        case WM_CAPTURECHANGED:pressed=-1;pressedAt=0;return 0;
        case WM_LBUTTONUP:{
            const int part=hit(hwnd,p);
            const bool fire=part>=0 && part==pressed && !submitted && foreground() && (part==2 || allowed[part]);
            const auto pressedTick=pressedAt;
            const auto releasedTick=hwnd==choices && GetCapture()==hwnd?GetTickCount64():0;
            pressed=-1;
            pressedAt=0;
            if(GetCapture()==hwnd)ReleaseCapture();
            if(fire){
                submitted=true;layout();
                Json params={{"epoch",epoch}};
                if(part!=2){
                    params["placement"]=part?"after":"before";params["target_ids"]=targets;
                    if(pressedTick && releasedTick)params["choice"]={{"hwnd",reinterpret_cast<uintptr_t>(hwnd)},
                        {"pressed",pressedTick},{"released",releasedTick}};
                }
                std::cout<<Json{{"type","action"},{"action",part==2?"layer.move.cancel":"layer.move.execute"},{"params",params}}.dump()<<std::endl;
            }else if(hwnd==choices)layout();
            return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT paint{};HDC dc=BeginPaint(hwnd,&paint);
            RECT r{};GetClientRect(hwnd,&r);
            if(hwnd==line){fill(dc,r,color(ImGuiCol_NavCursor));EndPaint(hwnd,&paint);return 0;}
            const LONG divider=r.bottom/2;
            fill(dc,r,color(ImGuiCol_Border));InflateRect(&r,-1,-1);fill(dc,r,color(ImGuiCol_Button));
            auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
            if(hwnd==capsule){
                RECT close=r;close.left=close.right-height;r.left+=height/4;r.right=close.left;
                const auto& label=hover>=0 && !allowed[hover]?reasons[hover]:caption;
                SetTextColor(dc,color(hover>=0 && !allowed[hover]?MenuControls::warningText:ImGuiCol_Text));
                DrawTextW(dc,label.c_str(),-1,&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
                SetTextColor(dc,color(ImGuiCol_Text));DrawTextW(dc,L"×",-1,&close,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            }else{
                for(int i=0;i<2;++i){
                    RECT part=r;if(i)part.top=divider+1;else part.bottom=divider;
                    if(i==hover && allowed[i])fill(dc,part,color(ImGuiCol_ButtonHovered));
                    SetTextColor(dc,color(allowed[i]?ImGuiCol_Text:ImGuiCol_TextDisabled));
                    DrawTextW(dc,i?L"↓ 下方":L"↑ 上方",-1,&part,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
                }
                RECT mid={r.left,divider,r.right,divider+1};fill(dc,mid,color(ImGuiCol_Border));
            }
            SelectObject(dc,old);EndPaint(hwnd,&paint);return 0;
        }}
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
public:
    static bool selfTestChoiceAnchor(){
        const RECT fallbackArea{3430,1416,3631,1610};
        const POINT pressedAt{3530,1464},outside{2700,1190};
        return preserveChoiceAnchor(false,true,fallbackArea,pressedAt,true,false) &&
            preserveChoiceAnchor(false,true,fallbackArea,outside,false,true) &&
            !preserveChoiceAnchor(false,true,fallbackArea,outside,false,false) &&
            !preserveChoiceAnchor(false,true,fallbackArea,pressedAt,false,false) &&
            !preserveChoiceAnchor(false,false,fallbackArea,pressedAt,true,true) &&
            !preserveChoiceAnchor(true,true,fallbackArea,pressedAt,true,true);
    }
    static void clear(){
        resetInteraction();submitted=target=false;
        for(auto hwnd:{line,choices,capsule})if(hwnd)DestroyWindow(hwnd);
        line=choices=capsule=owner=nullptr;
        if(font){DeleteObject(font);font=nullptr;}
        for(auto pixels:{&locator.strip,&locator.edge}){
            pixels->reset();if(pixels->dc){DeleteDC(pixels->dc);pixels->dc=nullptr;}
        }
        locator.sampledAt=0;
    }
    static void update(const Json& event){
        const auto phase=event.at("phase").get<std::string>();
        if(phase=="idle"){clear();return;}
        const auto nextOwner=reinterpret_cast<HWND>(event.at("owner").get<uintptr_t>());
        if(nextOwner!=owner || !capsule){
            clear();
            if(!IsWindow(nextOwner))return;
            owner=nextOwner;
            WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
            wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=name;RegisterClassW(&wc);
            capsule=make(false);choices=make(false);line=make(true);
            if(!capsule || !choices || !line){clear();return;}
            SetLayeredWindowAttributes(line,0,255,LWA_ALPHA);SetTimer(capsule,1,300,nullptr);
        }
        const int nextEpoch=event.at("epoch");
        const bool nextTarget=phase=="target",before=event.value("can_before",false),after=event.value("can_after",false);
        const auto nextTargets=event.value("target_ids",Json::array());
        const bool reanchor=submitted || nextEpoch!=epoch || nextTarget!=target || nextTargets!=targets ||
            before!=allowed[0] || after!=allowed[1];
        if(reanchor){resetInteraction();locator.sampledAt=0;GetCursorPos(&fallback);}
        submitted=false;epoch=nextEpoch;target=nextTarget;targets=nextTargets;
        allowed[0]=before;allowed[1]=after;
        reasons[0]=wide(event.value("reason_before",std::string()));
        reasons[1]=wide(event.value("reason_after",std::string()));
        const auto count=std::to_wstring(event.at("count").get<int>());
        caption=target?L"移动 "+count+L" 层到「"+wide(event.value("target_name",std::string()))+L"」":
            L"已标记 "+count+L" 层 · 请选择目标图层";
        layout(reanchor);
        InvalidateRect(capsule,nullptr,FALSE);InvalidateRect(choices,nullptr,FALSE);
    }
};
