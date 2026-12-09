#pragma once

// A compact, non-activating, click-through corner tip shown while holding CapsLock.
class ShortcutCornerTip {
    inline static HWND tip=nullptr,owner=nullptr;
    inline static HFONT font=nullptr;
    inline static int fontPixels=0;
    inline static int currentDpi=96;
    inline static std::vector<std::wstring> items;
    static std::wstring toWide(const std::string& text){
        if(text.empty())return {};
        int count=MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);
        if(count<=0)return {};
        std::wstring out(size_t(count),L'\0');
        MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),out.data(),count);
        return out;
    }
    static std::vector<std::wstring> parseItems(const Json& event){
        std::vector<std::wstring> result;
        if(event.contains("items") && event.at("items").is_array()){
            for(const auto& entry:event.at("items")){
                if(!entry.is_string())continue;
                auto wide=toWide(entry.get<std::string>());
                if(!wide.empty())result.push_back(std::move(wide));
            }
            if(!result.empty())return result;
        }
        const std::wstring fallback=toWide(event.value("text",std::string()));
        if(fallback.empty())return result;
        size_t start=0;
        while(start<=fallback.size()){
            const size_t pos=fallback.find(L" | ",start);
            const std::wstring part=pos==std::wstring::npos?fallback.substr(start):fallback.substr(start,pos-start);
            if(!part.empty())result.push_back(part);
            if(pos==std::wstring::npos)break;
            start=pos+3;
        }
        return result;
    }
    static COLORREF dividerColor(){
        const COLORREF bg=menuTipBackground&0xffffff;
        const COLORREF fg=menuTipText&0xffffff;
        const auto mix=[](BYTE a,BYTE b){return BYTE((int(a)*68+int(b)*32)/100);};
        return RGB(mix(GetRValue(bg),GetRValue(fg)),mix(GetGValue(bg),GetGValue(fg)),mix(GetBValue(bg),GetBValue(fg)));
    }
    static bool foreground(){return owner && GetAncestor(GetForegroundWindow(),GA_ROOTOWNER)==owner && IsWindowEnabled(owner);}
    static void place(){
        if(!tip)return;
        if(!foreground() || items.empty()){ShowWindow(tip,SW_HIDE);return;}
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
        const int dpi=int(std::lround(scale*96));
        currentDpi=dpi;
        const int margin=int(std::lround(MenuControls::PanelStyle::padding(scale)));
        const int padX=std::max(6,MulDiv(8,dpi,96));
        const int sepGap=std::max(5,MulDiv(6,dpi,96));
        const int sepW=std::max(1,MulDiv(1,dpi,96));
        const int em=menuShortcutTipFontPixels(dpi);
        if(!font || em!=fontPixels){
            if(font)DeleteObject(font);
            fontPixels=em;font=createMenuTipFont(em);
        }
        HDC dc=GetDC(tip);auto old=SelectObject(dc,font);
        int totalTextW=0,maxTextH=0;
        for(size_t i=0;i<items.size();++i){
            SIZE sz{};
            GetTextExtentPoint32W(dc,items[i].c_str(),int(items[i].size()),&sz);
            totalTextW+=int(sz.cx);
            if(int(sz.cy)>maxTextH)maxTextH=int(sz.cy);
            if(i+1<items.size())totalTextW+=2*sepGap+sepW;
        }
        SelectObject(dc,old);ReleaseDC(tip,dc);
        const int maxWidth=std::max(120,int(canvas.right-canvas.left)-2*margin);
        const int w=std::min(totalTextW+2*padX,maxWidth);
        const int h=std::max(maxTextH+MulDiv(8,dpi,96),MulDiv(20,dpi,96));
        const int x=std::max(int(canvas.left)+margin,int(canvas.right)-w-margin);
        const int y=std::max(int(canvas.top)+margin,int(canvas.bottom)-h-margin);
        RECT rect{};GetWindowRect(tip,&rect);
        if(w!=rect.right-rect.left || h!=rect.bottom-rect.top){
            int r=MulDiv(int(figmaCornerRadius*1.5f),dpi,96);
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
            const int padX=std::max(6,MulDiv(8,currentDpi,96));
            const int sepGap=std::max(5,MulDiv(6,currentDpi,96));
            const int sepW=std::max(1,MulDiv(1,currentDpi,96));
            const int height=r.bottom-r.top;
            const int sepH=std::max(8,int(std::lround(height*0.48f)));
            const int sepTop=(height-sepH)/2;
            const COLORREF sepColor=dividerColor();
            int x=r.left+padX;
            const int limit=r.right-padX;
            for(size_t i=0;i<items.size() && x<limit;++i){
                SIZE sz{};
                GetTextExtentPoint32W(dc,items[i].c_str(),int(items[i].size()),&sz);
                const int avail=limit-x;
                const int drawW=std::min(int(sz.cx),avail);
                RECT cell{x,r.top,x+drawW,r.bottom};
                DrawTextW(dc,items[i].c_str(),int(items[i].size()),&cell,DT_SINGLELINE|DT_LEFT|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
                x+=drawW;
                if(i+1<items.size() && x+sepGap+sepW+sepGap<limit){
                    x+=sepGap;
                    RECT bar{x,sepTop,x+sepW,sepTop+sepH};
                    SetDCBrushColor(dc,sepColor);
                    FillRect(dc,&bar,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
                    x+=sepW+sepGap;
                }
            }
            SelectObject(dc,old);EndPaint(hwnd,&ps);return 0;
        }}
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
public:
    static void clear(){
        items.clear();
        if(tip){KillTimer(tip,1);DestroyWindow(tip);tip=nullptr;}
        owner=nullptr;
        if(font){DeleteObject(font);font=nullptr;fontPixels=0;}
    }
    static void update(const Json& event){
        const bool visible=event.value("visible",false);
        const HWND nextOwner=reinterpret_cast<HWND>(event.value("owner",uintptr_t(0)));
        auto nextItems=parseItems(event);
        if(!visible || !IsWindow(nextOwner) || nextItems.empty()){
            if(tip){KillTimer(tip,1);ShowWindow(tip,SW_HIDE);}
            items.clear();
            return;
        }
        if(tip && owner!=nextOwner){DestroyWindow(tip);tip=nullptr;}
        owner=nextOwner;
        items=std::move(nextItems);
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
