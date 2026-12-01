// Uses the Caps ring and the shared icon-and-text controls.
struct ClipboardChoicePanel {
    bool waiting=false,active=false,copying=false,drawn=false;
    POINT openedAt{};
    std::array<std::string,2> commands;

    void open(const Json& event) {
        const auto options=event.value("commands",std::vector<std::string>{});
        if(options.size()!=commands.size())return;
        copying=event.value("copying",false);
        if(options[0]!=(copying?"shape.copyPaint":"shape.pastePaint") ||
           options[1]!=(copying?"copyStyle":"pasteStyle"))return;
        std::copy(options.begin(),options.end(),commands.begin());
        GetCursorPos(&openedAt);
        waiting=drawn=false;
        active=true;
    }

    void draw(ImVec2 center,float scale,bool enabled) {
        MenuControls::PanelStyle style(scale);
        auto* draw=ImGui::GetWindowDrawList();
        POINT cursor{};
        const bool canHover=enabled && GetCursorPos(&cursor) && GetForegroundWindow()==window;
        const bool moved=cursor.x!=openedAt.x || cursor.y!=openedAt.y;
        const float dx=cursor.x-center.x,dy=cursor.y-center.y;
        const bool inDirection=canHover && moved && std::abs(dx)>=std::abs(dy) &&
            dx*dx+dy*dy>=12*12*scale*scale;
        const int direction=inDirection?(dx<0?0:1):-1;
        const char* labels[]={"形状填充","图层样式"};
        const int icons[]={37,40};
        const auto origin=ImGui::GetWindowPos(),size=ImGui::GetWindowSize();
        const float inset=figmaPadding*scale, height=ImGui::GetFrameHeight();
        auto* font=ImGui::GetFont();
        int hovered=-1;
        for(int i=0;i<2;++i){
            const float width=font->CalcTextSizeA(font->LegacySize,FLT_MAX,0,labels[i]).x+
                (figmaBasicLeftPadding+figmaBasicIconSize+figmaBasicIconGap+figmaBasicRightPadding)*scale;
            const float left=i==0?std::max(origin.x+inset,center.x-65*scale-width):
                std::min(center.x+65*scale,origin.x+size.x-inset-width);
            const RECT bounds={LONG(std::lround(left)),LONG(std::lround(center.y-height*.5f)),
                LONG(std::lround(left+width)),LONG(std::lround(center.y+height*.5f))};
            const bool hit=canHover && moved && PtInRect(&bounds,cursor) && WindowFromPoint(cursor)==window;
            const bool hot=hit || direction==i;
            if(hit)hovered=i;
            const ImVec2 a={float(bounds.left),float(bounds.top)},b={float(bounds.right),float(bounds.bottom)};
            MenuControls::surface(draw,a,b,scale);
            MenuControls::segment(draw,a,b,true,true,hot,scale);
            MenuControls::outline(draw,a,b,scale);
            MenuControls::iconText(draw,a,b.y-a.y,icons[i],labels[i],font,scale,
                tint(enabled?ImGuiCol_Text:ImGuiCol_TextDisabled),tint(hot?ImGuiCol_ButtonHovered:ImGuiCol_Button));
        }
        const char* caption=copying?"复制":"粘贴";
        auto* body=menuFont(MenuTextRole::Body);
        const float width=body->CalcTextSizeA(body->LegacySize,FLT_MAX,0,caption).x;
        draw->AddText(body,body->LegacySize,{std::round(center.x-width*.5f),std::round(center.y-42*scale)},
            tint(ImGuiCol_Text),caption);
        drawMenuRingBackground(draw,center,scale);
        if(canHover)drawMenuRingDirection(draw,center,scale,cursor,direction>=0 || hovered>=0);
        drawMenuRingOutline(draw,center,scale);
        if(drawn && hovered>=0){
            active=false;
            holdFinished=true;
            send("clipboard.choice",{{"command",commands[hovered]}});
        }
        drawn=enabled;
    }
};
