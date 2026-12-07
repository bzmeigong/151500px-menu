#pragma once

// DirectWrite layout and hit testing, canvas background, and draft editing.
// Included by ToolsPanelHost.h after the shared editor declaration.

inline void MenuToolsPanel::rotateViewTo(float degrees){
    const float next=std::remainder(degrees,360.f);
    canvasPan=CanvasViewTransform({},next-canvasAngle).apply(canvasPan);
    canvasAngle=next;
}

inline int MenuToolsPanel::groupCallback(ImGuiInputTextCallbackData* data){
    if(data->EventFlag==ImGuiInputTextFlags_CallbackCharFilter)return 0;
    auto& cursor=*static_cast<GroupCursor*>(data->UserData);
    if(cursor.hit>=0 && cursor.text==std::string_view(data->Buf,data->BufTextLen)){
        data->SelectionStart=cursor.anchor;data->CursorPos=data->SelectionEnd=cursor.hit;
    }
    cursor.start=data->SelectionStart;cursor.end=data->SelectionEnd;cursor.cursor=data->CursorPos;
    return 0;
}

inline bool MenuToolsPanel::shapeGroup(GroupLayout& layout,std::array<int,2> range,float width,float em){
    auto* painter=scopedStyles?canvasGlyphTarget.prepare(device):nullptr;
    if(!painter)return false;
    if(layout.generation==draftGeneration && layout.deviceGeneration==canvasGlyphTarget.generation() &&
       layout.first==range[0] && layout.last==range[1] && layout.width==width && layout.em==em)return layout.ready;
    layout.generation=draftGeneration;layout.deviceGeneration=canvasGlyphTarget.generation();
    layout.first=range[0];layout.last=range[1];layout.width=width;layout.em=em;
    return layout.ready=shapeDraftRange(std::string_view(draft+range[0],range[1]-range[0]),range[0],styleDraft,false,
        width,1048576.f,em,0,true,*painter,layout.rows);
}

inline std::string MenuToolsPanel::splitRule()const{return std::to_string(splitMode)+"|"+std::to_string(splitLayout)+"|"+grouping+"|"+separator;}

inline bool MenuToolsPanel::hasSplitFields()const{
    return mode=="typeset" && textTab==3 && !groupFields.empty() && groupDraft==draft && groupRule==splitRule();
}

inline void MenuToolsPanel::replaceSplitFields(std::vector<std::array<int,2>> ranges){
    // ImGui retains the active input's own buffer. Keep its group untouched
    // until editing ends, then give the new ranges fresh widget identities.
    if(groupFields!=ranges && groupFieldActive){
        pendingGroupFields=std::move(ranges);pendingGroupGeneration=draftGeneration;
        return;
    }
    if(groupFields!=ranges)++groupFieldRevision;
    groupFields=std::move(ranges);groupDraft=draft;groupRule=splitRule();
    pendingGroupFields.clear();pendingGroupGeneration=-1;
}

inline void MenuToolsPanel::applyPendingSplitFields(){
    if(pendingGroupGeneration<0)return;
    if(pendingGroupGeneration!=draftGeneration || textTab!=3){
        pendingGroupFields.clear();pendingGroupGeneration=-1;
    }else if(!groupFieldActive)replaceSplitFields(std::move(pendingGroupFields));
}

inline void MenuToolsPanel::replaceGroupText(size_t index,std::string_view text){
    auto& range=groupFields[index];
    const int previous=range[1]-range[0];
    const int delta=int(text.size())-previous;
    groupDraft.replace(range[0],previous,text);
    std::memcpy(draft,groupDraft.c_str(),groupDraft.size()+1);
    range[1]+=delta;
    for(size_t j=index+1;j<groupFields.size();++j){groupFields[j][0]+=delta;groupFields[j][1]+=delta;}
}

inline void MenuToolsPanel::drawGroupFields(ImVec2 at,float width,float em,ImU32 ink,float scale,bool reference){
    groupFieldActive=false;
    if(width<=0 || !hasSplitFields())return;
    splitCanvasBounds=ImRect(at,at);
    ImGui::PushID("##canvas-split-fields");ImGui::PushID(draftBufferId);ImGui::PushID(groupFieldRevision);
    const float inset=menuCompactGap*scale;
    const float inner=std::max(1.f,width-2*inset);
    auto* draw=ImGui::GetWindowDrawList();
    auto* font=menuFont(MenuTextRole::Body);
    const auto& io=ImGui::GetIO();
    if(!io.MouseDown[0] || composingText())pickingGroup=-1;
    for(size_t i=0;i<groupFields.size();++i){
        auto& range=groupFields[i];
        const int bytes=range[1]-range[0];
        const int room=int(sizeof(draft))-int(groupDraft.size())+bytes;
        if(range[0]<0 || bytes<0 || range[1]>int(groupDraft.size()) || room<=bytes)break;
        ImGui::PushID(int(i));
        if(groupBuffer.size()<size_t(room))groupBuffer.resize(room);
        std::memcpy(groupBuffer.data(),draft+range[0],bytes);groupBuffer[bytes]=0;
        const char* content=groupBuffer.data();
        auto& layout=groupLayouts[i];
        const bool styled=shapeGroup(layout,range,inner,em);
        float height=styled?layout.rows.back().bottom:font->CalcTextSizeA(em,FLT_MAX,inner,content,content+bytes).y;
        if(!styled && bytes && content[bytes-1]=='\n')height+=em;
        height=std::max(em,height);
        height=std::ceil(height)+2*inset;
        const ImVec2 end={at.x+width,at.y+height};
        if(reference)draw->AddRectFilled(at,end,ImGui::GetColorU32(ImGuiCol_FrameBg));
        const ImVec2 origin={at.x+inset,at.y+inset};
        GroupCursor cursor{std::clamp(selectionStart-range[0],0,bytes),std::clamp(selectionEnd-range[0],0,bytes),
            std::clamp(cursorPos-range[0],0,bytes),0,-1,std::string_view(draft+range[0],bytes)};
        if(styled && !composingText()){
            const bool click=ImGui::IsMouseHoveringRect(origin,{origin.x+inner,end.y}) && ImGui::IsMouseClicked(0);
            if(click || pickingGroup==int(i)){
                const int clicks=click?ImGui::GetMouseClickedCount(0):1;
                const int hit=layoutByteAt(layout.rows,{io.MousePos.x-origin.x,io.MousePos.y-origin.y},cursor.text,cursor.cursor,clicks==1);
                if(click){
                    pickingGroup=int(i);
                    groupAnchor=io.KeyShift?(cursor.cursor==cursor.start?cursor.end:cursor.start):hit;
                }
                cursor.hit=hit;cursor.anchor=groupAnchor;
                if(clicks>1){
                    pickingGroup=-1;
                    const auto selected=canvasClickRange(cursor.text,hit,clicks);
                    cursor.anchor=selected[0];cursor.hit=selected[1];
                }
            }
        }
        ImGui::SetCursorScreenPos(origin);
        if(focusGroupAfterPaste==int(i)){
            ImGui::SetKeyboardFocusHere();cursor.hit=cursor.anchor=cursor.cursor;focusGroupAfterPaste=-1;
        }
        if(styled && ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
           ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(origin,end)){
            const int hit=range[0]+layoutByteAt(layout.rows,{io.MousePos.x-origin.x,io.MousePos.y-origin.y},cursor.text,cursor.cursor);
            if(hit<std::min(selectionStart,selectionEnd) || hit>std::max(selectionStart,selectionEnd) ||
               std::min(selectionStart,selectionEnd)<range[0] || std::max(selectionStart,selectionEnd)>range[1]){
                selectionStart=selectionEnd=cursorPos=hit;cursor.hit=cursor.anchor=hit-range[0];
            }
        }
        const int previousGeneration=draftGeneration;
        const bool active=editDraftWidget(scale,[&]{
            return MenuControls::canvasText("##group-text",groupBuffer.data(),room,{inner,height-inset},em,ink,
                true,!styled,groupCallback,&cursor,true);
        },int(i));
        const bool changed=draftGeneration!=previousGeneration;
        groupFieldActive|=active;
        if(active && focusGroupAfterPaste!=int(i)){
            selectionStart=range[0]+cursor.start;selectionEnd=range[0]+cursor.end;cursorPos=range[0]+cursor.cursor;
            if(cursor.start!=cursor.end){
                lastSelectionStart=std::min(selectionStart,selectionEnd);lastSelectionEnd=std::max(selectionStart,selectionEnd);
            }
        }
        if(styled && (!changed || shapeGroup(layout,range,inner,em))){
            const auto units=[&](int byte){return byte>0?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
                draft+range[0],std::min(byte,range[1]-range[0]),nullptr,0):0;};
            draw->PushClipRect(origin,end,true);
            drawLayoutSelection(*draw,CanvasViewTransform({},0),origin,{1,1},ink,active,false,layout.rows,
                inner,height-inset,units(cursor.start),units(cursor.end),units(cursor.cursor));
            draw->PopClipRect();
        }
        draw->AddRect(at,end,ImGui::GetColorU32(active?ImGuiCol_NavCursor:ImGuiCol_Border),0,0,menuControlBorder*scale);
        splitCanvasBounds.Max=end;at.y=end.y+inset;
        ImGui::PopID();
    }
    ImGui::PopID();ImGui::PopID();ImGui::PopID();
}

