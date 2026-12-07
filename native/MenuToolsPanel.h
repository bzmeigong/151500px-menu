#include "EditorColorPicker.h"
#include "MenuTextGroups.h"
#include "TableClipboard.h"
#include "FontSampleRaster.h"
#include "FontSampleWork.h"
#include "CanvasTransparency.h"
#include "CanvasGlyphTarget.h"
#include "CanvasViewTransform.h"
#include "CanvasNavigationCursor.h"
#include "TextStyleDraft.h"
#include <optional>
#include <limits>
#include <set>
#include <numeric>
#include <unordered_map>

struct MenuToolsPanel {
    bool active=false,opening=false,ready=false,pending=false,focus=false,vectorObject=false,objectSplitSupported=false,splitTypographySupported=false;
    std::string mode,error,source,sourceDisplay,revision,layerName;
    char name[801]{},grouping[4001]{};
    char draft[80001]{},find[801]{},replacement[2001]{},separator[801]{},joiner[801]=" ";
    bool focusFind=false,findInputActive=false,findDirty=false,findJump=false;
    int findDraft=-1,findFlags=-1,findCount=-1,findIndex=-1;
    unsigned findEpoch=0,requestedFindEpoch=0;
    double findChanged=0;
    std::string findTracked,findError;
    std::vector<MenuControls::TextRange> findRanges;
    char listCustom[9]{},listStart[9]="1";
    inline static constexpr const char* listKinds[]={"bullet","numbered","remove"},*listMarkers[]={"auto","disc","circle","square","dash","check","custom"},*listStyles[]={"decimal","right-paren","parens","lower-alpha","upper-alpha","lower-roman","upper-roman","hierarchical","mixed"};
    Json draftList=nullptr;bool draftListChanged=false;
    Json sourceStyles=nullptr;
    struct FontFace {std::string family,style,id;};
    std::vector<FontFace> fonts;
    std::vector<std::pair<std::string,std::string>> families;
    std::unordered_map<std::string,size_t> fontById;
    std::unordered_map<std::string,std::unordered_map<std::string,size_t>> fontsByFamilyStyle;
    struct FontSample {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> image;
        FontSampleRaster::Result status=FontSampleRaster::Result::unavailable;
    };
    FontSampleRaster fontRaster;
    std::map<std::string,FontSample> fontSamples;
    std::wstring fontSampleText;
    ID3D11Device* fontSampleDevice=nullptr;
    int fontSampleFrame=-1,fontSampleDrawn=0,fontSampleWidth=0,fontSampleHeight=0;
    float fontSampleEm=0;
    uint64_t fontSampleScope=0;
    ImGuiTextFilter fontFilter,faceFilter,presetFilter;
    bool fontsAvailable=false,fontsRequested=false;
    std::string fontCandidate,fontPreview;
    double fontHoverSince=0;
    bool scopeSupported=false,paragraphIndentsSupported=false,paragraphAlignmentSupported=false,extendedTypography=false,managedList=false;
    bool canvasReference=false,canvasAvailable=false,proofAvailable=false,objectProofAvailable=false,proofCurrent=false;
    bool isolatedProofAvailable=false;
    bool canvasTextFrame=false,canvasTextActive=false,canvasWrap=true,canvasPanning=false,boxShiftSupported=false;
    enum class CanvasState {idle,waiting,ready,limited,failed,stale};
    CanvasState canvasState=CanvasState::idle;
    std::string canvasMessage;
    bool fallbackDraftActive=false,firstEditable=false,imeComposing=false;
    ULONGLONG openedAt=0;
    std::array<float,4> textBox{};
    std::array<float,2> sourceBoxSize{},draftBoxSize{};
    float boxFontPixels=0;
    float draftBoxOffset=0;
    Json objectTextFrame=nullptr;
    int resizeHandle=0;
    ImVec2 resizeGestureStart{};
    std::array<float,2> resizeStartSize{};
    float resizeStartOffset=0;
    bool trackedResize=false;
    float canvasEm=0;
    float canvasSourceWidth=0,canvasSourceHeight=0;
    ImU32 canvasInk=0;
    std::string proofAttempt;
    int maxProofScale=1,wantedProofScale=1,sharpAttempt=1,sharpProofScale=1,pendingProofScale=1;
    ImVec2 proofNativeSize{};
    double proofZoomChanged=0;
    double canvasInteraction=0;
    bool tableObject=false,standaloneTable=false,newText=false;
    bool pickTextOrigin=false,placingText=false;
    ImVec2 placeStart={};
    ImVec2 textOrigin={.1f,.1f};
    std::vector<std::vector<std::string>> cells;
    std::array<float,3> tableCanvas{};
    std::array<float,4> tableFrame{};
    ImVec2 tablePosition{.5f,.5f};
    char tableWidth[7]{},tableHeight[7]{};
    int tableAlign=0,tableCell=-1;
    bool tableLayoutDirty=true;
    bool tableInspector=false,tablePlaced=false,tableFocus=false,tableEditing=false;
    bool tableFillEnabled=false,tableAlternateEnabled=false;
    float tableFill[3]={.9f,.9f,.9f},tableAlternate[3]={.94f,.94f,.97f};
    int tableMode=0,tableRadius=0,tablePadding=-1,tableColumnDrag=-1,tableGrip=0;
    ImRect tableResizeStart{};
    ImVec2 tableGripMouse{},tableResizeDocument{};
    float tableGripFit=1.f;
    int tableMargin=-1,tableFontFamily=0,tableFontSize=0,tableVertical=-1;
    bool tablePaddingPerSide=false,tableMarginPerSide=false,tableTextColorEnabled=false;
    std::array<int,4> tablePaddingSides{},tableMarginSides{};
    std::array<float,3> tableTextColor{.125f,.125f,.125f};
    inline static constexpr const char* tableFontFamilies[]={"","Microsoft YaHei","SimSun","SimHei","Arial","Calibri","Times New Roman"};
    inline static constexpr const wchar_t* tablePostScriptFaces[]={L"MicrosoftYaHei",L"MicrosoftYaHei",L"SimSun",L"SimHei",L"ArialMT",L"Calibri",L"TimesNewRomanPSMT"};
    float tableColumnPointer=0;
    std::array<int,8> tableWeights{1024,1024,1024,1024,1024,1024,1024,1024},tableColumnAlign{},tableDragWeights{};
    std::vector<FontSampleRaster::DraftLayout> tableGlyphs;
    std::vector<int> tableGlyphCells;
    struct TableCellLayout {
        std::string text;
        float width=0,height=0,em=0;
        std::array<float,4> padding{};
        std::array<float,3> color{};
        int font=0;
        DWRITE_TEXT_METRICS metrics{};
        FontSampleRaster::DraftLayout glyph;
    };
    std::array<TableCellLayout,96> tableCellLayouts;
    uint64_t tableGlyphDevice=0;
    inline static constexpr const char* tableAlignKeys[]={"left","center","right"};
    inline static constexpr const char* tableVerticalKeys[]={"top","center","bottom"};
    inline static constexpr const char* tableColumnAlignKeys[]={"inherit","left","center","right"};
    float canvasZoom=1,canvasAngle=0;
    ImVec2 canvasPan{},panGestureStart{},panBefore{};
    bool canvasZoomMode=false,canvasZoomDragging=false,canvasRotating=false;
    ImVec2 canvasZoomStart{};
    ImVec2 previousRotationRay{};
    float unsnappedAngle=0;
    void rotateViewTo(float degrees){
        const float next=std::remainder(degrees,360.f);
        canvasPan=CanvasViewTransform({},next-canvasAngle).apply(canvasPan);
        canvasAngle=next;
    }
    int styleScope=0,leadingMode=0,paragraphAlign=0,backgroundMode=0;
    inline static constexpr const char* alignmentKeys[]={"left","center","right","justifyLeft","justifyCenter","justifyRight","justifyAll"};
    inline static constexpr const char* enumKeys[]={"autoKern","fontCaps","baseline","underline","strikethrough","figureStyle",
        "kinsokuSetName","mojiKumiName","burasagari","preferredKinsokuOrder"};
    inline static constexpr const char* enumValues[][6]={
        {"","metricsKern","opticalKern",""},{"","normal","allCaps","smallCaps"},{"","normal","superScript","subScript"},
        {"","underlineOff","underlineOnLeftInVertical",""},{"","strikethroughOff","xHeightStrikethroughOn",""},
        {"","normal","proportionalLining","tabularLining","proportionalOldStyle","tabularOldStyle"},
        {"","None","Soft","Hard"},
        {"","Photoshop6MojiKumiNone","Photoshop6MojiKumiSet1","Photoshop6MojiKumiSet2","Photoshop6MojiKumiSet3","Photoshop6MojiKumiSet4"},
        {"","burasagariNone","burasagariStandard","burasagariStrong"},
        {"","pushIn","pushOutFirst","pushOut"}
    };
    inline static constexpr const char* switchKeys[]={"syntheticBold","syntheticItalic","ligature","noBreak","hyphenate",
        "contextualLigatures","stylisticAlternates","swash","titling","ornaments","fractions","ordinals"};
    int styleEnums[IM_ARRAYSIZE(enumKeys)]{},styleSwitches[IM_ARRAYSIZE(switchKeys)]{};
    bool advancedTypography=false,eastAsianParagraphSupported=false,textRgb=false,textColorChanged=false;
    bool openTypeSupported=false,kerningSupported=false,scopeExplicit=false;
    Json sourceKerns=Json::array(),sourceFontRuns=Json::array();
    std::map<int,Json> kerningEdits;
    std::string kerningAnchor;
    int kerningFieldAt=-1;
    bool kerningFieldInvalid=false;
    char kerningField[12]{};
    float textRgbDraft[3]={0,0,0},textRgbOriginal[3]={0,0,0};
    float backgroundRgb[3]={1.f,1.f,1.f};
    inline static constexpr const char* styleKeys[]={"fontPostScriptName","size","leading","tracking","baselineShift","horizontalScale","verticalScale","spaceBefore","spaceAfter","startIndent","endIndent","firstLineIndent"};
    inline static constexpr const char* styleLabels[]={"字体 PostScript 名称","字号 (pt)","行距 (pt)","字距 (1/1000 em)","基线偏移 (pt)","水平缩放 (%)","垂直缩放 (%)","段前距 (pt)","段后距 (pt)","左缩进 (pt)","右缩进 (pt)","首行缩进 (pt)"};
    static constexpr int leadingField=2;
    char styleValues[IM_ARRAYSIZE(styleKeys)][256]{};
    std::array<int,2> styleBytes{-1,-1};
    bool styleEndOfText=false;
    std::string styleAnchor;
    bool scopedStyles=false;
    TextStyleDraft styleDraft;
    std::array<int,4> editorStyleRange{-1,-1,-1,-1};
    std::map<std::string,Json> nextCharacterStyles;
    int nextCharacterAt=-1;
    std::map<std::string,std::array<char,80>> compositionFields;
    std::set<std::string> invalidComposition;
    Json styleLibrary=Json::object();
    char styleName[193]{};
    int stylePresetKind=0;
    std::string stylePresetError;
    struct TableDraft {
        decltype(cells) grid;
        std::string width,height;
        ImVec2 position;
        int align;
        bool placed;
        Json style;
    };
    std::shared_ptr<TableDraft> tableSnapshot;
    int lastTableEdit=-1;
    std::string tableEditOriginal,tablePasteStatus;

