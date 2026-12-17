#pragma once

// Local tool options only. Never share a shape.paint draft or its live preview.
struct CanvasShapePanel {
    int tool=-1,channel=0,dash=0;
    LPARAM epoch=0;
    POINT anchor{};
    RECT bounds{};
    bool entered=false,loaded=false;
    ULONGLONG started=0;
    std::string error;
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
            started=GetTickCount64();
            if(!selfTest)send("canvas.shape.read",Json{{"tool",shapeToolActions[i]}});
            pinned=true;renderedHit=pendingHit=-1;pieReady=false;
            hoverTip.reset();tipVisual.reset();
            publishCapsMenuKeys(false);
            return true;
        }
        return false;
    }
    void receive(const Json& event){
        if(!active() || loaded || !error.empty() || epoch!=menuEpoch || holdFinished || !holdMode ||
           epoch!=event.value("epoch",LPARAM(-1)) || event.value("tool","")!=shapeToolActions[tool])return;
        if(!event.contains("style")){
            error="未能读取形状设置，请按 Esc 重试";
            return;
        }
        const auto& options=event.at("style");
        width=options.at("width").get<double>();
        dash=options.at("dash")=="dashed"?1:0;
        for(int i=0;i<2;i++){
            const auto* key=i?"stroke":"fill";
            const auto& value=options.at(key);
            enabled[i]=!value.is_null();
            if(value.is_object()){
                paints.draft[key]=value;
                if(value.at("kind")=="gradient"){
                    paints.methodExplicit[i]=true;
                    paints.lastStops[i]=value.at("stops");
                }
            }else paints.draft[key]={{"kind","solid"},{"enabled",true},
                {"rgb",enabled[i]?value:Json::array({0,0,0})}};
        }
        channel=enabled[1] && (!enabled[0] || shapeToolActions[tool]==std::string_view("tool.line"))?1:0;
        paints.original=paints.draft;
        paints.channel=channel;paints.gradientEditor=true;paints.patterns=canvasPatterns;
        for(const auto& name:paints.patterns)if(name.is_string())requireText(name.get<std::string>());
        syncHex();
        loaded=true;
    }
    Json payload() const {
        return {{"fill",value(0)},{"stroke",value(1)},
            {"width",width},{"dash",dash?"dashed":"solid"}};
    }
    bool current() const {
        return active() && epoch==menuEpoch && holdMode && !holdFinished && shapeStyleReady && panelKind==1 && !inputFocused;
    }
    void publishExit(bool ready){
        if(selfTest || !window)return;
        if(!ready){RemovePropW(window,shapeExitEpoch);return;}
        const auto lo=shapePointHandle(bounds.left,bounds.top),hi=shapePointHandle(bounds.right,bounds.bottom);
        if(GetPropW(window,shapeExitEpoch)==reinterpret_cast<HANDLE>(epoch) &&
           GetPropW(window,shapeExitMin)==lo && GetPropW(window,shapeExitMax)==hi)return;
        RemovePropW(window,shapeExitEpoch);
        if(SetPropW(window,shapeExitMin,lo) && SetPropW(window,shapeExitMax,hi))
            SetPropW(window,shapeExitEpoch,reinterpret_cast<HANDLE>(epoch));
    }
    void leave(POINT cursor,bool blocked,bool foreground){
        if(!current() || !loaded || !shapeToolsEnabled() || !foreground || IsRectEmpty(&bounds))return;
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
        if(!loaded || !shapeToolsEnabled()){
            if(!loaded && GetTickCount64()-started>6000)error="读取超时，请按 Esc 重试";
            const char* message=error.empty()?"正在读取形状设置…":error.c_str();
            const float w=std::max(menuPanelWidth*scale,ImGui::CalcTextSize(message).x)+2*pad;
            const float x=std::clamp(float(anchor.x)-w*.5f,pos.x,std::max(pos.x,pos.x+size.x-w));
            const float y=std::clamp(float(anchor.y)-pad-h*.5f,pos.y,std::max(pos.y,pos.y+size.y-h-2*pad));
            MenuControls::panelFrame(ImGui::GetWindowDrawList(),{x,y},{x+w,y+h+2*pad},scale);
            ImGui::SetCursorScreenPos({x+pad,y+pad});
            ImGui::TextUnformatted(message);
            return;
        }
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
        if(PtInRect(&bounds,point))entered=true;
        publishExit(entered && valid() && !blocked && foreground && shapeToolsEnabled());
        leave(point,blocked,foreground);
    }
};
static CanvasShapePanel canvasShape;