inline void MenuToolsPanel::loadViewSettings(const Json& value) {
    backgroundMode=value.value("background",0);
    const auto rgb=value.value("rgb",std::array<float,3>{1,1,1});
    std::copy(rgb.begin(),rgb.end(),backgroundRgb);
    canvasZoom=value.value("zoom",1.f);canvasPan={};canvasAngle=0;
    canvasZoomMode=canvasZoomDragging=canvasRotating=canvasPanning=false;
    const int scope=value.value("scope",0);
    scopeExplicit=scope!=0;styleScope=std::max(0,scope-1);
    editorStyleRange={-1,-1,-1,-1};
    viewDirty=false;
}

inline void MenuToolsPanel::changedView(){viewDirty=true;lastViewChange=ImGui::GetTime();}

inline void MenuToolsPanel::saveViewSettings(bool reset) {
    if(!viewDirty && !reset)return;
    const Json value=reset?Json(nullptr):Json{{"background",backgroundMode},
        {"rgb",std::array<float,3>{backgroundRgb[0],backgroundRgb[1],backgroundRgb[2]}},
        {"zoom",canvasZoom},{"scope",scopeExplicit?styleScope+1:0}};
    sendMenuTool("menu.tools.preferences",Json{{"view_settings",value}});
    viewDirty=false;
}

inline std::vector<int> MenuToolsPanel::textUnitPositions(std::string_view value){
    std::vector<int> positions;
    for(int at=0;at<int(value.size());){
        unsigned code=0;
        const int bytes=ImTextCharFromUtf8(&code,value.data()+at,value.data()+value.size());
        positions.push_back(at);
        if(bytes==4)positions.push_back(at);
        at+=std::max(1,bytes);
    }
    positions.push_back(int(value.size()));
    positions.push_back(int(value.size())+1);
    return positions;
}

inline void MenuToolsPanel::clearProof(){
    for(auto** image:{&proofImage,&sharpProofImage})if(*image){(*image)->Release();*image=nullptr;}
    proofCurrent=false;sharpProofScale=sharpAttempt=1;
}

inline bool MenuToolsPanel::loadPixels(int w,int h,const void* pixels,ID3D11ShaderResourceView** proof){
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{pixels,UINT(w*4),0};ID3D11Texture2D* texture=nullptr;
    if(!device || FAILED(device->CreateTexture2D(&desc,&data,&texture)))return false;
    ID3D11ShaderResourceView* view=nullptr;
    const auto created=device->CreateShaderResourceView(texture,nullptr,&view);texture->Release();
    if(FAILED(created))return false;
    if(proof){if(*proof)(*proof)->Release();*proof=view;}
    else {thumbnail=view;thumbnailSize={float(w),float(h)};}
    return true;
}

inline std::wstring MenuToolsPanel::wideText(std::string_view text){
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    std::wstring result(length,L'\0');
    if(length)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),length);
    return result;
}

inline bool MenuToolsPanel::layoutLocalDraft(float width,float height,float em,bool processed,ImU32 bodyInk){
    auto* painter=scopedStyles?canvasGlyphTarget.prepare(device):nullptr;
    if(!painter)return false;
    const std::string_view plan=processed?std::string_view(planId):std::string_view{};
    if(localGlyphDevice==canvasGlyphTarget.generation() && localDraftGeneration==draftGeneration &&
       std::string_view(localLayoutPlan)==plan && width==localDraftWidth && height==localDraftHeight && localDraftEm==em && localDraftInk==bodyInk)
        return localDraftReady;
    localGlyphDevice=canvasGlyphTarget.generation();
    localDraftGeneration=draftGeneration;localDraftWidth=width;localDraftHeight=height;localDraftEm=em;
    localLayoutPlan=plan;localDraftInk=bodyInk;
    const std::string_view text=processed?std::string_view(resultValue):std::string_view(draft);
    TextStyleDraft resultStyles;
    const auto* styles=&styleDraft;
    if(processed && !resultDraftOrigins.empty()){
        const auto before=textUnitPositions(draft);
        resultStyles=styleDraft;
        const auto after=textUnitPositions(text);
        resultStyles.remap([&](int byte,bool){return mapResultByte(byte,before,after);});
        styles=&resultStyles;
    }
    return localDraftReady=shapeDraftRange(text,0,*styles,processed,width,height,em,bodyInk,
        hasParagraphMetrics() || canvasWrap,*painter,localLayout);
}