    void captureTable(){
        lastTableEdit=-1;
        tableSnapshot=std::make_shared<TableDraft>(TableDraft{cells,tableWidth,tableHeight,tablePosition,tableAlign,
            tablePlaced,cells.empty()?Json::object():tableStyle()});
    }
    bool editorColor(const char* id,float* rgb,bool character=false,const char* mixed=nullptr){
        const EditorColorPicker::Target target{0,menuEpoch,revision,character?activeStyleRange(false):std::array<int,2>{}};
        return editorColors.draw(id,rgb,target,mixed);
    }
    void tableChanged(){
        checkpointDraft(nullptr,true);
        captureTable();
        tableLayoutDirty=true;
    }
    void finishTableColumnDrag(){
        if(tableColumnChanged){tableChanged();tableColumnChanged=false;}
        tableColumnDrag=-1;
    }
    void tableCellChanged(size_t row,size_t column){
        const int cell=int(row*8+column);
        if(lastTableEdit==cell && tableSnapshot.unique()){
            tableSnapshot->grid[row][column]=cells[row][column];
            tableLayoutDirty=true;
        }else tableChanged();
        lastTableEdit=cell;
    }
    struct DraftState {
        std::shared_ptr<TableDraft> table;
        std::string text;
        TextStyleDraft styles;
        std::map<int,Json> kerning;
        std::array<float,2> box;
        float boxOffset;
        std::map<std::string,Json> typingStyles;
        int typingAt;
        Json list;
        bool listChanged;
        bool tableOnly=false;
        std::vector<std::array<int,2>> groups;
        std::string groupRule;
        ImVec2 origin={.1f,.1f};
    };
    std::vector<DraftState> undoDrafts,redoDrafts;
    ImGuiID typingWidget=0;
    int typingCaret=-1;
    double typingTime=0;
    std::vector<std::array<int,2>> groupFields;
    std::string groupDraft,groupRule;
    int groupFieldRevision=0,pendingGroupGeneration=-1;
    std::vector<std::array<int,2>> pendingGroupFields;
    bool groupFieldActive=false,sideTextActive=false,tableMoving=false,tableColumnChanged=false;
    ImVec2 tableGrab{};
    std::vector<char> groupBuffer;
    struct GroupLayout {
        std::vector<FontSampleRaster::DraftLayout> rows;
        int generation=-1,first=-1,last=-1;
        uint64_t deviceGeneration=0;
        float width=0,em=0;
        bool ready=false;
    };
    // The deferred renderer retains the address of each group's rows for one frame.
    std::map<size_t,GroupLayout> groupLayouts;
    int pickingGroup=-1,groupAnchor=0,focusGroupAfterPaste=-1;
    struct GroupCursor {
        int start,end,cursor;
        int anchor,hit;
        std::string_view text;
    };
    static int groupCallback(ImGuiInputTextCallbackData* data){
        if(data->EventFlag==ImGuiInputTextFlags_CallbackCharFilter)return 0;
        auto& cursor=*static_cast<GroupCursor*>(data->UserData);
        if(cursor.hit>=0 && cursor.text==std::string_view(data->Buf,data->BufTextLen)){
            data->SelectionStart=cursor.anchor;data->CursorPos=data->SelectionEnd=cursor.hit;
        }
        cursor.start=data->SelectionStart;cursor.end=data->SelectionEnd;cursor.cursor=data->CursorPos;
        return 0;
    }
    bool shapeGroup(GroupLayout& layout,std::array<int,2> range,float width,float em){
        auto* painter=scopedStyles?canvasGlyphTarget.prepare(device):nullptr;
        if(!painter)return false;
        if(layout.generation==draftGeneration && layout.deviceGeneration==canvasGlyphTarget.generation() &&
           layout.first==range[0] && layout.last==range[1] && layout.width==width && layout.em==em)return layout.ready;
        layout.generation=draftGeneration;layout.deviceGeneration=canvasGlyphTarget.generation();
        layout.first=range[0];layout.last=range[1];layout.width=width;layout.em=em;
        return layout.ready=shapeDraftRange(std::string_view(draft+range[0],range[1]-range[0]),range[0],styleDraft,false,
            width,1048576.f,em,0,true,*painter,layout.rows);
    }
    std::string splitRule()const{return std::to_string(splitMode)+"|"+std::to_string(splitLayout)+"|"+grouping+"|"+separator;}
    ImRect splitCanvasBounds{};
    bool hasSplitFields()const{
        return mode=="typeset" && textTab==3 && !groupFields.empty() && groupDraft==draft && groupRule==splitRule();
    }
    void replaceSplitFields(std::vector<std::array<int,2>> ranges){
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
    void applyPendingSplitFields(){
        if(pendingGroupGeneration<0)return;
        if(pendingGroupGeneration!=draftGeneration || textTab!=3){
            pendingGroupFields.clear();pendingGroupGeneration=-1;
        }else if(!groupFieldActive)replaceSplitFields(std::move(pendingGroupFields));
    }
    void replaceGroupText(size_t index,std::string_view text){
        auto& range=groupFields[index];
        const int previous=range[1]-range[0];
        const int delta=int(text.size())-previous;
        groupDraft.replace(range[0],previous,text);
        std::memcpy(draft,groupDraft.c_str(),groupDraft.size()+1);
        range[1]+=delta;
        for(size_t j=index+1;j<groupFields.size();++j){groupFields[j][0]+=delta;groupFields[j][1]+=delta;}
    }
    void drawGroupFields(ImVec2 at,float width,float em,ImU32 ink,float scale,bool reference=false){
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
    DraftState draftState(const char* text)const {
        DraftState state{tableSnapshot,text,styleDraft,kerningEdits,draftBoxSize,draftBoxOffset,nextCharacterStyles,nextCharacterAt,draftList,draftListChanged};
        state.origin=textOrigin;
        if(hasSplitFields() && groupDraft==text){state.groups=groupFields;state.groupRule=groupRule;}
        return state;
    }
    void checkpointDraft(const char* prior=nullptr,bool tableOnly=false) {
        if(!scopedStyles && mode!="typeset")return;
        typingWidget=0;
        if(undoDrafts.size()>=64)undoDrafts.erase(undoDrafts.begin());
        undoDrafts.push_back(draftState(prior?prior:draft));undoDrafts.back().tableOnly=tableOnly;redoDrafts.clear();
    }
    void restoreDraft(bool redo) {
        typingWidget=0;
        auto& source=redo?redoDrafts:undoDrafts;
        auto& target=redo?undoDrafts:redoDrafts;
        if(source.empty())return;
        lastTableEdit=-1;
        target.push_back(draftState(draft));
        auto state=std::move(source.back());source.pop_back();
        target.back().tableOnly=state.tableOnly;
        if(state.table && tableSnapshot!=state.table){
            tableSnapshot=state.table;
            const auto& t=*tableSnapshot;
            cells=t.grid;tablePosition=t.position;tableAlign=t.align;tablePlaced=t.placed;
            std::snprintf(tableWidth,sizeof(tableWidth),"%s",t.width.c_str());
            std::snprintf(tableHeight,sizeof(tableHeight),"%s",t.height.c_str());
            loadTableStyle(t.style);tableCell=-1;tableEditing=tableFocus=tableMoving=false;tableLayoutDirty=true;
        }
        if(state.tableOnly)return;
        std::snprintf(draft,sizeof(draft),"%s",state.text.c_str());
        if(textTab==3){
            groupFields=std::move(state.groups);groupRule=std::move(state.groupRule);groupDraft=draft;
        }
        styleAnchor=kerningAnchor=draft;
        styleDraft=std::move(state.styles);kerningEdits=std::move(state.kerning);draftBoxSize=state.box;draftBoxOffset=state.boxOffset;
        if(newText){textOrigin=state.origin;paragraphIndentsSupported=draftBoxSize[0]>0;}
        nextCharacterStyles=std::move(state.typingStyles);nextCharacterAt=state.typingAt;
        draftList=std::move(state.list);draftListChanged=state.listChanged;
        selectionStart=selectionEnd=cursorPos=std::min(cursorPos,int(state.text.size()));
        while(cursorPos>0 && (static_cast<unsigned char>(draft[cursorPos])&0xc0)==0x80)--cursorPos;
        selectionStart=selectionEnd=lastSelectionStart=lastSelectionEnd=cursorPos;
        ++draftBufferId;restoreDraftFocus=canvasTextActive || fallbackDraftActive || sideTextActive;
        editorStyleRange={-1,-1,-1,-1};kerningFieldAt=-1;kerningFieldInvalid=false;
        changedText();
    }
    bool viewDirty=false;
    double lastViewChange=0;

    bool listParagraphsManaged()const{return draftListChanged?draftList.is_object():managedList;}
    void loadViewSettings(const Json& value) {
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
    void changedView(){viewDirty=true;lastViewChange=ImGui::GetTime();}
    void saveViewSettings(bool reset=false) {
        if(!viewDirty && !reset)return;
        const Json value=reset?Json(nullptr):Json{{"background",backgroundMode},
            {"rgb",std::array<float,3>{backgroundRgb[0],backgroundRgb[1],backgroundRgb[2]}},
            {"zoom",canvasZoom},{"scope",scopeExplicit?styleScope+1:0}};
        sendMenuTool("menu.tools.preferences",Json{{"view_settings",value}});
        viewDirty=false;
    }

    static bool eastAsianParagraphProperty(std::string_view key) {
        return key=="kinsokuSetName" || key=="mojiKumiName" || key=="burasagari" || key=="preferredKinsokuOrder";
    }
    static bool paragraphProperty(std::string_view key) {
        return key=="align" || key.rfind("hyphenat",0)==0 || key.rfind("justify",0)==0 ||
            key=="hangingRoman" || key=="textEveryLineComposer" || key=="spaceBefore" || key=="spaceAfter" ||
            key=="startIndent" || key=="endIndent" || key=="firstLineIndent" || eastAsianParagraphProperty(key);
    }
    std::array<int,2> activeStyleRange(bool paragraph)const {
        const int length=int(std::strlen(draft));
        if(scopeExplicit && styleScope==0)return {0,length+1};
        const bool selected=selectionStart!=selectionEnd;
        auto range=selected || (scopeExplicit && styleScope==1)?selectedStyleBytes(1):
            std::array<int,2>{std::clamp(cursorPos,0,length),std::clamp(cursorPos,0,length)};
        if(paragraph || (scopeExplicit && styleScope==2)){
            if(scopeExplicit && styleScope==2)range={std::clamp(cursorPos,0,length),std::clamp(cursorPos,0,length)};
            int first=range[0],last=range[1]>first?range[1]-1:first;
            while(first>0 && draft[first-1]!='\n')--first;
            while(last<length && draft[last]!='\n')++last;
            return {first,last+1};
        }
        return range;
    }

    static std::string displayStyle(std::string_view key,const Json& value) {
        if(value.is_boolean()){
            if(key=="textEveryLineComposer")return value.get<bool>()?"整段":"逐行";
            return value.get<bool>()?"开启":"关闭";
        }
        if(key.rfind("justify",0)==0 && value.is_array()){
            char digits[80]{};
            std::snprintf(digits,sizeof(digits),"%.6g, %.6g, %.6g",value.at(0).get<double>(),value.at(1).get<double>(),value.at(2).get<double>());
            return digits;
        }
        if(key=="color" && value.is_array()){
            char hex[8]{};std::snprintf(hex,sizeof(hex),"#%02X%02X%02X",value.at(0).get<unsigned>(),
                value.at(1).get<unsigned>(),value.at(2).get<unsigned>());return hex;
        }
        if(key=="leading" && value=="auto")return "自动";
        if(key=="align"){
            const char* labels[]={"左对齐","居中","右对齐","两端对齐，末行左","两端对齐，末行居中","两端对齐，末行右","全部两端对齐"};
            for(int i=0;i<IM_ARRAYSIZE(alignmentKeys);++i)if(value==alignmentKeys[i])return labels[i];
        }
        const char* aliases[][6]={{"","度量","视觉"},{"","正常","大写","小型大写"},
            {"","正常","上标","下标"},{"","关闭","开启"},{"","关闭","开启"},
            {"","默认","比例等高","等宽等高","比例旧式","等宽旧式"},
            {"","关闭","JIS 弱","JIS 最大"},{"","关闭","组合 1","组合 2","组合 3","组合 4"},
            {"","关闭","常规","强制"},{"","优先挤入","优先推出","仅推出"}};
        static_assert(IM_ARRAYSIZE(enumKeys)==IM_ARRAYSIZE(aliases));
        for(int i=0;i<IM_ARRAYSIZE(enumKeys);++i)if(key==enumKeys[i]){
            for(int j=1;j<IM_ARRAYSIZE(enumValues[i]) && enumValues[i][j] && enumValues[i][j][0];++j)
                if(value==enumValues[i][j])return aliases[i][j];
        }
        return value.is_string()?value.get<std::string>():value.dump();
    }
    std::string currentStyle(const char* key)const {
        if(!scopedStyles)return sourceStyles.value(key,std::string("沿用原值"));
        const auto range=activeStyleRange(paragraphProperty(key));
        if(range[0]==range[1] && nextCharacterAt==range[0]){
            const auto it=nextCharacterStyles.find(key);
            if(it!=nextCharacterStyles.end())return displayStyle(key,it->second);
        }
        return styleDraft.current(key,range,displayStyle);
    }
    Json currentStyleOverride(const char* key)const {
        const auto range=activeStyleRange(paragraphProperty(key));
        if(range[0]!=range[1])return styleDraft.overrideFor(key,range);
        const auto it=nextCharacterStyles.find(key);
        return nextCharacterAt==range[0] && it!=nextCharacterStyles.end()?it->second:Json(nullptr);
    }
    static Json parseDisplayedStyle(const std::string& key,const std::string& shown){
        Json value;
        if(shown.empty() || shown=="继承" || shown=="混合" || shown=="沿用原值")return value;
        if(key=="fontPostScriptName")value=shown;
        else if(key=="leading" && shown=="自动")value="auto";
        else if(key=="color" && shown.size()==7 && shown[0]=='#'){
            unsigned int rgb=0;
            if(std::sscanf(shown.c_str(),"#%x",&rgb)==1)value=Json::array({(rgb>>16)&255,(rgb>>8)&255,rgb&255});
        }else if(key=="textEveryLineComposer")value=shown=="整段";
        else if(key.rfind("justify",0)==0){
            float a=0,b=0,c=0;
            if(std::sscanf(shown.c_str()," %f , %f , %f",&a,&b,&c)==3)value=Json::array({a,b,c});
        }else if(key=="align"){
            for(const char* name:alignmentKeys)if(displayStyle(key,name)==shown)value=name;
        }else{
            bool enumeration=false;
            for(int i=0;i<IM_ARRAYSIZE(enumKeys);++i)if(key==enumKeys[i]){
                enumeration=true;
                for(int j=1;j<IM_ARRAYSIZE(enumValues[i]) && enumValues[i][j] && enumValues[i][j][0];++j)
                    if(displayStyle(key,enumValues[i][j])==shown)value=enumValues[i][j];
            }
            if(!enumeration){
                if(shown=="开启" || shown=="关闭")value=shown=="开启";
                else{
                    char* end=nullptr;const double number=std::strtod(shown.c_str(),&end);
                    if(end!=shown.c_str() && !*end && std::isfinite(number))value=number;
                }
            }
        }
        return value;
    }
    Json captureStylePreset(bool paragraph)const {
        auto fields=Json::object();
        for(const auto& [key,runs]:styleDraft.source){
            if(paragraphProperty(key)!=paragraph || (eastAsianParagraphProperty(key) && !eastAsianParagraphSupported))continue;
            auto value=currentStyleOverride(key.c_str());
            if(!value.is_null()){fields[key]=std::move(value);continue;}
            const auto shown=currentStyle(key.c_str());
            if(shown=="继承" || shown=="混合")continue;
            value=parseDisplayedStyle(key,shown);
            if(!value.is_null())fields[key]=std::move(value);
        }
        return fields;
    }
    void drawStylePresets(float scale){
        if(!scopedStyles || !MenuControls::section("样式预设",false))return;
        const char* kinds[]={"字符","段落"};
        MenuControls::segments("##preset-kind",kinds,stylePresetKind,scale);
        const char* kind=stylePresetKind?"paragraph":"character";
        std::vector<std::pair<std::string,std::string>> rows;
        for(const auto& [name,entry]:styleLibrary.items())if(entry.value("kind",std::string())==kind)rows.emplace_back(name,name);
        const int selected=MenuControls::listChoice("##saved-styles","应用已保存样式",rows,&presetFilter,nullptr,nullptr,{},scale,
            "暂无已保存样式","搜索样式");
        if(selected>=0){
            checkpointDraft();
            for(const auto& [key,value]:styleLibrary.at(rows[selected].second).at("values").items()){
                if((key=="color" && !textRgb) || (eastAsianParagraphProperty(key) && !eastAsianParagraphSupported) ||
                   (paragraphProperty(key) && key!="spaceBefore" && key!="spaceAfter" &&
                    ((!paragraphIndentsSupported && key!="align") || !paragraphAlignmentSupported || listParagraphsManaged())))continue;
                stageStyle(key.c_str(),value,false);
            }
            editorStyleRange={-1,-1,-1,-1};
        }
        MenuControls::input("##style-name","样式名称",styleName,sizeof(styleName));
        ImGui::BeginDisabled(!styleName[0]);
        if(MenuControls::button("保存当前样式",scale)){
            const auto fields=captureStylePreset(stylePresetKind!=0);
            if(fields.empty())stylePresetError="当前范围没有统一的可保存样式";
            else{
                stylePresetError.clear();
                sendMenuTool("menu.tools.preferences",Json{{"style_name",styleName},{"style",Json{{"kind",kind},{"values",fields}}}});
            }
        }
        ImGui::EndDisabled();
        if(!stylePresetError.empty()){MenuTextStyle note(MenuTextRole::Secondary);ImGui::TextWrapped("%s",stylePresetError.c_str());}
    }
    void loadStyleRanges(const Json& profiles) {
        styleDraft={};scopedStyles=mode=="typeset" && profiles.is_object();
        editorStyleRange={-1,-1,-1,-1};
        nextCharacterStyles.clear();nextCharacterAt=-1;
        typingWidget=0;undoDrafts.clear();redoDrafts.clear();groupFields.clear();groupDraft.clear();groupFieldActive=false;pendingGroupGeneration=-1;pendingGroupFields.clear();
        styleAnchor=draft;
        if(!scopedStyles)return;
        std::vector<int> offsets{0};
        for(int i=0;draft[i];){
            unsigned int point=0;
            const int bytes=ImTextCharFromUtf8(&point,draft+i,nullptr);
            if(bytes<=0)break;
            if(point>0xffff)offsets.push_back(i);
            i+=bytes;offsets.push_back(i);
        }
        offsets.push_back(int(std::strlen(draft))+1);
        for(const auto& rows:profiles)for(const auto& row:rows){
            const int first=row.at("from").get<int>(),last=row.at("to").get<int>();
            if(first<0 || last<=first || last>=int(offsets.size()))continue;
            for(const auto& [key,value]:row.at("values").items())
                styleDraft.source[key].push_back({offsets[first],offsets[last],value});
        }
    }
    void stageStyle(const char* key,Json value,bool remember=true) {
        if(!scopedStyles){changedStyle();return;}
        const auto range=activeStyleRange(paragraphProperty(key));
        if(remember)checkpointDraft();
        if(range[0]==range[1]){
            if(nextCharacterAt!=range[0])nextCharacterStyles.clear();
            nextCharacterAt=range[0];
            if(value.is_null())nextCharacterStyles.erase(key);else nextCharacterStyles[key]=std::move(value);
            return;
        }
        styleDraft.set(key,range,std::move(value));
        changedText();
    }
    void refreshStyleEditor() {
        if(!scopedStyles)return;
        const auto character=activeStyleRange(false),paragraph=activeStyleRange(true);
        const std::array<int,4> stamp={character[0],character[1],paragraph[0],paragraph[1]};
        if(stamp==editorStyleRange)return;
        editorStyleRange=stamp;
        invalidComposition.clear();
        for(auto& [key,buffer]:compositionFields){
            const auto value=currentStyleOverride(key.c_str());
            std::snprintf(buffer.data(),buffer.size(),"%s",value.is_null()?"":displayStyle(key,value).c_str());
        }
        for(int i=0;i<IM_ARRAYSIZE(styleKeys);++i){
            const auto value=currentStyleOverride(styleKeys[i]);
            const auto text=value.is_null() || value=="auto"?std::string():displayStyle(styleKeys[i],value);
            std::snprintf(styleValues[i],sizeof(styleValues[i]),"%s",text.c_str());
        }
        const auto leading=currentStyleOverride("leading");
        leadingMode=leading.is_null()?0:leading=="auto"?2:1;
        for(int i=0;i<IM_ARRAYSIZE(enumKeys);++i){
            styleEnums[i]=0;
            const auto value=currentStyleOverride(enumKeys[i]);
            for(int j=1;j<IM_ARRAYSIZE(enumValues[i]) && enumValues[i][j] && enumValues[i][j][0];++j)
                if(value==enumValues[i][j])styleEnums[i]=j;
        }
        for(int i=0;i<IM_ARRAYSIZE(switchKeys);++i){
            const auto value=currentStyleOverride(switchKeys[i]);
            styleSwitches[i]=value.is_boolean()?(value.get<bool>()?2:1):0;
        }
        paragraphAlign=0;
        const auto align=currentStyleOverride("align");
        for(int i=0;i<IM_ARRAYSIZE(alignmentKeys);++i)if(align==alignmentKeys[i])paragraphAlign=i+1;
        const auto color=currentStyleOverride("color");
        textColorChanged=color.is_array();
        const auto shown=currentStyle("color");
        unsigned int rgb=0;
        if(shown.size()==7 && shown[0]=='#')std::sscanf(shown.c_str(),"#%x",&rgb);
        for(int i=0;i<3;++i)textRgbDraft[i]=((rgb>>(16-8*i))&255)/255.f;
    }
    std::array<int,2> selectedStyleBytes(int scope)const {
        const int length=int(std::strlen(draft));
        if(!scope)return {-1,-1};
        const bool selected=selectionStart!=selectionEnd;
        int start=std::clamp(selected?std::min(selectionStart,selectionEnd):lastSelectionStart,0,length);
        int end=std::clamp(selected?std::max(selectionStart,selectionEnd):lastSelectionEnd,0,length);
        if(scope==2){
            start=end=std::clamp(cursorPos,0,length);
            while(start>0 && draft[start-1]!='\n')--start;
            while(end<length && draft[end]!='\n')++end;
            ++end;
        }
        return {start,end};
    }
    Json styleChanges()const {
        Json changes=Json::object();
        for(int i=0;i<IM_ARRAYSIZE(styleKeys);++i)if(styleValues[i][0])changes[styleKeys[i]]=styleValues[i];
        if(extendedTypography){
            if(leadingMode==2)changes["leading"]="auto";
            if(paragraphAlign)changes["align"]=alignmentKeys[paragraphAlign-1];
        }
        if(advancedTypography){
            for(int i=0;i<IM_ARRAYSIZE(enumKeys);++i)if(styleEnums[i])changes[enumKeys[i]]=enumValues[i][styleEnums[i]];
            for(int i=0;i<IM_ARRAYSIZE(switchKeys);++i)if(styleSwitches[i])changes[switchKeys[i]]=styleSwitches[i]==2;
            if(textColorChanged)changes["color"]={int(std::lround(textRgbDraft[0]*255)),int(std::lround(textRgbDraft[1]*255)),int(std::lround(textRgbDraft[2]*255))};
        }
        const auto range=changes.empty() && !fontPreview.empty()
            ? selectedStyleBytes(!scopeExplicit && selectionStart!=selectionEnd?1:styleScope)
            : std::array<int,2>{styleBytes[0],styleBytes[1]+int(styleEndOfText)};
        if(!fontPreview.empty())changes["fontPostScriptName"]=fontPreview;
        if(range[0]>=0 && !changes.empty()){
            if(range[0]>=range[1])return Json::object();
            const int length=int(std::strlen(draft));
            changes["range"]={draftUnits(range[0]),draftUnits(std::min(range[1],length))+(range[1]>length?1:0)};
        }
        return changes;
    }
    void restoreList(const Json& value) {
        if(!value.is_object())return;
        const auto kind=value.value("kind",std::string()),marker=value.value("marker",std::string()),numbering=value.value("numbering",std::string());
        const auto k=std::find(std::begin(listKinds),std::end(listKinds),kind),m=std::find(std::begin(listMarkers),std::end(listMarkers),marker),n=std::find(std::begin(listStyles),std::end(listStyles),numbering);
        if(k==std::end(listKinds) || k-std::begin(listKinds)>1 || m==std::end(listMarkers) || n==std::end(listStyles) || !value.contains("start") || !value.at("start").is_number_integer())return;
        const auto start=value.at("start").get<int64_t>();const auto custom=value.value("custom_marker",std::string());
        if(start<1 || start>9999 || custom.size()>=sizeof(listCustom))return;
        listMode=int(k-std::begin(listKinds));listMarker=int(m-std::begin(listMarkers));listNumbering=int(n-std::begin(listStyles));
        std::snprintf(listStart,sizeof(listStart),"%d",int(start));std::snprintf(listCustom,sizeof(listCustom),"%s",custom.c_str());textTab=4;
    }
    int listMarker=0,listNumbering=0,indentCommand=0,selectionStart=0,selectionEnd=0,lastSelectionStart=0,lastSelectionEnd=0,cursorPos=0,draftBufferId=0;
    bool restoreDraftFocus=false;
    bool showCanvasSource=false;
    bool editingCanvasResult=false;
    int directTextTool=-1,textTab=0,replaceMode=0,caseMode=0,tidyMode=0,listMode=0,splitMode=0,splitLayout=0,draftGeneration=0,previewGeneration=0,resultCount=0;
    std::string pendingAction,writeProgress,planId,resultValue,resultPreview,resultKind;
    std::vector<int> resultDraftOrigins;
    std::vector<MenuControls::TextRange> textMatches;std::string matchSource;
    bool textDirty=false;double textChanged=0;
    static std::pair<int,int> pairSpan(std::string_view text,int at){
        const auto trail=[](char value){return (static_cast<unsigned char>(value)&0xc0)==0x80;};
        if(at<1 || at>=int(text.size()) || trail(text[at]) || text[at]=='\n' || text[at-1]=='\n')return {-1,-1};
        int from=at-1,to=at+1;
        while(from>0 && trail(text[from]))--from;
        while(to<int(text.size()) && trail(text[to]))++to;
        return {from,to};
    }
    void remapKerning(){
        if(kerningEdits.empty() || kerningAnchor==draft)return;
        const std::string_view newer(draft),older(kerningAnchor);
        const size_t limit=std::min(older.size(),newer.size());
        size_t prefix=0,suffix=0;
        while(prefix<limit && older[prefix]==newer[prefix])++prefix;
        while(suffix<limit-prefix && older[older.size()-suffix-1]==newer[newer.size()-suffix-1])++suffix;
        std::map<int,Json> kept;
        for(const auto& [at,value]:kerningEdits){
            const auto [start,end]=pairSpan(older,at);
            if(start<0)continue;
            const int mapped=end<=int(prefix)?at:start>=int(older.size()-suffix)?at+int(newer.size())-int(older.size()):-1;
            const auto [mappedStart,mappedEnd]=pairSpan(newer,mapped);
            if(mappedStart>=0 && newer.substr(mappedStart,mappedEnd-mappedStart)==older.substr(start,end-start))kept.emplace(mapped,value);
        }
        kerningEdits=std::move(kept);kerningAnchor=draft;kerningFieldAt=-1;
    }
    void remapStyleRange(){
        if((!scopedStyles && styleBytes[0]<0) || styleAnchor==draft)return;
        const std::string_view old(styleAnchor),next(draft);
        int prefix=0,suffix=0;
        const int oldSize=int(old.size()),nextSize=int(next.size());
        while(prefix<std::min(oldSize,nextSize) && old[prefix]==next[prefix])++prefix;
        while(prefix>0 && prefix<nextSize && (static_cast<unsigned char>(next[prefix])&0xc0)==0x80)--prefix;
        while(suffix<std::min(oldSize,nextSize)-prefix && old[oldSize-1-suffix]==next[nextSize-1-suffix])++suffix;
        while(suffix>0 && (static_cast<unsigned char>(next[nextSize-suffix])&0xc0)==0x80)--suffix;
        const int oldEnd=oldSize-suffix,newEnd=nextSize-suffix;
        const auto remap=[&](int offset,bool end){
            if(offset<prefix || (end && offset==prefix))return offset;
            if(offset>=oldEnd)return offset+newEnd-oldEnd;
            return end?newEnd:prefix;
        };
        if(scopedStyles){
            styleDraft.remap(remap);
            if(oldEnd==prefix && newEnd>prefix && nextCharacterAt==prefix){
                for(const auto& [key,value]:nextCharacterStyles)styleDraft.set(key.c_str(),{prefix,newEnd},value);
                nextCharacterAt=newEnd;
            }else{nextCharacterStyles.clear();nextCharacterAt=-1;}
            editorStyleRange={-1,-1,-1,-1};
        }else{
            styleBytes={remap(styleBytes[0],false),remap(styleBytes[1],true)};
            styleBytes[1]=std::max(styleBytes[0],styleBytes[1]);
        }
        styleAnchor=draft;
    }
    void changedText(){if(directTextTool>=0){directTextTool=-1;textTab=0;}remapKerning();remapStyleRange();if(!scopedStyles)styleAnchor=draft;proofCurrent=false;proofAttempt.clear();sharpAttempt=sharpProofScale=1;++draftGeneration;planId.clear();resultValue.clear();resultPreview.clear();resultKind.clear();resultDraftOrigins.clear();textMatches.clear();matchSource.clear();error.clear();textDirty=true;textChanged=ImGui::GetTime();}
    void changedStyle(){
        styleBytes=selectedStyleBytes(styleScope);styleAnchor=draft;
        styleEndOfText=styleBytes[1]>int(styleAnchor.size());
        if(styleEndOfText)styleBytes[1]=int(styleAnchor.size());
        changedText();
    }
    void setDraft(const std::string& value){std::snprintf(draft,sizeof(draft),"%s",value.c_str());kerningEdits.clear();kerningFieldAt=-1;kerningFieldInvalid=false;++draftBufferId;indentCommand=selectionStart=selectionEnd=lastSelectionStart=lastSelectionEnd=cursorPos=0;restoreDraftFocus=false;changedText();}
    int draftUnits(int bytes)const{return bytes>0?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,draft,bytes,nullptr,0):0;}
    static std::vector<int> textUnitPositions(std::string_view value){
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
    int mapResultByte(int byte,const std::vector<int>& before,const std::vector<int>& after)const{
        const auto unit=std::lower_bound(before.begin(),before.end(),byte)-before.begin();
        const auto mapped=std::lower_bound(resultDraftOrigins.begin(),resultDraftOrigins.end(),unit)-resultDraftOrigins.begin();
        return after[mapped];
    }
    bool hasStyles()const{return (scopedStyles?!styleDraft.edits.empty():!styleChanges().empty()) || !kerningEdits.empty() || sourceBoxSize!=draftBoxSize || draftBoxOffset!=0;}
    static int draftCallback(ImGuiInputTextCallbackData* data) {
        auto& panel=*static_cast<MenuToolsPanel*>(data->UserData);
        const bool listIndent=panel.textTab==4 || (panel.mode=="typeset" && panel.listParagraphsManaged());
        if(data->EventFlag==ImGuiInputTextFlags_CallbackCharFilter) {
            const auto& io=ImGui::GetIO();
            if(listIndent && data->EventChar=='\t' && ImGui::IsKeyDown(ImGuiKey_Tab) && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper){panel.indentCommand=1;return 1;}
            return 0;
        }
        if(panel.restoreDraftFocus){data->SelectionStart=panel.selectionStart;data->SelectionEnd=panel.selectionEnd;data->CursorPos=panel.cursorPos;panel.restoreDraftFocus=false;}
        const auto& io=ImGui::GetIO();
        if(panel.pickFromLayout && std::strcmp(data->Buf,panel.draft)==0){
            data->SelectionStart=panel.canvasSelectionAnchor;data->SelectionEnd=panel.canvasPickedByte;
            data->CursorPos=panel.canvasPickedByte;
        }
        if(listIndent)ImGui::SetKeyOwner(ImGuiKey_Tab,data->ID);
        if(listIndent && io.KeyShift && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_Tab))panel.indentCommand=-1;
        if(panel.indentCommand) {
            const auto result=menuIndentLines(data->Buf,data->SelectionStart,data->SelectionEnd,data->CursorPos,panel.indentCommand);panel.indentCommand=0;
            if(!result.error.empty()){panel.error=result.error;requireText(panel.error);}
            else if(result.text!=data->Buf){data->DeleteChars(0,data->BufTextLen);data->InsertChars(0,result.text.c_str());data->SelectionStart=result.start;data->SelectionEnd=result.end;data->CursorPos=result.cursor;}
        }
        const bool selectionChanged=panel.selectionStart!=data->SelectionStart || panel.selectionEnd!=data->SelectionEnd;
        const bool rangeChanged=selectionChanged && data->SelectionStart!=data->SelectionEnd;
        if(rangeChanged){
            panel.lastSelectionStart=std::min(data->SelectionStart,data->SelectionEnd);
            panel.lastSelectionEnd=std::max(data->SelectionStart,data->SelectionEnd);
        }
        if(selectionChanged || panel.cursorPos!=data->CursorPos)panel.canvasInteraction=ImGui::GetTime();
        panel.selectionStart=data->SelectionStart;panel.selectionEnd=data->SelectionEnd;panel.cursorPos=data->CursorPos;
        return 0;
    }
    bool textDue(double now)const{return textDirty && active && ready && !pending && !resizeHandle && !revision.empty() && canvasState!=CanvasState::stale && !kerningFieldInvalid && (kerningEdits.empty() || textTab==0) && (textTab!=1 || find[0] || editingCanvasResult) && (textTab!=3 || splitMode==0 || separator[0]) && now-textChanged>=.12;}
    bool canWriteText()const{return !pending && !revision.empty() && canvasState!=CanvasState::stale && !kerningFieldInvalid && invalidComposition.empty() && draft[0];}
    bool composingText()const{
        if(imeComposing)return true;
        const auto focused=GetFocus();
        if(!focused)return false;
        const auto context=ImmGetContext(focused);
        if(!context)return false;
        const bool composing=ImmGetCompositionStringW(context,GCS_COMPSTR,nullptr,0)>0;
        ImmReleaseContext(focused,context);
        return composing;
    }
    std::string textStatus()const {
        if(!error.empty())return textTab==3 && mode!="typeset"?error+"；仍可写回当前文字":error;
        if(!fontCandidate.empty() || !fontPreview.empty())return "字体预览 · 点击候选可选定";
        if(pending && pendingAction=="text.preview")return "正在自动预览 · 可继续编辑，尚未写入PS";
        if(pending && (pendingAction=="text.write" || pendingAction=="text.apply" || pendingAction=="text.vector"))return pendingAction=="text.apply" && resultKind=="split"?"正在拆成多个图层…":pendingAction=="text.vector" || vectorObject?"正在生成矢量文字对象…":"正在写回文字…";
        if(planId.empty()) {
            if(textTab==1 && !find[0])return "请输入查找内容后自动预览";
            if(textTab==3 && splitMode!=0 && !separator[0])return "请输入分隔符或正则；仍可写回当前文字";
            return "等待自动预览 · 尚未写入PS";
        }
        return resultKind=="split"?"拆分预览 · "+std::to_string(resultCount)+(vectorObject?" 个智能对象":" 个文字层"):"处理结果 · 确认后写入PS";
    }
    Json textParams()const {
        Json args={{"revision",revision},{"draft",draft},{"operation","edit"}};
        if(textTab==1 && !editingCanvasResult){args["operation"]="replace";args["find"]=find;args["replacement"]=replacement;args["regex"]=replaceMode==1;args["ignore_case"]=caseMode==1;}
        if(textTab==2 && !editingCanvasResult){const char* operations[]={"trim","remove-empty","space","join","upper","lower"};args["operation"]=operations[tidyMode];if(tidyMode==3)args["separator"]=joiner;}
        if(textTab==3){const char* modes[]={"lines","literal","regex"};args["operation"]="split";args["mode"]=modes[splitMode];args["groups"]=grouping[0]?std::string(grouping):menuDefaultGroups(draft);args["separator"]=separator;args["layout"]=splitLayout==0?"original":"lines";}
        if(textTab==4){args["operation"]="list";args["kind"]=listKinds[listMode];args["marker"]=listMarkers[listMarker];args["custom_marker"]=listMarker==6?listCustom:"";args["numbering"]=listStyles[listNumbering];args["start"]=listMode==1?listStart:"1";}
        else if(textTab!=3 && draftListChanged)args["list_options"]=draftList;
        if(textTab!=3 || splitTypographySupported){
            if(scopedStyles){
                auto styles=styleDraft.serialize(int(std::strlen(draft)),[&](int at){return draftUnits(at);});
                if(!styles.empty())args["typography_runs"]=std::move(styles);
            }else{
                const auto styles=styleChanges();
                if(!styles.empty())args["typography"]=styles;
                if(!fontPreview.empty())args["font_preview"]=true;
            }
        }
        if(textTab!=3 && (sourceBoxSize!=draftBoxSize || draftBoxOffset!=0)){
            args["box_size"]=draftBoxSize;
            if(draftBoxOffset!=0)args["box_shift_x"]=draftBoxOffset;
        }
        if(textTab==0 && !kerningEdits.empty()){
            auto pairs=Json::array();
            for(const auto& [at,value]:kerningEdits)pairs.push_back({draftUnits(at),value});
            args["kerning"]=std::move(pairs);
        }
        return args;
    }
    ID3D11ShaderResourceView* thumbnail=nullptr;
    ID3D11ShaderResourceView* proofImage=nullptr;
    ID3D11ShaderResourceView* sharpProofImage=nullptr;
    CanvasTransparency transparency;
    int localDraftGeneration=-1;
    uint64_t localGlyphDevice=0;
    std::string localLayoutPlan;
    float localDraftWidth=0,localDraftHeight=0,localDraftEm=0;
    ImU32 localDraftInk=0;
    bool localDraftReady=false;
    std::vector<FontSampleRaster::DraftLayout> localLayout;
    int canvasSelectionAnchor=0,canvasPickedByte=0,canvasClickCount=0;
    bool canvasPicking=false,pickFromLayout=false;
    ImVec2 thumbnailSize{};
    int previewHovered=-1,previewTarget=-1,previewRequest=0;
    double previewAt=0;
    bool previewPending=false,previewVisible=false;
    std::string previewQuery,previewMessage;
    void clearPreview(){if(thumbnail){thumbnail->Release();thumbnail=nullptr;}thumbnailSize={};previewTarget=-1;previewVisible=false;previewMessage.clear();}
    void clearProof(){
        for(auto** image:{&proofImage,&sharpProofImage})if(*image){(*image)->Release();*image=nullptr;}
        proofCurrent=false;sharpProofScale=sharpAttempt=1;
    }
    bool loadPreview(const Json& result) {
        clearPreview();
        if(!result.value("available",false)){previewMessage=result.value("reason",std::string("没有可显示的内容"));return false;}
        const int w=result.value("width",0),h=result.value("height",0);
        if(w<1 || h<1 || w>128 || h>128 || !result.contains("pixels") || !result.at("pixels").is_array() || result.at("pixels").size()!=size_t(w*h*4))return false;
        std::vector<unsigned char> pixels;pixels.reserve(w*h*4);
        for(const auto& item:result.at("pixels")){if(!item.is_number_integer() || item.get<int64_t>()<0 || item.get<int64_t>()>255)return false;pixels.push_back(item.get<unsigned char>());}
        return loadPixels(w,h,pixels.data());
    }
    bool loadPixels(int w,int h,const void* pixels,ID3D11ShaderResourceView** proof=nullptr){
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
    static std::wstring wideText(std::string_view text){
        const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
        std::wstring result(length,L'\0');
        if(length)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),length);
        return result;
    }
    bool layoutLocalDraft(float width,float height,float em,bool processed=false,ImU32 bodyInk=0){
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
    using DraftRows=std::vector<FontSampleRaster::DraftLayout>;
    bool shapeDraftRange(std::string_view text,int start,const TextStyleDraft& styles,bool processed,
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
    static int layoutByteAt(const DraftRows& rows,ImVec2 point,std::string_view text,int fallback,bool caret=true){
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
    int canvasByteAt(ImVec2 point,std::string_view text,bool caret=true)const{return layoutByteAt(localLayout,point,text,cursorPos,caret);}
    int canvasByteAt(ImVec2 point)const{return canvasByteAt(point,draft);}
    // DirectWrite returns UTF-16 cluster positions. The backing input takes UTF-8 byte offsets.
    static std::array<int,2> canvasClickRange(std::string_view text,int at,int clicks){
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
    void beginCanvasSelection(ImVec2 point){
        const int clicks=ImGui::GetMouseClickedCount(0);
        const int at=canvasByteAt(point,draft,clicks==1);
        const auto range=canvasClickRange(draft,at,clicks);
        canvasPicking=true;canvasClickCount=clicks;
        canvasSelectionAnchor=clicks==1 && ImGui::GetIO().KeyShift?(cursorPos==selectionStart?selectionEnd:selectionStart):range[0];
        canvasPickedByte=range[1];
    }
    static void drawGlyphs(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,
                           float width,float height,const std::vector<FontSampleRaster::DraftLayout>& layout,int skip=-1){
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
    void drawCanvasSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,bool focus,bool followCaret=false){
        const float clipHeight=localDraftInk && !localLayout.empty()?std::max(localDraftHeight,localLayout.back().bottom):localDraftHeight;
        drawLayoutSelection(draw,view,at,factor,ink,focus,followCaret,localLayout,localDraftWidth,clipHeight,
            draftUnits(selectionStart),draftUnits(selectionEnd),draftUnits(cursorPos));
    }
    static void drawLayoutSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,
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
    bool loadProofPixels(BYTE* bytes,DWORD length,int width,int height,ID3D11ShaderResourceView** image){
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
    bool loadCanvas(const Json& value){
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
    bool searchDirty=false;
    double searchChanged=0;
    void changeSearch(double now){clearPreview();previewHovered=-1;searchDirty=true;searchChanged=now;results=Json();error.clear();}
    bool searchDue(double now)const{return searchDirty && !pending && !previewPending && ready && now-searchChanged>=.18;}
    bool needsIdleTick()const{
        const auto now=ImGui::GetTime();
        if(mode=="search")return (searchDirty && !pending && !previewPending && ready) ||
            (previewHovered>=0 && now-previewAt<.25);
        return viewDirty || fontCandidate!=fontPreview || (findDirty && !pending && ready) ||
            (textDirty && !pending && ready && now-textChanged<.12);
    }
    int kind=0,request=0;
    Json results;
    MenuSplitPreview split;
    bool dragging=false,maximized=false;
    POINT dragPointer{};
    RECT restoredRect{};
    enum WindowEdge {windowLeft=1,windowTop=2,windowRight=4,windowBottom=8};
    int windowResize=0;
    POINT windowResizeStart{};
    RECT windowResizeRect{};
    static POINT dragPosition(RECT own,RECT limit,POINT delta) {
        return {std::clamp(own.left+delta.x,limit.left,std::max(limit.left,limit.right-(own.right-own.left))),
                std::clamp(own.top+delta.y,limit.top,std::max(limit.top,limit.bottom-(own.bottom-own.top)))};
    }
    static bool windowBounds(RECT& limit){
        HWND owner=GetWindow(window,GW_OWNER);
        RECT ownerRect{};
        MONITORINFO monitor{sizeof(MONITORINFO)};
        return owner && GetWindowRect(owner,&ownerRect)
            && GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor)
            && IntersectRect(&limit,&ownerRect,&monitor.rcWork);
    }
    static int windowEdges(RECT bounds,POINT pointer,LONG grip){
        if(!PtInRect(&bounds,pointer))return 0;
        return (pointer.x-bounds.left<grip?windowLeft:pointer.x>=bounds.right-grip?windowRight:0) |
            (pointer.y-bounds.top<grip?windowTop:pointer.y>=bounds.bottom-grip?windowBottom:0);
    }
    static RECT typesetFrame(RECT bounds,float scale){
        const LONG inset=std::min(std::lround(menuFloatingInset*scale),
            std::max(0L,(std::min(bounds.right-bounds.left,bounds.bottom-bounds.top)-1)/2));
        InflateRect(&bounds,-inset,-inset);
        return bounds;
    }
    static RECT resizedWindow(RECT bounds,RECT limit,POINT delta,int edge,SIZE minimum){
        minimum.cx=std::min(minimum.cx,limit.right-limit.left);
        minimum.cy=std::min(minimum.cy,limit.bottom-limit.top);
        if(edge&windowLeft)bounds.left=std::clamp(bounds.left+delta.x,limit.left,std::max(limit.left,bounds.right-minimum.cx));
        if(edge&windowRight)bounds.right=std::clamp(bounds.right+delta.x,std::min(limit.right,bounds.left+minimum.cx),limit.right);
        if(edge&windowTop)bounds.top=std::clamp(bounds.top+delta.y,limit.top,std::max(limit.top,bounds.bottom-minimum.cy));
        if(edge&windowBottom)bounds.bottom=std::clamp(bounds.bottom+delta.y,std::min(limit.bottom,bounds.top+minimum.cy),limit.bottom);
        return bounds;
    }
    ImGuiMouseCursor canvasCursor=ImGuiMouseCursor_None;
    CanvasPointer navigationPointer=CanvasPointer::normal;
    bool nativeCanvasCursor=false;
    static HCURSOR canvasCursorHandle(ImGuiMouseCursor cursor){
        switch(cursor){
        case ImGuiMouseCursor_TextInput:return LoadCursorW(nullptr,IDC_IBEAM);
        case ImGuiMouseCursor_Hand:return LoadCursorW(nullptr,IDC_HAND);
        case ImGuiMouseCursor_ResizeEW:return LoadCursorW(nullptr,IDC_SIZEWE);
        case ImGuiMouseCursor_ResizeNS:return LoadCursorW(nullptr,IDC_SIZENS);
        case ImGuiMouseCursor_ResizeNWSE:return LoadCursorW(nullptr,IDC_SIZENWSE);
        case ImGuiMouseCursor_ResizeNESW:return LoadCursorW(nullptr,IDC_SIZENESW);
        case ImGuiMouseCursor_ResizeAll:return LoadCursorW(nullptr,IDC_SIZEALL);
        default:return nullptr;
        }
    }
    bool applyCanvasCursor(HWND hwnd){
        if(!active || mode!="typeset" || !IsWindowVisible(hwnd) ||
           (!nativeCanvasCursor && navigationPointer==CanvasPointer::normal && canvasCursor==ImGuiMouseCursor_None))return false;
        const HWND foreground=GetForegroundWindow();
        const HWND owner=GetWindow(hwnd,GW_OWNER);
        POINT pointer{};RECT bounds{};
        if((foreground!=hwnd && (!owner || !IsWindowEnabled(owner) ||
           (foreground!=owner && GetAncestor(foreground,GA_ROOTOWNER)!=owner))) || !GetCursorPos(&pointer) ||
           (WindowFromPoint(pointer)!=hwnd && !(GetCapture()==hwnd && (resizeHandle || canvasZoomDragging || canvasRotating || canvasPanning)))){
            nativeCanvasCursor=false;
            return false;
        }
        const float dpi=ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);
        if(windowResize || (!maximized && !resizeHandle && GetWindowRect(hwnd,&bounds) &&
           windowEdges(typesetFrame(bounds,dpi),pointer,std::max(1L,std::lround(5*dpi))))){
            nativeCanvasCursor=false;
            return false;
        }
        HCURSOR cursor=canvasNavigationCursor(navigationPointer,UINT(std::lround(96*dpi)));
        if(!cursor)cursor=canvasCursorHandle(canvasCursor);
        if(!cursor && !nativeCanvasCursor)return false;
        SetCursor(cursor?cursor:LoadCursorW(nullptr,IDC_ARROW));
        nativeCanvasCursor=cursor!=nullptr;
        return true;
    }
    bool windowResizeMessage(HWND hwnd,UINT message,WPARAM wp){
        if(message==WM_CAPTURECHANGED){windowResize=0;return false;}
        const bool sizingMessage=message==WM_SETCURSOR || message==WM_LBUTTONDOWN || message==WM_MOUSEMOVE;
        if(!windowResize && (!sizingMessage || !active || mode!="typeset" || maximized))return false;
        const HWND foreground=GetForegroundWindow();
        const bool available=active && mode=="typeset" && !maximized && IsWindowVisible(hwnd) &&
            (foreground==hwnd || foreground==GetWindow(hwnd,GW_OWNER));
        if(windowResize && (!available || message==WM_CANCELMODE || (message==WM_SHOWWINDOW && !wp) || message==WM_LBUTTONUP)){
            windowResize=0;
            if(GetCapture()==hwnd)ReleaseCapture();
            return message==WM_LBUTTONUP;
        }
        if(!available || !sizingMessage)return false;
        POINT pointer{};RECT bounds{};
        if(!GetCursorPos(&pointer) || !GetWindowRect(hwnd,&bounds))return false;
        const float dpi=ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);
        const int edge=windowResize?windowResize:windowEdges(typesetFrame(bounds,dpi),pointer,std::max(1L,std::lround(5*dpi)));
        if(!edge)return false;
        if(message==WM_SETCURSOR){
            const bool horizontal=(edge&(windowLeft|windowRight))!=0,vertical=(edge&(windowTop|windowBottom))!=0;
            const bool diagonal=(edge==(windowLeft|windowTop) || edge==(windowRight|windowBottom));
            SetCursor(LoadCursorW(nullptr,horizontal&&vertical?(diagonal?IDC_SIZENWSE:IDC_SIZENESW):horizontal?IDC_SIZEWE:IDC_SIZENS));
            return true;
        }
        if(message==WM_LBUTTONDOWN){
            SetCapture(hwnd);
            if(GetCapture()!=hwnd)return false;
            windowResize=edge;windowResizeStart=pointer;windowResizeRect=bounds;dragging=false;
            return true;
        }
        if(!windowResize || GetCapture()!=hwnd)return false;
        RECT limit{};
        if(windowBounds(limit)){
            const auto sized=resizedWindow(windowResizeRect,limit,{pointer.x-windowResizeStart.x,pointer.y-windowResizeStart.y},
                edge,{std::lround(520*dpi),std::lround(360*dpi)});
            if(!EqualRect(&bounds,&sized))SetWindowPos(hwnd,nullptr,sized.left,sized.top,sized.right-sized.left,sized.bottom-sized.top,
                SWP_NOZORDER|SWP_NOACTIVATE);
        }
        return true;
    }
    void toggleMaximized(){
        RECT limit{};
        if(!windowBounds(limit))return;
        RECT bounds=limit;
        if(maximized){
            auto at=dragPosition(restoredRect,limit,{});
            bounds={at.x,at.y,std::min(limit.right,at.x+restoredRect.right-restoredRect.left),
                             std::min(limit.bottom,at.y+restoredRect.bottom-restoredRect.top)};
        }else if(!GetWindowRect(window,&restoredRect))return;
        if(SetWindowPos(window,nullptr,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,
                        SWP_NOZORDER|SWP_NOACTIVATE)){
            maximized=!maximized;dragging=false;
        }
    }

    void reset(){editorColors.discard();closeFontSamples();clearPreview();clearProof();*this=MenuToolsPanel{};}
    void open(const char* value){reset();opening=true;mode=value;sendMenuTool("menu.tools.open",Json{{"mode",value}});}
    void traceTypeset(const char* stage)const{
        if(mode=="typeset" && openedAt && !selfTest && !stabilityInspection)
            std::cerr<<"Typeset epoch="<<menuEpoch<<" request="<<request<<" stage="<<stage
                     <<" elapsed_ms="<<GetTickCount64()-openedAt<<std::endl;
    }
    void markEditable(bool available){
        if(mode=="typeset" && available && !firstEditable){firstEditable=true;traceTypeset("editable");}
    }
    void submit(const char* action,Json args) {
        if(!ready || pending)return;
        pending=true;writeProgress.clear();pendingAction=action;if(pendingAction=="text.preview"){previewGeneration=draftGeneration;planId.clear();textMatches.clear();}
        if(pendingAction!="text.find")error.clear();
        sendMenuTool("menu.tools.request",Json{{"request",++request},{"action",action},{"args",args}});
    }
    void regroup(){split=menuSplitPreview(source,grouping[0]?std::string(grouping):menuDefaultGroups(source));}
    void loadFonts(const Json& rows){
        fonts.clear();families.clear();fontById.clear();fontsByFamilyStyle.clear();
        if(!rows.is_array())return;
        for(const auto& row:rows)if(row.is_array() && (row.size()==2 || row.size()==3) &&
            std::all_of(row.begin(),row.end(),[](const auto& value){return value.is_string();})){
            const auto& id=row.back().get_ref<const std::string&>();
            if(!id.empty() && id.size()<sizeof(styleValues[0]))
                fonts.push_back({row[0].get<std::string>(),row.size()==3?row[1].get<std::string>():"",id});
        }
        for(size_t i=0;i<fonts.size();++i){
            const auto& face=fonts[i];
            fontById.try_emplace(face.id,i);
            fontsByFamilyStyle[face.family].try_emplace(face.style,i);
            if(families.empty() || families.back().first!=face.family)families.emplace_back(face.family,face.id);
        }
    }
    std::string status() const {
        if(pending)return mode=="search"?"正在查找图层…":"正在处理…";
        if(mode!="search" || results.is_null())return "";
        return "找到图层："+std::to_string(results.at("items").size())+" · 已扫描："+std::to_string(results.value("scanned",0))+
            (results.value("truncated",false)?" · 请缩小条件":"");
    }
    static bool canReturnFocus(HWND owner,HWND front){
        return owner && IsWindowEnabled(owner) && !IsIconic(owner) && (front==owner ||
            (front && GetAncestor(front,GA_ROOTOWNER)==owner && (GradientNavigation::windowClass(front,L"OWL.Dock") ||
                GradientNavigation::windowClass(front,L"OWL.DocumentWindow"))));
    }
    void focusFromPhotoshop() const {
        const HWND front=GetForegroundWindow();
        if(!selfTest && IsWindowVisible(window) && front!=window && canReturnFocus(GetWindow(window,GW_OWNER),front))
            SetForegroundWindow(window);
    }
    void receive(const Json& event) {
        if(event.value("epoch",LPARAM(-1))!=menuEpoch || !IsWindowVisible(window))return;
        if(event.value("type",std::string())=="menu.tools.opened") {
            if(!event.value("ok",true)){reset();active=true;error=event.value("error",std::string("面板未能打开"));requireText(error);return;}
            reset();active=ready=focus=true;mode=event.at("mode").get<std::string>();
            standaloneTable=mode=="table";newText=mode=="new-text";if(standaloneTable || newText)mode="typeset";
            if(mode=="typeset"){
                openedAt=GetTickCount64();
                focusFromPhotoshop();
                traceTypeset("opened");
                loadViewSettings(event.value("view_settings",Json::object()));
                styleLibrary=event.value("style_library",Json::object());
            }
            if(mode=="split" || mode=="typeset")submit("text.read",Json::object());
            else changeSearch(ImGui::GetTime()-.18);
            return;
        }
        if(event.value("type",std::string())=="menu.tools.styles"){
            if(active && mode=="typeset"){
                if(event.value("ok",false)){styleLibrary=event.at("styles");styleName[0]='\0';stylePresetError.clear();}
                else stylePresetError=event.value("message","排版预设保存失败");
            }
            return;
        }
        if(event.value("type",std::string())=="menu.tools.preview.result") {
            if(!active || !previewPending || event.value("request",-1)!=previewRequest)return;
            previewPending=false;
            if(results.is_null() || results.value("search_id",std::string())!=previewQuery)return;
            const int selected=previewTarget;
            if(!event.value("ok",false))previewMessage=event.value("error",std::string("预览未能读取"));
            else if(!loadPreview(event.at("result")) && previewMessage.empty())previewMessage="预览像素不可用";
            previewTarget=selected;previewVisible=true;requireText(previewMessage);return;
        }
        if(!active || !pending || event.value("request",-1)!=request || event.value("action",std::string())!=pendingAction)return;
        if(event.value("type",std::string())=="menu.tools.progress"){
            writeProgress=event.value("message",std::string());requireText(writeProgress);return;
        }
        pending=false;
        if(pendingAction=="text.find"){
            if(requestedFindEpoch!=findEpoch || findDraft!=draftGeneration || findTracked!=find)return;
            if(!event.value("ok",false)){findError=event.value("error",std::string("查找失败"));requireText(findError);return;}
            const auto& result=event.at("result");
            const int count=result.at("count").get<int>(),length=int(std::strlen(draft));
            const auto& ranges=result.at("matches");
            if(count<0 || !ranges.is_array() || ranges.size()!=size_t(count))return;
            std::vector<MenuControls::TextRange> checked;
            for(const auto& row:ranges){
                if(!row.is_array() || row.size()!=2 || !row[0].is_number_integer() || !row[1].is_number_integer())return;
                const int first=row[0].get<int>(),last=row[1].get<int>();
                if(first<0 || last<first || last>length || (static_cast<unsigned char>(draft[first])&0xc0)==0x80 ||
                   (static_cast<unsigned char>(draft[last])&0xc0)==0x80)return;
                checked.emplace_back(first,last);
            }
            findRanges=std::move(checked);findCount=count;return;
        }
        if((pendingAction=="text.preview" || pendingAction=="text.proof") && previewGeneration!=draftGeneration)return;
        if(event.value("action",std::string())=="layers.search" && searchDirty)return;
        if(!event.value("ok",false)){
            const auto message=event.value("error",std::string("操作失败"));
            requireText(message);
            if(pendingAction=="text.canvas"){
                const auto state=event.value("canvas_state",std::string());
                canvasState=state=="stale"?CanvasState::stale:state=="limited"?CanvasState::limited:CanvasState::failed;
                if(canvasState==CanvasState::stale){clearPreview();clearProof();canvasTextFrame=false;changedText();}
                canvasMessage=message;
                traceTypeset("background-unavailable");
            }else{
                error=message;
                if(pendingAction=="text.read")traceTypeset("text-unavailable");
                if(pendingAction=="text.preview" && directTextTool>=0){directTextTool=-1;textTab=0;textDirty=true;textChanged=ImGui::GetTime();}
            }
            return;
        }
        const auto action=event.value("action",std::string());const auto& result=event.at("result");
        if(action=="layers.search") {
            results=result;
            for(const auto& row:results.at("items")){requireText(row.at("name"));requireText(row.at("document_name"));}
        } else if(action=="text.read") {
            traceTypeset("text-received");
            showCanvasSource=editingCanvasResult=false;
            clearPreview();
            canvasState=CanvasState::idle;canvasMessage.clear();fallbackDraftActive=false;canvasReference=false;
            canvasSourceWidth=canvasSourceHeight=0;
            fontRaster.setPhotoshopOwner(GetWindow(window,GW_OWNER));
            if(newText){pickTextOrigin=true;placingText=false;textOrigin={.1f,.1f};}
            vectorObject=result.value("vector_object",false);
            splitTypographySupported=result.value("split_typography_supported",false);
            objectSplitSupported=vectorObject && result.value("object_split_supported",false);
            clearProof();proofAvailable=result.value("proof_available",false);
            objectProofAvailable=result.value("object_proof",false);proofAttempt.clear();
            isolatedProofAvailable=result.value("isolated_proof",false) && (proofAvailable || objectProofAvailable);
            maxProofScale=wantedProofScale=1;proofNativeSize={};
            const auto proofSize=result.value("proof_size",Json(nullptr));
            if((proofAvailable || objectProofAvailable) && proofSize.is_array() && proofSize.size()==2
               && proofSize[0].is_number_integer() && proofSize[1].is_number_integer()){
                const int width=proofSize[0].get<int>(),height=proofSize[1].get<int>();
                if(width>0 && height>0 && width<=8192 && height<=8192){
                    proofNativeSize={float(width),float(height)};
                    while(maxProofScale<8 && width*(maxProofScale+1)<=8192 && height*(maxProofScale+1)<=8192
                          && uint64_t(width)*height*(maxProofScale+1)*(maxProofScale+1)<=16777216)++maxProofScale;
                }
            }
            canvasTextFrame=canvasTextActive=false;
            const auto boxSize=result.value("box_size",Json(nullptr));
            sourceBoxSize=draftBoxSize=boxSize.is_array()?boxSize.get<std::array<float,2>>():std::array<float,2>{};draftBoxOffset=0;
            boxFontPixels=result.value("box_font_pixels",0.f);
            boxShiftSupported=result.value("box_shift_supported",false);
            objectTextFrame=result.value("object_text_frame",Json(nullptr));resizeHandle=0;
            tableObject=result.contains("table");
            tableCanvas=result.value(tableObject?"table_canvas":"table_document",std::array<float,3>{});
            tableFrame=result.value("table_frame",std::array<float,4>{});
            tableAlign=0;
            const auto align=result.value("table_align",std::string());
            for(int index=1;index<IM_ARRAYSIZE(tableAlignKeys);++index)if(align==tableAlignKeys[index])tableAlign=index;
            tableWidth[0]=tableHeight[0]=0;
            tablePosition={.5f,.5f};tablePlaced=tableObject;tableGrip=0;tablePasteStatus.clear();tableFocus=tableEditing=false;tableCell=-1;tableLayoutDirty=true;
            if(tableObject){
                cells=result.at("table").get<decltype(cells)>();
                for(const auto& row:cells)for(const auto& cell:row)requireText(cell);
                textTab=6;
            }else{
                cells.assign(2,std::vector<std::string>(2));
                if(textTab==6)textTab=0;
            }
            loadTableStyle(result.value("table_style",Json::object()));captureTable();
            sourceStyles=result.value("styles",Json(nullptr));std::memset(styleValues,0,sizeof(styleValues));
            styleBytes={-1,-1};styleEndOfText=false;styleAnchor.clear();
            fontFilter.Clear();fontsAvailable=result.value("fonts_available",false);fontsRequested=false;
            fontCandidate.clear();fontPreview.clear();
            loadFonts(result.value("fonts",Json::array()));
            scopeSupported=result.value("style_scope_supported",false);
            if(mode!="typeset" || !scopeSupported){styleScope=0;scopeExplicit=false;}
            kerningSupported=result.value("kerning_supported",false);
            openTypeSupported=result.value("opentype_supported",false);
            sourceKerns=result.value("kerning_pairs",Json::array());sourceFontRuns=result.value("font_runs",Json::array());
            paragraphIndentsSupported=result.value("paragraph_indents_supported",false);
            extendedTypography=result.value("extended_typography",false);
            eastAsianParagraphSupported=result.value("east_asian_paragraph_supported",false);
            advancedTypography=result.value("advanced_typography",false);textRgb=result.value("text_rgb",false);
            textColorChanged=false;std::fill_n(styleEnums,IM_ARRAYSIZE(styleEnums),0);std::fill_n(styleSwitches,IM_ARRAYSIZE(styleSwitches),0);
            unsigned int rgb=0;
            const auto originalColor=sourceStyles.is_object()?sourceStyles.value("color",std::string()):std::string();
            if(originalColor.size()==7)std::sscanf(originalColor.c_str(),"#%x",&rgb);
            for(int i=0;i<3;++i)textRgbOriginal[i]=textRgbDraft[i]=((rgb>>(16-8*i))&255)/255.f;
            paragraphAlignmentSupported=result.value("paragraph_alignment_supported",false);
            leadingMode=paragraphAlign=0;
            managedList=result.value("list_options",Json(nullptr)).is_object();
            canvasAvailable=result.value("canvas_available",false) || result.value("canvas_edit_available",false);
            if((textTab==5 || textTab==7) && !sourceStyles.is_object())textTab=0;
            source=result.at("text").get<std::string>();sourceDisplay=source;std::replace(sourceDisplay.begin(),sourceDisplay.end(),'\r','\n');
            revision=result.at("revision").get<std::string>();layerName=result.at("name").get<std::string>();
            grouping[0]=0;splitLayout=source.find_first_of("\r\n")==std::string::npos?1:0;regroup();requireText(source);requireText(layerName);
            scopedStyles=false;setDraft(sourceDisplay);
            loadStyleRanges(result.value("style_ranges",Json(nullptr)));
            draftList=nullptr;draftListChanged=false;
            if(result.contains("list_options"))restoreList(result.at("list_options"));
            if(result.contains("list_warning")){error=result.at("list_warning").get<std::string>();requireText(error);}
            if(mode=="typeset"){
                if(standaloneTable){textTab=6;tablePlaced=true;captureTable();textDirty=false;}
                else if(!tableObject)textTab=0;
                if(canvasAvailable)requestCanvas();
                else {canvasState=CanvasState::limited;canvasMessage=standaloneTable?"当前画布背景不可用，可继续编辑表格。":"当前以文字模式编辑，可直接拆分图层。";}
            }
        } else if(action=="text.fonts"){
            loadFonts(result.value("fonts",Json::array()));
        } else if(action=="text.canvas"){
            const auto actualRevision=result.value("revision",std::string());
            if(actualRevision.empty()){
                canvasState=CanvasState::failed;canvasMessage="画布回执缺少文字版本，请重试背景";return;
            }
            if(revision!=actualRevision){revision=actualRevision;changedText();}
            if(!loadCanvas(result)){
                canvasState=CanvasState::failed;canvasMessage="画布图像已过期，请重试背景";
                traceTypeset("background-image-unavailable");
            }
            else{
                canvasState=CanvasState::ready;canvasMessage.clear();traceTypeset("background-received");
                canvasSourceWidth=result.value("source_width",0.f);
                canvasSourceHeight=result.value("source_height",0.f);
                tableLayoutDirty=true;
                const auto frame=objectTextFrame.is_object()?objectTextFrame:result.value("text_frame",Json(nullptr));
                canvasReference=result.value("reference",false);
                canvasTextFrame=(!canvasReference || newText) && frame.is_object();
                if(canvasTextFrame){
                    canvasWrap=frame.at("wrap").get<bool>();
                    textBox=frame.at("box").get<decltype(textBox)>();
                    canvasEm=frame.at("em").get<float>();
                    const auto color=frame.at("color").get<std::array<int,3>>();
                    canvasInk=ImGui::ColorConvertFloat4ToU32({color[0]/255.f,color[1]/255.f,color[2]/255.f,1.f});
                }
            }
        } else if(action=="text.proof"){
            if(result.value("isolated",false)!=(backgroundMode!=0))return;
            if(result.value("table",false)){
                if(!objectProofAvailable || textTab!=6)return;
            }else if(!proofAvailable || result.value("plan_id",std::string())!=planId)return;
            const int receivedScale=result.value("scale",1);
            if(receivedScale!=pendingProofScale)return;
            if(receivedScale==1){
                proofCurrent=loadCanvas(result);
                if(!proofCurrent)error="草稿图像读取失败，请重新预览";
            }else if(loadCanvas(result))sharpProofScale=receivedScale;
            else error="高清草稿图像读取失败";
        } else if(action=="text.preview") {
            textMatches.clear();matchSource.clear();
            for(size_t i=0;draft[i];++i){if(draft[i]=='\r'){matchSource+='\n';if(draft[i+1]=='\n')++i;}else matchSource+=draft[i];}
            std::vector<MenuControls::TextRange> validated;
            const auto matches=result.value("matches",Json::array());int last=0;const int length=int(matchSource.size());
            if(!matches.is_array()){error="匹配范围无效，请重新预览";return;}
            for(const auto& span:matches) {
                if(!span.is_array() || span.size()!=2 || !span[0].is_number_integer() || !span[1].is_number_integer()){error="匹配范围无效，请重新预览";return;}
                const auto start=span[0].get<int64_t>(),end=span[1].get<int64_t>();
                if(start<last || end<=start || end>length || (static_cast<unsigned char>(matchSource[start])&0xc0)==0x80 || (static_cast<unsigned char>(matchSource[end])&0xc0)==0x80){textMatches.clear();error="匹配范围无效，请重新预览";return;}
                validated.emplace_back(int(start),int(end));last=int(end);
            }
            textMatches=std::move(validated);
            resultValue=result.at("value").get<std::string>();
            std::replace(resultValue.begin(),resultValue.end(),'\r','\n');
            resultDraftOrigins=result.value("draft_origins",std::vector<int>());
            if(result.contains("draft_origins")){
                const int originalUnits=int(textUnitPositions(matchSource).size())-2;
                if(resultDraftOrigins.size()+1!=textUnitPositions(resultValue).size() || resultDraftOrigins.empty() ||
                    resultDraftOrigins.front()<0 || resultDraftOrigins.back()!=originalUnits ||
                    !std::is_sorted(resultDraftOrigins.begin(),resultDraftOrigins.end())){
                    planId.clear();resultDraftOrigins.clear();error="结果位置无效，请重新预览";return;
                }
            }
            if(result.value("kind",std::string())=="split" && result.contains("group_ranges")){
                auto ranges=result.at("group_ranges").get<std::vector<std::array<int,2>>>();
                int previous=0;const int length=int(std::strlen(draft));
                if(ranges.size()<2 || ranges.size()>64 || std::any_of(ranges.begin(),ranges.end(),[&](const auto& r){
                    const bool invalid=r[0]<previous || r[1]<=r[0] || r[1]>length ||
                        (static_cast<unsigned char>(draft[r[0]])&0xc0)==0x80 || (static_cast<unsigned char>(draft[r[1]])&0xc0)==0x80;
                    previous=r[1];return invalid;
                })){error="拆分输入范围无效，请重新预览";return;}
                replaceSplitFields(std::move(ranges));
            }
            planId=result.at("plan_id").get<std::string>();
            resultPreview=result.at("preview").get<std::string>();resultKind=result.at("kind").get<std::string>();resultCount=result.at("count").get<int>();requireText(resultPreview);
            if(directTextTool==textTab && resultKind=="replace"){
                directTextTool=-1;
                continueTextResult();
                tableEditing=tableFocus=false;
            }
        } else if(action=="text.table" || result.value("continue_editing",false)){
            source.clear();revision.clear();clearPreview();clearProof();
            if(!standaloneTable && result.value("continue_editing",false)){
                newText=false;
                if(mode=="typeset")focusFromPhotoshop();
                submit("text.read",Json::object());
            }
            else send("hide");
        } else if(action=="text.split" || action=="text.apply" || action=="text.write" || action=="text.vector") {source.clear();revision.clear();clearPreview();clearProof();changedText();}
    }
    static int tableDimension(const char* field){
        if(!field[0])return 0;
        char* end=nullptr;
        const long value=std::strtol(field,&end,10);
        return end!=field && !*end && value>=1 && value<=30000?int(value):-1;
    }
    static bool tableCellHasInk(const std::string& value){
        const char* at=value.data();
        const char* end=at+value.size();
        while(at<end){
            unsigned c=0;
            const int bytes=ImTextCharFromUtf8(&c,at,end);
            if(!bytes)break;
            at+=bytes;
            const bool space=(c>=9 && c<=13) || (c>=28 && c<=32) || c==0x85 || c==0xa0 ||
                c==0x1680 || (c>=0x2000 && c<=0x200d) || c==0x2028 || c==0x2029 ||
                c==0x202f || c==0x205f || c==0x3000 || c==0xfeff;
            if(!space)return true;
        }
        return false;
    }
    bool editTableCell(size_t row,size_t column,ImVec2 size,float inset,float em,ImU32 ink){
        char value[513];
        auto& cell=cells[row][column];
        std::snprintf(value,sizeof(value),"%s",cell.c_str());
        const bool enter=MenuControls::gridCellInput("##cell",value,sizeof(value),size,inset,em,ink);
        for(char* ch=value;*ch;++ch)if(static_cast<unsigned char>(*ch)<32)*ch=' ';
        if(cell!=value){
            const char* end=value+std::strlen(value);
            const char* limit=value;
            for(int count=0;limit<end && count<128;++count){
                unsigned codepoint=0;
                limit+=ImTextCharFromUtf8(&codepoint,limit,end);
            }
            cell.assign(value,size_t(limit-value));requireText(cell);tableCellChanged(row,column);
        }
        return enter;
    }
    void loadTableStyle(const Json& style){
        tableWeights.fill(1024);tableColumnAlign.fill(0);tableColumnDrag=-1;
        tableMode=style.value("mode",std::string())=="tags"?1:0;
        tableRadius=style.value("radius",0);
        tablePadding=style.value("padding",-1);
        tableMargin=style.value("margin",-1);
        const auto readSides=[&](const char* key,std::array<int,4>& sides){
            sides={};
            if(!style.contains(key) || !style.at(key).is_array() || style.at(key).size()!=sides.size())return false;
            for(size_t i=0;i<sides.size();++i)sides[i]=style.at(key).at(i).get<int>();
            return true;
        };
        tablePaddingPerSide=readSides("padding_sides",tablePaddingSides);
        tableMarginPerSide=readSides("margin_sides",tableMarginSides);
        tableFontFamily=0;
        const auto family=style.value("font_family",std::string());
        for(int i=1;i<IM_ARRAYSIZE(tableFontFamilies);++i)if(family==tableFontFamilies[i])tableFontFamily=i;
        tableFontSize=style.value("font_size",0);
        tableVertical=-1;
        const auto vertical=style.value("vertical_align",std::string());
        for(int i=0;i<IM_ARRAYSIZE(tableVerticalKeys);++i)if(vertical==tableVerticalKeys[i])tableVertical=i;
        const auto fill=style.value("fill",Json(nullptr));
        const auto alternate=style.value("alternate_fill",Json(nullptr));
        const auto textColor=style.value("text_color",Json(nullptr));
        const auto validColor=[](const Json& color){
            return color.is_array() && color.size()==3 &&
                std::all_of(color.begin(),color.end(),[](const Json& c){return c.is_number() && c>=0 && c<=255;});
        };
        tableFillEnabled=validColor(fill);
        tableAlternateEnabled=validColor(alternate);
        tableTextColorEnabled=validColor(textColor);
        for(int i=0;i<3;++i){
            tableFill[i]=tableFillEnabled?fill.at(i).get<float>()/255.f:.9f;
            tableAlternate[i]=tableAlternateEnabled?alternate.at(i).get<float>()/255.f:(i==2?.97f:.94f);
            tableTextColor[i]=tableTextColorEnabled?textColor.at(i).get<float>()/255.f:.125f;
        }
        const size_t columns=cells.empty()?0:std::min(cells.front().size(),tableWeights.size());
        const auto weights=style.value("weights",Json::array());
        if(weights.is_array())
            for(size_t i=0;i<std::min(columns,weights.size());++i)
                if(weights[i].is_number_integer() && weights[i]>=1 && weights[i]<=100000)tableWeights[i]=weights[i].get<int>();
        const auto alignments=style.value("alignments",Json::array());
        if(alignments.is_array())
            for(size_t i=0;i<std::min(columns,alignments.size());++i)
                for(int index=1;index<IM_ARRAYSIZE(tableColumnAlignKeys);++index)
                    if(alignments[i]==tableColumnAlignKeys[index])tableColumnAlign[i]=index;
    }
    Json tableStyle()const{
        Json alignments=Json::array();
        const size_t columns=cells.front().size();
        for(size_t i=0;i<columns;++i)alignments.push_back(tableColumnAlignKeys[tableColumnAlign[i]]);
        const auto rgb=[](const float* color,bool enabled)->Json{
            if(!enabled)return nullptr;
            return {int(std::lround(color[0]*255)),int(std::lround(color[1]*255)),int(std::lround(color[2]*255))};
        };
        Json style={{"mode",tableMode?"tags":"grid"},{"radius",tableRadius},{"fill",rgb(tableFill,tableFillEnabled)},
            {"alternate_fill",rgb(tableAlternate,tableAlternateEnabled)},{"alignments",alignments},
            {"weights",std::vector<int>(tableWeights.begin(),tableWeights.begin()+columns)}};
        if(tablePaddingPerSide)style["padding_sides"]=tablePaddingSides;
        else if(tablePadding>=0)style["padding"]=tablePadding;
        if(tableMarginPerSide)style["margin_sides"]=tableMarginSides;
        else if(tableMargin>=0)style["margin"]=tableMargin;
        if(tableFontFamily)style["font_family"]=tableFontFamilies[tableFontFamily];
        if(tableFontSize)style["font_size"]=tableFontSize;
        if(tableVertical>=0)style["vertical_align"]=tableVerticalKeys[tableVertical];
        if(tableTextColorEnabled)style["text_color"]=rgb(tableTextColor.data(),true);
        return style;
    }
    int tableVerticalAlign()const{return tableVertical>=0?tableVertical:tablePaddingPerSide?0:1;}
    void drawTableTypography(float scale){
        MenuControls::sectionHeading("文本样式",scale,false);
        const char* families[]={"默认字体","微软雅黑","宋体","黑体","Arial","Calibri","Times New Roman"};
        size_t selected=tableFontFamily;
        MenuControls::fieldLabel("字体",ImGui::CalcTextSize("字体").x+menuControlPadding*scale);
        ImGui::SetNextItemWidth(-1);
        if(MenuControls::choice("##table-font",families,selected)){tableFontFamily=int(selected);tableChanged();}
        bool customSize=tableFontSize>0;
        if(MenuControls::check("固定字号",customSize)){tableFontSize=customSize?12:0;tableChanged();}
        if(customSize){
            double size=tableFontSize;
            if(MenuControls::number("##table-font-size",size,ImGui::GetContentRegionAvail().x,1,1,1296,"%.0f pt")){
                tableFontSize=int(std::lround(size));tableChanged();
            }
        }
        if(MenuControls::check("自定字色",tableTextColorEnabled))tableChanged();
        if(tableTextColorEnabled){
            ImGui::SameLine();
            float textColor[3]={tableTextColor[0],tableTextColor[1],tableTextColor[2]};
            if(editorColor("##table-text-color",textColor)){
                std::copy_n(textColor,3,tableTextColor.begin());tableChanged();
            }
        }
        const char* align[]={"左对齐","居中","右对齐"};
        if(MenuControls::segments("##table-align",align,tableAlign,scale))tableChanged();
        const char* vertical[]={"顶对齐","垂直居中","底对齐"};
        int next=tableVerticalAlign();
        if(MenuControls::segments("##table-vertical-align",vertical,next,scale) && next!=tableVerticalAlign()){
            tableVertical=next;tableChanged();
        }
    }
    void drawTableSpacing(const char* title,int& uniform,bool& perSide,std::array<int,4>& sides,int defaultValue,float scale){
        ImGui::PushID(title);
        MenuControls::sectionHeading(title,scale);
        const char* modes[]={"默认","统一","分侧"};
        int mode=perSide?2:uniform>=0?1:0;
        if(MenuControls::segments("##spacing-mode",modes,mode,scale)){
            const int initial=uniform>=0?uniform:defaultValue;
            if(mode==2 && !perSide)sides.fill(initial);
            if(mode==1)uniform=perSide?sides[0]:initial;
            if(mode==0)uniform=-1;
            perSide=mode==2;tableChanged();
        }
        const auto edit=[&](const char* name,int& current){
            double value=current;
            if(*name)MenuControls::fieldLabel(name,ImGui::CalcTextSize(name).x+menuControlPadding*scale);
            ImGui::PushID(name);
            if(MenuControls::number("##spacing",value,std::max(1.f,ImGui::GetContentRegionAvail().x),1,0,15000,"%.0f px")){
                current=int(std::lround(value));tableChanged();
            }
            ImGui::PopID();
        };
        if(mode==1)edit("",uniform);
        if(mode==2){
            MenuControls::propertyPair("##vertical",scale,true,[&]{edit("上",sides[0]);},[&]{edit("下",sides[2]);});
            MenuControls::propertyPair("##horizontal",scale,true,[&]{edit("左",sides[3]);},[&]{edit("右",sides[1]);});
        }
        ImGui::PopID();
    }
    std::array<float,9> tableEdges(float width)const{
        const size_t cols=cells.front().size();
        const int total=std::accumulate(tableWeights.begin(),tableWeights.begin()+cols,0);
        std::array<float,9> edges{};
        int weight=0;
        for(size_t i=0;i<cols;++i){weight+=tableWeights[i];edges[i+1]=width*weight/total;}
        return edges;
    }
    void selectTableCell(int index,bool edit){
        if(index!=tableCell || !tableEditing || !edit)lastTableEdit=-1;
        if(edit && index>=0 && (index!=tableCell || !tableEditing)){
            tableEditOriginal=cells[index/8][index%8];
        }
        tableCell=index;tableFocus=tableEditing=edit;
    }
    void cancelTableCellEdit(){
        if(tableEditing && tableCell>=0 && lastTableEdit==tableCell && !undoDrafts.empty()){
            // A cell editing session contributes exactly one table checkpoint.
            if(undoDrafts.back().tableOnly && undoDrafts.back().table){
                cells[tableCell/8][tableCell%8]=tableEditOriginal;
                tableSnapshot=undoDrafts.back().table;undoDrafts.pop_back();
                tableLayoutDirty=true;
            }
        }
        lastTableEdit=-1;tableEditing=tableFocus=false;
    }
    bool pasteTableBlock(std::string_view text){
        if(tableCell<0 || cells.empty() || cells.front().empty())return false;
        const auto row=size_t(tableCell/8),column=size_t(tableCell%8),prior=cells.front().size();
        if(row>=cells.size() || column>=prior)return false;
        auto data=TableClipboard::parse(text,12-row,8-column);
        const auto columns=std::max(prior,column+data.columns);
        const int weight=std::accumulate(tableWeights.begin(),tableWeights.begin()+prior,0)/int(prior);
        for(size_t j=prior;j<columns;++j){tableWeights[j]=weight;tableColumnAlign[j]=0;}
        cells.resize(std::max(cells.size(),row+data.rows.size()));
        for(auto& line:cells)line.resize(columns);
        for(size_t i=0;i<data.rows.size();++i)for(size_t j=0;j<data.rows[i].size();++j){
            cells[row+i][column+j]=std::move(data.rows[i][j]);requireText(cells[row+i][column+j]);
        }
        tableEditing=tableFocus=false;tableChanged();
        tablePasteStatus="已粘贴 "+std::to_string(data.rows.size())+" × "+std::to_string(data.columns)+
            (data.clipped?"，超出上限部分已截断":"");
        return true;
    }
    static ImVec2 tableDropPosition(ImVec2 pointer,ImVec2 origin,ImVec2 travel,float fit){
        return {travel.x>0?std::clamp((pointer.x-origin.x)/fit/travel.x,0.f,1.f):0.f,
                travel.y>0?std::clamp((pointer.y-origin.y)/fit/travel.y,0.f,1.f):0.f};
    }
    bool tableReadPending()const{
        return pendingAction=="text.canvas" || pendingAction=="text.fonts" || pendingAction=="text.preview" || pendingAction=="text.proof" || pendingAction=="text.find";
    }
    void drawTableInsertion(float scale){
        ImGui::BeginDisabled(tableCanvas[0]<=0 || tableCanvas[1]<=0 || (pending && !tableReadPending()));
        const char* label=tablePlaced?"拖动表格":"新建表格";
        if(MenuControls::button(label,scale) && !tablePlaced){
            tablePlaced=true;tablePosition={.5f,.5f};tableChanged();selectTableCell(0,true);
        }
        if(ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoDisableHover)){
            ImGui::SetDragDropPayload("TYPESET_TABLE",nullptr,0);
            MenuTextStyle text(MenuTextRole::Control);
            ImGui::TextUnformatted("拖到画布放置表格");
            ImGui::EndDragDropSource();
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            MenuControls::tip(tablePlaced?"拖到画布上的新位置":"单击居中放置，或拖到画布指定位置",scale);
        ImGui::EndDisabled();
    }
    void changeTableStructure(bool rowAxis,int row,int column,int delta,bool after){
        const int rows=int(cells.size()),cols=int(cells.front().size());
        int& index=rowAxis?row:column;
        const int count=rowAxis?rows:cols,limit=rowAxis?12:8;
        if(index<0 || index>=count || (delta<0?count<=1:count>=limit))return;
        if(after && delta>0)++index;
        if(rowAxis){
            if(delta>0)cells.emplace(cells.begin()+index,cols);
            else cells.erase(cells.begin()+index);
        }else if(delta>0){
            const int average=std::accumulate(tableWeights.begin(),tableWeights.begin()+cols,0)/cols;
            for(auto& line:cells)line.emplace(line.begin()+index);
            std::move_backward(tableWeights.begin()+index,tableWeights.begin()+cols,tableWeights.begin()+cols+1);
            std::move_backward(tableColumnAlign.begin()+index,tableColumnAlign.begin()+cols,tableColumnAlign.begin()+cols+1);
            tableWeights[index]=average;tableColumnAlign[index]=0;
        }else{
            for(auto& line:cells)line.erase(line.begin()+index);
            std::move(tableWeights.begin()+index+1,tableWeights.begin()+cols,tableWeights.begin()+index);
            std::move(tableColumnAlign.begin()+index+1,tableColumnAlign.begin()+cols,tableColumnAlign.begin()+index);
            tableWeights[cols-1]=1024;tableColumnAlign[cols-1]=0;
        }
        if(delta<0)index=std::min(index,count-2);
        selectTableCell(row*8+column,false);tableChanged();
    }
    bool drawTableStructure(bool rowAxis,int row,int col,float scale){
        const int count=int(rowAxis?cells.size():cells.front().size());
        const char* labels[]={rowAxis?"在上方插入行":"在左侧插入列",rowAxis?"在下方添加行":"在右侧添加列",rowAxis?"删除行":"删除列"};
        bool changed=false;
        for(int i=0;i<3;++i){
            if(i)ImGui::SameLine();
            ImGui::BeginDisabled(i==2?count<=1:count>=(rowAxis?12:8));
            if(MenuControls::iconButton(labels[i],(rowAxis?95:97)+(i==2),scale)){
                changeTableStructure(rowAxis,row,col,i==2?-1:1,i==1);changed=true;
            }
            ImGui::EndDisabled();
        }
        return changed;
    }
    void fitTableContent(){
        auto* painter=canvasGlyphTarget.prepare(device);
        if(!painter)return;
        const float density=tableCanvas[2]>0?tableCanvas[2]/72.f:1.f,em=(tableFontSize?tableFontSize:12)*density;
        const int cols=int(cells.front().size());
        const int weight=std::accumulate(tableWeights.begin(),tableWeights.begin()+cols,0);
        const auto sides=[&](bool horizontal){
            const int i=horizontal?1:0,j=horizontal?3:2;
            const auto margin=tableMarginPerSide?tableMarginSides[i]+tableMarginSides[j]:2*std::max(0,tableMargin<0?(tableMode?int(std::ceil(3*density)):0):tableMargin);
            const auto padding=tablePaddingPerSide?tablePaddingSides[i]+tablePaddingSides[j]:2*(tablePadding<0?int(std::ceil(4*density)):tablePadding);
            return float(margin+padding)+2*std::max(1.f,density);
        };
        float width=1,height=em;
        for(const auto& row:cells)for(int i=0;i<cols;++i){
            FontSampleRaster::DraftParagraph para;para.text=wideText(row[i]);
            para.runs.push_back({{0,UINT32(para.text.size())},tablePostScriptFaces[tableFontFamily],em,0,{0,0,0},false,false,false,false,{}});
            std::vector<FontSampleRaster::DraftLayout> lines;DWRITE_TEXT_METRICS metrics{};
            if(!fontRaster.layoutDraft({para},30000,30000,em,false,*painter,lines) || FAILED(lines.front().text->GetMetrics(&metrics)))return;
            width=std::max(width,(metrics.widthIncludingTrailingWhitespace+sides(true))*weight/tableWeights[i]);
            height=std::max(height,metrics.height);
        }
        height=std::ceil((height+sides(false))*cells.size());
        width=std::ceil(width);
        const float cap=std::min({1.f,(tableObject?30000.f:std::min(30000.f,tableCanvas[0]))/width,
            (tableObject?30000.f:std::min(30000.f,tableCanvas[1]))/height,std::sqrt(64000000.f/(width*height))});
        if(cap<=0)return;
        setTableSize(std::floor(width*cap),std::floor(height*cap));tableChanged();
        tablePasteStatus=cap<1?"内容超出可用尺寸，已适合画布":"";
    }
    void setTableSize(float width,float height){
        std::snprintf(tableWidth,sizeof(tableWidth),"%d",std::clamp(int(std::ceil(width)),1,30000));
        std::snprintf(tableHeight,sizeof(tableHeight),"%d",std::clamp(int(std::ceil(height)),1,30000));
        tableLayoutDirty=true;
    }
    void drawTable(float scale){
        if(cells.empty() || cells.front().empty())return;
        const int cols=int(cells.front().size());
        const int rows=int(cells.size());
        const int selectedRow=tableCell<0?rows-1:std::min(tableCell/8,rows-1);
        const int selectedCol=tableCell<0?cols-1:std::min(tableCell%8,cols-1);
        ImGui::BeginDisabled(pending && !tableReadPending());
        if(!tableObject){
            if(!standaloneTable && tablePlaced && MenuControls::button("撤下表格",scale)){tablePlaced=false;tableChanged();tableCell=-1;tableEditing=false;}
            if(!tablePlaced && tableCanvas[0]>0 && tableCanvas[1]>0){
                MenuTextStyle text(MenuTextRole::Secondary);
                ImGui::TextWrapped("点击「新建表格」居中放置，也可把按钮拖到画布上。");
            }
            if(tableCanvas[0]<=0 || tableCanvas[1]<=0){
                MenuTextStyle text(MenuTextRole::Secondary);
                ImGui::TextWrapped("表格需要 RGB 8 位文档和最新的 Photoshop 插件。");
                ImGui::EndDisabled();return;
            }
        }
        MenuControls::sectionHeading("结构",scale,false);
        drawTableStructure(true,selectedRow,selectedCol,scale);
        drawTableStructure(false,selectedRow,selectedCol,scale);
        if(MenuControls::button("复制为 TSV",scale))ImGui::SetClipboardText(TableClipboard::encode(cells).c_str());
        if(!tablePasteStatus.empty()){MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("%s",tablePasteStatus.c_str());}
        const char* modes[]={"网格","标签"};
        if(MenuControls::segments("##table-mode",modes,tableMode,scale)){
            if(tableMode && !tableRadius)tableRadius=12;
            if(tableMode && !tableFillEnabled)tableFillEnabled=true;
            tableChanged();
        }
        const auto countControl=[&](bool rowAxis){
            const auto* label=rowAxis?"行数":"列数";
            const int prior=int(cells.front().size());
            double count=rowAxis?cells.size():cells.front().size();
            MenuControls::fieldLabel(label,ImGui::CalcTextSize(label).x+menuCompactGap*scale);
            if(!MenuControls::number(rowAxis?"##table-row-count":"##table-count",count,
                std::max(1.f,ImGui::GetContentRegionAvail().x),1,1,rowAxis?12:8,"%.0f"))return;
            const int next=int(std::lround(count));
            if(rowAxis)cells.resize(next,std::vector<std::string>(prior));
            else{
                const int average=std::accumulate(tableWeights.begin(),tableWeights.begin()+prior,0)/prior;
                for(auto& line:cells)line.resize(next);
                for(int index=std::min(prior,next);index<int(tableWeights.size());++index){
                    tableWeights[index]=index<next?average:1024;tableColumnAlign[index]=0;
                }
            }
            selectTableCell(std::min(selectedRow,int(cells.size())-1)*8+std::min(selectedCol,int(cells.front().size())-1),false);
            tableChanged();
        };
        MenuControls::propertyPair("##table-counts",scale,true,[&]{countControl(true);},[&]{countControl(false);});
        MenuControls::sectionHeading("尺寸",scale);
        const auto dimensions=tableSize();
        const auto dimension=[&](bool horizontal){
            double value=horizontal?dimensions.x:dimensions.y;
            MenuControls::fieldLabel(horizontal?"宽":"高",ImGui::CalcTextSize("宽").x+menuCompactGap*scale);
            if(MenuControls::number(horizontal?"##table-width":"##table-height",value,ImGui::GetContentRegionAvail().x,1,1,30000,"%.0f px")){
                setTableSize(horizontal?float(value):dimensions.x,horizontal?dimensions.y:float(value));tableChanged();
            }
        };
        MenuControls::propertyPair("##table-size",scale,true,[&]{dimension(true);},[&]{dimension(false);});
        if(MenuControls::button("自适应内容",scale))fitTableContent();
        MenuControls::sectionHeading("当前列",scale);
        ImGui::BeginDisabled(tableCell<0);
        {
            const int columns=int(cells.front().size()),column=std::clamp(tableCell%8,0,columns-1);
            const auto edges=tableEdges(dimensions.x);
            double width=edges[column+1]-edges[column];
            const auto label=std::string(1,char('A'+column))+" 列宽";
            MenuControls::fieldLabel(label.c_str(),ImGui::CalcTextSize(label.c_str()).x+menuControlPadding*scale);
            ImGui::BeginDisabled(columns<2 || dimensions.x<=2);
            if(MenuControls::number("##table-column-width",width,std::max(1.f,ImGui::GetContentRegionAvail().x),1,1,
                                   std::max(1.f,dimensions.x-1),"%.0f px")){
                const int others=std::accumulate(tableWeights.begin(),tableWeights.begin()+columns,0)-tableWeights[column];
                const double remaining=std::max(1.0,double(dimensions.x)-width);
                tableWeights[column]=int(std::lround(std::clamp(others*width/remaining,1.0,100000.0)));
                tableChanged();
            }
            ImGui::EndDisabled();
            const char* columnAlign[]={"继承","靠左","居中","靠右"};
            if(MenuControls::segments("##table-column-align",columnAlign,tableColumnAlign[column],scale))tableChanged();
        }
        ImGui::EndDisabled();
        MenuControls::sectionHeading("外观",scale);
        const auto fillControl=[&](const char* label,const char* id,bool& enabled,float (&rgb)[3]){
            if(MenuControls::check(label,enabled))tableChanged();
            if(enabled){
                ImGui::SameLine();
                if(editorColor(id,rgb))tableChanged();
            }
        };
        fillControl("填充色","##table-fill",tableFillEnabled,tableFill);
        fillControl("交替填色","##table-alternate-fill",tableAlternateEnabled,tableAlternate);
        const float density=std::max(1.f,tableCanvas[2])/72.f;
        drawTableSpacing("单元格内边距",tablePadding,tablePaddingPerSide,tablePaddingSides,int(std::lround(4*density)),scale);
        drawTableSpacing("单元格外间距",tableMargin,tableMarginPerSide,tableMarginSides,tableMode?int(std::lround(3*density)):0,scale);
        double radius=tableRadius;
        MenuControls::fieldLabel("圆角",ImGui::CalcTextSize("圆角").x+menuControlPadding*scale);
        if(MenuControls::number("##table-radius",radius,std::max(1.f,ImGui::GetContentRegionAvail().x),1,0,15000,"%.0f px")){
            tableRadius=int(std::lround(radius));tableChanged();
        }
        ImGui::EndDisabled();
    }
    ImVec2 tableSize()const{
        const float density=tableCanvas[2]>0?tableCanvas[2]/72.f:1.f;
        const float width=tableObject?tableCanvas[0]:std::round(cells.front().size()*110*density);
        const float height=tableObject?tableCanvas[1]:std::round(cells.size()*32*density);
        const auto dimension=[&](const char* field,float automatic,float limit){
            const int specified=tableDimension(field);
            const float requested=std::max(1.f,specified>0?float(specified):automatic);
            return !tableObject && limit>0?std::min(limit,requested):requested;
        };
        return {dimension(tableWidth,width,tableCanvas[0]),dimension(tableHeight,height,tableCanvas[1])};
    }
    void drawCanvasBackground(ImDrawList& draw,const std::array<ImVec2,4>& corners,int mode,bool showImage){
        if(mode==2)draw.AddQuadFilled(corners[0],corners[1],corners[2],corners[3],
            ImGui::ColorConvertFloat4ToU32({backgroundRgb[0],backgroundRgb[1],backgroundRgb[2],1.f}));
        else transparency.draw(draw,corners,device,[&](const ImU32* pixels,ID3D11ShaderResourceView** image){
            return loadPixels(2,2,pixels,image);
        });
        if(mode==0 && showImage && thumbnail)
            draw.AddImageQuad((ImTextureID)(intptr_t)thumbnail,corners[0],corners[1],corners[2],corners[3]);
    }
    bool tableHasPlacement()const{return tableFrame[2]>tableFrame[0] && tableFrame[3]>tableFrame[1];}
    ImRect tableBackgroundBounds(ImVec2 top,ImVec2 localEnd,float fit)const{
        if(!tableObject || !tableHasPlacement())return {top,localEnd};
        const ImVec2 extent={tableCanvas[0]*fit/(tableFrame[2]-tableFrame[0]),tableCanvas[1]*fit/(tableFrame[3]-tableFrame[1])};
        const ImVec2 start={top.x-tableFrame[0]*extent.x,top.y-tableFrame[1]*extent.y};
        return {start,{start.x+extent.x,start.y+extent.y}};
    }
    void drawTableCanvas(float scale,ImU32 pasteboard,bool available){
        if(cells.empty() || cells.front().empty() || tableCanvas[0]<=0 || tableCanvas[1]<=0)return;
        const auto p=ImGui::GetCursorScreenPos(),extent=ImGui::GetContentRegionAvail();
        const float header=menuControlHeight*scale;
        const ImVec2 viewportStart={p.x+header,p.y+header};
        const ImVec2 viewportSize={extent.x-header,extent.y-header};
        if(viewportSize.x<=1 || viewportSize.y<=1)return;
        const ImVec2 viewportCenter={viewportStart.x+viewportSize.x*.5f,viewportStart.y+viewportSize.y*.5f};
        const ImVec2 end={p.x+extent.x,p.y+extent.y},size=tableSize();
        const ImVec2 document=tableObject?(tableGrip?tableResizeDocument:size):ImVec2{tableCanvas[0],tableCanvas[1]};
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##table-canvas",extent);
        const auto& io=ImGui::GetIO();
        const bool over=ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p,end);
        if(over && available && io.MouseWheel){
            ImGui::SetKeyOwner(ImGuiKey_MouseWheelY,ImGui::GetCurrentWindow()->ID);
            const float zoom=std::clamp(canvasZoom*std::pow(1.2f,io.MouseWheel),.25f,8.f);
            const float shift=1.f-zoom/canvasZoom;
            canvasPan.x+=(io.MousePos.x-viewportCenter.x-canvasPan.x)*shift;
            canvasPan.y+=(io.MousePos.y-viewportCenter.y-canvasPan.y)*shift;
            canvasZoom=zoom;changedView();
        }
        const bool spacePan=ImGui::IsKeyDown(ImGuiKey_Space) && !tableEditing && !io.KeyCtrl && !io.KeyAlt;
        if(over && available && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
           (spacePan && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))){
            canvasPanning=true;panGestureStart=io.MousePos;panBefore=canvasPan;
        }
        if(!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !(spacePan && ImGui::IsMouseDown(ImGuiMouseButton_Left)))canvasPanning=false;
        if(canvasPanning)canvasPan={panBefore.x+io.MousePos.x-panGestureStart.x,panBefore.y+io.MousePos.y-panGestureStart.y};
        const float fit=std::min(viewportSize.x/document.x,viewportSize.y/document.y)*canvasZoom;
        const ImVec2 top={viewportCenter.x-document.x*fit*.5f+canvasPan.x,viewportCenter.y-document.y*fit*.5f+canvasPan.y};
        const ImVec2 documentEnd={top.x+document.x*fit,top.y+document.y*fit};
        auto& draw=*ImGui::GetWindowDrawList();
        draw.PushClipRect(p,end,true);
        draw.AddRectFilled(p,end,pasteboard);
        const CanvasViewTransform upright({},0);
        const bool showDocument=thumbnail && (standaloneTable || tableHasPlacement());
        const auto page=backgroundMode==0 && showDocument?tableBackgroundBounds(top,documentEnd,fit):ImRect(top,documentEnd);
        drawCanvasBackground(draw,upright.quad(page.Min,page.Max),backgroundMode,showDocument);
        draw.PopClipRect();
        drawTableControl(scale,available && !canvasPanning,p,end,top,document,fit,upright);
    }
    ImRect tableControlBounds(ImVec2 top,ImVec2 document,float fit,float header)const{
        const ImVec2 size=tableSize();
        const ImVec2 pos={top.x+(document.x-size.x)*fit*tablePosition.x,top.y+(document.y-size.y)*fit*tablePosition.y};
        return {{pos.x-header,pos.y-header},{pos.x+size.x*fit,pos.y+size.y*fit}};
    }
    static std::array<float,4> fittedTableSides(const std::array<int,4>& sides,float width,float height,float fraction){
        const int horizontal=sides[1]+sides[3],vertical=sides[0]+sides[2];
        const float x=horizontal?std::min(1.f,width*fraction/horizontal):1.f;
        const float y=vertical?std::min(1.f,height*fraction/vertical):1.f;
        return {sides[0]*y,sides[1]*x,sides[2]*y,sides[3]*x};
    }
    static ImRect resizedTable(ImRect start,int grip,ImVec2 delta,ImVec2 limit,bool lockRatio){
        const bool left=grip&1,right=grip&2,up=grip&4,down=grip&8;
        float maxW=left?start.Max.x:limit.x-start.Min.x,maxH=up?start.Max.y:limit.y-start.Min.y;
        maxW=std::max(1.f,maxW);maxH=std::max(1.f,maxH);
        float w=std::clamp(start.GetWidth()+(right?delta.x:left?-delta.x:0),1.f,maxW);
        float h=std::clamp(start.GetHeight()+(down?delta.y:up?-delta.y:0),1.f,maxH);
        if(lockRatio){
            const float ratio=start.GetWidth()/start.GetHeight();
            if(!(left || right) || ((up || down) && std::abs(h-start.GetHeight())*ratio>std::abs(w-start.GetWidth())))w=h*ratio;
            w=std::clamp(w,std::min(1.f,maxH*ratio),std::min(maxW,maxH*ratio));h=w/ratio;
        }
        w=std::max(1.f,std::round(w));h=std::max(1.f,std::round(h));
        if(left)start.Min.x=start.Max.x-w;else start.Max.x=start.Min.x+w;
        if(up)start.Min.y=start.Max.y-h;else start.Max.y=start.Min.y+h;
        return start;
    }
    void drawTableControl(float scale,bool available,ImVec2 p,ImVec2 end,ImVec2 top,ImVec2 document,float fit,const CanvasViewTransform& view){
        if(cells.empty() || cells.front().empty() || fit<=0 || document.x<=0 || document.y<=0)return;
        const auto& io=ImGui::GetIO();
        const auto mouse=view.unapply(io.MousePos);
        if(tableGrip && (!available || !io.MouseDown[0])){
            if(tableSnapshot && (tableSnapshot->width!=tableWidth || tableSnapshot->height!=tableHeight ||
               tableSnapshot->position.x!=tablePosition.x || tableSnapshot->position.y!=tablePosition.y))tableChanged();
            tableGrip=0;
        }
        if(tableGrip){
            const auto next=resizedTable(tableResizeStart,tableGrip,{(mouse.x-tableGripMouse.x)/tableGripFit,
                (mouse.y-tableGripMouse.y)/tableGripFit},tableObject?ImVec2{30000,30000}:document,io.KeyShift);
            setTableSize(next.GetWidth(),next.GetHeight());
            const auto size=tableSize();
            tablePosition=tableDropPosition(next.Min,{},ImVec2{document.x-size.x,document.y-size.y},1);
        }
        const auto size=tableSize();
        const float header=menuControlHeight*scale;
        const bool over=ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p,end);
        const ImVec2 documentEnd={top.x+document.x*fit,top.y+document.y*fit};
        const ImVec2 travel={document.x-size.x,document.y-size.y};
        if(tableMoving && (!available || !ImGui::IsMouseDown(ImGuiMouseButton_Left))){
            tableMoving=false;
            if(tableSnapshot && (tableSnapshot->position.x!=tablePosition.x || tableSnapshot->position.y!=tablePosition.y))tableChanged();
        }
        const ImVec2 tableTop={top.x+tablePosition.x*travel.x*fit,top.y+tablePosition.y*travel.y*fit};
        const ImRect moveGrip({tableTop.x-header,tableTop.y-header},tableTop);
        const float gripRadius=menuCompactGap*scale;
        if(tablePlaced && !tableObject && available && over && moveGrip.Contains(mouse) &&
           (mouse.x<tableTop.x-gripRadius || mouse.y<tableTop.y-gripRadius) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
            tableMoving=true;tableEditing=false;tableGrab={mouse.x-tableTop.x,mouse.y-tableTop.y};
        }
        if(tableMoving){
            tablePosition=tableDropPosition({mouse.x-tableGrab.x,mouse.y-tableGrab.y},top,travel,fit);
        }
        auto previewPosition=tablePosition;
        bool draggingTable=false;
        if(!tableObject && available && ImRect(top,documentEnd).Contains(mouse) && ImGui::BeginDragDropTargetCustom(ImRect(p,end),ImGui::GetID("##place-table"))){
            if(const auto* payload=ImGui::AcceptDragDropPayload("TYPESET_TABLE",ImGuiDragDropFlags_AcceptPeekOnly)){
                previewPosition=tableDropPosition(mouse,top,travel,fit);
                draggingTable=!payload->IsDelivery();
                if(payload->IsDelivery()){
                    tablePosition=previewPosition;tablePlaced=true;tableChanged();selectTableCell(0,true);
                }
            }
            ImGui::EndDragDropTarget();
        }
        auto& draw=*ImGui::GetWindowDrawList();
        draw.PushClipRect(p,end,true);
        const int firstVertex=draw.VtxBuffer.Size;
        if(!tablePlaced && !draggingTable){draw.PopClipRect();return;}
        const ImVec2 origin={top.x+previewPosition.x*travel.x*fit,top.y+previewPosition.y*travel.y*fit};
        const int columns=int(cells.front().size()),rows=int(cells.size());
        auto edges=tableEdges(size.x);
        const float rowHeight=size.y/rows;
        const float density=tableCanvas[2]>0?tableCanvas[2]/72.f:1.f;
        const auto ink=ImGui::ColorConvertFloat4ToU32({.125f,.125f,.125f,1});
        const auto rowFill=[&](int row)->const float*{
            return row%2 && tableAlternateEnabled?tableAlternate:tableFillEnabled?tableFill:nullptr;
        };
        const auto textColorFor=[&](int row){
            if(tableTextColorEnabled)return tableTextColor;
            const auto* fill=rowFill(row);
            const auto* backdrop=fill?fill:backgroundMode==2?backgroundRgb:nullptr;
            const float tone=backdrop && .299f*backdrop[0]+.587f*backdrop[1]+.114f*backdrop[2]<.42f?1.f:.125f;
            return std::array<float,3>{tone,tone,tone};
        };
        const auto highlight=ImGui::GetColorU32(ImGuiCol_NavCursor);
        const ImVec2 tableEnd={origin.x+size.x*fit,origin.y+size.y*fit};
        const auto screen=[&](float x,float y){return ImVec2{origin.x+x*fit,origin.y+y*fit};};
        const bool columnButtonDown=ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            (selfTest || (GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0);
        if(!columnButtonDown || !available)finishTableColumnDrag();
        const bool acrossHeader=over && mouse.y>=origin.y-header && mouse.y<origin.y;
        int divider=-1;
        if(tablePlaced && !tableObject){
            const ImVec2 a{origin.x-header,origin.y-header};
            draw.AddRectFilled(a,origin,ImGui::GetColorU32(ImGuiCol_FrameBg),ImGui::GetStyle().FrameRounding);
            const float icon=MenuControls::controlIconSize(header,header,scale);
            drawStyledMenuIcon(&draw,22,{a.x+(header-icon)*.5f,a.y+(header-icon)*.5f},icon,
                ImGui::GetColorU32(ImGuiCol_Text),ImGui::GetColorU32(ImGuiCol_FrameBg));
            if((over && moveGrip.Contains(mouse)) || tableMoving){ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);MenuControls::tip("拖动表格",scale);}
        }
        const float mx=(origin.x+tableEnd.x)*.5f,my=(origin.y+tableEnd.y)*.5f;
        const std::array<std::pair<int,ImVec2>,8> handles={{{5,origin},{4,{mx,origin.y}},{6,{tableEnd.x,origin.y}},
            {1,{origin.x,my}},{2,{tableEnd.x,my}},{9,{origin.x,tableEnd.y}},{8,{mx,tableEnd.y}},{10,tableEnd}}};
        int gripHover=0;
        if(!draggingTable && !tableMoving && !tableEditing && over && available){
            for(const auto& [grip,point]:handles)if(std::abs(mouse.x-point.x)<=gripRadius && std::abs(mouse.y-point.y)<=gripRadius){gripHover=grip;break;}
        }
        if(gripHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
            tableGrip=gripHover;tableGripMouse=mouse;tableGripFit=fit;tableResizeDocument=document;
            tableResizeStart={{(origin.x-top.x)/fit,(origin.y-top.y)/fit},{(tableEnd.x-top.x)/fit,(tableEnd.y-top.y)/fit}};
        }
        if(gripHover || tableGrip){
            const int grip=tableGrip?tableGrip:gripHover;
            const int dir=(grip&3)?((grip&12)?((grip==5 || grip==10)?3:6):1):2;
            ImGui::SetMouseCursor(view.resizeCursor(dir));
        }
        if(!draggingTable && available && over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)){
            if(acrossHeader && mouse.x>=origin.x && mouse.x<tableEnd.x){
                const int col=std::clamp(int(std::upper_bound(edges.begin(),edges.begin()+columns+1,(mouse.x-origin.x)/fit)-edges.begin())-1,0,columns-1);
                selectTableCell(std::max(0,tableCell/8)*8+col,false);ImGui::OpenPopup("##table-column-actions");
            }else if(mouse.x>=origin.x-header && mouse.x<origin.x && mouse.y>=origin.y && mouse.y<tableEnd.y){
                const int row=std::clamp(int((mouse.y-origin.y)/(rowHeight*fit)),0,rows-1);
                selectTableCell(row*8+std::max(0,tableCell%8),false);ImGui::OpenPopup("##table-row-actions");
            }
        }
        for(bool rowAxis:{true,false})if(ImGui::BeginPopup(rowAxis?"##table-row-actions":"##table-column-actions")){
            const bool changed=available && drawTableStructure(rowAxis,tableCell/8,tableCell%8,scale);
            if(changed)ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            if(changed){draw.PopClipRect();return;}
        }
        if(!draggingTable && !tableGrip && !gripHover && !tableMoving && available && acrossHeader){
            for(int col=1;col<columns;++col){
                if(std::abs(mouse.x-screen(edges[col],0).x)<=menuCompactGap*scale){
                    divider=col;break;
                }
            }
        }
        if(divider>=0 || tableColumnDrag>=0){
            canvasCursor=view.resizeCursor(1);
            ImGui::SetMouseCursor(canvasCursor);
            if(divider>=0 && columnButtonDown && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                tableColumnDrag=divider;tableColumnPointer=mouse.x;tableDragWeights=tableWeights;
                selectTableCell((tableCell<0?0:tableCell/8)*8+divider-1,false);
            }
            if(tableColumnDrag>0 && tableColumnDrag<columns){
                const int index=tableColumnDrag;
                const int total=std::accumulate(tableDragWeights.begin(),tableDragWeights.begin()+columns,0);
                const int left=tableDragWeights[index-1],right=tableDragWeights[index];
                const double span=std::max(1e-6,double(fit)*size.x);
                const auto shift=std::lround(std::clamp((mouse.x-tableColumnPointer)/span,-1.0,1.0)*total);
                const int offset=std::clamp(int(shift),std::max(1-left,right-100000),std::min(right-1,100000-left));
                if(tableWeights[index-1]!=left+offset){
                    tableWeights[index-1]=left+offset;tableWeights[index]=right-offset;
                    edges=tableEdges(size.x);tableColumnChanged=true;tableLayoutDirty=true;
                }
            }
        }else if(!draggingTable && !tableMoving && !tableGrip && !gripHover && over && available && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
            if(ImRect(origin,tableEnd).Contains(mouse) ||
               (acrossHeader && mouse.x>=origin.x && mouse.x<tableEnd.x)){
                const float x=(mouse.x-origin.x)/fit;
                const int col=std::clamp(int(std::upper_bound(edges.begin(),edges.begin()+columns+1,x)-edges.begin())-1,0,columns-1);
                const int row=acrossHeader?std::max(0,tableCell/8):std::clamp(int((mouse.y-origin.y)/(rowHeight*fit)),0,rows-1);
                const int index=row*8+col;
                if(index!=tableCell || !tableEditing || acrossHeader)
                    selectTableCell(index,!acrossHeader && (index==tableCell || ImGui::GetMouseClickedCount(0)>1));
            }else if(mouse.x>=origin.x-header && mouse.x<origin.x && mouse.y>=origin.y && mouse.y<tableEnd.y){
                selectTableCell(int((mouse.y-origin.y)/(rowHeight*fit))*8+std::max(0,tableCell%8),false);
            }else selectTableCell(-1,false);
        }
        const bool cellKeyboard=!draggingTable && available && tableCell>=0 && !composingText() &&
            ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && (!ImGui::IsAnyItemActive() || tableEditing);
        if(cellKeyboard && io.KeyCtrl && !io.KeyShift && !io.KeyAlt &&
           ImGui::IsKeyPressed(ImGuiKey_V,ImGuiInputFlags_None,ImGuiKeyOwner_Any)){
            const char* data=ImGui::GetClipboardText();
            if(data && (!tableEditing || std::strpbrk(data,"\t\r\n"))){
                ImGui::ClearActiveID();pasteTableBlock(data);
            }
        }
        if(cellKeyboard && !tableEditing && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C,false))
            ImGui::SetClipboardText(TableClipboard::encode({{cells[tableCell/8][tableCell%8]}}).c_str());
        if(cellKeyboard && !tableEditing && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper){
            int row=tableCell/8,col=tableCell%8;
            if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow))--col;
            if(ImGui::IsKeyPressed(ImGuiKey_RightArrow))++col;
            if(ImGui::IsKeyPressed(ImGuiKey_UpArrow))--row;
            if(ImGui::IsKeyPressed(ImGuiKey_DownArrow))++row;
            const int index=8*std::clamp(row,0,rows-1)+std::clamp(col,0,columns-1);
            if(index!=tableCell)selectTableCell(index,false);
            if(ImGui::IsKeyPressed(ImGuiKey_Delete,false) || ImGui::IsKeyPressed(ImGuiKey_Backspace,false)){
                auto& value=cells[index/8][index%8];
                if(!value.empty()){value.clear();tableChanged();}
            }else if(ImGui::IsKeyPressed(ImGuiKey_F2,false) || ImGui::IsKeyPressed(ImGuiKey_Enter,false))
                selectTableCell(index,true);
            else if(!io.InputQueueCharacters.empty() && !ImGui::IsKeyDown(ImGuiKey_Space)){
                std::string text;
                int count=0;
                for(auto c:io.InputQueueCharacters)if(c>=32 && c!=127 && count<128){
                    char bytes[5]{};ImTextCharToUtf8(bytes,c);text+=bytes;++count;
                }
                if(!text.empty()){
                    selectTableCell(index,true);
                    cells[index/8][index%8]=std::move(text);
                    requireText(cells[index/8][index%8]);tableCellChanged(index/8,index%8);
                    ImGui::GetIO().InputQueueCharacters.clear();
                }
            }
        }
        float smallest=size.x;
        for(int i=0;i<columns;++i)smallest=std::min(smallest,edges[i+1]-edges[i]);
        const float rule=std::min({density,smallest/12,rowHeight/12});
        const bool explicitMargin=tableMarginPerSide || tableMargin>=0;
        const bool separated=tableMode || (tableMarginPerSide?
            std::any_of(tableMarginSides.begin(),tableMarginSides.end(),[](int value){return value>0;}):tableMargin>0);
        const auto cellBox=[&](int row,int col,bool insetTag){
            const float width=edges[col+1]-edges[col];
            if(explicitMargin){
                const auto sides=tableMarginPerSide?tableMarginSides:std::array<int,4>{tableMargin,tableMargin,tableMargin,tableMargin};
                const auto margin=fittedTableSides(sides,width,rowHeight,.8f);
                return ImRect({edges[col]+margin[3],row*rowHeight+margin[0]},
                    {edges[col+1]-margin[1],(row+1)*rowHeight-margin[2]});
            }
            const float gap=tableMode && insetTag?std::min({3*density,width/8,rowHeight/8}):0.f;
            return ImRect({edges[col]+gap,row*rowHeight+gap},{edges[col+1]-gap,(row+1)*rowHeight-gap});
        };
        const auto cellRule=[&](float width,float height){return explicitMargin?std::min({rule,width/12,height/12}):rule;};
        const auto fillInk=[](const float* rgb){
            return ImGui::ColorConvertFloat4ToU32({rgb[0],rgb[1],rgb[2],1});
        };
        const auto shape=[&](ImRect bounds,float radius,const float* fill){
            const auto start=screen(bounds.Min.x,bounds.Min.y),finish=screen(bounds.Max.x,bounds.Max.y);
            const float corner=std::min({radius,bounds.GetWidth()*.5f,bounds.GetHeight()*.5f});
            if(fill)draw.AddRectFilled(start,finish,fillInk(fill),corner*fit);
            const float stroke=cellRule(bounds.GetWidth(),bounds.GetHeight())*fit;
            const float half=stroke*.5f;
            draw.AddRect({start.x+half,start.y+half},{finish.x-half,finish.y-half},ink,
                std::max(0.f,corner*fit-half),0,stroke);
        };
        if(separated){
            for(int row=0;row<rows;++row)for(int col=0;col<columns;++col)
                if(!tableMode || tableCellHasInk(cells[row][col]) || (tableEditing && tableCell==row*8+col))
                    shape(cellBox(row,col,true),float(tableRadius),rowFill(row));
                else{
                    const auto box=cellBox(row,col,true);
                    const auto a=screen(box.Min.x,box.Min.y),b=screen(box.Max.x,box.Max.y);
                    const auto color=ImGui::GetColorU32(ImGuiCol_Border);
                    const float dash=std::max(1.f,menuCompactGap*scale);
                    for(float x=a.x;x<b.x;x+=2*dash)for(const float y:{a.y,b.y})
                        draw.AddLine({x,y},{std::min(x+dash,b.x),y},color,menuControlBorder*scale);
                    for(float y=a.y;y<b.y;y+=2*dash)for(const float x:{a.x,b.x})
                        draw.AddLine({x,y},{x,std::min(y+dash,b.y)},color,menuControlBorder*scale);
                }
        }else{
            const float radius=std::min({float(tableRadius),smallest*.5f,rowHeight*.5f});
            if(tableFillEnabled)draw.AddRectFilled(origin,tableEnd,fillInk(tableFill),radius*fit);
            if(tableAlternateEnabled)for(int row=1;row<rows;row+=2){
                const bool last=row==rows-1;
                draw.AddRectFilled(screen(0,row*rowHeight),screen(size.x,(row+1)*rowHeight),fillInk(tableAlternate),
                    last?radius*fit:0.f,last?ImDrawFlags_RoundCornersBottom:ImDrawFlags_None);
            }
            shape(ImRect({0,0},size),radius,nullptr);
            for(int i=1;i<columns;++i)
                draw.AddRectFilled(screen(edges[i]-rule*.5f,0),screen(edges[i]+rule*.5f,size.y),ink);
            for(int i=1;i<rows;++i){
                const float middle=i*rowHeight;
                draw.AddRectFilled(screen(0,middle-rule*.5f),screen(size.x,middle+rule*.5f),ink);
            }
        }
        if(draggingTable){
            draw.AddRect(origin,tableEnd,highlight,0,0,menuControlBorder*scale);
        }else{
            MenuTextStyle text(MenuTextRole::Secondary);
            const auto label=[&](ImVec2 start,ImVec2 finish,const char* value,bool selected){
                draw.AddRectFilled(start,finish,ImGui::GetColorU32(selected?ImGuiCol_ButtonHovered:ImGuiCol_FrameBg));
                draw.AddRect(start,finish,ImGui::GetColorU32(ImGuiCol_Border),0,0,menuControlBorder*scale);
                const auto measured=ImGui::CalcTextSize(value);
                if(measured.x+2>=finish.x-start.x || measured.y+2>=finish.y-start.y)return;
                draw.AddText({(start.x+finish.x-measured.x)*.5f,(start.y+finish.y-measured.y)*.5f},
                    ImGui::GetColorU32(ImGuiCol_Text),value);
            };
            for(int col=0;col<columns;++col){
                const char name[]={char('A'+col),0};
                label({screen(edges[col],0).x,origin.y-header},screen(edges[col+1],0),name,tableCell>=0 && tableCell%8==col);
            }
            for(int row=0;row<rows;++row){
                const auto name=std::to_string(row+1);
                label({origin.x-header,screen(0,row*rowHeight).y},screen(0,(row+1)*rowHeight),name.c_str(),
                    tableCell>=0 && tableCell/8==row);
            }
            if(tableCell>=0){
                const auto box=cellBox(tableCell/8,tableCell%8,false);
                draw.AddRect(screen(box.Min.x,box.Min.y),screen(box.Max.x,box.Max.y),highlight,0,0,menuControlBorder*scale);
            }
            for(bool addRow:{true,false}){
                if((addRow?rows:columns)>=(addRow?12:8))continue;
                const ImVec2 next=addRow?ImVec2{origin.x-header,tableEnd.y}:ImVec2{tableEnd.x,origin.y-header};
                const ImRect button(next,{next.x+header,next.y+header});
                const bool inside=over && button.Contains(mouse);
                if(inside || ImRect({origin.x-header,origin.y-header},{tableEnd.x+header,tableEnd.y+header}).Contains(mouse)){
                    draw.AddRectFilled(button.Min,button.Max,ImGui::GetColorU32(inside?ImGuiCol_ButtonHovered:ImGuiCol_FrameBg));
                    const auto mid=button.GetCenter();const float arm=header*.21f;
                    const auto tint=ImGui::GetColorU32(ImGuiCol_Text);
                    draw.AddLine({mid.x-arm,mid.y},{mid.x+arm,mid.y},tint,menuControlBorder*scale);
                    draw.AddLine({mid.x,mid.y-arm},{mid.x,mid.y+arm},tint,menuControlBorder*scale);
                }
                if(inside && available && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                    changeTableStructure(addRow,addRow?rows-1:std::max(0,tableCell/8),addRow?std::max(0,tableCell%8):columns-1,1,true);
                    draw.PopClipRect();return;
                }
            }
            if(!tableEditing)for(const auto& [grip,point]:handles){
                const float side=std::max(1.f,gripRadius*.65f);
                draw.AddRectFilled({point.x-side,point.y-side},{point.x+side,point.y+side},
                    ImGui::GetColorU32((tableGrip==grip || gripHover==grip)?ImGuiCol_NavCursor:ImGuiCol_Border));
            }
            if(divider>=0 || tableColumnDrag>=0){
                const int col=tableColumnDrag>=0?tableColumnDrag:divider;
                const float x=screen(edges[col],0).x;
                draw.AddLine({x,origin.y-header},{x,tableEnd.y},highlight,menuControlBorder*scale);
            }
        }
        if(view.sine!=0 || view.cosine!=1){
            for(int v=firstVertex;v<draw.VtxBuffer.Size;++v)draw.VtxBuffer[v].pos=view.apply(draw.VtxBuffer[v].pos);
        }
        const ImRect edited=tableCell>=0?cellBox(tableCell/8,tableCell%8,true):ImRect();
        const bool inlineEdit=!draggingTable && tableEditing && tableCell>=0 && edited.GetWidth()*fit>8 && edited.GetHeight()*fit>5;
        const int vertical=tableVerticalAlign();
        const auto cellPadding=[&](float w,float h){
            const float border=cellRule(w,h);
            if(tablePaddingPerSide){
                auto sides=fittedTableSides(tablePaddingSides,w,h,2.f/3);
                for(auto& side:sides)side=std::max(border,side);
                return sides;
            }
            const float padding=std::max(border,tablePadding<0?std::min({4*density,w/8,h/8}):std::min({float(tablePadding),w/3,h/3}));
            return std::array<float,4>{padding,padding,padding,padding};
        };
        if(auto* painter=canvasGlyphTarget.prepare(device)){
            if(tableGlyphDevice!=canvasGlyphTarget.generation()){
                tableGlyphDevice=canvasGlyphTarget.generation();
                tableCellLayouts={};tableLayoutDirty=true;
            }
            if(tableLayoutDirty){
                tableLayoutDirty=false;tableGlyphs.clear();tableGlyphCells.clear();
                for(int row=0;row<rows;++row)for(int col=0;col<columns;++col){
                    const auto& text=cells[row][col];
                    const int index=row*8+col;
                    auto& cached=tableCellLayouts[index];
                    const auto box=cellBox(row,col,true);
                    const float w=box.GetWidth(),h=box.GetHeight();
                    const auto padding=cellPadding(w,h);
                    const float contentWidth=w-padding[1]-padding[3],contentHeight=h-padding[0]-padding[2];
                    if(text.empty() || contentWidth<=0 || contentHeight<=0){cached={};continue;}
                    const float em=tableFontSize?tableFontSize*density:std::min(12*density,h*.55f);
                    const auto color=textColorFor(row);
                    if(cached.text!=text || std::abs(cached.width-w)>.0001f || cached.height!=h ||
                       cached.padding!=padding || cached.em!=em || cached.color!=color || cached.font!=tableFontFamily){
                        cached={text,w,h,em,padding,color,tableFontFamily,{},{}};
                        FontSampleRaster::DraftParagraph para;para.text=wideText(text);
                        para.runs.push_back({{0,UINT32(para.text.size())},tablePostScriptFaces[tableFontFamily],em,0,color,false,false,false,false,{}});
                        std::vector<FontSampleRaster::DraftLayout> lines;
                        const auto layout=[&]{return fontRaster.layoutDraft({para},w,h,em,false,*painter,lines) &&
                            SUCCEEDED(lines.front().text->GetMetrics(&cached.metrics));};
                        if(!layout()){cached={};continue;}
                        const float shrink=std::min({1.f,contentWidth/std::max(1.f,cached.metrics.width),
                            contentHeight/std::max(1.f,cached.metrics.height)});
                        if(shrink<1){
                            para.runs.front().em*=shrink*.98f;
                            if(!layout()){cached={};continue;}
                        }
                        cached.glyph=std::move(lines.front());
                    }
                    if(!cached.glyph.text)continue;
                    auto line=cached.glyph;
                    const int align=tableColumnAlign[col]?tableColumnAlign[col]-1:tableAlign;
                    const float spare=contentWidth-cached.metrics.width;
                    line.x=box.Min.x+padding[3]+(align==1?spare*.5f:align==2?spare:0.f);
                    float top=(contentHeight-cached.metrics.height)*.5f;
                    DWRITE_OVERHANG_METRICS overhang{};
                    if(vertical!=1 && SUCCEEDED(line.text->GetOverhangMetrics(&overhang)))
                        top=vertical==0?overhang.top:contentHeight-cached.metrics.layoutHeight-overhang.bottom;
                    line.y=box.Min.y+padding[0]+top;
                    tableGlyphCells.push_back(index);tableGlyphs.push_back(std::move(line));
                }
            }
            if(!tableGlyphs.empty()){
                const auto found=std::find(tableGlyphCells.begin(),tableGlyphCells.end(),tableCell);
                drawGlyphs(draw,view,origin,{fit,fit},size.x,size.y,tableGlyphs,
                    inlineEdit && found!=tableGlyphCells.end()?int(found-tableGlyphCells.begin()):-1);
            }
        }
        draw.PopClipRect();
        if(inlineEdit){
            const auto padding=cellPadding(edited.GetWidth(),edited.GetHeight());
            const bool useContentBox=tablePaddingPerSide || vertical!=1;
            auto textBox=useContentBox?ImRect({edited.Min.x+padding[3],edited.Min.y+padding[0]},
                {edited.Max.x-padding[1],edited.Max.y-padding[2]}):edited;
            const float em=std::max(1.f,std::min({(tableFontSize?tableFontSize:12)*density*fit,textBox.GetHeight()*fit*.75f,192.f}));
            if(vertical==0)textBox.Max.y=textBox.Min.y+em/fit;
            if(vertical==2)textBox.Min.y=textBox.Max.y-em/fit;
            const ImVec2 bounds={textBox.GetWidth()*fit,textBox.GetHeight()*fit};
            const ImVec2 center=view.apply(screen(textBox.GetCenter().x,textBox.GetCenter().y));
            const ImVec2 start={center.x-bounds.x*.5f,center.y-bounds.y*.5f},finish={start.x+bounds.x,start.y+bounds.y};
            const float inset=useContentBox?0.f:padding[3]*fit;
            ImGui::PushClipRect(p,end,true);ImGui::PushClipRect(start,finish,true);
            ImGui::SetCursorScreenPos(start);ImGui::PushID(tableCell);
            ImGui::BeginDisabled(!available);
            if(tableFocus){ImGui::SetKeyboardFocusHere();tableFocus=false;}
            const auto color=textColorFor(tableCell/8);
            const bool enter=editTableCell(tableCell/8,tableCell%8,bounds,inset,em,fillInk(color.data()));
            if(!composingText() && (enter || (ImGui::IsItemActive() &&
                ImGui::IsKeyPressed(ImGuiKey_Tab,ImGuiInputFlags_None,ImGuiKeyOwner_Any)))){
                const int step=io.KeyShift?-1:1;
                const int index=(tableCell/8)*columns+tableCell%8;
                const int next=std::clamp(index+step*(enter?columns:1),0,rows*columns-1);
                selectTableCell(next/columns*8+next%columns,true);
            }else if(ImGui::IsItemDeactivated())tableEditing=false;
            ImGui::EndDisabled();ImGui::PopID();ImGui::PopClipRect();ImGui::PopClipRect();
        }
    }
    void requestCanvas(){
        if(pending || revision.empty() || canvasState==CanvasState::stale)return;
        canvasState=CanvasState::waiting;canvasMessage.clear();
        submit("text.canvas",Json{{"revision",revision},{"background",!standaloneTable && !newText}});
    }
    bool draftInCanvas()const{
        return mode=="typeset" && textTab!=6 && !revision.empty() && (!thumbnail || fallbackDraftActive);
    }
    bool editingOnCanvas()const{
        return mode=="typeset" && canvasTextFrame && thumbnail && textTab!=6 && !fallbackDraftActive;
    }
    bool hasParagraphMetrics()const{
        return boxFontPixels>0 && draftBoxSize[0]>0 && draftBoxSize[1]>0;
    }
    std::vector<ImRect> draftContextAreas;
    bool ownsDraftContext(POINT screen)const{
        if(!active || !ready || mode!="typeset" || composingText())return false;
        const ImVec2 point{float(screen.x),float(screen.y)};
        return std::any_of(draftContextAreas.begin(),draftContextAreas.end(),
            [&](const ImRect& area){return area.Contains(point);});
    }
    struct StyledTextClip {
        std::string text;
        TextStyleDraft::Runs styles;
        DWORD sequence;
    };
    static StyledTextClip& textClipboard(){
        static StyledTextClip clip{};
        return clip;
    }
    TextStyleDraft::Runs clipboardStyles(int first,int last,bool includeParagraphs=false)const{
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
    void applyClipboardStyles(const TextStyleDraft::Runs& runs,int at,int length,bool uniform){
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
    template<class Draw>
    bool editDraftWidget(float scale,const Draw& drawInput,int group=-1){
        const auto id=ImGui::GetID(group>=0?"##group-text":"##draft");
        const int start=group>=0?groupFields[group][0]:0;
        const int end=group>=0?groupFields[group][1]:int(std::strlen(draft));
        auto* state=ImGui::GetInputTextState(id);
        const auto& io=ImGui::GetIO();
        const bool active=scopedStyles && state && ImGui::GetActiveID()==id && !composingText() &&
            !(GImGui->CurrentItemFlags&ImGuiItemFlags_Disabled);
        // STB can leave two equal selection endpoints at the old click while the caret advances.
        const int anchor=active?start+(state->HasSelection()?state->GetSelectionStart():state->GetCursorPos()):
            (selectionStart==selectionEnd?cursorPos:selectionStart);
        const int extent=active?start+(state->HasSelection()?state->GetSelectionEnd():state->GetCursorPos()):
            (selectionStart==selectionEnd?cursorPos:selectionEnd);
        const int first=std::min(anchor,extent),last=std::max(anchor,extent);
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
            const int lo=selectionStart==selectionEnd?cursorPos:std::min(selectionStart,selectionEnd);
            const int hi=selectionStart==selectionEnd?cursorPos:std::max(selectionStart,selectionEnd);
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
    bool drawDraft(float height,float scale) {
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
    void maybeProof(bool available,const std::string& key,Json args){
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
    std::string sourceFont()const{
        if(scopedStyles)return currentStyle("fontPostScriptName");
        const auto whole=sourceStyles.value("fontPostScriptName",std::string("沿用原值"));
        if(sourceDisplay!=draft || sourceFontRuns.empty() || (scopeExplicit&&styleScope==0))return whole;
        const int start=draftUnits(std::min(selectionStart,selectionEnd));
        const int end=draftUnits(std::max(selectionStart,selectionEnd));
        if(start==end)return whole;
        std::string result;
        for(const auto& row:sourceFontRuns)if(row[0].get<int>()<end && row[1].get<int>()>start){
            const auto& name=row[2].get_ref<const std::string&>();
            if(!result.empty() && result!=name)return "混合";
            result=name;
        }
        return result.empty()?whole:result;
    }
    std::wstring chosenFontSample()const {
        const int length=int(std::strlen(draft)),start=std::clamp(std::min(selectionStart,selectionEnd),0,length);
        const int selectionEndByte=std::clamp(std::max(selectionStart,selectionEnd),0,length);
        const int from=start==selectionEndByte?0:start;
        int to=std::min(from+96,start==selectionEndByte?length:selectionEndByte);
        while(to>from && to<length && (static_cast<unsigned char>(draft[to])&0xc0)==0x80)--to;
        const int count=to==from?0:MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,draft+from,to-from,nullptr,0);
        if(count<=0)return L"Aa";
        std::wstring text(count,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,draft+from,to-from,text.data(),count);
        for(auto& ch:text)if(ch<32)ch=L' ';
        const auto first=text.find_first_not_of(L' ');
        return first==std::wstring::npos?L"Aa":text.substr(first);
    }
    void closeFontSamples(){
        if(fontSampleScope){fontSampleWork().cancel(fontSampleScope);fontSampleScope=0;}
    }
    void drawFontSample(const std::string& id,const std::wstring& sample,ImVec2 at,ImVec2 end){
        const int width=int(std::round(end.x-at.x)),height=int(std::round(end.y-at.y));
        const float em=ImGui::GetFontSize();
        if(width<8 || height<8 || !device)return;
        const auto frame=ImGui::GetFrameCount();
        if(frame!=fontSampleFrame){
            fontSampleFrame=frame;fontSampleDrawn=0;
            if(fontSamples.size()>96 || fontSampleText!=sample || fontSampleWidth!=width || fontSampleHeight!=height ||
               fontSampleEm!=em || fontSampleDevice!=device){closeFontSamples();fontSamples.clear();}
            fontSampleText=sample;fontSampleWidth=width;fontSampleHeight=height;fontSampleEm=em;fontSampleDevice=device;
            if(fontSampleScope)fontSampleWork().nextFrame(fontSampleScope,frame);
        }
        auto found=fontSamples.find(id);
        if(found==fontSamples.end() && fontSampleDrawn<3){
            if(!fontSampleScope)fontSampleScope=fontSampleWork().begin(GetWindow(window,GW_OWNER));
            auto rendered=fontSampleWork().request(fontSampleScope,frame,id,wideText(id),sample,width,height,em);
            if(!rendered)return;
            ++fontSampleDrawn;
            FontSample image;image.status=rendered->status;
            if(image.status==FontSampleRaster::Result::pixels && !loadPixels(width,height,rendered->pixels.data(),image.image.GetAddressOf()))
                image.status=FontSampleRaster::Result::unavailable;
            found=fontSamples.emplace(id,std::move(image)).first;
        }
        if(found==fontSamples.end())return;
        auto* draw=ImGui::GetWindowDrawList();
        if(found->second.image)draw->AddImage((ImTextureID)(intptr_t)found->second.image.Get(),at,end,{0,0},{1,1},ImGui::GetColorU32(ImGuiCol_Text));
        else {
            draw->PushClipRect(at,end,true);
            draw->AddText(at,ImGui::GetColorU32(ImGuiCol_TextDisabled),found->second.status==FontSampleRaster::Result::missingGlyph?"部分缺字":"仅画布预览");
            draw->PopClipRect();
        }
    }
    void setFont(const std::string& id){
        if(!scopedStyles && scopeSupported && !scopeExplicit && selectionStart!=selectionEnd)styleScope=1;
        std::snprintf(styleValues[0],sizeof(styleValues[0]),"%s",id.c_str());stageStyle(styleKeys[0],id);
    }
    void updateFontPreview(std::string candidate){
        const auto now=ImGui::GetTime();
        if(candidate!=fontCandidate){fontCandidate=std::move(candidate);fontHoverSince=now;}
        if(fontCandidate!=fontPreview && (fontCandidate.empty() || now-fontHoverSince>=.20)){
            fontPreview=fontCandidate;
            if(scopedStyles)localDraftGeneration=-1;
            else changedText();
        }
    }
    void drawManualKerning(float scale){
        MenuTextStyle role(MenuTextRole::Control);
        const int at=cursorPos;
        const auto [first,last]=pairSpan(draft,at);
        if(first<0 || selectionStart!=selectionEnd){
            kerningFieldAt=-1;kerningFieldInvalid=false;
            ImGui::BeginDisabled();
            MenuControls::fieldIcon("手动字偶微调 (1/1000 em)",62,scale,menuCompactGap*scale);
            char empty[1]{};MenuControls::input("##kerning-inactive","光标置于两字之间",empty,sizeof(empty));
            ImGui::EndDisabled();
            return;
        }
        const std::string left(draft+first,draft+at),right(draft+at,draft+last);
        const std::string pair=left+" | "+right;
        const bool flat=mode=="typeset";
        if(!flat)ImGui::TextUnformatted(pair.c_str());
        const auto edit=kerningEdits.find(at);
        Json value=edit==kerningEdits.end()?Json(nullptr):edit->second;
        if(edit==kerningEdits.end() && sourceDisplay==draft){
            const int offset=draftUnits(at);
            for(const auto& row:sourceKerns)if(row[0].get<int>()==offset){value=row[1];break;}
        }
        if(kerningFieldAt!=at){
            kerningFieldAt=at;kerningFieldInvalid=false;
            if(value.is_number_integer())std::snprintf(kerningField,sizeof(kerningField),"%d",value.get<int>());
            else kerningField[0]='\0';
        }
        const auto stage=[&](Json change,bool remember=true){
            if(kerningEdits.size()>=256 && edit==kerningEdits.end()){
                error="字偶草稿已达 256 对，请先写回";
                return;
            }
            if(remember)checkpointDraft();
            kerningAnchor=draft;kerningEdits[at]=std::move(change);changedText();
        };
        ImGui::PushID(at);
        MenuControls::FieldScrub numeric{kerningField[0]?propertyValue(kerningField,"0"):
            value.is_number()?value.get<float>():0.f,-1000,1000,1,1};
        const auto stageNumber=[&]{
            const int amount=int(std::lround(numeric.value));
            std::snprintf(kerningField,sizeof(kerningField),"%d",amount);
            kerningFieldInvalid=false;stage(amount,numeric.firstChange);
        };
        if(MenuControls::fieldIcon("手动字偶微调 (1/1000 em)",62,scale,menuCompactGap*scale,flat?&numeric:nullptr))stageNumber();
        if(flat)MenuControls::propertyInput("##manual-kerning","自动",kerningField,sizeof(kerningField),"‰",scale);
        else MenuControls::input("##manual-kerning","自动",kerningField,sizeof(kerningField));
        if(ImGui::IsItemEdited()){
            char* end=nullptr;
            const long amount=std::strtol(kerningField,&end,10);
            kerningFieldInvalid=end==kerningField || *end!='\0' || amount<-1000 || amount>1000;
            if(!kerningFieldInvalid)stage(int(amount));
            if(!kerningField[0]){
                kerningFieldInvalid=false;
                if(!value.is_null())stage(nullptr);
            }
        }else if(flat && MenuControls::stepNumber(numeric,composingText())){
            stageNumber();
            if(auto* input=ImGui::GetInputTextState(ImGui::GetItemID()))input->ReloadUserBufAndKeepSelection();
        }
        if(kerningFieldInvalid){MenuTextStyle hint(MenuTextRole::Secondary);ImGui::TextWrapped("请输入 −1000 到 1000 的整数");}
        if(flat){
            MenuControls::detailLine(pair.c_str(),scale,value.is_null()?0:ImGui::GetFrameHeight()+ImGui::GetStyle().ItemSpacing.x);
            if(!value.is_null())ImGui::SameLine();
        }
        if(!value.is_null() && MenuControls::iconButton("恢复自动字偶",88,scale)){
            kerningField[0]='\0';kerningFieldInvalid=false;stage(nullptr);
        }
        ImGui::PopID();
    }
    static float propertyValue(const char* entry,const char* inherited){
        const char* text=*entry?entry:inherited;
        char* end=nullptr;const float value=std::strtof(text,&end);
        return end!=text && !*end && std::isfinite(value)?value:std::numeric_limits<float>::quiet_NaN();
    }
    enum class TypographyRegion { all, paragraph, character };
    void drawTypography(float scale,TypographyRegion region=TypographyRegion::all) {
        if(!sourceStyles.is_object() || revision.empty() || tableObject){closeFontSamples();updateFontPreview({});return;}
        const bool inBar=region==TypographyRegion::character;
        const bool paragraphs=!inBar;
        const bool characters=region!=TypographyRegion::paragraph;
        if(inBar){
            const int columns=ImGui::GetContentRegionAvail().x>=880*scale?4:2;
            if(!ImGui::BeginTable("##character-fields",columns,ImGuiTableFlags_SizingStretchSame))return;
            ImGui::TableNextColumn();
        }
        std::string hoveredFont;
        ImGui::BeginDisabled(textTab==3 || textTab==6);
        const char* scopes[]={"整层","文字选区","当前段落"};
        const char* automaticScopes[]={"自动","整层","文字选区","当前段落"};
        const bool flat=mode=="typeset";
        if(paragraphs){
            if(scopedStyles){
                int selected=scopeExplicit?styleScope+1:0;
                if(MenuControls::segments("##style-scope",automaticScopes,selected,scale)){
                    scopeExplicit=selected!=0;styleScope=std::max(0,selected-1);
                    updateFontPreview({});
                    changedView();
                }
                refreshStyleEditor();
            }else if(scopeSupported && MenuControls::segments("##style-scope",scopes,styleScope,scale)){scopeExplicit=true;}
            drawStylePresets(scale);
        }
        const auto label=[&](const char* title){ImGui::TextWrapped("%s",title);};
        const auto section=[&](const char* title,bool first=false,bool expanded=false){
            if(!flat)return MenuControls::section(title,first||expanded);
            MenuControls::sectionHeading(title,scale,!first || scopeSupported);
            return true;
        };
        const auto icon=[&](const char* title,int glyph){MenuControls::fieldIcon(title,glyph,scale,flat?menuCompactGap*scale:-1);};
        const auto original=[&](const char* key){return currentStyle(key);};
        const auto field=[&](int index){
            ImGui::PushID(styleKeys[index]);
            const int glyphs[]={57,59,60,61,63,64,65,66,67,68,69,70};
            const char* units[]={"","pt","pt","‰","pt","%","%","pt","pt","pt","pt","pt"};
            const auto hint=original(styleKeys[index]);
            requireText(hint);
            const float low[]={0,.01f,.01f,-1000,-1296,1,1,0,0,0,0,-1296};
            const float high[]={0,1296,1296,1000,1296,1000,1000,1296,1296,1296,1296,1296};
            const float step[]={0,.25f,.25f,1.f,.25f,.5f,.5f,.25f,.25f,.25f,.25f,.25f};
            MenuControls::FieldScrub numeric{propertyValue(styleValues[index],hint.c_str()),low[index],high[index],step[index],index==3?1.f:.01f};
            const bool leading=index==leadingField && extendedTypography;
            const auto stageNumber=[&]{
                std::snprintf(styleValues[index],sizeof(styleValues[index]),"%.7g",numeric.value);
                stageStyle(styleKeys[index],numeric.value,numeric.firstChange);
            };
            if(flat && index && (!leading || leadingMode==1)){
                if(MenuControls::fieldIcon(styleLabels[index],glyphs[index],scale,menuCompactGap*scale,&numeric))stageNumber();
            }else icon(styleLabels[index],glyphs[index]);
            if(leading){
                const char* modes[]={"沿用原行距","固定行距","自动行距"};
                const char* compactModes[]={"沿用","固定","自动"};
                size_t selected=leadingMode;
                const float available=ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x;
                const float padding=2*ImGui::GetStyle().FramePadding.x;
                const float modeWidth=ImGui::CalcTextSize(compactModes[selected]).x+padding+ImGui::GetFrameHeight();
                const float numberWidth=std::max(ImGui::CalcTextSize("自动").x,ImGui::CalcTextSize("00.0").x)+padding;
                const bool inlineValue=flat && available>=modeWidth+numberWidth;
                ImGui::SetNextItemWidth(inlineValue?std::clamp(std::floor(available*.48f),modeWidth,available-numberWidth):-1.f);
                if(flat?MenuControls::choice("##leading-mode",compactModes,selected):MenuControls::choice("##leading-mode",modes,selected)){
                    leadingMode=int(selected);styleValues[index][0]='\0';
                    stageStyle(styleKeys[index],leadingMode==2?Json("auto"):Json(nullptr));
                }
                if(flat && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip(modes[selected],scale);
                if(inlineValue)ImGui::SameLine();
                else if(!flat && leadingMode==1)icon("固定行距 (pt)",60);
            }
            if(!leading || flat || leadingMode==1){
                const bool fixed=(!leading || leadingMode==1);
                if(!fixed)ImGui::BeginDisabled();
                if(flat && index)MenuControls::propertyInput("##style",hint.c_str(),styleValues[index],sizeof(styleValues[index]),units[index],scale);
                else MenuControls::input("##style",hint.c_str(),styleValues[index],sizeof(styleValues[index]));
                if(!fixed)ImGui::EndDisabled();
                if(fixed && ImGui::IsItemEdited())stageStyle(styleKeys[index],styleValues[index][0]?Json(styleValues[index]):Json(nullptr));
                else if(fixed && flat && index && MenuControls::stepNumber(numeric,composingText())){
                    stageNumber();
                    if(auto* input=ImGui::GetInputTextState(ImGui::GetItemID()))input->ReloadUserBufAndKeepSelection();
                }
            }
            ImGui::PopID();
        };
        const auto select=[&](const char* title,const char* key,const auto& choices,int& index,int glyph,bool inlineLabel=false){
            ImGui::PushID(key);
            const auto hint=original(key);
            const char* preview=flat && index==0?hint.c_str():choices[index];
            requireText(preview);
            if(!flat){
                label(title);
                if(index==0){MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("%s",hint.c_str());}
            }
            icon(title,glyph);
            float indent=0;
            if(flat && inlineLabel){
                const float nameWidth=ImGui::CalcTextSize(title).x+menuCompactGap*scale;
                if(ImGui::GetContentRegionAvail().x>=nameWidth+ImGui::CalcTextSize(preview).x+
                    ImGui::GetFrameHeight()+2*ImGui::GetStyle().FramePadding.x)MenuControls::fieldLabel(title,nameWidth);
                else{label(title);indent=(menuIconContent+menuCompactGap)*scale;ImGui::Indent(indent);}
            }
            size_t choice=index;
            ImGui::SetNextItemWidth(-1);
            if(MenuControls::choice("##option",choices,choice,preview)){
                index=int(choice);
                Json value=nullptr;
                if(index){
                    const auto it=std::find(std::begin(enumKeys),std::end(enumKeys),key);
                    value=it==std::end(enumKeys)?Json(index==2):Json(enumValues[it-std::begin(enumKeys)][index]);
                }
                stageStyle(key,std::move(value));
            }
            if(flat && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)){
                const char* value=index?choices[index]:hint.c_str();
                MenuControls::tip((std::string(title)+"\n当前值 · "+value).c_str(),scale);
            }
            if(indent)ImGui::Unindent(indent);
            ImGui::PopID();
        };
        const auto pair=[&](const char* id,const auto& left,const auto& right){
            MenuControls::propertyPair(id,scale,flat,left,right);
        };
        const auto unavailableFace=[&](const char* value){
            ImGui::BeginDisabled();
            icon("样式／字重",58);
            MenuControls::detailLine(value,scale);
            ImGui::EndDisabled();
        };
        const char* switches[]={"沿用","关闭","开启"};
        struct StyleToggle {const char* title;const char* key;int glyph;int& draftValue;};
        const auto toggles=[&](const char* id,const auto& rows){
            constexpr int count=std::extent_v<std::remove_reference_t<decltype(rows)>>;
            const bool edited=std::any_of(std::begin(rows),std::end(rows),[](const StyleToggle& row){return row.draftValue!=0;});
            MenuControls::iconGroup<count+1>(id,scale,false,[&](int i)->MenuControls::IconGroupItem{
                if(i==count)return {"恢复本组原值",88,false,edited};
                const auto& row=rows[i];
                std::string value=row.draftValue?switches[row.draftValue]:original(row.key);
                const bool on=value=="开启",known=on || value=="关闭";
                return {row.title,row.glyph,on,true,!known,std::move(value)};
            },[&](int i){
                if(i==count){
                    if(scopedStyles)checkpointDraft();
                    for(const auto& row:rows){
                        if(scopedStyles && row.draftValue)stageStyle(row.key,nullptr,false);
                        row.draftValue=0;
                    }
                    if(!scopedStyles)changedText();
                    return;
                }
                const auto& row=rows[i];
                const auto inherited=scopedStyles?styleDraft.current(row.key,activeStyleRange(false),displayStyle,false):original(row.key);
                const bool on=row.draftValue?row.draftValue==2:original(row.key)=="开启";
                const int next=on?1:2;
                row.draftValue=inherited==switches[next]?0:next;
                if(scopedStyles){
                    Json value=nullptr;
                    if(row.draftValue){
                        const auto it=std::find(std::begin(enumKeys),std::end(enumKeys),row.key);
                        value=it==std::end(enumKeys)?Json(next==2):Json(enumValues[it-std::begin(enumKeys)][next]);
                    }
                    stageStyle(row.key,std::move(value));
                }else if(row.draftValue)changedStyle();
                else changedText();
            },true);
        };
        if(characters && section("字符",true)){
            if(mode=="typeset" && (fontsAvailable || !fonts.empty())){
                const auto id=styleValues[0][0]?std::string(styleValues[0]):sourceFont();
                const auto identity=fontById.find(id);
                const auto face=identity==fontById.end()?fonts.end():fonts.begin()+identity->second;
                icon("字体",57);
                const char* family=face==fonts.end()?(id=="沿用原值"?"浏览 Photoshop 字体":id.c_str()):face->family.c_str();
                requireText(family);
                bool opened=false;
                int familyHover=-1;
                const std::string preferredStyle=face==fonts.end()?"Regular":face->style;
                const auto familyFace=[&](int index)->const std::string&{
                    const auto& picked=families[index];
                    const auto family=fontsByFamilyStyle.find(picked.first);
                    if(family==fontsByFamilyStyle.end())return picked.second;
                    const auto preferred=family->second.find(preferredStyle);
                    return preferred==family->second.end()?picked.second:fonts[preferred->second].id;
                };
                std::optional<std::wstring> sample;
                const auto drawSample=[&](const std::string& face,ImVec2 at,ImVec2 end){
                    if(!sample)sample=chosenFontSample();
                    drawFontSample(face,*sample,at,end);
                };
                const int chosen=MenuControls::listChoice("##font-family",family,families,&fontFilter,&opened,&familyHover,
                    [&](int row,ImVec2 at,ImVec2 end){drawSample(familyFace(row),at,end);},scale);
                if(opened && fonts.empty() && !fontsRequested && !pending){
                    fontsRequested=true;submit("text.fonts",Json{{"revision",revision}});
                }
                if(chosen>=0)setFont(familyFace(chosen));
                else if(familyHover>=0 && familyFace(familyHover)!=id)hoveredFont=familyFace(familyHover);
                if(face!=fonts.end()){
                    icon("样式／字重",58);
                    const auto shown=face->style.empty()?face->id:face->style;
                    requireText(shown);
                    std::vector<std::pair<std::string,std::string>> faces;
                    for(const auto& row:fonts)if(row.family==face->family)faces.emplace_back(row.style.empty()?row.id:row.style,row.id);
                    int faceHover=-1;
                    const int picked=MenuControls::listChoice("##font-face",shown.c_str(),faces,&faceFilter,nullptr,&faceHover,
                        [&](int row,ImVec2 at,ImVec2 end){drawSample(faces[row].second,at,end);},scale,"没有可用字重","搜索字重",id.c_str());
                    if(picked>=0){
                        setFont(faces[picked].second);
                    }else if(faceHover>=0 && faces[faceHover].second!=id)hoveredFont=faces[faceHover].second;
                }else unavailableFace(id=="混合"?"混合":"沿用原值");
                if(styleValues[0][0] && MenuControls::iconButton("沿用原字体",88,scale)){styleValues[0][0]='\0';stageStyle(styleKeys[0],nullptr);}
            }else if(flat){
                icon("字体",57);
                MenuControls::detailLine(original(styleKeys[0]).c_str(),scale);
                unavailableFace("沿用原值");
            }else field(0);
            if(inBar)ImGui::TableNextColumn();
            if(flat && !inBar && extendedTypography){field(1);field(2);}
            else pair("##size-leading",[&]{field(1);},[&]{field(2);});
            pair("##kerning-tracking",[&]{
                if(advancedTypography){
                    const char* kern[]={"沿用","度量","视觉"};
                    select("字偶间距",enumKeys[0],kern,styleEnums[0],62);
                }
            },[&]{field(3);});
            if(advancedTypography && textRgb){
                icon("文字颜色",71);
                const auto shown=currentStyle("color");
                const char* hint=(!textColorChanged && !shown.empty() && shown[0]!='#')?shown.c_str():nullptr;
                if(editorColor("##文字颜色",textRgbDraft,true,hint)){
                    textColorChanged=true;
                    stageStyle("color",Json::array({int(std::lround(textRgbDraft[0]*255)),int(std::lround(textRgbDraft[1]*255)),int(std::lround(textRgbDraft[2]*255))}));
                }
                if(textColorChanged){
                    ImGui::SameLine();
                    if(MenuControls::iconButton("沿用原文字颜色",88,scale)){
                        std::copy_n(textRgbOriginal,3,textRgbDraft);textColorChanged=false;stageStyle("color",nullptr);
                        editorStyleRange={-1,-1,-1,-1};
                    }
                }
            }
        }
        if(paragraphs && section("段落",false,true)){
            const bool paragraphEditable=!listParagraphsManaged() && textTab!=4;
            const bool canAlign=extendedTypography && paragraphAlignmentSupported && paragraphEditable;
            const bool canHyphenate=advancedTypography && paragraphIndentsSupported && paragraphEditable;
            if(flat || canAlign){
                ImGui::BeginDisabled(!canAlign);
                if(!flat){label("对齐");MenuControls::detailLine(original("align").c_str(),scale);}
                int selected=paragraphAlign-1;
                const char* basic[]={"左对齐","居中","右对齐"};
                const int basicIcons[]={50,51,52};
                const char* full[]={"左对齐","居中","右对齐","两端对齐，末行左","两端对齐，末行居中","两端对齐，末行右","全部两端对齐"};
                const int fullIcons[]={50,51,52,53,54,55,56};
                const bool changed=advancedTypography && paragraphIndentsSupported
                    ?MenuControls::iconSegments("##align",full,fullIcons,selected,scale)
                    :MenuControls::iconSegments("##align",basic,basicIcons,selected,scale);
                if(changed){paragraphAlign=selected+1;stageStyle("align",alignmentKeys[selected]);}
                if(paragraphAlign && MenuControls::iconButton("沿用原对齐",88,scale)){paragraphAlign=0;stageStyle("align",nullptr);}
                ImGui::EndDisabled();
            }
            if(flat || paragraphIndentsSupported){
                if(flat || paragraphEditable){
                    const auto indent=[&](int index){
                        ImGui::BeginDisabled(!paragraphIndentsSupported || (!paragraphEditable && index!=10));
                        field(index);
                        ImGui::EndDisabled();
                    };
                    pair("##indents",[&]{indent(9);},[&]{indent(10);});indent(11);
                }else field(10);
            }
            pair("##paragraph-spacing",[&]{field(7);},[&]{field(8);});
            if(flat || canHyphenate){
                ImGui::BeginDisabled(!canHyphenate);
                select("自动断字",switchKeys[4],switches,styleSwitches[4],73);
                ImGui::EndDisabled();
            }
        }
        if(paragraphs && scopedStyles && paragraphIndentsSupported && !listParagraphsManaged() && textTab!=4 &&
           MenuControls::section("高级段落排版",false)){
            const auto choice=[&](const char* key,const char* title,const char* const (&values)[3]){
                const auto value=currentStyleOverride(key);
                int selection=value.is_boolean()?(value.get<bool>()?2:1):0;
                select(title,key,values,selection,73,true);
            };
            const char* composers[]={"沿用","逐行","整段"};
            choice("textEveryLineComposer","排版方式",composers);
            choice("hangingRoman","罗马标点悬挂",switches);
            choice("hyphenateCapitalized","断开大写单词",switches);
            if(eastAsianParagraphSupported){
                const auto eastAsian=[&](std::string_view key,const char* title,const auto& values){
                    const auto it=std::find_if(std::begin(enumKeys),std::end(enumKeys),
                        [key](const char* candidate){return key==candidate;});
                    if(it!=std::end(enumKeys))select(title,*it,values,styleEnums[it-std::begin(enumKeys)],73,true);
                };
                const char* kinsoku[]={"沿用","关闭","JIS 弱","JIS 最大"};
                const char* mojikumi[]={"沿用","关闭","组合 1","组合 2","组合 3","组合 4"};
                const char* burasagari[]={"沿用","关闭","常规","强制"};
                const char* order[]={"沿用","优先挤入","优先推出","仅推出"};
                eastAsian("kinsokuSetName","避头尾规则",kinsoku);
                eastAsian("mojiKumiName","日文标点间距",mojikumi);
                ImGui::BeginDisabled(original("kinsokuSetName")=="关闭");
                eastAsian("preferredKinsokuOrder","避头尾方式",order);
                eastAsian("burasagari","东亚标点悬挂",burasagari);
                ImGui::EndDisabled();
            }
            const auto edit=[&](const char* key,const char* title,const char* unit,bool triple=false){
                ImGui::PushID(key);label(title);
                auto& buffer=compositionFields[key];
                const auto hint=original(key);requireText(hint);
                if(*unit)MenuControls::propertyInput("##composition",hint.c_str(),buffer.data(),buffer.size(),unit,scale);
                else MenuControls::input("##composition",hint.c_str(),buffer.data(),buffer.size());
                if(ImGui::IsItemEdited()){
                    Json value=nullptr;
                    bool valid=true;
                    if(buffer[0]){
                        if(triple){
                            float a=0,b=0,c=0;char extra=0;
                            valid=std::sscanf(buffer.data()," %f , %f , %f %c",&a,&b,&c,&extra)==3 &&
                                  std::isfinite(a) && std::isfinite(b) && std::isfinite(c) && a<=b && b<=c;
                            if(valid)value=Json::array({a,b,c});
                        }else value=buffer.data();
                    }
                    if(valid){invalidComposition.erase(key);stageStyle(key,std::move(value));}
                    else invalidComposition.insert(key);
                }
                if(invalidComposition.count(key)){
                    MenuTextStyle note(MenuTextRole::Secondary);
                    ImGui::TextWrapped("输入最小、理想、最大三个值，用逗号隔开");
                }
                ImGui::PopID();
            };
            pair("##hyphen-lengths",[&]{edit("hyphenateWordSize","最短单词","");},[&]{edit("hyphenateLimit","连续断字上限","");});
            pair("##hyphen-sides",[&]{edit("hyphenatePreLength","断字前字符数","");},[&]{edit("hyphenatePostLength","断字后字符数","");});
            edit("hyphenationZone","断字区域","pt");
            edit("justifyWord","词距 · 最小／理想／最大","%",true);
            edit("justifyLetter","字距 · 最小／理想／最大","%",true);
            edit("justifyGlyph","字形缩放 · 最小／理想／最大","%",true);
        }
        if(inBar)ImGui::TableNextColumn();
        if(characters && extendedTypography && section(flat?"高级字符":"更多字符设置")){
            if(!flat)field(0);
            pair("##scale-pair",[&]{field(5);},[&]{field(6);});field(4);
            if(advancedTypography){
                const char* caps[]={"沿用","正常","大写","小型大写"};
                const char* baseline[]={"沿用","正常","上标","下标"};
                pair("##caps-baseline",[&]{select("大小写",enumKeys[1],caps,styleEnums[1],89);},
                     [&]{select("上下标",enumKeys[2],baseline,styleEnums[2],90);});
                const StyleToggle chars[]={{"仿粗体",switchKeys[0],58,styleSwitches[0]},
                    {"仿斜体",switchKeys[1],93,styleSwitches[1]},{"下划线",enumKeys[3],91,styleEnums[3]},
                    {"删除线",enumKeys[4],92,styleEnums[4]},{"标准连字",switchKeys[2],94,styleSwitches[2]},
                    {"禁止换行",switchKeys[3],74,styleSwitches[3]}};
                if(flat)toggles("##character-switches",chars);
                else for(const auto& item:chars)select(item.title,item.key,switches,item.draftValue,item.glyph);
            }
        }
        if(inBar)ImGui::TableNextColumn();
        if(characters && kerningSupported && textTab==0 && section("手动字偶"))drawManualKerning(scale);
        if(characters && openTypeSupported && section("OpenType")){
            const char* figures[]={"沿用","默认","比例等高","等宽等高","比例旧式","等宽旧式"};
            select("数字样式",enumKeys[5],figures,styleEnums[5],101,true);
            const StyleToggle features[]={{"上下文连字",switchKeys[5],102,styleSwitches[5]},
                {"样式替代",switchKeys[6],103,styleSwitches[6]},{"花体",switchKeys[7],104,styleSwitches[7]},
                {"标题替代",switchKeys[8],105,styleSwitches[8]},{"装饰字形",switchKeys[9],106,styleSwitches[9]},
                {"分数",switchKeys[10],107,styleSwitches[10]},{"序数",switchKeys[11],108,styleSwitches[11]}};
            if(flat)toggles("##opentype-switches",features);
            else for(const auto& item:features)select(item.title,item.key,switches,item.draftValue,item.glyph);
        }
        ImGui::EndDisabled();
        if(inBar)ImGui::EndTable();
        if(characters){
            updateFontPreview(mode=="typeset" && (scopedStyles || proofAvailable) && textTab==0?std::move(hoveredFont):std::string());
            if(fontSampleFrame!=ImGui::GetFrameCount())closeFontSamples();
        }
    }
    bool canWriteTable(bool available)const{
        if(!available || canvasState==CanvasState::stale || !tablePlaced || cells.empty() || cells.front().empty() ||
           tableCanvas[0]<=0 || tableCanvas[1]<=0)return false;
        if(tableMode && std::none_of(cells.begin(),cells.end(),[](const auto& row){
            return std::any_of(row.begin(),row.end(),[](const auto& value){return tableCellHasInk(value);});
        }))return false;
        const int width=tableDimension(tableWidth),height=tableDimension(tableHeight);
        const auto size=tableSize();
        return width>=0 && height>=0 && (!width || width<=size.x) && (!height || height<=size.y) &&
            size.x<=30000.f && size.y<=30000.f && size.x*size.y<=64000000.f;
    }
    bool usesCanvasResult()const{return mode=="typeset" && textTab>=1 && textTab<=4;}
    bool showsCanvasResult()const{return usesCanvasResult() && !showCanvasSource && !editingCanvasResult && !planId.empty() &&
        (textTab==3?resultKind=="split":resultKind=="replace") &&
        (!(canvasTextActive || fallbackDraftActive) || !composingText());}
    void continueTextResult(bool keepTool=false){
        checkpointDraft();
        if(textTab==4){
            const auto params=textParams();
            draftList=nullptr;
            if(listMode!=2){
                draftList=Json::object();
                for(const char* key:{"kind","marker","custom_marker","numbering","start"})draftList[key]=params.at(key);
            }
            draftListChanged=true;
        }
        const auto value=resultValue;
        int caret=0,first=0,last=0;
        if(!resultDraftOrigins.empty()){
            const auto before=textUnitPositions(draft),after=textUnitPositions(value);
            const auto remap=[&](int byte,bool){return mapResultByte(byte,before,after);};
            caret=remap(cursorPos,false);first=remap(selectionStart,false);last=remap(selectionEnd,true);
            if(scopedStyles){
                styleDraft.remap(remap);nextCharacterStyles.clear();nextCharacterAt=-1;
                editorStyleRange={-1,-1,-1,-1};
            }else if(styleBytes[0]>=0){styleBytes={remap(styleBytes[0],false),remap(styleBytes[1],true)};}
            styleAnchor=value;
        }
        setDraft(value);if(!keepTool)textTab=0;
        editingCanvasResult=keepTool;
        cursorPos=caret;selectionStart=first;selectionEnd=last;
        restoreDraftFocus=true;
    }
    void applyToTextFrame(int tool){
        // A tool acts once on the current draft. Its parameters stay in the inspector.
        directTextTool=-1;textTab=tool;
        showCanvasSource=true;editingCanvasResult=false;
        changedText();directTextTool=tool;
        if(!pending){textDirty=false;submit("text.preview",textParams());}
    }
    void textFrameAction(int tool,const char* label,float scale){
        ImGui::BeginDisabled((pending && !tableReadPending()) || composingText() ||
            (tool==1 && !find[0]) || !kerningEdits.empty());
        if(MenuControls::button(label,scale))applyToTextFrame(tool);
        ImGui::EndDisabled();
    }
    bool offersOriginalTextWrite()const{
        return mode=="typeset" && !newText && !vectorObject && !tablePlaced && textTab!=3 && textTab!=6 &&
            !draftListChanged && !listParagraphsManaged();
    }
    const char* splitDraftBlockReason()const{
        if(!fontCandidate.empty() || !fontPreview.empty())return "请先确认或移开字体试用";
        if(!kerningEdits.empty())return "请先应用手动字偶间距，再拆分";
        if(draftListChanged)return "请先应用列表改动，再拆分";
        if(sourceBoxSize!=draftBoxSize || draftBoxOffset!=0)return "请先应用文字框尺寸或位置，再拆分";
        if(!splitTypographySupported && hasStyles())return "当前执行插件不支持带样式拆分，请更新插件";
        return nullptr;
    }
    void drawTypesetAction(float scale,bool available,bool alignRight=false){
        if(revision.empty())return;
        const bool table=textTab==6 || (mode=="typeset" && tablePlaced),split=textTab==3 && !table;
        const bool splitWithTable=table && textTab==3 && !tableObject;
        const bool combined=table && !tableObject && (draft!=sourceDisplay || hasStyles() || draftListChanged || (resultKind=="replace" && resultValue!=sourceDisplay));
        const bool original=offersOriginalTextWrite();
        const char* splitBlock=split?splitDraftBlockReason():nullptr;
        const char* label=table?(combined?"应用文字和表格":tableObject?"更新表格":"创建独立表格"):
            split?(vectorObject?"拆成多个智能对象":"拆成多个文字层"):original?"写回原文字层":vectorObject?"更新矢量智能对象":"生成矢量智能对象";
        const bool toolPreviewReady=!table || !usesCanvasResult() || (!textDirty && !planId.empty());
        const bool eligible=available && !pending && directTextTool<0 && toolPreviewReady && !splitWithTable && (table?(canWriteTable(available) && (!combined || (!vectorObject && !planId.empty() && resultKind=="replace"))):
            split?(!vectorObject || objectSplitSupported) && !splitBlock && !planId.empty() && resultKind=="split":
            fontCandidate.empty() && fontPreview.empty() && canWriteText() && !planId.empty() && resultKind=="replace" &&
                (kerningEdits.empty() || textTab==0));
        const char* reason=!available?"当前 Photoshop 目标不可用":pending?"正在处理上一项请求":
            splitWithTable?"请返回编辑文字模式，或撤下待创建的表格":!fontCandidate.empty() || !fontPreview.empty()?"请先确认或移开字体试用":
            !table && !draft[0]?"正文不能为空":table && !tablePlaced?"请先将表格放入画布":
            table && tableMode && std::none_of(cells.begin(),cells.end(),[](const auto& row){
                return std::any_of(row.begin(),row.end(),tableCellHasInk);})?"请先输入至少一个标签":
            table && !canWriteTable(available)?"请检查表格尺寸并输入有效内容":
            split && vectorObject && !objectSplitSupported?"此文字对象需要核对可拆分的文字源":splitBlock?splitBlock:planId.empty()?"等待预览结果计算完成":
            "请检查当前草稿和预览结果";
        if(original){
            ImGui::BeginDisabled(!eligible);
            if(MenuControls::button("生成矢量智能对象",scale))submit("text.vector",Json{{"revision",revision},{"plan_id",planId}});
            ImGui::EndDisabled();
        }
        if(alignRight){
            const auto w=ImGui::CalcTextSize(label).x+2*ImGui::GetStyle().FramePadding.x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.f,ImGui::GetContentRegionAvail().x-w));
        }
        const auto& io=ImGui::GetIO();
        const bool keyboard=mode=="typeset" && eligible && !composingText() && !io.KeyAlt && !io.KeySuper &&
            io.KeyCtrl && !io.KeyShift && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false));
        if(MenuControls::primaryButton(label,0,eligible,reason) || keyboard){
            if(table){
                Json layout={{"align",tableAlignKeys[tableAlign]}};
                if(const int width=tableDimension(tableWidth);width>0)layout["width"]=width;
                if(const int height=tableDimension(tableHeight);height>0)layout["height"]=height;
                Json args={{"revision",revision},{"cells",cells},{"layout",layout},{"style",tableStyle()}};
                if(combined)args["plan_id"]=planId;
                if(!tableObject)args["position"]={tablePosition.x,tablePosition.y};
                submit("text.table",std::move(args));
            }
            else{
                Json args={{"revision",revision},{"plan_id",planId}};
                if(newText)args["position"]={textOrigin.x,textOrigin.y};
                submit(split || original?"text.apply":"text.vector",std::move(args));
            }
        }
    }
    void drawFindBar(float scale,bool wide){
        const float gap=ImGui::GetStyle().ItemSpacing.x;
        const float width=ImGui::GetContentRegionAvail().x;
        const float field=wide?std::max(1.f,(width-gap)*.5f):-1.f;
        const float findWidth=wide?field:width;
        const float countWidth=std::min(findWidth*.47f,ImGui::CalcTextSize("20000 处匹配").x+2*gap);
        bool edited=false;
        if(focusFind){ImGui::SetKeyboardFocusHere();focusFind=false;}
        const bool jump=MenuControls::input("##find","查找内容",find,sizeof(find),MenuControls::Emphasis::Neutral,
            std::max(1.f,findWidth-countWidth-gap));
        findInputActive=ImGui::IsItemActive();
        edited|=ImGui::IsItemEdited();
        ImGui::SameLine();
        const auto count=findCount<0?std::string(find[0]?"查找中…":"匹配数"):std::to_string(findCount)+" 处匹配";
        MenuControls::countLabel(findError.empty()?count.c_str():"查找失败",countWidth,scale);
        if(!findError.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip(findError.c_str(),scale);
        if(wide)ImGui::SameLine();
        const bool enter=MenuControls::input("##replacement","替换为（可留空）",replacement,sizeof(replacement),MenuControls::Emphasis::Neutral,field);
        findInputActive|=ImGui::IsItemActive();
        edited|=ImGui::IsItemEdited();
        const char* labels[]={"正则","区分大小写"};
        MenuControls::textSegments("##find-options",labels,scale,[&](size_t i){return i?caseMode==0:replaceMode==1;},
            [&](size_t i){if(i)caseMode=1-caseMode;else replaceMode=1-replaceMode;edited=true;},true);
        if(edited && directTextTool>=0){directTextTool=-1;textTab=0;changedText();}
        const int flags=replaceMode|caseMode<<1;
        if(findTracked!=find || findDraft!=draftGeneration || findFlags!=flags){
            findTracked=find;findDraft=draftGeneration;findFlags=flags;++findEpoch;
            findRanges.clear();findError.clear();findCount=findIndex=-1;
            findDirty=bool(find[0]);findJump=false;findChanged=ImGui::GetTime();
        }
        if(jump && find[0] && !composingText())findJump=true;
        if(findDirty && !pending && !composingText() && !(GImGui->CurrentItemFlags&ImGuiItemFlags_Disabled) &&
           (findJump || ImGui::GetTime()-findChanged>=.18)){
            findDirty=false;requestedFindEpoch=findEpoch;
            submit("text.find",Json{{"revision",revision},{"draft",draft},{"find",find},{"regex",replaceMode==1},{"ignore_case",caseMode==1}});
        }
        if(findJump && findCount>=0){
            findJump=false;
            if(!findRanges.empty()){
                findIndex=(findIndex+1)%int(findRanges.size());
                selectionStart=findRanges[findIndex].first;selectionEnd=cursorPos=findRanges[findIndex].second;
                showCanvasSource=true;restoreDraftFocus=true;
            }
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip("正则表达式支持捕获组",scale);
        ImGui::SameLine();
        if(enter && find[0] && !pending && !composingText() && kerningEdits.empty())applyToTextFrame(1);
        textFrameAction(1,"替换到文字框",scale);
    }
    void drawListStyle(float scale,bool unified){
        if(unified)MenuControls::sectionHeading("列表",scale);
        const auto updateTool=[&]{
            if(unified){
                if(directTextTool>=0){directTextTool=-1;textTab=0;changedText();}
            }else{textTab=4;editingCanvasResult=false;changedText();}
        };
        const char* lists[]={"项目列表","编号列表","移除列表"};const int listGlyphs[]={83,84,85};
        if(MenuControls::iconSegments("##list-mode",lists,listGlyphs,listMode,scale))updateTool();
        if(listMode==0) {
            const char* markers[]={"随层级 • ◦ ▪","•","◦","▪","–","✓","自定义"};if(MenuControls::segments("##list-markers",markers,listMarker,scale))updateTool();
            if(listMarker==6){MenuControls::input("##list-custom","项目符号（一个字符）",listCustom,sizeof(listCustom));if(ImGui::IsItemEdited())updateTool();}
        } else if(listMode==1) {
            const char* styles[]={"1.","1)","(1)","a)","A)","i)","I)","1.1","1.a.i"};if(MenuControls::segments("##list-numbering",styles,listNumbering,scale))updateTool();
            MenuControls::input("##list-start","起始编号 1—9999",listStart,sizeof(listStart));if(ImGui::IsItemEdited())updateTool();
        }
        int indent=-1;const char* actions[]={"减少缩进","增加缩进"};const int indentGlyphs[]={99,100};
        if(MenuControls::iconSegments("##list-indent",actions,indentGlyphs,indent,scale)){
            const int delta=indent==0?-1:1;
            if(showsCanvasResult()){
                const auto changed=menuIndentLines(draft,selectionStart,selectionEnd,cursorPos,delta);
                if(!changed.error.empty()){error=changed.error;requireText(error);}
                else if(changed.text!=draft && changed.text.size()<sizeof(draft)){
                    checkpointDraft();++draftBufferId;
                    std::snprintf(draft,sizeof(draft),"%s",changed.text.c_str());
                    selectionStart=changed.start;selectionEnd=changed.end;cursorPos=changed.cursor;
                    changedText();
                }
            }else{indentCommand=delta;restoreDraftFocus=true;}
        }
        MenuControls::detailLine("Tab / Shift+Tab 调级，最多 6 级",scale);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip("调整选中行或当前行。每级写入 4 个空格，保留空行，写回 Photoshop 后不自动续号。",scale);
        if(unified)textFrameAction(4,"应用列表到文字框",scale);
    }
    void drawText(float scale,bool available,bool pinnedAction=false) {
        if(!revision.empty()){
            MenuControls::detailLine(layerName.c_str(),scale,ImGui::GetFrameHeight()+ImGui::GetStyle().ItemSpacing.x);
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(pending || !available);
        const bool reload=revision.empty()?MenuControls::button("重新读取文字",scale):
            MenuControls::iconButton("重新读取 Photoshop 文字（将覆盖当前草稿）",88,scale);
        if(reload){
            source.clear();revision.clear();canvasState=CanvasState::idle;canvasMessage.clear();
            clearPreview();clearProof();changedText();submit("text.read",Json::object());
        }
        ImGui::EndDisabled();
        if(revision.empty()){
            MenuTextStyle text(MenuTextRole::Secondary);
            ImGui::TextWrapped("%s",error.empty()?"正在读取文字…":error.c_str());
            return;
        }
        const char* tabs[]={"编辑","查找替换","整理","拆分","列表"};
        const char* styleTabs[]={"编辑","查找替换","整理","拆分","列表","排版"};
        const bool unified=mode=="typeset" && !tableObject;
        if(mode!="typeset"){
            if(canvasAvailable){
                ImGui::BeginDisabled(pending || draft!=sourceDisplay || hasStyles() || draftListChanged);
                if(MenuControls::button("打开画布排版",scale)){open("typeset");ImGui::EndDisabled();return;}
                ImGui::EndDisabled();
            }
            if(tableObject)return;
            if(sourceStyles.is_object()?MenuControls::segments("##text-tabs",styleTabs,textTab,scale):MenuControls::segments("##text-tabs",tabs,textTab,scale))changedText();
        }
        if(textTab==6 && !unified){
            if(!error.empty()){
                {MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("%s",error.c_str());}
            }
            drawTable(scale);
            if(!pinnedAction)drawTypesetAction(scale,available);
            return;
        }
        sideTextActive=false;
        if(!hasSplitFields() && !editingOnCanvas() && !draftInCanvas()){
            {MenuTextStyle text(MenuTextRole::Body);ImGui::TextUnformatted("编辑文字");}
            sideTextActive=drawDraft(110*scale,scale);
            markEditable(available);
        }
        if(unified){
            const char* modes[]={"编辑文字","拆分模式"};
            int selected=textTab==3?1:0;
            if(MenuControls::segments("##text-edit-mode",modes,selected,scale)){
                directTextTool=-1;textTab=selected?3:0;showCanvasSource=true;editingCanvasResult=false;changedText();
            }
        }
        int editingTool=textTab;
        const auto section=[&](int tool,const char* label){
            editingTool=tool;
            if(!unified)return textTab==tool;
            if((textTab==3)!=(tool==3))return false;
            MenuControls::sectionHeading(label,scale);
            return true;
        };
        const auto updateTool=[&]{
            if(unified && editingTool!=3){
                if(directTextTool>=0){directTextTool=-1;textTab=0;changedText();}
                return;
            }
            textTab=editingTool;editingCanvasResult=false;changedText();
        };
        if(!unified && section(1,"查找替换")) {
            const char* modes[]={"普通查找","正则表达式"};if(MenuControls::segments("##replace-mode",modes,replaceMode,scale))updateTool();
            const char* cases[]={"区分大小写","忽略大小写"};if(MenuControls::segments("##replace-case",cases,caseMode,scale))updateTool();
            MenuControls::input("##find","查找内容",find,sizeof(find));if(ImGui::IsItemEdited())updateTool();
            MenuControls::input("##replacement","替换为（可留空）",replacement,sizeof(replacement));if(ImGui::IsItemEdited())updateTool();
            if(replaceMode==1){MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("Python 正则；替换可用 \\1 或 \\g<名称> 引用分组");}
        }
        if(section(2,"整理")) {
            const char* tidy[]={"去首尾空白","删空行","合并空格","合并行","大写","小写"};
            if(MenuControls::segments("##tidy",tidy,tidyMode,scale))updateTool();
            if(tidyMode==3){MenuControls::input("##joiner","合并行的连接符（可留空）",joiner,sizeof(joiner));if(ImGui::IsItemEdited())updateTool();}
            if(unified){ImGui::Spacing();textFrameAction(2,"整理文本框",scale);}
        }
        if(section(3,"拆分")) {
            const char* modes[]={"按行分组","分隔符","正则分隔"};if(MenuControls::segments("##split-mode",modes,splitMode,scale)){
                splitLayout=splitMode==0 && std::string_view(draft).find_first_of("\r\n")!=std::string_view::npos?0:1;
                updateTool();
            }
            if(splitMode==0){MenuControls::input("##groups","如 1-2,3",grouping,sizeof(grouping));if(ImGui::IsItemEdited())updateTool();}
            else {MenuControls::input("##separator",splitMode==1?"输入分隔符":"如 [,，]",separator,sizeof(separator));if(ImGui::IsItemEdited())updateTool();}
            const char* layouts[]={"保留位置","逐行排列"};if(MenuControls::segments("##split-layout",layouts,splitLayout,scale))updateTool();
            MenuControls::detailLine("留空按行拆分，最多 64 组",scale);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip("分组示例：1-2,3。保留位置需要原有换行边界。",scale);
        }
        if(!unified && textTab==4)drawListStyle(scale,false);
        if(textTab==5)drawTypography(scale);
        if(available && textDue(ImGui::GetTime())){textDirty=false;submit("text.preview",textParams());}
        if(textTab==1 && !planId.empty()) {
            {MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("匹配 %d 处 · 强调色为匹配内容",resultCount);}
            MenuControls::textPreview("##text-matches",matchSource.c_str(),80*scale,textMatches);
        }
        {
            MenuTextStyle text(MenuTextRole::Secondary);ImGui::TextWrapped("%s",textStatus().c_str());
            if(unified && textTab==3 && !planId.empty()){
                if(vectorObject && !objectSplitSupported)ImGui::TextWrapped("此对象缺少可核验的文字源或拆分能力");
                else if(hasStyles())ImGui::TextWrapped("请先在编辑文字模式写入当前排版改动");
            }
        }
        const bool showResult=mode!="typeset";
        if(showResult)
            MenuControls::textPreview("##text-result",planId.empty()?draft:resultPreview.c_str(),130*scale,{},textTab==4 && !planId.empty() && listMode!=2);
        const bool processed=textTab!=3 && !planId.empty() && resultKind=="replace";
        const bool typeset=mode=="typeset";
        ImGui::BeginDisabled(!processed || pending);
        if(textTab!=3 && (showResult || (usesCanvasResult() && directTextTool<0)) && MenuControls::button("将结果继续编辑",scale))
            continueTextResult(usesCanvasResult());
        ImGui::EndDisabled();
        if(typeset){
            if(!pinnedAction)drawTypesetAction(scale,available);
            return;
        }
        ImGui::BeginDisabled(!available || !fontCandidate.empty() || !fontPreview.empty() || !canWriteText() ||
            (hasStyles() && !processed) || (!kerningEdits.empty() && textTab!=0));
        if(MenuControls::button(vectorObject?"更新矢量文字对象":processed?"写回预览结果":"写回当前文字",scale)){
            if(processed)submit("text.apply",Json{{"revision",revision},{"plan_id",planId}});
            else {Json args={{"revision",revision},{"draft",draft}};if(draftListChanged)args["list_options"]=draftList;submit("text.write",args);}
        }
        if(!vectorObject && textTab!=3 && MenuControls::button("生成矢量智能对象",scale)){
            if(processed)submit("text.vector",Json{{"revision",revision},{"plan_id",planId}});
            else {Json args={{"revision",revision},{"draft",draft}};if(draftListChanged)args["list_options"]=draftList;submit("text.vector",args);}
        }
        ImGui::EndDisabled();
        if(textTab==3) {
            ImGui::BeginDisabled((vectorObject && !objectSplitSupported) || splitDraftBlockReason() || planId.empty() || resultKind!="split" || pending);
            if(MenuControls::button("拆成多个图层",scale))submit("text.apply",Json{{"revision",revision},{"plan_id",planId}});
            ImGui::EndDisabled();
        }
    }
    void draw(float scale,ImVec2 center,bool available,bool hostForeground,ImU32 pasteboardColor) {
        draftContextAreas.clear();
        canvasCursor=ImGuiMouseCursor_None;
        navigationPointer=CanvasPointer::normal;
        const auto pos=ImGui::GetWindowPos(),size=ImGui::GetWindowSize();
        const bool typeset=mode=="typeset";
        MenuControls::PanelStyle controls(scale,false,false,typeset);
        const float gap=menuControlPadding*scale,h=menuControlHeight*scale;
        const float margin=typeset && maximized?0.f:std::min(menuFloatingInset*scale,
            std::max(0.f,(std::min(size.x,size.y)-1.f)*.5f));
        const float width=std::max(1.f,typeset?size.x-margin*2:std::min((mode=="search"?420:620)*scale,size.x-margin*2));
        const char* kinds[]={"全部","像素","文字","组","形状","智能对象","调整","填充","其他"};
        const float filters=MenuControls::segmentsHeight(kinds,width-2*ImGui::GetStyle().WindowPadding.x,scale);
        const int rows=results.is_null()?0:std::min(8,int(results.at("items").size()));
        const float contentHeight=mode=="search"?(140+30*std::max(0,rows-1))*scale+filters-figmaDisplayWidgetHeight*scale:size.y-margin*2;
        const float height=std::max(1.f,typeset?size.y-margin*2:std::min(contentHeight,size.y-60*scale-margin*2));
        const ImVec2 at={pos.x+margin,pos.y+margin};
        menuShadow::draw(ImGui::GetWindowDrawList(),at,{at.x+width,at.y+height},ImGui::GetStyle().FrameRounding,scale);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushStyleColor(ImGuiCol_ChildBg,ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
        ImGui::BeginChild("##caps-tools",{width,height},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,
            typeset?ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse:0);
        ImGui::PopStyleColor();
        bool fitKey=false;
        const bool toolbarInTitle=typeset && !standaloneTable && ready && !opening && !(pending && !writeProgress.empty());
        const auto titleStart=ImGui::GetCursorScreenPos();
        const float titleHeight=figmaDisplayWidgetHeight*scale;
        const float windowButtonsX=titleStart.x+ImGui::GetContentRegionAvail().x-2*titleHeight-gap;
        const auto dragBar=[&](float width){
            if(width<=0)return;
            bool doubleClick=false;
            if(MenuControls::windowDragBar("",titleHeight,width,scale,doubleClick) && !maximized){
                dragging=true;GetCursorPos(&dragPointer);
            }
            if(doubleClick)toggleMaximized();
        };
        if(typeset){
            const char* resize=maximized?"还原":"最大化";
            if(!toolbarInTitle)dragBar(windowButtonsX-titleStart.x-gap);
            ImGui::SetCursorScreenPos({windowButtonsX,titleStart.y});
            if(MenuControls::iconButton(resize,maximized?49:48,scale,false,titleHeight))toggleMaximized();
            ImGui::SameLine();
            if(MenuControls::iconButton("关闭",41,scale,false,titleHeight)){
                saveViewSettings();send("hide");ImGui::EndChild();reset();return;
            }
            const auto& io=ImGui::GetIO();
            const bool keyboard=available && hostForeground && !composingText() && !io.KeyAlt && !io.KeySuper &&
                !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) && !resizeHandle;
            if(keyboard && io.KeyCtrl && !io.KeyShift){
                if(!standaloneTable && textTab!=3 && !revision.empty() && ImGui::IsKeyPressed(ImGuiKey_F,false))focusFind=true;
                fitKey=ImGui::IsKeyPressed(ImGuiKey_0,false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0,false);
                const bool zoomIn=ImGui::IsKeyPressed(ImGuiKey_Equal,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd,false);
                const bool zoomOut=ImGui::IsKeyPressed(ImGuiKey_Minus,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract,false);
                if(fitKey || zoomIn || zoomOut){
                    if(fitKey){canvasZoom=1;canvasPan={};}
                    else canvasZoom=std::clamp(canvasZoom*(zoomIn?1.2f:1.f/1.2f),.25f,8.f);
                    changedView();
                }
            }
            if(keyboard && !io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
                if(canvasTextActive || fallbackDraftActive || sideTextActive || groupFieldActive || findInputActive || tableEditing){
                    if(tableEditing)cancelTableCellEdit();
                    ImGui::ClearActiveID();restoreDraftFocus=focusFind=tableEditing=false;
                }else if(pickTextOrigin || canvasZoomMode || canvasZoomDragging){
                    placingText=pickTextOrigin=canvasZoomMode=canvasZoomDragging=false;
                    ImGui::ClearActiveID();
                }else if(ImGui::IsAnyItemActive()){
                    ImGui::ClearActiveID();
                }else if(textTab==3){
                    directTextTool=-1;textTab=0;showCanvasSource=true;editingCanvasResult=false;changedText();
                }else if(!pending){
                    if(draft!=sourceDisplay || hasStyles() || draftListChanged || tablePlaced)ImGui::OpenPopup("关闭排版草稿");
                    else{saveViewSettings();send("hide");ImGui::EndChild();reset();return;}
                }
            }
            if(ImGui::BeginPopupModal("关闭排版草稿",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
                ImGui::TextUnformatted("关闭后将丢弃未写回的草稿。");
                const bool close=MenuControls::primaryButton("关闭草稿",0,!pending);
                ImGui::SameLine();
                if(close || MenuControls::button("继续编辑",scale))ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
                if(close){saveViewSettings();send("hide");ImGui::EndChild();reset();return;}
            }
            if(available && hostForeground && !composingText() && (canvasTextActive || sideTextActive || tableEditing || fallbackDraftActive || (textTab==3 && groupFieldActive) || !ImGui::IsAnyItemActive()) &&
               io.KeyCtrl && !io.KeyAlt && !io.KeySuper){
                if(ImGui::IsKeyPressed(ImGuiKey_Z,false))restoreDraft(io.KeyShift);
                else if(!io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Y,false))restoreDraft(true);
            }
        }
        if(opening || !ready){ImGui::TextWrapped("%s",error.empty()?"正在准备输入保护…":error.c_str());if(!typeset && MenuControls::button("关闭",scale))send("hide");ImGui::EndChild();return;}
        if(pending && !writeProgress.empty())ImGui::TextWrapped("%s",writeProgress.c_str());
        const bool editableRead=typeset && (pendingAction=="text.canvas" || pendingAction=="text.fonts" || pendingAction=="text.find");
        ImGui::BeginDisabled((pending && mode!="search" && !editableRead && pendingAction!="text.preview" && pendingAction!="text.proof") || !available);
        if(standaloneTable){
            if(!error.empty())ImGui::TextWrapped("%s",error.c_str());
            if(!canvasMessage.empty())ImGui::TextWrapped("%s",canvasMessage.c_str());
            if(revision.empty()){if(error.empty())ImGui::TextUnformatted("正在读取表格画布…");}
            else{
                const char* backgrounds[]={"文档背景","透明背景","纯色背景"};const int icons[]={78,79,13};
                if(MenuControls::iconSegments("##table-background",backgrounds,icons,backgroundMode,scale,true))changedView();
                if(backgroundMode==2){
                    ImGui::SameLine();if(MenuControls::colorSwatch("##table-canvas-color",backgroundRgb,false))changedView();
                }
                ImGui::SameLine();
                const char* zoomLabels[]={"缩小","放大","适合窗口"};const int zoomIcons[]={75,76,77};int zoom=-1;
                if(MenuControls::iconSegments("##table-zoom",zoomLabels,zoomIcons,zoom,scale,true)){
                    if(zoom==2){canvasZoom=1;canvasPan={};}else canvasZoom=std::clamp(canvasZoom*(zoom==0?1.f/1.2f:1.2f),.25f,8.f);
                    changedView();
                }
                for(const bool redo:{false,true}){
                    ImGui::SameLine();ImGui::BeginDisabled((redo?redoDrafts:undoDrafts).empty());
                    if(MenuControls::button(redo?"重做":"撤销",scale))restoreDraft(redo);
                    ImGui::EndDisabled();
                }
                const auto body=ImGui::GetContentRegionAvail();
                const float typography=std::min(body.x*.25f,190*scale);
                const float inspector=std::min(body.x*.35f,210*scale);
                ImGui::BeginChild("##standalone-table-text-style",{typography,body.y},ImGuiChildFlags_Borders,ImGuiWindowFlags_AlwaysVerticalScrollbar);
                drawTableTypography(scale);
                ImGui::EndChild();ImGui::SameLine();
                ImGui::BeginChild("##standalone-table-canvas",{std::max(1.f,body.x-inspector-typography-2*gap),body.y},ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
                drawTableCanvas(scale,pasteboardColor,available && hostForeground);
                ImGui::EndChild();ImGui::SameLine();
                const auto edge=ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddLine({edge.x-gap*.5f,edge.y},{edge.x-gap*.5f,edge.y+body.y},
                    ImGui::GetColorU32(ImGuiCol_Border),menuControlBorder*scale);
                ImGui::BeginGroup();
                ImGui::BeginChild("##standalone-table-inspector",{inspector,std::max(h,body.y-h-gap)},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);
                drawTable(scale);ImGui::EndChild();
                drawTypesetAction(scale,available && hostForeground,true);ImGui::EndGroup();
            }
        }else if(mode=="search") {
            if(focus){ImGui::SetKeyboardFocusHere();focus=false;}
            ImGui::PushID(int(menuEpoch));
            const bool enter=MenuControls::input("##layer","搜索图层…",name,sizeof(name),MenuControls::Emphasis::Neutral);
            ImGui::PopID();
            if(ImGui::IsItemEdited())changeSearch(ImGui::GetTime());
            const char* ids[]={"all","pixel","text","group","shape","smart-object","adjustment","fill","other"};
            const int icons[]={7,35,36,2,37,38,6,1,40};
            if(MenuControls::segments("##types",kinds,kind,scale))changeSearch(ImGui::GetTime()-.18);
            if(enter && !pending)changeSearch(ImGui::GetTime()-.18);
            if(available && searchDue(ImGui::GetTime())) {
                searchDirty=false;submit("layers.search",Json{{"name",name},{"type",ids[kind]}});
            }
            if(!results.is_null()) {
                const float rows=std::max(menuSearchRowHeight*scale,ImGui::GetContentRegionAvail().y-h-gap);
                ImGui::BeginChild("##results",{0,rows},ImGuiChildFlags_None);
                int index=0,hover=-1;bool previewInView=false;ImVec2 anchor{},selectedAnchor{};
                for(const auto& row:results.at("items")) {
                    ImGui::PushID(index);ImGui::BeginDisabled(pending || previewPending);
                    const auto type=row.value("type",std::string("other"));int typeIndex=8;
                    for(int i=0;i<IM_ARRAYSIZE(ids);++i)if(type==ids[i])typeIndex=i;
                    const bool canPreview=type!="adjustment" && (layerPreviewReady && type!="group");
                    const bool textSource=type=="smart-object" && row.value("text_source",false);
                    const bool editable=type=="text" || textSource;
                    bool over=false,previewClick=false,editClick=false;ImVec2 point{};
                    const bool focusClick=MenuControls::resultRow("##result",textSource?36:icons[typeIndex],
                        row.at("name").get_ref<const std::string&>().c_str(),row.at("document_name").get_ref<const std::string&>().c_str(),
                        scale,over,point,&previewClick,canPreview,editable?&editClick:nullptr);
                    if(editClick || focusClick)submit(editClick?"layers.edit-text":"layers.focus",
                        Json{{"search_id",results.at("search_id")},{"index",index}});
                    if(previewClick && !previewPending) {
                        if(previewTarget==index && previewVisible)previewVisible=false;
                        else {
                            clearPreview();previewTarget=index;previewVisible=true;
                            if(!layerPreviewReady)previewMessage="请更新执行插件以读取缩略图";
                            else {
                                previewPending=true;previewQuery=results.at("search_id").get<std::string>();
                                sendMenuTool("menu.tools.preview",Json{{"request",++previewRequest},{"search_id",previewQuery},{"index",index}});
                            }
                        }
                    }
                    if(over){hover=index;anchor=point;}
                    if(canPreview && previewTarget==index){selectedAnchor=point;previewInView=ImGui::IsRectVisible(point,{point.x+menuSearchRowHeight*scale,point.y+menuSearchRowHeight*scale});}
                    ImGui::EndDisabled();ImGui::PopID();++index;
                }
                if(hover!=previewHovered){previewHovered=hover;previewAt=ImGui::GetTime();}
                if(previewVisible && previewTarget>=0 && previewInView)
                    MenuControls::previewTile(thumbnail,thumbnailSize,previewMessage.empty()?"正在生成预览…":previewMessage.c_str(),selectedAnchor,{at.x,at.y,at.x+width,at.y+height},scale);
                else if(hover>=0 && ImGui::GetTime()-previewAt>=.25)MenuControls::tip("点击预览图层",scale);
                ImGui::EndChild();
            }
        } else {
            const bool canIsolate=typeset && (editingOnCanvas() || textTab==6 || tablePlaced);
            bool focusText=false,fitView=fitKey;
            if(typeset){
                const float iconWidth=figmaDisplayIconWidth*scale;
                const float toolbarHeight=figmaDisplayWidgetHeight*scale;
                MenuControls::ToolbarStyle toolbarStyle(toolbarHeight);
                if(toolbarInTitle)ImGui::SetCursorScreenPos(titleStart);
                const auto toolbarStart=ImGui::GetCursorScreenPos();
                const float fullEnd=toolbarStart.x+ImGui::GetContentRegionAvail().x;
                float firstRowEnd=toolbarStart.x;
                const auto recordFirstRow=[&]{
                    if(ImGui::GetItemRectMin().y<toolbarStart.y+toolbarHeight)
                        firstRowEnd=std::max(firstRowEnd,ImGui::GetItemRectMax().x);
                };
                const auto joinToolbar=[&](float width,bool divider=true){
                    recordFirstRow();
                    const auto previous=ImGui::GetItemRectMax();
                    const bool first=ImGui::GetItemRectMin().y<toolbarStart.y+toolbarHeight;
                    const float toolbarEnd=toolbarInTitle && first?windowButtonsX-titleHeight-gap:fullEnd;
                    if(previous.x+gap+width>toolbarEnd)return;
                    ImGui::SameLine(0,gap);
                    if(divider){
                        const auto at=ImGui::GetCursorScreenPos();
                        const float x=at.x-gap*.5f;
                        ImGui::GetWindowDrawList()->AddLine({x,at.y+menuCompactGap*scale},{x,at.y+toolbarHeight-menuCompactGap*scale},
                            ImGui::GetColorU32(ImGuiCol_Border),menuControlBorder*scale);
                    }
                };
                const auto toolbarWidth=[&](const auto& labels){
                    float width=0;
                    for(const auto* label:labels)width+=ImGui::CalcTextSize(label).x+2*ImGui::GetStyle().FramePadding.x;
                    return width;
                };
                ImGui::PushID("##canvas-toolbar");
                const char* zoomLabels[]={"缩小","放大","适合窗口"};const int zoomGlyphs[]={75,76,77};int zoomAction=-1;
                if(MenuControls::iconSegments("##canvas-zoom",zoomLabels,zoomGlyphs,zoomAction,scale,true)){
                    if(zoomAction==2){fitView=true;canvasZoom=1;canvasPan={};}
                    else canvasZoom=std::clamp(zoomAction==0?canvasZoom/1.2f:canvasZoom*1.2f,.25f,8.f);
                    changedView();
                }
                if(newText && thumbnail){
                    const char* labels[]={"文字起点"};const int icons[]={77};int selected=pickTextOrigin?0:-1;
                    joinToolbar(toolbarWidth(labels)+iconWidth);
                    MenuControls::iconGroup<1>("##text-origin",scale,true,
                        [&](int){return MenuControls::IconGroupItem{labels[0],icons[0],selected==0,true,false,{},true};},
                        [&](int){placingText=false;pickTextOrigin=!pickTextOrigin;});
                }
                if(!newText && !tableObject && !revision.empty()){
                    const char* tools[]={"表格"};const int icons[]={86};int selected=tableInspector?0:-1;
                    joinToolbar(iconWidth+ImGui::CalcTextSize(tools[0]).x+menuCompactGap*scale);
                    MenuControls::iconGroup<1>("##table-inspector",scale,true,
                        [&](int){return MenuControls::IconGroupItem{tools[0],icons[0],selected==0,true,false,{},true};},
                        [&](int){tableInspector=!tableInspector;});
                }
                if(canIsolate){
                    joinToolbar(3*iconWidth);
                    const char* backgrounds[]={"文档背景","透明背景","纯色背景"};
                    const int backgroundGlyphs[]={78,79,13};
                    if(MenuControls::iconSegments("##canvas-background",backgrounds,backgroundGlyphs,backgroundMode,scale,true))changedView();
                    if(backgroundMode==2){
                        joinToolbar(ImGui::GetFrameHeight()+ImGui::GetStyle().ItemSpacing.x+editorColors.hexWidth(),false);
                        if(editorColor("##canvas-bg-color",backgroundRgb))changedView();
                        if(ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))MenuControls::tip("背景颜色",scale);
                    }
                }
                if(thumbnail && !draftInCanvas() && textTab!=6){
                    ImGui::BeginDisabled(!hostForeground || resizeHandle || composingText());
                    const char* zoomRegion[]={"框选放大"};
                    joinToolbar(toolbarWidth(zoomRegion));
                    MenuControls::textSegments("##canvas-region-zoom",zoomRegion,scale,
                        [&](size_t){return canvasZoomMode;},[&](size_t){
                            canvasZoomMode=!canvasZoomMode;canvasZoomDragging=false;
                        },true);
                    ImGui::EndDisabled();
                }else canvasZoomMode=canvasZoomDragging=false;
                if(editingOnCanvas() && scopedStyles && canvasGlyphTarget.prepare(device)){
                    ImGui::BeginDisabled(resizeHandle || composingText());
                    const char* viewActions[]={"左转","回正","右转","聚焦文字"};
                    joinToolbar(toolbarWidth(viewActions));
                    MenuControls::textSegments("##canvas-orientation",viewActions,scale,[](size_t){return false;},[&](size_t action){
                        if(action==3)focusText=true;
                        else rotateViewTo(action==1?0:canvasAngle+(action==0?-90.f:90.f));
                    },true);
                    ImGui::EndDisabled();
                }else canvasAngle=0;
                const char* historyActions[]={"撤销","重做"};
                joinToolbar(iconWidth+(!revision.empty()?toolbarWidth(historyActions)+2*ImGui::GetStyle().ItemSpacing.x:0.f));
                ImGui::BeginGroup();
                if(MenuControls::iconButton("恢复排版视图默认设置",88,scale,false,toolbarHeight)){
                    loadViewSettings(Json::object());saveViewSettings(true);
                }
                if(!revision.empty()){
                    ImGui::SameLine();
                    ImGui::BeginDisabled(undoDrafts.empty());
                    if(MenuControls::button("撤销",scale,false,toolbarHeight))restoreDraft(false);
                    ImGui::EndDisabled();ImGui::SameLine();
                    ImGui::BeginDisabled(redoDrafts.empty());
                    if(MenuControls::button("重做",scale,false,toolbarHeight))restoreDraft(true);
                    ImGui::EndDisabled();
                }
                ImGui::EndGroup();
                if(usesCanvasResult() && textTab!=3 && directTextTool<0){
                    const char* content[]={"处理结果","原草稿"};
                    joinToolbar(toolbarWidth(content));
                    ImGui::BeginDisabled(!hostForeground || composingText());
                    MenuControls::textSegments("##canvas-text-content",content,scale,[&](size_t i){return i==size_t(showCanvasSource || editingCanvasResult);},
                        [&](size_t i){
                            if(!i && editingCanvasResult)changedText();
                            editingCanvasResult=false;showCanvasSource=i==1;
                        },true);
                    ImGui::EndDisabled();
                }
                if(toolbarInTitle){
                    recordFirstRow();
                    const auto bodyStart=ImGui::GetCursorScreenPos();
                    ImGui::SetCursorScreenPos({firstRowEnd+gap,titleStart.y});
                    dragBar(windowButtonsX-firstRowEnd-2*gap);
                    ImGui::SetCursorScreenPos(bodyStart);
                }
                ImGui::PopID();
            }
            const auto body=ImGui::GetContentRegionAvail();
            const float bodyHeight=std::max(h,body.y-(typeset?0.f:h+gap));
            const bool showTable=typeset && tableInspector && !tableObject && !revision.empty();
            const bool tableBeside=showTable && body.x>=960*scale;
            const float tableWidth=tableBeside?190*scale:0;
            const auto tablePanel=[&](ImVec2 panelSize){
                ImGui::BeginChild("##table-properties",panelSize,ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
                MenuControls::sectionHeading("表格",scale,false);
                drawTableInsertion(scale);
                ImGui::BeginChild("##table-options",{},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);
                drawTable(scale);
                ImGui::EndChild();
                ImGui::EndChild();
            };
            if(typeset){
                const float scrollGutter=ImGui::GetStyle().ScrollbarSize;
                const float left=std::floor(std::min(250*scale,(body.x-scrollGutter)*.31f))+scrollGutter;
                const float right=std::floor(std::min(200*scale,body.x*.29f));
                const float centerWidth=std::max(1.f,body.x-left-right-2*gap-(tableBeside?tableWidth+gap:0));
                const auto origin=ImGui::GetCursorScreenPos();
                for(const float x:{origin.x+left+gap*.5f,origin.x+left+centerWidth+gap*1.5f})
                    ImGui::GetWindowDrawList()->AddLine({x,origin.y},{x,origin.y+bodyHeight},ImGui::GetColorU32(ImGuiCol_Border),menuControlBorder*scale);
                {
                    MenuControls::PropertyRowSpacing spacing(scale);
                    ImGui::BeginChild("##layout-typography",{left,bodyHeight},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);
                    if(tablePlaced || tableInspector || tableObject)drawTableTypography(scale);
                    drawTypography(scale,TypographyRegion::paragraph);
                    if(!tableObject && !revision.empty())drawListStyle(scale,true);
                    ImGui::EndChild();
                }
                ImGui::SameLine();
                // Only canvasPan moves this viewport. ImGui can otherwise scroll the
                // child to reveal an off-screen text caret, leaving a bare strip.
                const bool showFind=textTab!=3 && !tableObject && !revision.empty();
                const bool wideFind=centerWidth>=340*scale;
                const float findHeight=showFind?(wideFind?2.f:3.f)*(h+ImGui::GetStyle().ItemSpacing.y):0.f;
                ImGui::BeginGroup();
                const bool showCharacterBar=!tableObject && sourceStyles.is_object() && !revision.empty();
                const float characterHeight=showCharacterBar?std::min(bodyHeight*.35f,6*(h+gap)):0;
                if(showCharacterBar){
                    MenuControls::PropertyRowSpacing spacing(scale);
                    ImGui::BeginChild("##layout-character-bar",{centerWidth,characterHeight},ImGuiChildFlags_Borders);
                    drawTypography(scale,TypographyRegion::character);
                    ImGui::EndChild();
                }
                ImGui::SetNextWindowScroll({0,0});
                ImGui::BeginChild("##layout-canvas",{centerWidth,std::max(h,bodyHeight-findHeight-(showFind?gap:0)-characterHeight-(showCharacterBar?gap:0))},
                    ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
                applyPendingSplitFields();
                const bool splitCanvas=hasSplitFields();
                if(!splitCanvas){groupFieldActive=false;splitCanvasBounds={};}
                const bool processedCanvas=textTab!=3 && directTextTool<0 && showsCanvasResult();
                const bool shapedResult=processedCanvas && textTab!=3 && editingOnCanvas() && scopedStyles && canvasGlyphTarget.prepare(device);
                const int shownBackground=canIsolate?backgroundMode:0;
                if(canvasState==CanvasState::limited || canvasState==CanvasState::failed){
                    ImGui::BeginDisabled(pending || !hostForeground);
                    if(MenuControls::button("重试背景",scale))requestCanvas();
                    ImGui::EndDisabled();
                }
                if(canvasState==CanvasState::waiting || !canvasMessage.empty()){
                    MenuTextStyle status(MenuTextRole::Secondary);
                    ImGui::TextWrapped("%s",canvasState==CanvasState::waiting?"正在读取背景…":canvasMessage.c_str());
                }else if(textTab==6 && tableObject && backgroundMode==0 && thumbnail && !tableHasPlacement()){
                    MenuTextStyle status(MenuTextRole::Secondary);
                    ImGui::TextWrapped("表格变换无法对齐文档背景，可切换透明或纯色背景。");
                }
                const auto extent=ImGui::GetContentRegionAvail(),p=ImGui::GetCursorScreenPos();
                if(tableObject && textTab==6){
                    canvasTextActive=fallbackDraftActive=false;
                    drawTableCanvas(scale,pasteboardColor,available && hostForeground && (!pending || tableReadPending()));
                }else if(processedCanvas && !shapedResult){
                    canvasTextActive=fallbackDraftActive=false;
                    MenuControls::textPreview("##canvas-processed-text",resultPreview.c_str(),std::max(h,extent.y-gap),
                        {},textTab==4 && listMode!=2);
                    if(available && hostForeground && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                        if(textTab==3){showCanvasSource=true;restoreDraftFocus=true;}
                        else continueTextResult(true);
                    }
                }else if(draftInCanvas()){
                    const ImVec2 doc={tableCanvas[0],tableCanvas[1]},end={p.x+extent.x,p.y+extent.y};
                    const bool withTable=doc.x>0 && doc.y>0 && !cells.empty() && (tablePlaced || ImGui::GetDragDropPayload());
                    const float fit=withTable?std::min(extent.x/doc.x,extent.y/doc.y)*canvasZoom:0;
                    const ImVec2 top={p.x+(extent.x-doc.x*fit)*.5f+canvasPan.x,p.y+(extent.y-doc.y*fit)*.5f+canvasPan.y};
                    const auto pointer=ImGui::GetIO().MousePos;
                    const bool hit=withTable && tablePlaced && tableControlBounds(top,doc,fit,h).Contains(pointer);
                    if(hit)ImGui::GetIO().MousePos={-FLT_MAX,-FLT_MAX};
                    if(splitCanvas){
                        fallbackDraftActive=canvasTextActive=false;
                        if(ImGui::BeginChild("##split-without-background",extent)){
                            drawGroupFields(ImGui::GetCursorScreenPos(),ImGui::GetContentRegionAvail().x,
                                ImGui::GetFontSize(),ImGui::GetColorU32(ImGuiCol_Text),scale);
                        }
                        ImGui::EndChild();
                    }else fallbackDraftActive=drawDraft(std::max(h,extent.y-gap),scale);
                    if(hit)ImGui::GetIO().MousePos=pointer;
                    if(withTable)drawTableControl(scale,available && hostForeground && (!pending || tableReadPending()),
                        p,end,top,doc,fit,CanvasViewTransform({},0));
                    markEditable(available && hostForeground);
                }else if(thumbnail && extent.x>1 && extent.y>1){
                    if(editingOnCanvas())markEditable(available && hostForeground);
                    const ImVec2 end={p.x+extent.x,p.y+extent.y};
                    const auto& io=ImGui::GetIO();
                    const auto pointer=io.MousePos;
                    const bool hovered=ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)
                        && ImGui::IsMouseHoveringRect(p,end);
                    if(!hostForeground)canvasPanning=canvasRotating=canvasZoomDragging=false;
                    if(!hostForeground || (canvasZoomMode && !composingText() &&
                       (ImGui::IsKeyPressed(ImGuiKey_Escape,false) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))))
                        canvasZoomMode=canvasZoomDragging=false;
                    // The editor owns these view shortcuts only between text edits.
                    // ImGui assigns a window move ID to a drag starting on empty canvas.
                    const bool canvasDrag=canvasRotating || canvasZoomDragging || canvasPanning;
                    const bool ownsBlankDrag=canvasDrag && GImGui->ActiveIdWindow && GImGui->ActiveId==GImGui->ActiveIdWindow->MoveId;
                    const bool browse=available && hostForeground && (!ImGui::IsAnyItemActive() || ownsBlankDrag) && !restoreDraftFocus &&
                        !resizeHandle && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) && !composingText();
                    const bool framing=browse && !io.KeyShift && editingOnCanvas() && ImGui::IsKeyDown(ImGuiKey_F);
                    if(framing && ImGui::IsKeyPressed(ImGuiKey_F,false))focusText=true;
                    const bool hand=browse && !io.KeyShift && ImGui::IsKeyDown(ImGuiKey_Space);
                    const bool rotate=browse && editingOnCanvas() && scopedStyles && canvasGlyphTarget.prepare(device) &&
                        ImGui::IsKeyDown(ImGuiKey_R);
                    const bool zooming=!hand && !rotate && (canvasZoomMode || (browse && !io.KeyShift && ImGui::IsKeyDown(ImGuiKey_Z)));
                    const ImVec2 center={p.x+extent.x*.5f,p.y+extent.y*.5f};
                    const ImVec2 zoomEnd={std::clamp(pointer.x,p.x,end.x),std::clamp(pointer.y,p.y,end.y)};
                    if(!rotate || !ImGui::IsMouseDown(ImGuiMouseButton_Left))canvasRotating=false;
                    const ImVec2 ray={pointer.x-center.x,pointer.y-center.y};
                    if(rotate && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                        canvasRotating=true;previousRotationRay=ray;unsnappedAngle=canvasAngle;
                    }
                    if(canvasRotating && ImGui::IsMousePosValid(&pointer)){
                        unsnappedAngle=std::remainder(unsnappedAngle+CanvasViewTransform::turn(previousRotationRay,ray,5*scale),360.f);
                        previousRotationRay=ray;
                        rotateViewTo(io.KeyShift?std::round(unsnappedAngle/15.f)*15.f:unsnappedAngle);
                    }
                    if(hovered && framing)navigationPointer=CanvasPointer::focus;
                    if(hovered && hand)navigationPointer=CanvasPointer::hand;
                    if((hovered && rotate) || canvasRotating)navigationPointer=CanvasPointer::rotate;
                    if((hand || rotate) && hovered)canvasCursor=ImGuiMouseCursor_Hand;
                    if(zooming && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                        canvasZoomDragging=true;canvasZoomStart=zoomEnd;
                    }
                    if((zooming && hovered) || canvasZoomDragging){
                        canvasCursor=ImGuiMouseCursor_ResizeAll;navigationPointer=CanvasPointer::zoom;
                    }
                    if(canvasZoomDragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)){
                        canvasZoomDragging=false;
                        const float width=std::abs(canvasZoomStart.x-zoomEnd.x),height=std::abs(canvasZoomStart.y-zoomEnd.y);
                        if(ImGui::IsMousePosValid(&pointer) && width>=6*scale && height>=6*scale){
                            const float next=std::clamp(canvasZoom*std::min(extent.x/width,extent.y/height),.25f,8.f);
                            canvasPan={(center.x+canvasPan.x-(canvasZoomStart.x+zoomEnd.x)*.5f)*next/canvasZoom,
                                (center.y+canvasPan.y-(canvasZoomStart.y+zoomEnd.y)*.5f)*next/canvasZoom};
                            canvasZoom=next;canvasZoomMode=false;changedView();
                        }else if(zooming && hovered && width<6*scale && height<6*scale){
                            const float next=std::min(8.f,canvasZoom*1.2f);
                            const float ratio=next/canvasZoom;
                            canvasPan={pointer.x-center.x+(center.x+canvasPan.x-pointer.x)*ratio,
                                pointer.y-center.y+(center.y+canvasPan.y-pointer.y)*ratio};
                            canvasZoom=next;canvasZoomMode=false;changedView();
                        }
                    }
                    if(hovered){
                        ImGui::SetKeyOwner(ImGuiKey_MouseWheelY,ImGui::GetCurrentWindow()->ID);
                        if(!zooming && io.MouseWheel && !resizeHandle && io.KeyAlt && editingOnCanvas() && scopedStyles && !composingText()){
                            rotateViewTo(canvasAngle+io.MouseWheel*15.f);
                        }else if(!zooming && io.MouseWheel && !resizeHandle){
                            const float next=std::clamp(canvasZoom*std::pow(1.2f,io.MouseWheel),.25f,8.f);
                            const float shift=1.f-next/canvasZoom;
                            canvasPan.x+=(io.MousePos.x-p.x-extent.x*.5f-canvasPan.x)*shift;
                            canvasPan.y+=(io.MousePos.y-p.y-extent.y*.5f-canvasPan.y)*shift;
                            canvasZoom=next;
                            changedView();
                        }
                    }
                    if(!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle))canvasPanning=false;
                    if(canvasPanning && (ImGui::IsMouseDragging(0,2*scale) || ImGui::IsMouseDragging(2,2*scale))){
                        canvasPan={panBefore.x+io.MousePos.x-panGestureStart.x,panBefore.y+io.MousePos.y-panGestureStart.y};
                    }
                    const auto visibleSize=ImVec2{canvasSourceWidth>0?canvasSourceWidth:(tableCanvas[0]>0?tableCanvas[0]:thumbnailSize.x),
                        canvasSourceHeight>0?canvasSourceHeight:(tableCanvas[1]>0?tableCanvas[1]:thumbnailSize.y)};
                    const CanvasViewTransform rotation({},canvasAngle);
                    const auto rotatedSize=[&](ImVec2 size){
                        return ImVec2{std::abs(rotation.cosine)*size.x+std::abs(rotation.sine)*size.y,
                            std::abs(rotation.sine)*size.x+std::abs(rotation.cosine)*size.y};
                    };
                    const float baseFit=std::min(extent.x/visibleSize.x,extent.y/visibleSize.y);
                    if(fitView){
                        const auto bounds=rotatedSize(visibleSize);
                        canvasZoom=std::clamp(std::min(extent.x/bounds.x,extent.y/bounds.y)/baseFit,.25f,8.f);
                    }
                    if(focusText){
                        const float width=textBox[2]-textBox[0],height=textBox[3]-textBox[1];
                        const float unitsX=sourceBoxSize[0]>0?width/sourceBoxSize[0]:0,unitsY=sourceBoxSize[1]>0?height/sourceBoxSize[1]:0;
                        const auto textSize=rotatedSize({(unitsX?draftBoxSize[0]*unitsX:width)*visibleSize.x,
                            (unitsY?draftBoxSize[1]*unitsY:height)*visibleSize.y});
                        if(textSize.x>0 && textSize.y>0){
                            canvasZoom=std::clamp(.85f*std::min(extent.x/textSize.x,extent.y/textSize.y)/baseFit,.25f,8.f);
                            const auto offset=rotation.apply({(textBox[0]+draftBoxOffset*unitsX+
                                (unitsX?draftBoxSize[0]*unitsX:width)*.5f-.5f)*visibleSize.x*baseFit*canvasZoom,
                                (textBox[1]+(unitsY?draftBoxSize[1]*unitsY:height)*.5f-.5f)*visibleSize.y*baseFit*canvasZoom});
                            canvasPan={-offset.x,-offset.y};
                            changedView();
                        }
                    }
                    const float fit=baseFit*canvasZoom;
                    const ImVec2 imageSize={visibleSize.x*fit,visibleSize.y*fit};
                    const CanvasViewTransform view({center.x+canvasPan.x,center.y+canvasPan.y},canvasAngle);
                    const ImVec2 min={view.center.x-imageSize.x*.5f,view.center.y-imageSize.y*.5f};
                    const auto planePointer=view.unapply(pointer);
                    const bool placingThisFrame=newText && pickTextOrigin;
                    if(placingThisFrame){
                        const ImVec2 plane={(planePointer.x-min.x)/imageSize.x,(planePointer.y-min.y)/imageSize.y};
                        if(!hostForeground || !available){placingText=false;}
                        else if(hovered && ImGui::IsMouseClicked(0) && plane.x>=0 && plane.x<=1 && plane.y>=0 && plane.y<=1){
                            placingText=true;placeStart=plane;
                        }
                        if(placingText){
                            const ImVec2 tip={std::clamp(plane.x,0.f,1.f),std::clamp(plane.y,0.f,1.f)};
                            const float x=std::min(tip.x,placeStart.x),y=std::min(tip.y,placeStart.y);
                            const float w=std::abs(tip.x-placeStart.x),h=std::abs(tip.y-placeStart.y);
                            const bool box=w*imageSize.x>=4*scale && h*imageSize.y>=4*scale &&
                                w*visibleSize.x>=1 && h*visibleSize.y>=1;
                            if(box){
                                const ImVec2 corners[]={{x,y},{x+w,y},{x+w,y+h},{x,y+h}};
                                ImVec2 outline[4];
                                for(int i=0;i<4;++i)outline[i]=view.apply({min.x+corners[i].x*imageSize.x,min.y+corners[i].y*imageSize.y});
                                ImGui::GetWindowDrawList()->AddPolyline(outline,4,ImGui::GetColorU32(ImGuiCol_NavCursor),ImDrawFlags_Closed,menuControlBorder*scale);
                            }
                            if(ImGui::IsMouseReleased(0)){
                                checkpointDraft();
                                textOrigin=box?ImVec2{x,y}:ImVec2{std::min(placeStart.x,.99f),std::min(placeStart.y,std::max(0.f,1.f-canvasEm))};
                                draftBoxSize=box?std::array<float,2>{w*visibleSize.x,h*visibleSize.y}:std::array<float,2>{};
                                paragraphIndentsSupported=box;pickTextOrigin=placingText=false;restoreDraftFocus=true;changedText();
                            }
                        }
                    }
                    if(newText){
                        canvasWrap=draftBoxSize[0]>0;
                        textBox={textOrigin.x,textOrigin.y,canvasWrap?textOrigin.x+draftBoxSize[0]/visibleSize.x:1.f,
                            canvasWrap?textOrigin.y+draftBoxSize[1]/visibleSize.y:1.f};
                    }
                    const bool supportsTable=!tableObject && tableCanvas[0]>0 && tableCanvas[1]>0 && !cells.empty();
                    const ImVec2 tableDoc={tableCanvas[0],tableCanvas[1]};
                    const float tableFit=supportsTable?imageSize.x/tableDoc.x:0;
                    const bool tableHit=supportsTable && tablePlaced && (tableMoving || tableColumnDrag>=0 ||
                        tableControlBounds(min,tableDoc,tableFit,menuControlHeight*scale).Contains(planePointer));
                    if(proofNativeSize.x>0){
                        const float demand=std::max(imageSize.x/proofNativeSize.x,imageSize.y/proofNativeSize.y);
                        const int scale=std::min(maxProofScale,demand>4.f?8:demand>2.f?4:demand>1.15f?2:1);
                        if(scale!=wantedProofScale){wantedProofScale=scale;proofZoomChanged=ImGui::GetTime();}
                    }
                    const ImVec2 max={min.x+imageSize.x,min.y+imageSize.y};
                    const ImVec2 inputStart={min.x+textBox[0]*imageSize.x,min.y+textBox[1]*imageSize.y};
                    const ImVec2 inputEnd={min.x+textBox[2]*imageSize.x,min.y+textBox[3]*imageSize.y};
                    ImVec2 textAt=inputStart,textEnd=inputEnd;
                    std::array<ImVec2,5> handles{};
                    const bool paragraphBox=editingOnCanvas() && canvasWrap && sourceBoxSize[0]>0 && sourceBoxSize[1]>0 &&
                        inputEnd.x>inputStart.x && inputEnd.y>inputStart.y;
                    const bool resizable=!splitCanvas && paragraphBox && (!pending || pendingAction=="text.preview" || pendingAction=="text.proof");
                    if(!resizable || !ImGui::IsMouseDown(ImGuiMouseButton_Left))resizeHandle=0;
                    const float grip=3.f*scale;
                    int gripHover=0;
                    if(paragraphBox){
                        const ImVec2 pixelsPerUnit={(inputEnd.x-inputStart.x)/sourceBoxSize[0],(inputEnd.y-inputStart.y)/sourceBoxSize[1]};
                        const auto updateHandles=[&]{
                            textAt.x=inputStart.x+draftBoxOffset*pixelsPerUnit.x;
                            textEnd={textAt.x+draftBoxSize[0]*pixelsPerUnit.x,textAt.y+draftBoxSize[1]*pixelsPerUnit.y};
                            handles={{{textEnd.x,(textAt.y+textEnd.y)*.5f},{(textAt.x+textEnd.x)*.5f,textEnd.y},
                                textEnd,{textAt.x,(textAt.y+textEnd.y)*.5f},{textAt.x,textEnd.y}}};
                        };
                        updateHandles();
                        if(resizeHandle && (trackedResize || ImGui::IsMouseDragging(0,2*scale))){
                            if(!trackedResize){checkpointDraft();trackedResize=true;}
                            const auto before=draftBoxSize;const float offsetBefore=draftBoxOffset;
                            const float dx=(planePointer.x-resizeGestureStart.x)/pixelsPerUnit.x;
                            const float dy=(planePointer.y-resizeGestureStart.y)/pixelsPerUnit.y;
                            if(resizeHandle&1)draftBoxSize[0]=std::clamp(resizeStartSize[0]+dx,1.f,100000.f);
                            if(resizeHandle&4){
                                const float right=resizeStartOffset+resizeStartSize[0];
                                draftBoxSize[0]=std::clamp(resizeStartSize[0]-dx,std::max(1.f,right-100000.f),std::min(100000.f,right+100000.f));
                                draftBoxOffset=right-draftBoxSize[0];
                            }
                            if(resizeHandle&2)draftBoxSize[1]=std::clamp(resizeStartSize[1]+dy,1.f,100000.f);
                            if(draftBoxSize!=before || draftBoxOffset!=offsetBefore){updateHandles();changedText();canvasInteraction=ImGui::GetTime();}
                        }
                        if(resizable && !tableHit && hovered && !canvasPanning && !zooming && !hand && !rotate && !canvasZoomDragging){
                            const float hit=2*grip;
                            if(planePointer.y>=textAt.y-hit && planePointer.y<=textEnd.y+hit){
                                if(boxShiftSupported && std::abs(planePointer.x-textAt.x)<=hit)gripHover=4;
                                if(std::abs(planePointer.x-textEnd.x)<=hit && (!gripHover || planePointer.x>=(textAt.x+textEnd.x)*.5f))gripHover=1;
                            }
                            if(planePointer.x>=textAt.x-hit && planePointer.x<=textEnd.x+hit && std::abs(planePointer.y-textEnd.y)<=hit)gripHover|=2;
                        }
                        if(gripHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                            resizeHandle=gripHover;trackedResize=false;
                            resizeGestureStart=planePointer;resizeStartSize=draftBoxSize;resizeStartOffset=draftBoxOffset;
                        }
                    }
                    const bool onText=!tableHit && (splitCanvas?splitCanvasBounds.Contains(pointer):editingOnCanvas() && ImRect(textAt,textEnd).Contains(planePointer));
                    if(hovered && onText && tableEditing && ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                        selectTableCell(-1,false);
                        ImGui::ClearActiveID();
                    }
                    if(hovered && !resizeHandle && !zooming && !rotate && !canvasZoomDragging && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
                       ((hand || (!onText && !tableHit && !ImGui::GetDragDropPayload())) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))){
                        canvasPanning=true;panGestureStart=io.MousePos;panBefore=canvasPan;
                    }
                    const bool navigating=placingThisFrame || zooming || canvasZoomDragging || rotate || hand || canvasPanning;
                    if(canvasPanning){canvasCursor=ImGuiMouseCursor_Hand;navigationPointer=CanvasPointer::grabbing;}
                    else if(available && hostForeground && hovered && onText && !navigating)canvasCursor=ImGuiMouseCursor_TextInput;
                    if(hovered && canvasTextActive && ((ImGui::IsMouseClicked(0) && (!onText || resizeHandle)) ||
                       ImGui::IsMouseClicked(ImGuiMouseButton_Middle))){
                        ImGui::ClearActiveID();restoreDraftFocus=false;
                    }
                    if((hovered && onText && ImGui::IsMouseDown(ImGuiMouseButton_Left)) || restoreDraftFocus ||
                       (canvasTextActive && (io.InputQueueCharacters.Size || ImGui::IsKeyPressed(ImGuiKey_Backspace) ||
                          ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                          (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Z) || ImGui::IsKeyPressed(ImGuiKey_Y) ||
                                         ImGui::IsKeyPressed(ImGuiKey_V) || ImGui::IsKeyPressed(ImGuiKey_X))))))
                        canvasInteraction=ImGui::GetTime();
                    auto* draw=ImGui::GetWindowDrawList();
                    draw->PushClipRect(p,end,true);
                    draw->AddRectFilled(p,end,pasteboardColor);
                    const auto canvasPoints=view.quad(min,max),textPoints=view.quad(textAt,textEnd);
                    drawCanvasBackground(*draw,canvasPoints,shownBackground,true);
                    if(editingOnCanvas() && !splitCanvas)draw->AddPolyline(textPoints.data(),int(textPoints.size()),ImGui::GetColorU32(ImGuiCol_NavCursor),
                        ImDrawFlags_Closed,menuControlBorder*scale);
                    if(resizable)for(size_t i=0;i<(boxShiftSupported?handles.size():3);++i){
                        const auto pos=view.apply(handles[i]);
                        constexpr int gripMasks[]={1,2,3,4,6};
                        const float radius=grip*((resizeHandle?resizeHandle:gripHover)==gripMasks[i]?1.4f:1.f);
                        draw->AddRectFilled({pos.x-radius,pos.y-radius},{pos.x+radius,pos.y+radius},ImGui::GetColorU32(ImGuiCol_PopupBg));
                        const float inset=menuControlBorder*scale;
                        draw->AddRect({pos.x-radius+inset,pos.y-radius+inset},{pos.x+radius-inset,pos.y+radius-inset},
                            ImGui::GetColorU32(ImGuiCol_Text),0,0,inset);
                    }
                    draw->PopClipRect();
                    ImGui::Dummy(extent);
                    const bool wasTextActive=canvasTextActive;
                    canvasTextActive=false;
                    ImRect rotatedText(textPoints[0],textPoints[0]);
                    for(const auto point:textPoints)rotatedText.Add(point);
                    if(splitCanvas){
                        const auto start=canvasTextFrame?view.apply(textAt):view.apply(min);
                        const float width=std::max(h,canvasTextFrame?textEnd.x-textAt.x:imageSize.x);
                        const float em=canvasEm>0?std::clamp(canvasEm*imageSize.y,4.f,192.f):ImGui::GetFontSize();
                        ImGui::PushClipRect(p,end,true);
                        if(tableHit || navigating)ImGui::GetIO().MousePos={-FLT_MAX,-FLT_MAX};
                        drawGroupFields(start,width,em,canvasTextFrame?canvasInk:ImGui::GetColorU32(ImGuiCol_Text),scale,canvasReference);
                        if(tableHit || navigating)ImGui::GetIO().MousePos=pointer;
                        ImGui::PopClipRect();
                    }else if(editingOnCanvas() && (rotatedText.Overlaps(ImRect(p,end)) || wasTextActive)
                       && textEnd.x>textAt.x && textEnd.y>textAt.y){
                        ImGui::PushClipRect(p,end,true);
                        const float layoutHeight=canvasSourceHeight>0?canvasSourceHeight:thumbnailSize.y;
                        const float draftEm=canvasEm>0?canvasEm*layoutHeight:menuFont(MenuTextRole::Body)->LegacySize;
                        const float boxWidth=(textBox[2]-textBox[0])*visibleSize.x;
                        const float boxHeight=(textBox[3]-textBox[1])*layoutHeight;
                        const bool styled=paragraphBox && hasParagraphMetrics()
                            ?layoutLocalDraft(draftBoxSize[0],draftBoxSize[1],boxFontPixels,processedCanvas)
                            :layoutLocalDraft(paragraphBox?boxWidth*draftBoxSize[0]/sourceBoxSize[0]:boxWidth,
                                paragraphBox?boxHeight*draftBoxSize[1]/sourceBoxSize[1]:boxHeight,draftEm,processedCanvas);
                        const ImVec2 factor=styled?ImVec2{(textEnd.x-textAt.x)/localDraftWidth,(textEnd.y-textAt.y)/localDraftHeight}:ImVec2{1,1};
                        const auto ink=canvasEm>0?canvasInk:ImGui::GetColorU32(ImGuiCol_Text);
                        if(processedCanvas){
                            canvasPicking=pickFromLayout=false;
                            if(styled){
                                drawCanvasSelection(*draw,view,textAt,factor,ink,false);
                                if(available && hostForeground && hovered && onText && !resizeHandle && !navigating &&
                                   ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
                                    const int byte=canvasByteAt({(planePointer.x-textAt.x)/factor.x,(planePointer.y-textAt.y)/factor.y},resultValue);
                                    continueTextResult(true);
                                    cursorPos=selectionStart=selectionEnd=std::clamp(byte,0,int(std::strlen(draft)));
                                }
                            }
                            else{
                                ImGui::SetCursorScreenPos(p);
                                MenuControls::textPreview("##canvas-result-fallback",resultPreview.c_str(),extent.y,{},textTab==4 && listMode!=2);
                            }
                        }else{
                            const bool rotated=canvasAngle!=0;
                            ImGui::SetCursorScreenPos(rotated?p:textAt);
                            ImGui::PushID(int(menuEpoch));ImGui::PushID(draftBufferId);
                            const float em=canvasEm>0?std::clamp(canvasEm*imageSize.y,4.f,192.f):menuFont(MenuTextRole::Body)->LegacySize;
                            if(!io.MouseDown[0] || resizeHandle || !styled || navigating)canvasPicking=false;
                            if(styled && !resizeHandle && !navigating && hovered && onText && ImGui::IsMouseClicked(0)){
                                beginCanvasSelection({(planePointer.x-textAt.x)/factor.x,(planePointer.y-textAt.y)/factor.y});
                                if(rotated && !composingText()){
                                    selectionStart=canvasSelectionAnchor;selectionEnd=cursorPos=canvasPickedByte;
                                    restoreDraftFocus=true;
                                }
                            }
                            pickFromLayout=canvasPicking && !composingText();
                            if(pickFromLayout && canvasClickCount==1)canvasPickedByte=canvasByteAt({(planePointer.x-textAt.x)/factor.x,(planePointer.y-textAt.y)/factor.y});
                            if(restoreDraftFocus)ImGui::SetKeyboardFocusHere();
                            // A rotated text box uses the layout hit-test above. Hide
                            // its backing input's unrotated pointer hit area.
                            if(rotated || navigating || tableHit)ImGui::GetIO().MousePos={-FLT_MAX,-FLT_MAX};
                            ImGui::BeginDisabled(resizeHandle!=0);
                            canvasTextActive=editDraftWidget(scale,[&]{return MenuControls::canvasText("##draft",draft,sizeof(draft),
                                {textEnd.x-textAt.x,textEnd.y-textAt.y},em,ink,canvasWrap,!styled,draftCallback,this,true);});
                            if(rotated || navigating || tableHit)ImGui::GetIO().MousePos=pointer;
                            pickFromLayout=false;
                            ImGui::EndDisabled();
                            if(styled){
                                draw->PushClipRect(p,end,true);
                                drawCanvasSelection(*draw,view,textAt,factor,ink,canvasTextActive && localDraftGeneration==draftGeneration);
                                draw->PopClipRect();
                            }
                            ImGui::PopID();ImGui::PopID();
                        }
                        ImGui::PopClipRect();
                    }
                    if(canvasZoomDragging){
                        draw->PushClipRect(p,end,true);
                        const ImVec2 first={std::min(canvasZoomStart.x,zoomEnd.x),std::min(canvasZoomStart.y,zoomEnd.y)};
                        const ImVec2 last={std::max(canvasZoomStart.x,zoomEnd.x),std::max(canvasZoomStart.y,zoomEnd.y)};
                        draw->AddRectFilled(first,last,ImGui::GetColorU32(ImGuiCol_TextSelectedBg));
                        draw->AddRect(first,last,ImGui::GetColorU32(ImGuiCol_NavCursor),0,0,menuControlBorder*scale);
                        draw->PopClipRect();
                    }
                    if(canvasRotating && ImGui::IsMouseDragging(ImGuiMouseButton_Left,2*scale)){
                        draw->PushClipRect(p,end,true);
                        const CanvasViewTransform compass(center,canvasAngle);
                        const float radius=20*scale;
                        const auto north=compass.apply({center.x,center.y-radius}),south=compass.apply({center.x,center.y+radius});
                        const auto left=compass.apply({center.x-4*scale,center.y}),right=compass.apply({center.x+4*scale,center.y});
                        const auto ink=ImGui::GetColorU32(ImGuiCol_Text);
                        draw->AddCircle(center,radius,ImGui::GetColorU32(ImGuiCol_PopupBg),40,3*scale);
                        draw->AddCircle(center,radius,ink,40,scale);
                        draw->AddTriangleFilled(north,left,right,labelColors[1].color);
                        draw->AddTriangleFilled(south,right,left,ink);
                        char angle[32];std::snprintf(angle,sizeof(angle),"%.1f°",canvasAngle);
                        MenuTextStyle status(MenuTextRole::Secondary);
                        draw->AddText({center.x+radius+menuCompactGap*scale,center.y-ImGui::GetTextLineHeight()*.5f},ink,angle);
                        draw->PopClipRect();
                    }
                    if(supportsTable && (tablePlaced || ImGui::GetDragDropPayload()))
                        drawTableControl(scale,available && hostForeground && !navigating && (!pending || tableReadPending()),
                                         p,end,min,tableDoc,tableFit,view);
                    const int gripCursor=resizeHandle?resizeHandle:gripHover;
                    if(gripCursor){canvasCursor=view.resizeCursor(gripCursor);navigationPointer=CanvasPointer::normal;}
                    if(canvasCursor!=ImGuiMouseCursor_None)ImGui::SetMouseCursor(canvasCursor);
                }
                ImGui::EndChild();
                if(showFind){
                    const auto separator=ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddLine(separator,{separator.x+centerWidth,separator.y},ImGui::GetColorU32(ImGuiCol_Border),menuControlBorder*scale);
                    ImGui::BeginChild("##canvas-find-bar",{centerWidth,findHeight},ImGuiChildFlags_None);
                    ImGui::BeginDisabled(!available || !hostForeground);drawFindBar(scale,wideFind);ImGui::EndDisabled();
                    ImGui::EndChild();
                }
                ImGui::EndGroup();ImGui::SameLine();
                if(tableBeside){tablePanel({tableWidth,bodyHeight});ImGui::SameLine();}
            }
            const bool canEdit=available && (!typeset || hostForeground);
            ImGui::BeginChild("##text-body",{0,bodyHeight},ImGuiChildFlags_None);
            const float stacked=showTable && !tableBeside?std::floor((bodyHeight-h-gap)*.45f):0.f;
            if(stacked>0)tablePanel({0,stacked});
            const float actionsHeight=(offersOriginalTextWrite()?2.f:1.f)*(h+gap);
            if(typeset)ImGui::BeginChild("##text-options",{0,std::max(h,bodyHeight-actionsHeight-(stacked>0?stacked+gap:0))},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);
            drawText(scale,canEdit,typeset);
            if(typeset){ImGui::EndChild();drawTypesetAction(scale,canEdit,true);}
            ImGui::EndChild();
        }
        ImGui::EndDisabled();
        if(typeset && viewDirty && ImGui::GetTime()-lastViewChange>=.25)saveViewSettings();
        if(!typeset && MenuControls::button("关闭",scale))send("hide");
        if(!typeset && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive()) {
            dragging=true;GetCursorPos(&dragPointer);
        }
        if((mode!="typeset" && (!available || pending)) || !ImGui::IsMouseDown(ImGuiMouseButton_Left))dragging=false;
        if(dragging && (typeset || !pending)) {
            POINT pointer{};GetCursorPos(&pointer);
            RECT own{},limit{};GetWindowRect(window,&own);
            if(windowBounds(limit)) {
                const auto at=dragPosition(own,limit,{pointer.x-dragPointer.x,pointer.y-dragPointer.y});
                SetWindowPos(window,nullptr,at.x,at.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
            dragPointer=pointer;
        }
        ImGui::EndChild();
    }
};
static MenuToolsPanel menuTools;
