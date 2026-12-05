#pragma once

namespace PaintHistory {
static std::filesystem::path path;
static Json items;
static std::string feedback;

static std::string model(const Json& paint) {
    const auto& color=paint.at("kind")=="solid"?paint:paint.at("stops").at(0);
    return color.contains("native")?color.at("native").at("model").get<std::string>():"rgb";
}
static Json portable(Json paint) {
    paint.erase("enabled");paint.erase("width");
    if(paint.contains("stops"))for(auto& node:paint.at("stops"))node.erase("origin");
    return paint;
}
static bool valid(const Json& p) {
    try {
        if(!p.is_object())return false;
        const auto kind=p.at("kind");
        if(kind!="solid" && kind!="gradient")return false;
        const auto space=model(p);
        const auto color=[&](const Json& node){
            if(space=="rgb")return node.at("rgb").is_array() && node.at("rgb").size()==3 &&
                std::all_of(node.at("rgb").begin(),node.at("rgb").end(),[](const Json& n){return n.is_number() && n>=0 && n<=255;});
            const auto& c=node.at("native");const auto& v=c.at("values");
            const size_t count=space=="gray"?1:space=="lab"?3:space=="cmyk"?4:0;
            if(!count || c.at("model")!=space || !v.is_array() || v.size()!=count)return false;
            for(size_t i=0;i<count;++i){
                const bool chroma=space=="lab" && i>0;
                if(!v[i].is_number() || v[i]<(chroma?-128:0) || v[i]>(chroma?127:100))return false;
            }
            return true;
        };
        if(kind=="solid")return color(p);
        for(const char* lane:{"stops","opacity_stops"}){
            if(!p.contains(lane) && std::string_view(lane)=="opacity_stops")continue;
            const auto& nodes=p.at(lane);
            if(!nodes.is_array() || nodes.empty() || nodes.size()>32)return false;
            int last=-1;
            for(const auto& n:nodes){
                if(!n.at("location").is_number_integer() || n.at("location")<std::max(last,0) || n.at("location")>4096)return false;
                last=n.at("location");
                if(n.contains("midpoint") && (!n.at("midpoint").is_number_integer() || n.at("midpoint")<0 || n.at("midpoint")>100))return false;
                if(std::string_view(lane)=="stops"){if(!color(n))return false;}
                else if(!n.at("opacity").is_number() || n.at("opacity")<0 || n.at("opacity")>100)return false;
                if(p.contains("options") && !n.contains("midpoint"))return false;
            }
        }
        if(p.at("method")!="classic" && p.at("method")!="perceptual" && p.at("method")!="linear")return false;
        if(p.contains("options")){
            if(!p.contains("opacity_stops"))return false;
            const auto& opts=p.at("options");
            if(!opts.is_object())return false;
            for(const auto& [key,v]:opts.items()){
                if(key=="style"){if(v!="linear" && v!="angle" && v!="radial" && v!="reflected" && v!="diamond")return false;}
                else if(key=="align" || key=="dither" || key=="reverse"){if(!v.is_boolean())return false;}
                else if(!v.is_number())return false;
            }
        }
        return true;
    }catch(const Json::exception&){return false;}
}
static bool compatible(const Json& row,const Json& target){
    if(!valid(row) || row.at("kind")!=target.at("kind") || model(row)!=model(target) ||
       row.contains("options")!=target.contains("options") || row.contains("opacity_stops")!=target.contains("opacity_stops"))return false;
    if(row.contains("options")){
        for(const auto& [key,value]:target.at("options").items())if(!row.at("options").contains(key))return false;
    }
    return true;
}
static bool load(Json& data){
    data=Json::object();
    if(path.empty())return false;
    std::error_code ec;
    if(!std::filesystem::exists(path,ec))return !ec;
    if(std::filesystem::file_size(path,ec)>2*1024*1024 || ec)return false;
    std::ifstream file(path,std::ios::binary);
    if(!file)return false;
    data=Json::parse(file,nullptr,false);
    if(!data.is_object())return false;
    for(auto& [key,rows]:data.items())if(!rows.is_array() || rows.size()>32)return false;
    return true;
}
static bool save(const Json& value,bool pinned,bool remove=false){
    if(path.empty() || !valid(value))return false;
    const auto lock=CreateFileW((path.wstring()+L".lock").c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(lock==INVALID_HANDLE_VALUE)return false;
    struct Guard {HANDLE file;~Guard(){CloseHandle(file);}} guard{lock};
    Json data;
    if(!load(data))return false;
    const auto key=value.at("kind").get<std::string>()+(pinned?"-saved":"-recent");
    auto& rows=data[key];if(rows.is_null())rows=Json::array();
    auto entry=portable(value);
    if(!remove && !rows.empty() && rows.front()==entry){items=std::move(data);return true;}
    auto prev=std::find(rows.begin(),rows.end(),entry);
    if(prev!=rows.end())rows.erase(prev);
    if(!remove){
        if(pinned && rows.size()>=32)return false;
        rows.insert(rows.begin(),std::move(entry));
    }
    if(!pinned && rows.size()>12)rows.erase(rows.end()-1);
    const auto tmp=path.wstring()+L".tmp";
    {std::ofstream stream(std::filesystem::path(tmp),std::ios::binary|std::ios::trunc);stream<<data.dump();stream.close();if(!stream)return false;}
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
    items=std::move(data);return true;
}
static bool button(Json& paint,float scale){
    if(MenuControls::button("历史",scale,true)){
        feedback.clear();
        if(!load(items)){items=Json::object();feedback="历史记录读取失败";}
        ImGui::OpenPopup("##paint-history");
    }
    if(!ImGui::IsPopupOpen("##paint-history"))return false;
    bool picked=false;
    MenuControls::PanelStyle panelStyle(scale);
    if(ImGui::BeginPopup("##paint-history")){
        if(MenuControls::button("保存当前",scale,true))feedback=save(paint,true)?"已保存":"保存失败或已满";
        if(!feedback.empty()){ImGui::SameLine();ImGui::TextUnformatted(feedback.c_str());}
        Json removed;
        for(bool pinned:{true,false}){
            ImGui::SeparatorText(pinned?"已保存":"最近使用");
            const auto key=paint.at("kind").get<std::string>()+(pinned?"-saved":"-recent");
            int count=0;
            if(items.contains(key))for(const auto& row:items.at(key)){
                if(!compatible(row,paint))continue;
                if(count%5)ImGui::SameLine();
                ImGui::PushID(key.c_str());ImGui::PushID(count++);
                const auto at=ImGui::GetCursorScreenPos();const float height=ImGui::GetFrameHeight(),width=height*1.6f;
                const bool click=ImGui::InvisibleButton("paint",{width,height});
                auto* draw=ImGui::GetWindowDrawList();const bool solid=row.at("kind")=="solid";
                const auto rgb=[](const Json& c){const auto& v=c.at("rgb");return ImGui::ColorConvertFloat4ToU32({v[0].get<float>()/255.f,v[1].get<float>()/255.f,v[2].get<float>()/255.f,1.f});};
                if(model(row)=="rgb"){
                    if(solid)draw->AddRectFilled(at,{at.x+width,at.y+height},rgb(row),ImGui::GetStyle().FrameRounding);
                    else {
                        const auto& stops=row.at("stops");float left=0;auto last=rgb(stops.front());
                        for(const auto& stop:stops){float x=width*stop.at("location").get<float>()/4096;
                            auto next=rgb(stop);if(x>left)draw->AddRectFilledMultiColor({at.x+left,at.y},{at.x+x,at.y+height},last,next,next,last);
                            left=x;last=next;}
                        if(left<width)draw->AddRectFilled({at.x+left,at.y},{at.x+width,at.y+height},last);
                    }
                }else draw->AddText(at,ImGui::GetColorU32(ImGuiCol_Text),model(row).c_str());
                draw->AddRect(at,{at.x+width,at.y+height},ImGui::GetColorU32(ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_Border),ImGui::GetStyle().FrameRounding);
                if(ImGui::IsItemHovered()){
                    if(solid && model(row)=="rgb"){const auto& c=row.at("rgb");ImGui::SetTooltip("#%02X%02X%02X",int(c[0]),int(c[1]),int(c[2]));}
                    else if(!solid)ImGui::SetTooltip("%s · %d 色标",row.value("options",Json::object()).value("style",std::string("渐变")).c_str(),int(row.at("stops").size()));
                }
                if(pinned && ImGui::BeginPopupContextItem("##saved-actions")){
                    if(MenuControls::button("移除收藏",scale,true)){removed=row;ImGui::CloseCurrentPopup();}
                    ImGui::EndPopup();
                }
                if(click){
                    Json out=row;out["enabled"]=true;if(paint.contains("width"))out["width"]=paint.at("width");
                    if(out.contains("options"))for(auto it=out["options"].begin();it!=out["options"].end();){
                        if(!paint.at("options").contains(it.key()))it=out["options"].erase(it);else ++it;
                    }
                    paint=std::move(out);picked=true;ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();ImGui::PopID();
            }
            if(!count)ImGui::TextDisabled("暂无记录");
        }
        if(!removed.is_null())feedback=save(removed,true,true)?"已移除":"移除失败";
        ImGui::EndPopup();
    }
    return picked;
}
}