inline bool MenuToolsPanel::shapeDraftRange(std::string_view text,int start,const TextStyleDraft& styles,bool processed,
                     float width,float height,float em,ImU32 bodyInk,bool wrap,ID2D1RenderTarget& painter,DraftRows& rows){
    const auto positions=textUnitPositions(text);
    const auto unitsAt=[&](int byte){return int(std::lower_bound(positions.begin(),positions.end(),byte)-positions.begin());};
    const bool listed=processed && textTab==4?listMode!=2:listParagraphsManaged();
    std::vector<FontSampleRaster::DraftParagraph> paragraphs;
    const int length=int(text.size());
    const auto number=[](const std::string& text,float fallback){
        char* end=nullptr;const float n=std::strtof(text.c_str(),&end);
        return end==text.c_str() || *end || !std::isfinite(n)?fallback:n;
    };
    const auto at=[&](const char* key,int byte,bool edited=true){
        return styles.current(key,{start+byte,start+byte},displayStyle,edited);
    };
    const auto referenceSize=sourceStyles.is_object() && sourceStyles.contains("size") && sourceStyles.at("size").is_string()?
        sourceStyles.at("size").get<std::string>():styleDraft.current("size",{0,0},displayStyle,false);
    const float point=em/std::max(1.f,number(referenceSize,number(styleDraft.current("size",{0,0},displayStyle,false),12.f)));
    auto hover=activeStyleRange(false);
    for(auto& pos:hover)pos=std::clamp(pos-start,0,length);
    std::vector<int> breaks{0,length};
    for(const auto* map:{&styles.source,&styles.edits})for(const auto& [key,runs]:*map){
        if(paragraphProperty(key))continue;
        for(const auto& run:runs){
            if(run.first>start && run.first<start+length)breaks.push_back(run.first-start);
            if(run.last>start && run.last<start+length)breaks.push_back(run.last-start);
        }
    }
    if(!processed && !fontPreview.empty()){breaks.push_back(hover[0]);breaks.push_back(std::min(length,hover[1]));}
    std::sort(breaks.begin(),breaks.end());breaks.erase(std::unique(breaks.begin(),breaks.end()),breaks.end());
    struct Feature {const char* key;DWRITE_FONT_FEATURE_TAG tag;};
    static constexpr Feature features[]={
        {"ligature",DWRITE_FONT_FEATURE_TAG_STANDARD_LIGATURES},{"contextualLigatures",DWRITE_FONT_FEATURE_TAG_CONTEXTUAL_LIGATURES},
        {"stylisticAlternates",DWRITE_FONT_FEATURE_TAG_STYLISTIC_ALTERNATES},{"swash",DWRITE_FONT_FEATURE_TAG_SWASH},
        {"titling",DWRITE_FONT_FEATURE_TAG_TITLING},{"ornaments",static_cast<DWRITE_FONT_FEATURE_TAG>(DWRITE_MAKE_OPENTYPE_TAG('o','r','n','m'))},
        {"fractions",DWRITE_FONT_FEATURE_TAG_FRACTIONS},{"ordinals",DWRITE_FONT_FEATURE_TAG_ORDINALS},
    };
    for(int first=0;first<=length;){
        int last=first;while(last<length && text[last]!='\n')++last;
        FontSampleRaster::DraftParagraph paragraph;
        paragraph.text=wideText(text.substr(first,last-first));
        paragraph.left=number(at("startIndent",first),0)*point;
        paragraph.right=number(at("endIndent",first),0)*point;
        paragraph.first=number(at("firstLineIndent",first),0)*point;
        paragraph.before=number(at("spaceBefore",first),0)*point;paragraph.after=number(at("spaceAfter",first),0)*point;
        paragraph.leading=number(at("leading",first),0)*point;
        const auto align=at("align",first);
        if(align=="居中")paragraph.align=DWRITE_TEXT_ALIGNMENT_CENTER;
        else if(align=="右对齐")paragraph.align=DWRITE_TEXT_ALIGNMENT_TRAILING;
        else if(align.find("两端对齐")!=std::string::npos)paragraph.align=DWRITE_TEXT_ALIGNMENT_JUSTIFIED;
        if(listed && paragraph.align==DWRITE_TEXT_ALIGNMENT_LEADING){
            const auto leading=paragraph.text.find_first_not_of(L" \t");
            const auto delimiter=paragraph.text.find_first_of(L" \t",leading);
            if(delimiter!=std::wstring::npos && delimiter-leading<=32 &&
               paragraph.text[delimiter]==L'\t' && delimiter+1<paragraph.text.size()){
                paragraph.markerEnd=UINT32(delimiter+1);
                paragraph.listLevel=std::min<size_t>(5,(leading+3)/4);
            }
        }
        const int firstUnit=unitsAt(first);
        for(int offset=first;offset<last;){
            const int end=std::min(last,*std::upper_bound(breaks.begin(),breaks.end(),offset));
            unsigned int rgb=0;
            const auto color=at("color",offset);
            if(color.size()==7 && color[0]=='#')std::sscanf(color.c_str(),"#%x",&rgb);
            const auto font=!processed && !fontPreview.empty() && offset>=hover[0] && offset<hover[1]?fontPreview:at("fontPostScriptName",offset);
            const float size=std::clamp(number(at("size",offset),12.f)*point,.01f,65536.f);
            const int unit=unitsAt(offset);
            FontSampleRaster::DraftRun run{{UINT32(unit-firstUnit),UINT32(unitsAt(end)-unit)},
                wideText(font),size,number(at("tracking",offset),0)*size/1000,
                {float((rgb>>16)&255)/255,float((rgb>>8)&255)/255,float(rgb&255)/255},
                at("syntheticBold",offset)=="开启",at("syntheticItalic",offset)=="开启",
                at("underline",offset)=="开启",at("strikethrough",offset)=="开启",{}};
            if(bodyInk && !(color.size()==7 && color[0]=='#')){
                const auto color=ImGui::ColorConvertU32ToFloat4(bodyInk);
                run.rgb={color.x,color.y,color.z};
            }
            for(const auto& feature:features){
                const auto value=at(feature.key,offset);
                if(value=="开启" || value=="关闭")run.features.push_back({feature.tag,value=="开启"?1u:0u});
            }
            const auto caps=at("fontCaps",offset),baseline=at("baseline",offset),figures=at("figureStyle",offset);
            if(caps=="小型大写")run.features.push_back({DWRITE_FONT_FEATURE_TAG_SMALL_CAPITALS,1});
            if(baseline=="上标")run.features.push_back({DWRITE_FONT_FEATURE_TAG_SUPERSCRIPT,1});
            if(baseline=="下标")run.features.push_back({DWRITE_FONT_FEATURE_TAG_SUBSCRIPT,1});
            if(figures=="比例等高" || figures=="比例旧式")run.features.push_back({DWRITE_FONT_FEATURE_TAG_PROPORTIONAL_FIGURES,1});
            if(figures=="等宽等高" || figures=="等宽旧式")run.features.push_back({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES,1});
            if(figures=="比例等高" || figures=="等宽等高")run.features.push_back({DWRITE_FONT_FEATURE_TAG_LINING_FIGURES,1});
            if(figures=="比例旧式" || figures=="等宽旧式")run.features.push_back({DWRITE_FONT_FEATURE_TAG_OLD_STYLE_FIGURES,1});
            paragraph.runs.push_back(std::move(run));offset=end;
        }
        paragraphs.push_back(std::move(paragraph));
        if(last==length)break;
        first=last+1;
    }
    return fontRaster.layoutDraft(paragraphs,width,height,em,wrap,painter,rows);
}

