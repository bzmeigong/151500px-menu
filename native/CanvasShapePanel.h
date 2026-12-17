#pragma once

// Local tool options only. Never share a shape.paint draft or its live preview.
struct CanvasShapePanel {
    int tool=-1,channel=0,dash=0;
    LPARAM epoch=0;
    POINT anchor{};
    RECT bounds{};
    bool entered=false;
    bool enabled[2]={true,false};
    ShapeColorEditor paints;
    Json& color(){return paints.current().at("rgb");}
    Json value(int index) const {
        if(!enabled[index])return Json();
        Json paint=paints.draft.at(index?"stroke":"fill");
        if(paint.at("kind")=="solid")return paint.at("rgb");
        paint.erase("width");paint["enabled"]=true;
        return paint;
    }
    bool valid() const {
        for(int i=0;i<2;++i){
            const auto& p=paints.draft.at(i?"stroke":"fill");
            if(enabled[i] && p.at("kind")=="pattern" && p.value("name","").empty())return false;
        }
        return enabled[0] || enabled[1];
    }
    double width=1;
    PerceptualPickerState picker;
    char hex[9]{};
    bool active() const {return tool>=0;}
    void syncHex(){
        if(paints.current().at("kind")=="solid")std::snprintf(hex,sizeof(hex),"%s",shapeHex(color()).c_str());
    }
    bool begin(POINT point){
        if(active() || !shapeStyleReady || !shapeToolsEnabled() || !holdMode || !pieReady ||
           pieAnimating || holdFinished || stabilityInspection || menuToolsVisible() || globalSettings.visible)return false;
        for(int i=0;i<int(shapeToolRows.size());++i){
            if(!shapeToolHit(i,point))continue;
            *this={};
            tool=i;epoch=menuEpoch;anchor=point;
            if(shapeToolActions[i]==std::string_view("tool.line")){channel=1;enabled[0]=false;enabled[1]=true;}
            const Json solid={{"kind","solid"},{"enabled",true},{"rgb",Json::array({0,0,0})}};
            paints.original=paints.draft={{"fill",solid},{"stroke",solid}};
            paints.channel=channel;paints.gradientEditor=true;paints.patterns=canvasPatterns;
            for(const auto& name:paints.patterns)if(name.is_string())requireText(name.get<std::string>());
            syncHex();
            pinned=true;renderedHit=pendingHit=-1;pieReady=false;
            hoverTip.reset();tipVisual.reset();
            publishCapsMenuKeys(false);
            return true;
        }
        return false;
    }
    Json payload() const {
        return {{"fill",value(0)},{"stroke",value(1)},
            {"width",width},{"dash",dash?"dashed":"solid"}};
    }
    bool current() const {
        return active() && epoch==menuEpoch && holdMode && !holdFinished && shapeStyleReady && shapeToolsEnabled();
    }
    void leave(POINT cursor,bool blocked,bool foreground){
        if(!current() || !foreground || IsRectEmpty(&bounds))return;
        if(PtInRect(&bounds,cursor)){entered=true;return;}
        if(!entered || blocked || !valid())return;
        const auto action=shapeToolActions[tool];
        const auto params=payload();
        tool=-1;holdFinished=true;pieReady=false;
        send(action,params);
        setOpacity(0.f);
    }
    void draw(ImVec2 pos,ImVec2 size){
        if(!current()){
            if(epoch==menuEpoch && !holdFinished)send("hide");
            tool=-1;holdFinished=true;return;
        }
        MenuControls::PanelStyle style(scale);
        const float pad=MenuControls::PanelStyle::padding(scale),gap=menuPanelGap*scale,h=menuControlHeight*scale;
        if(paints.patterns.empty() && !canvasPatterns.empty())paints.patterns=canvasPatterns;
        const bool full=enabled[channel] && paints.current().at("kind")=="gradient";
        // Reserve space for the largest editor before positioning the header. Switching
        // channels must never move the clicked button out from under the pointer.
        const float base=menuPanelWidth*scale,standard=perceptualSquareSide(base)+5*(h+gap)+2*pad;
        const auto& ui=ImGui::GetStyle();
        const float gradientWidth=ImGui::CalcTextSize("参数删除重置中点感知").x+8*ui.FramePadding.x+
            3*ui.ItemSpacing.x+ui.ScrollbarSize+2*gap;
        const float wide=std::min(size.x-2*pad,std::max(base,gradientWidth));
        const float inner=full?wide:base,w=inner+2*pad;
        const float tallest=std::min(size.y-2*gap,standard+4*(h+gap));
        const float x=std::clamp(float(anchor.x)-base*.5f-pad,pos.x,std::max(pos.x,pos.x+size.x-wide-2*pad));
        const float y=std::max(std::clamp(float(anchor.y)-pad-h*.5f,pos.y,std::max(pos.y,pos.y+size.y-tallest)),
            float(anchor.y)-standard+pad);
        const float height=std::min(pos.y+size.y-y,full?tallest:standard);
        bounds={LONG(x),LONG(y),LONG(x+w),LONG(y+height)};
        MenuControls::panelFrame(ImGui::GetWindowDrawList(),{x,y},{x+w,y+height},scale);
        ImGui::PushID("canvas-shape-options");
        ImGui::SetCursorScreenPos({x+pad,y+pad});
        const char* channels[]={"填充","描边"};
        if(MenuControls::segments("##channel",channels,channel,scale,true)){
            paints.channel=channel;paints.stop=0;syncHex();
        }
        const char* types[]={"无","纯色","渐变","图案"};
        ImGui::SetCursorScreenPos({x+pad,y+pad+h+gap});
        int kind=enabled[channel]?shapePaintIndex(paints.current().at("kind"))+1:0;
        if(MenuControls::segments("##paint",types,kind,scale,true)){
            enabled[channel]=kind!=0;
            if(kind && paints.current().at("kind")!=shapePaintKinds[kind-1])paints.mode(kind-1);
            syncHex();
        }
        const float body=y+pad+2*(h+gap);
        float row=y+height-pad-2*h-gap;
        ImGui::SetCursorScreenPos({x+pad,body});
        ImGui::PushID(channel);
        if(kind==1){
            auto& rgb=color();
            if(drawPerceptualPicker(picker,rgb,inner,channel?"tool-stroke":"tool-fill"))syncHex();
            ImGui::SetCursorScreenPos({x+pad,body+perceptualSquareSide(inner)+gap});
            const bool accepted=MenuControls::input("##hex","#RRGGBB",hex,sizeof(hex),MenuControls::Emphasis::Accent,inner);
            if(accepted || ImGui::IsItemDeactivatedAfterEdit()){
                parseShapeHex(hex,rgb);syncHex();
            }
        }else if(kind==2){
            if(ImGui::BeginChild("##tool-gradient",{inner,row-body-gap},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar|ImGuiWindowFlags_HorizontalScrollbar)){
                drawSimpleGradient(ImGui::GetContentRegionAvail().x,h,paints);
            }
            ImGui::EndChild();
        }else if(kind==3){
            drawPaintPatterns(paints,inner,false);
        }
        ImGui::PopID();
        ImGui::SetCursorScreenPos({x+pad,row});
        const char* lines[]={"实线","虚线"};
        if(MenuControls::segments("##dash",lines,dash,scale,true))enabled[1]=true;
        ImGui::SameLine();
        const float remaining=x+pad+inner-ImGui::GetCursorScreenPos().x;
        if(MenuControls::number("##width",width,remaining,.1f,.1,1000,"%.1f px"))enabled[1]=true;
        ImGui::SetCursorScreenPos({x+pad,row+h+gap});
        MenuTextStyle small(MenuTextRole::Secondary);
        ImGui::TextDisabled("%s",valid()?"移出后绘制   Esc 取消":"请选择填充或描边");
        ImGui::PopID();
        POINT point{};
        if(!GetCursorPos(&point))return;
        const auto fg=GetForegroundWindow(),owner=GetWindow(window,GW_OWNER);
        const bool foreground=fg==window || (owner && fg==owner && IsWindowEnabled(owner));
        const bool blocked=ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId) || paints.gradientDragging || ImGui::IsAnyItemActive() || ImGui::GetIO().WantTextInput ||
            (GetAsyncKeyState(VK_LBUTTON)&0x8000) || (GetAsyncKeyState(VK_RBUTTON)&0x8000);
        leave(point,blocked,foreground);
    }
};
static CanvasShapePanel canvasShape;
