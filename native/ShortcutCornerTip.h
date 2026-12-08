#pragma once

// A compact, non-activating, click-through corner tip shown while holding CapsLock.
class ShortcutCornerTip {
    inline static HWND tip=nullptr,owner=nullptr;
    inline static HFONT font=nullptr;
    inline static int fontPixels=0;
    inline static std::wstring label;
    static std::wstring toWide(const std::string& text){
        if(text.empty())return {};
        int count=MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);
        if(count<=0)return {};
        std::wstring out(size_t(count),L'\0');
        MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),out.data(),count);
        return out;
    }
    static bool foreground(){return owner && GetAncestor(GetForegroundWindow(),GA_ROOTOWNER)==owner && IsWindowEnabled(owner);}
    static void place(){
        if(!tip)return;
        if(!foreground() || label.empty()){ShowWindow(tip,SW_HIDE);return;}
        RECT canvas{};
        EnumChildWindows(owner,[](HWND child,LPARAM data)->BOOL{
            RECT surface{};
            if(IsWindowVisible(child) && GradientNavigation::windowClass(child,L"PSViewC") && GetWindowRect(child,&surface) &&
               GradientNavigation::findImage(child,surface,*reinterpret_cast<RECT*>(data)))return FALSE;
            return TRUE;
        },reinterpret_cast<LPARAM>(&canvas));
        if(IsRectEmpty(&canvas)){
            if(!GetWindowRect(owner,&canvas) || IsRectEmpty(&canvas)){ShowWindow(tip,SW_HIDE);return;}
        }
        const float scale=ImGui_ImplWin32_GetDpiScaleForHwnd(owner);
        const int dpi=int(std::lround(scale*96)),pad=int(std::lround(MenuControls::PanelStyle::padding(scale)));
        const int em=menuTipFontPixels(dpi);
        if(!font || em!=fontPixels){
            if(font)DeleteObject(font);
            fontPixels=em;font=createMenuTipFont(em);
        }
        HDC dc=GetDC(tip);auto old=SelectObject(dc,font);SIZE size{};
        GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&size);SelectObject(dc,old);ReleaseDC(tip,dc);
        const int maxWidth=std::max(120,int(canvas.right-canvas.left)-2*pad);
        const int w=std::min(int(size.cx)+2*pad,maxWidth);
        const int h=std::max(int(size.cy)+pad+pad/2,MulDiv(int(menuControlHeight)-4,dpi,96));
        const int x=std::max(int(canvas.left)+pad,int(canvas.right)-w-pad);
        const int y=std::max(int(canvas.top)+pad,int(canvas.bottom)-h-pad);
        RECT rect{};GetWindowRect(tip,&rect);
        if(w!=rect.right-rect.left || h!=rect.bottom-rect.top){
            int r=MulDiv(int(figmaCornerRadius*2),dpi,96);
            SetWindowRgn(tip,CreateRoundRectRgn(0,0,w+1,h+1,r,r),FALSE);
        }
        SetWindowPos(tip,HWND_TOP,x,y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        InvalidateRect(tip,nullptr,FALSE);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        switch(msg){
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_NCHITTEST:return HTTRANSPARENT;
        case WM_TIMER:place();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
            SetDCBrushColor(dc,menuTipBackground&0xffffff);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,menuTipText&0xffffff);
            DrawTextW(dc,label.c_str(),int(label.size()),&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
            SelectObject(dc,old);EndPaint(hwnd,&ps);return 0;
        }}
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
public:
    static void clear(){
        label.clear();
        if(tip){KillTimer(tip,1);DestroyWindow(tip);tip=nullptr;}
        owner=nullptr;
        if(font){DeleteObject(font);font=nullptr;fontPixels=0;}
    }
    static void update(const Json& event){
        const bool visible=event.value("visible",false);
        const HWND nextOwner=reinterpret_cast<HWND>(event.value("owner",uintptr_t(0)));
        const std::wstring nextText=toWide(event.value("text",std::string()));
        if(!visible || !IsWindow(nextOwner) || nextText.empty()){
            if(tip){KillTimer(tip,1);ShowWindow(tip,SW_HIDE);}
            label.clear();
            return;
        }
        if(tip && owner!=nextOwner){DestroyWindow(tip);tip=nullptr;}
        owner=nextOwner;
        label=nextText;
        if(!tip){
            WNDCLASSW wc{};wc.lpfnWndProc=procedure;wc.hInstance=GetModuleHandleW(nullptr);
            wc.lpszClassName=L"PhotoshopMenuShortcutCornerTip";RegisterClassW(&wc);
            tip=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_LAYERED,
                wc.lpszClassName,L"",WS_POPUP,0,0,1,1,owner,nullptr,wc.hInstance,nullptr);
            if(tip)SetLayeredWindowAttributes(tip,0,BYTE(menuTipBackground>>IM_COL32_A_SHIFT),LWA_ALPHA);
        }
        if(tip){place();SetTimer(tip,1,300,nullptr);}
    }
};