inline int MenuToolsPanel::layoutByteAt(const DraftRows& rows,ImVec2 point,std::string_view text,int fallback,bool caret){
    const auto row=std::lower_bound(rows.begin(),rows.end(),point.y,
        [](const auto& para,float y){return para.bottom<y;});
    if(row==rows.end())return int(text.size());
    const auto& span=row->marker.text && point.y<=row->firstLineBottom && point.x<row->x?
        row->marker:static_cast<const FontSampleRaster::DraftFragment&>(*row);
    DWRITE_HIT_TEST_METRICS hit{};BOOL trailing=FALSE,inside=FALSE;
    if(FAILED(span.text->HitTestPoint(point.x-span.x,point.y-span.y,&trailing,&inside,&hit)))return fallback;
    const auto unit=span.start+std::min(span.length,hit.textPosition+(caret && trailing?hit.length:0));
    const char* const end=text.data()+text.size();
    const char* byte=text.data();
    for(UINT32 next=0;next<unit && byte<end;){
        unsigned int ch=0;
        const int consumed=ImTextCharFromUtf8(&ch,byte,end);
        next+=ch>0xffff?2:1;
        if(!consumed || next>unit)break;
        byte+=consumed;
    }
    return int(byte-text.data());
}

inline int MenuToolsPanel::canvasByteAt(ImVec2 point,std::string_view text,bool caret)const{return layoutByteAt(localLayout,point,text,cursorPos,caret);}

inline int MenuToolsPanel::canvasByteAt(ImVec2 point)const{return canvasByteAt(point,draft);}

inline std::array<int,2> MenuToolsPanel::canvasClickRange(std::string_view text,int at,int clicks){
    const int length=int(text.size());
    at=std::clamp(at,0,length);
    if(clicks<2 || !length)return {at,at};
    int lo=at,hi=at;
    if(clicks>=3){
        while(lo>0 && text[lo-1]!='\n')--lo;
        while(hi<length && text[hi]!='\n')++hi;
        return {lo,hi};
    }
    const char* begin=text.data();
    const auto previous=[&](int i){return int(ImTextFindPreviousUtf8Codepoint(begin,begin+i)-begin);};
    if(at==length)at=previous(at);
    const auto kind=[&](int i,int& bytes){
        unsigned int cp=0;
        bytes=std::max(1,ImTextCharFromUtf8(&cp,begin+i,begin+length));
        if(cp=='\n' || cp=='\r')return 0;
        if(cp=='_')return 1;
        if(cp>0xffff)return cp>=0x20000 && cp<=0x323af?2:3;
        const WCHAR ch=WCHAR(cp);WORD flags=0,script=0;
        GetStringTypeW(CT_CTYPE1,&ch,1,&flags);GetStringTypeW(CT_CTYPE3,&ch,1,&script);
        if(flags&C1_SPACE)return 4;
        if(script&C3_IDEOGRAPH)return 2;
        if((flags&(C1_ALPHA|C1_DIGIT)) || (script&(C3_NONSPACING|C3_DIACRITIC)))return 1;
        return 3;
    };
    int bytes=0;
    const int type=kind(at,bytes);
    lo=at;hi=at+bytes;
    if(type!=0 && type!=3){
        while(lo>0){const int prev=previous(lo);if(kind(prev,bytes)!=type)break;lo=prev;}
        while(hi<length && kind(hi,bytes)==type)hi+=bytes;
    }
    return {lo,hi};
}

inline void MenuToolsPanel::beginCanvasSelection(ImVec2 point){
    const int clicks=ImGui::GetMouseClickedCount(0);
    const int at=canvasByteAt(point,draft,clicks==1);
    const auto range=canvasClickRange(draft,at,clicks);
    canvasPicking=true;canvasClickCount=clicks;
    canvasSelectionAnchor=clicks==1 && ImGui::GetIO().KeyShift?(cursorPos==selectionStart?selectionEnd:selectionStart):range[0];
    canvasPickedByte=range[1];
}

inline void MenuToolsPanel::drawGlyphs(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,
                       float width,float height,const std::vector<FontSampleRaster::DraftLayout>& layout,int skip){
    struct GlyphDraw {
        const std::vector<FontSampleRaster::DraftLayout>* paragraphs;
        ImVec2 at,right,down;
        float width,height;
        int skip;
        bool axisAligned;
    };
    const auto origin=view.apply(at),right=view.apply({at.x+factor.x,at.y}),down=view.apply({at.x,at.y+factor.y});
    GlyphDraw glyphs{&layout,origin,{right.x-origin.x,right.y-origin.y},{down.x-origin.x,down.y-origin.y},
        width,height,skip,view.sine==0.f && view.cosine==1.f};
    draw.AddCallback([](const ImDrawList*,const ImDrawCmd* command){
        const auto& glyphs=*static_cast<const GlyphDraw*>(command->UserCallbackData);
        const auto& data=*ImGui::GetDrawData();
        const auto* state=static_cast<ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
        auto* gpu=state->DeviceContext;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
        gpu->OMGetRenderTargets(1,view.GetAddressOf(),nullptr);
        gpu->OMSetRenderTargets(0,nullptr,nullptr);
        if(auto* painter=canvasGlyphTarget.prepare(state->Device);painter && canvasGlyphTarget.bind(view.Get())){
            const auto scale=data.FramebufferScale;
            const auto screen=[&](float x,float y){return D2D1::Point2F((x-data.DisplayPos.x)*scale.x,(y-data.DisplayPos.y)*scale.y);};
            const auto min=screen(command->ClipRect.x,command->ClipRect.y),max=screen(command->ClipRect.z,command->ClipRect.w);
            const auto origin=screen(glyphs.at.x,glyphs.at.y);
            const auto ink=canvasGlyphTarget.blackBrush();
            if(min.x<max.x && min.y<max.y && ink){
                painter->BeginDraw();
                painter->SetTransform(D2D1::Matrix3x2F::Identity());
                painter->PushAxisAlignedClip(D2D1::RectF(min.x,min.y,max.x,max.y),D2D1_ANTIALIAS_MODE_ALIASED);
                painter->SetTransform(D2D1::Matrix3x2F(glyphs.right.x*scale.x,glyphs.right.y*scale.y,
                    glyphs.down.x*scale.x,glyphs.down.y*scale.y,origin.x,origin.y));
                Microsoft::WRL::ComPtr<ID2D1Factory> factory;
                Microsoft::WRL::ComPtr<ID2D1RectangleGeometry> box;
                const auto layoutBounds=D2D1::RectF(0,0,glyphs.width,glyphs.height);
                if(glyphs.axisAligned)painter->PushAxisAlignedClip(layoutBounds,D2D1_ANTIALIAS_MODE_ALIASED);
                else{
                    painter->GetFactory(factory.GetAddressOf());
                    if(SUCCEEDED(factory->CreateRectangleGeometry(layoutBounds,box.GetAddressOf())))
                        painter->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(),box.Get()),nullptr);
                }
                for(size_t i=0;i<glyphs.paragraphs->size();++i){
                    if(int(i)==glyphs.skip)continue;
                    const auto& paragraph=(*glyphs.paragraphs)[i];
                    const auto& marker=paragraph.marker;
                    if(marker.text)painter->DrawTextLayout({marker.x,marker.y},marker.text.Get(),ink,D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
                    painter->DrawTextLayout({paragraph.x,paragraph.y},paragraph.text.Get(),ink,D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
                }
                if(glyphs.axisAligned)painter->PopAxisAlignedClip();
                else if(box)painter->PopLayer();
                painter->PopAxisAlignedClip();
                if(FAILED(painter->EndDraw()))canvasGlyphTarget.detach();
            }
        }
        gpu->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
    },&glyphs,sizeof(glyphs));
    draw.AddCallback(ImDrawCallback_ResetRenderState,nullptr);
}

inline void MenuToolsPanel::drawCanvasSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,bool focus,bool followCaret){
    const float clipHeight=localDraftInk && !localLayout.empty()?std::max(localDraftHeight,localLayout.back().bottom):localDraftHeight;
    drawLayoutSelection(draw,view,at,factor,ink,focus,followCaret,localLayout,localDraftWidth,clipHeight,
        draftUnits(selectionStart),draftUnits(selectionEnd),draftUnits(cursorPos));
}

inline void MenuToolsPanel::drawLayoutSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,
                                bool focus,bool followCaret,const DraftRows& rows,float width,float clipHeight,
                                UINT32 firstUnit,UINT32 lastUnit,UINT32 cursorUnit){
    const UINT32 lo=std::min(firstUnit,lastUnit),hi=std::max(firstUnit,lastUnit);
    const auto transform=[&](float x,float y){return ImVec2{at.x+x*factor.x,at.y+y*factor.y};};
    if(focus && hi>lo){
        const auto background=ImGui::GetColorU32(ImGuiCol_TextSelectedBg);
        for(const auto& para:rows)for(const auto* fragment:{
            static_cast<const FontSampleRaster::DraftFragment*>(&para),&para.marker}){
            const auto& span=*fragment;
            const UINT32 first=std::max(lo,span.start),last=std::min(hi,span.start+span.length);
            if(first>=last)continue;
            UINT32 count=0;
            span.text->HitTestTextRange(first-span.start,last-first,span.x,span.y,nullptr,0,&count);
            std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
            if(SUCCEEDED(span.text->HitTestTextRange(first-span.start,last-first,span.x,span.y,boxes.data(),count,&count)))
                for(const auto& box:boxes){
                    const ImRect clipped({std::max(0.f,box.left),std::max(0.f,box.top)},
                        {std::min(width,box.left+box.width),std::min(clipHeight,box.top+box.height)});
                    if(clipped.Min.x>=clipped.Max.x || clipped.Min.y>=clipped.Max.y)continue;
                    const auto points=view.quad(transform(clipped.Min.x,clipped.Min.y),transform(clipped.Max.x,clipped.Max.y));
                    draw.AddQuadFilled(points[0],points[1],points[2],points[3],background);
                }
        }
    }
    drawGlyphs(draw,view,at,factor,width,clipHeight,rows);
    if(!focus)return;
    const UINT32 unit=cursorUnit;
    const auto row=std::lower_bound(rows.begin(),rows.end(),unit,
        [](const auto& para,UINT32 at){return para.start+para.length<at;});
    if(row==rows.end())return;
    const auto& span=row->marker.text && unit<row->start?row->marker:static_cast<const FontSampleRaster::DraftFragment&>(*row);
    const auto pos=unit-span.start;
    const bool trailing=pos && pos==span.length;
    float x=0,y=0;DWRITE_HIT_TEST_METRICS hit{};
    if(FAILED(span.text->HitTestTextPosition(pos-(trailing?1:0),trailing,&x,&y,&hit)))return;
    const auto top=view.apply(transform(span.x+x,span.y+y)),bottom=view.apply(transform(span.x+x,span.y+y+hit.height));
    if(followCaret)ImGui::ScrollToRect(ImGui::GetCurrentWindow(),ImRect(top,{top.x+1,bottom.y}),
        ImGuiScrollFlags_KeepVisibleEdgeX|ImGuiScrollFlags_KeepVisibleEdgeY);
    const auto& state=GImGui->InputTextState;
    if(!ImGui::GetIO().ConfigInputTextCursorBlink || state.CursorAnim<=0 || std::fmod(state.CursorAnim,1.2f)<=.8f)
        draw.AddLine(top,bottom,ink);
    if(GImGui->PlatformImeData.WantTextInput){
        const auto min=draw.GetClipRectMin(),max=draw.GetClipRectMax();
        GImGui->PlatformImeData.InputPos={std::clamp(top.x,min.x,max.x),std::clamp(top.y,min.y,max.y)};
        GImGui->PlatformImeData.InputLineHeight=hit.height*factor.y;
    }
}

inline bool MenuToolsPanel::loadProofPixels(BYTE* bytes,DWORD length,int width,int height,ID3D11ShaderResourceView** image){
    const auto factory=fontRaster.imagingFactory();
    if(!factory)return false;
    IWICStream* stream=nullptr;IWICBitmapDecoder* decoder=nullptr;
    IWICBitmapFrameDecode* frame=nullptr;IWICFormatConverter* converter=nullptr;
    HRESULT hr=factory->CreateStream(&stream);
    if(SUCCEEDED(hr))hr=stream->InitializeFromMemory(bytes,length);
    if(SUCCEEDED(hr))hr=factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&decoder);
    if(SUCCEEDED(hr))hr=decoder->GetFrame(0,&frame);
    UINT w=0,h=0;
    if(SUCCEEDED(hr))hr=frame->GetSize(&w,&h);
    if(SUCCEEDED(hr) && (w!=UINT(width)||h!=UINT(height)))hr=E_INVALIDARG;
    if(SUCCEEDED(hr))hr=factory->CreateFormatConverter(&converter);
    if(SUCCEEDED(hr))hr=converter->Initialize(frame,GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom);
    bool loaded=false;
    if(SUCCEEDED(hr)){
        std::vector<BYTE> pixels(size_t(w)*h*4);
        if(SUCCEEDED(converter->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data())))loaded=loadPixels(width,height,pixels.data(),image);
    }
    if(converter)converter->Release();if(frame)frame->Release();if(decoder)decoder->Release();
    if(stream)stream->Release();
    return loaded;
}

inline bool MenuToolsPanel::loadCanvas(const Json& value){
    const bool proof=value.value("encoding",std::string())=="png";
    const bool reference=value.value("reference",false);
    if(!proof || reference)clearPreview();
    const auto key=value.value("mapping",std::string());
    const int w=value.value("width",0),h=value.value("height",0);
    const int limit=proof?8192:reference?1024:value.value("background",false)?2048:640;
    if(key.size()!=32 || key.find_first_not_of("0123456789abcdef")!=std::string::npos || w<1 || h<1 || w>limit || h>limit || size_t(w)*h>16777216)return false;
    const int bytes=proof?value.value("bytes",0):w*h*4;
    if(bytes<=0||bytes>80*1024*1024)return false;
    HANDLE file=OpenFileMappingA(FILE_MAP_READ,FALSE,("Local\\151500px-menu-canvas-"+key).c_str());
    if(!file)return false;
    void* view=MapViewOfFile(file,FILE_MAP_READ,0,0,bytes);
    const bool loaded=view && (proof?loadProofPixels(static_cast<BYTE*>(view),DWORD(bytes),w,h,
        reference?&thumbnail:value.value("scale",1)>1?&sharpProofImage:&proofImage):loadPixels(w,h,view));
    if(loaded && proof && reference)thumbnailSize={float(w),float(h)};
    if(view)UnmapViewOfFile(view);
    CloseHandle(file);return loaded;
}

inline void MenuToolsPanel::drawCanvasBackground(ImDrawList& draw,const std::array<ImVec2,4>& corners,int mode,bool showImage){
    if(mode==2)draw.AddQuadFilled(corners[0],corners[1],corners[2],corners[3],
        ImGui::ColorConvertFloat4ToU32({backgroundRgb[0],backgroundRgb[1],backgroundRgb[2],1.f}));
    else transparency.draw(draw,corners,device,[&](const ImU32* pixels,ID3D11ShaderResourceView** image){
        return loadPixels(2,2,pixels,image);
    });
    if(mode==0 && showImage && thumbnail)
        draw.AddImageQuad((ImTextureID)(intptr_t)thumbnail,corners[0],corners[1],corners[2],corners[3]);
}

inline void MenuToolsPanel::requestCanvas(){
    if(pending || revision.empty() || canvasState==CanvasState::stale)return;
    canvasState=CanvasState::waiting;canvasMessage.clear();
    submit("text.canvas",Json{{"revision",revision},{"background",!standaloneTable && !newText}});
}

inline bool MenuToolsPanel::draftInCanvas()const{
    return mode=="typeset" && textTab!=6 && !revision.empty() && (!thumbnail || fallbackDraftActive);
}

inline bool MenuToolsPanel::editingOnCanvas()const{
    return mode=="typeset" && canvasTextFrame && thumbnail && textTab!=6 && !fallbackDraftActive;
}

inline bool MenuToolsPanel::hasParagraphMetrics()const{
    return boxFontPixels>0 && draftBoxSize[0]>0 && draftBoxSize[1]>0;
}

inline bool MenuToolsPanel::ownsDraftContext(POINT screen)const{
    if(!active || !ready || mode!="typeset" || composingText())return false;
    const ImVec2 point{float(screen.x),float(screen.y)};
    return std::any_of(draftContextAreas.begin(),draftContextAreas.end(),
        [&](const ImRect& area){return area.Contains(point);});
}

inline MenuToolsPanel::StyledTextClip& MenuToolsPanel::textClipboard(){
    static StyledTextClip clip{};
    return clip;
}

inline TextStyleDraft::Runs MenuToolsPanel::clipboardStyles(int first,int last,bool includeParagraphs)const{
    TextStyleDraft::Runs result;
    std::set<std::string> keys;
    for(const auto* ranges:{&styleDraft.source,&styleDraft.edits})
        for(const auto& [key,runs]:*ranges)if(includeParagraphs || !paragraphProperty(key))keys.insert(key);
    const std::string_view body(draft);
    for(const auto& key:keys){
        if(paragraphProperty(key)){
            for(int head=first;head<last;){
                const auto newline=body.find('\n',head);
                const int stop=int(newline==body.npos?body.size():newline);
                if((!head || body[head-1]=='\n') && stop<=last){
                    const auto base=styleDraft.source.find(key),edit=styleDraft.edits.find(key);
                    const auto staged=edit==styleDraft.edits.end()?nullptr:TextStyleDraft::valueAt(edit->second,head);
                    const auto original=base==styleDraft.source.end()?nullptr:TextStyleDraft::valueAt(base->second,head);
                    Json value=staged?*staged:original?parseDisplayedStyle(key,original->get<std::string>()):Json(nullptr);
                    if(!value.is_null())result[key].push_back({head-first,stop+1-first,std::move(value)});
                }
                head=stop+1;
            }
            continue;
        }
        std::set<int> edges{first,last};
        for(const auto* ranges:{&styleDraft.source,&styleDraft.edits}){
            auto it=ranges->find(key);
            if(it==ranges->end())continue;
            for(const auto& run:it->second){
                if(run.first>first && run.first<last)edges.insert(run.first);
                if(run.last>first && run.last<last)edges.insert(run.last);
            }
        }
        for(auto at=edges.begin();at!=edges.end() && std::next(at)!=edges.end();++at){
            const int end=*std::next(at);
            Json value=styleDraft.overrideFor(key.c_str(),{*at,end});
            if(value.is_null())value=parseDisplayedStyle(key,styleDraft.current(key.c_str(),{*at,*at},displayStyle,false));
            if(!value.is_null())result[key].push_back({*at-first,end-first,std::move(value)});
        }
    }
    return result;
}

inline void MenuToolsPanel::applyClipboardStyles(const TextStyleDraft::Runs& runs,int at,int length,bool uniform){
    const std::string_view body(draft);
    for(const auto& [key,entries]:runs){
        if(key=="color" && !textRgb)continue;
        const bool paragraph=paragraphProperty(key);
        for(const auto& run:entries){
            const int first=at+(uniform?0:run.first),last=at+(uniform?length:run.last);
            if(paragraph){
                // Only a complete pasted paragraph owns the destination's paragraph marker.
                if(uniform || first<0 || last<=first || size_t(last-1)>body.size() ||
                   (first && body[first-1]!='\n') || (size_t(last-1)<body.size() && body[last-1]!='\n'))continue;
                if(key=="align"){
                    if(!extendedTypography || !paragraphAlignmentSupported || listParagraphsManaged())continue;
                    if(run.value!="left" && run.value!="center" && run.value!="right" &&
                       (!advancedTypography || !paragraphIndentsSupported))continue;
                }else if(key!="spaceBefore" && key!="spaceAfter"){
                    if(!paragraphIndentsSupported || (listParagraphsManaged() && key!="endIndent") ||
                       (eastAsianParagraphProperty(key) && !eastAsianParagraphSupported) ||
                       ((key=="hyphenate" || key=="hyphenateCapitalized" || key=="hangingRoman" ||
                         key=="textEveryLineComposer") && !advancedTypography))continue;
                }
            }
            styleDraft.set(key.c_str(),{first,last},run.value);
        }
    }
    editorStyleRange={-1,-1,-1,-1};
    localDraftGeneration=-1;
}

inline std::array<int,2> MenuToolsPanel::clipboardSelection(int anchor,int end,int caret){
    if(anchor==end)return {caret,caret};
    return {std::min(anchor,end),std::max(anchor,end)};
}

template<class Draw>
inline bool MenuToolsPanel::editDraftWidget(float scale,const Draw& drawInput,int group){
    const auto id=ImGui::GetID(group>=0?"##group-text":"##draft");
    const int start=group>=0?groupFields[group][0]:0;
    const int end=group>=0?groupFields[group][1]:int(std::strlen(draft));
    auto* state=ImGui::GetInputTextState(id);
    const auto& io=ImGui::GetIO();
    const bool active=scopedStyles && state && ImGui::GetActiveID()==id && !composingText() &&
        !(GImGui->CurrentItemFlags&ImGuiItemFlags_Disabled);
    const auto range=active?clipboardSelection(start+state->GetSelectionStart(),start+state->GetSelectionEnd(),start+state->GetCursorPos()):
        clipboardSelection(selectionStart,selectionEnd,cursorPos);
    const int first=range[0],last=range[1];
    const bool ctrl=active && io.KeyCtrl && !io.KeyShift && !io.KeyAlt && !io.KeySuper;
    const bool shift=active && io.KeyShift && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper;
    const auto pressed=[&](ImGuiKey k){return ImGui::IsKeyPressed(k,ImGuiInputFlags_None,id);};
    const bool copy=(ctrl && (pressed(ImGuiKey_C) || pressed(ImGuiKey_X) || pressed(ImGuiKey_Insert))) ||
        (shift && pressed(ImGuiKey_Delete));
    const bool paste=(ctrl && pressed(ImGuiKey_V)) || (shift && pressed(ImGuiKey_Insert));
    auto& clip=textClipboard();
    const std::string_view before(draft);
    const bool valid=first>=start && last>=first && last<=end && size_t(last)<=before.size();
    StyledTextClip copied{};
    if(copy && valid && last>first){
        copied.text=before.substr(first,last-first);copied.styles=clipboardStyles(first,last,true);
    }
    const auto sequence=GetClipboardSequenceNumber();
    const bool richPaste=paste && valid && sequence && sequence==clip.sequence && !clip.styles.empty();
    std::string expected;
    if(richPaste){
        expected=before;expected.replace(first,last-first,clip.text);
    }
    const bool structuralEdit=indentCommand!=0 || ImGui::IsKeyPressed(ImGuiKey_Tab,ImGuiInputFlags_None,ImGuiKeyOwner_Any);
    const bool edited=drawInput();
    const bool focused=ImGui::IsItemActive();
    if(scopedStyles && ImGui::IsItemVisible() && !(GImGui->CurrentItemFlags&ImGuiItemFlags_Disabled)){
        ImRect area(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
        area.ClipWith(ImGui::GetCurrentWindow()->ClipRect);
        draftContextAreas.push_back(area);
    }
    if(copy && !copied.text.empty()){
        const auto after=GetClipboardSequenceNumber();
        const char* text=ImGui::GetClipboardText();
        if(after && after!=sequence && text && copied.text==text){
            copied.sequence=after;clip=std::move(copied);
        }
    }
    if(edited || (richPaste && expected==draft && sequence==GetClipboardSequenceNumber())){
        const auto oldText=group>=0?std::string_view(groupDraft).substr(start,end-start):std::string_view(styleAnchor);
        const auto newText=group>=0?std::string_view(groupBuffer.data()):std::string_view(draft);
        const int at=first-start,added=int(newText.size())-int(oldText.size());
        const bool typing=focused && first==last && at>=0 && size_t(at)<=oldText.size() && added>0 &&
            !copy && !paste && !structuralEdit && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper &&
            newText.substr(0,at)==oldText.substr(0,at) && newText.substr(at+added)==oldText.substr(at) &&
            newText.substr(at,added).find_first_of("\r\n\t")==std::string_view::npos;
        const double now=ImGui::GetTime();
        if(!typing || typingWidget!=id || typingCaret!=first || now-typingTime>=.6)
            checkpointDraft(group>=0?nullptr:styleAnchor.c_str());
        typingWidget=typing?id:0;typingCaret=first+added;typingTime=now;
        if(group>=0 && edited)replaceGroupText(group,groupBuffer.data());
        changedText();
        if(richPaste && expected==draft && sequence==GetClipboardSequenceNumber())
            applyClipboardStyles(clip.styles,first,int(clip.text.size()),false);
    }
    if(!edited && typingWidget==id && (!focused || selectionStart!=selectionEnd || cursorPos!=typingCaret))typingWidget=0;
    if(scopedStyles && !composingText() && !(GImGui->CurrentItemFlags&ImGuiItemFlags_Disabled) &&
       ImGui::BeginPopupContextItem("##draft-paste")){
        const char* clipboard=ImGui::GetClipboardText();
        std::string text;
        if(clipboard){
            const size_t bytes=strnlen(clipboard,sizeof(draft));
            if(bytes<sizeof(draft))text.assign(clipboard,bytes);
        }
        const auto destination=clipboardSelection(selectionStart,selectionEnd,cursorPos);
        const int lo=destination[0],hi=destination[1];
        const bool rich=clip.sequence && clip.sequence==GetClipboardSequenceNumber() && text==clip.text && !clip.styles.empty();
        std::string normalized;
        for(size_t i=0;i<text.size();++i){
            if(text[i]=='\r'){
                normalized.push_back('\n');
                if(i+1<text.size() && text[i+1]=='\n')++i;
            }else normalized.push_back(text[i]);
        }
        std::string next=draft;
        bool fits=lo>=start && hi>=lo && hi<=end && size_t(hi)<=next.size() && !normalized.empty();
        if(fits){
            next.replace(lo,hi-lo,normalized);
            const int units=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,next.data(),int(next.size()),nullptr,0);
            fits=next.size()<sizeof(draft) && units>0 && units<=20000;
        }
        ImGui::BeginDisabled(!rich || !fits);
        const bool keep=MenuControls::button("保留样式粘贴",scale);
        ImGui::EndDisabled();ImGui::BeginDisabled(!fits);
        const bool plain=MenuControls::button("不带样式粘贴",scale);
        ImGui::EndDisabled();
        if(keep || plain){
            const int styleAt=lo==end && lo>start?int(ImTextFindPreviousUtf8Codepoint(draft,draft+lo)-draft):lo;
            const auto target=plain?clipboardStyles(styleAt,styleAt+1):TextStyleDraft::Runs{};
            checkpointDraft();
            if(group>=0){
                replaceGroupText(group,std::string_view(next).substr(start,end-start-(hi-lo)+normalized.size()));
                focusGroupAfterPaste=group;
            }else std::memcpy(draft,next.c_str(),next.size()+1);
            changedText();
            applyClipboardStyles(keep?clip.styles:target,lo,int(normalized.size()),plain);
            cursorPos=selectionStart=selectionEnd=lo+int(normalized.size());
            ++draftBufferId;restoreDraftFocus=group<0;ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return focused;
}

inline bool MenuToolsPanel::drawDraft(float height,float scale) {
    ImGui::PushID(int(menuEpoch));
    ImGui::PushID(draftBufferId);
    bool active;
    if(hasParagraphMetrics()){
        // Lay out in Photoshop source pixels. Only the viewport scrolls when the panel is narrow.
        MenuTextStyle body(MenuTextRole::Body);
        ImGui::BeginChild("##body-viewport",{-1,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_HorizontalScrollbar);
        const ImVec2 origin=ImGui::GetCursorScreenPos();
        const float em=ImGui::GetFontSize(),zoom=em/boxFontPixels;
        const auto ink=ImGui::GetColorU32(ImGuiCol_Text);
        const bool styled=layoutLocalDraft(draftBoxSize[0],draftBoxSize[1],boxFontPixels,false,ink);
        const float contentHeight=styled && !localLayout.empty()?std::max(draftBoxSize[1],localLayout.back().bottom):draftBoxSize[1];
        const ImVec2 size={std::max(1.f,draftBoxSize[0]*zoom),std::max(em,contentHeight*zoom)};
        const int before=cursorPos;
        const auto pointer=ImGui::GetIO().MousePos;
        if(!ImGui::IsMouseDown(0))canvasPicking=false;
        if(styled && ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
           ImGui::IsMouseHoveringRect(origin,{origin.x+size.x,origin.y+size.y})){
            beginCanvasSelection({(pointer.x-origin.x)/zoom,(pointer.y-origin.y)/zoom});
        }
        pickFromLayout=styled && canvasPicking && !composingText();
        if(pickFromLayout && canvasClickCount==1)canvasPickedByte=canvasByteAt({(pointer.x-origin.x)/zoom,(pointer.y-origin.y)/zoom});
        if(restoreDraftFocus)ImGui::SetKeyboardFocusHere();
        active=editDraftWidget(scale,[&]{return MenuControls::canvasText("##draft",draft,sizeof(draft),size,em,ink,true,!styled,draftCallback,this,mode=="typeset");});
        pickFromLayout=false;
        if(styled){
            // Keep overset paragraphs editable here even though the document clips them.
            drawCanvasSelection(*ImGui::GetWindowDrawList(),CanvasViewTransform({},0),origin,{zoom,zoom},ink,
                active && localDraftGeneration==draftGeneration,active && cursorPos!=before);
        }
        ImGui::EndChild();
    }else{
        if(restoreDraftFocus)ImGui::SetKeyboardFocusHere();
        active=editDraftWidget(scale,[&]{return MenuControls::multiline("##draft",draft,sizeof(draft),height,draftCallback,this,mode=="typeset");});
    }
    ImGui::PopID();ImGui::PopID();
    return active;
}

inline void MenuToolsPanel::maybeProof(bool available,const std::string& key,Json args){
    const auto now=ImGui::GetTime();
    if(!available || pending || resizeHandle || now-std::max(textChanged,canvasInteraction)<(fontPreview.empty()?.35:.12) || composingText())return;
    if(proofAttempt!=key){
        proofAttempt=key;pendingProofScale=1;
    }else if(proofCurrent && wantedProofScale>sharpAttempt && now-proofZoomChanged>=.4){
        pendingProofScale=sharpAttempt=wantedProofScale;args["scale"]=pendingProofScale;
    }else return;
    if(backgroundMode)args["isolated"]=true;
    previewGeneration=draftGeneration;submit("text.proof",std::move(args));
}

inline bool MenuToolsPanel::usesCanvasResult()const{return mode=="typeset" && textTab>=1 && textTab<=4;}

inline bool MenuToolsPanel::showsCanvasResult()const{return usesCanvasResult() && !showCanvasSource && !editingCanvasResult && !planId.empty() &&
    (textTab==3?resultKind=="split":resultKind=="replace") &&
    (!(canvasTextActive || fallbackDraftActive) || !composingText());}
