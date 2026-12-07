#pragma once

#include "../EditorColorPicker.h"
#include "../MenuTextGroups.h"
#include "../TableClipboard.h"
#include "../FontSampleRaster.h"
#include "../FontSampleWork.h"
#include "../CanvasTransparency.h"
#include "../CanvasGlyphTarget.h"
#include "../CanvasViewTransform.h"
#include "../CanvasNavigationCursor.h"
#include "../TextStyleDraft.h"
#include <optional>
#include <limits>
#include <set>
#include <numeric>
#include <unordered_map>

// The host owns the shared draft and request lifetime across text and table tools.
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
    void rotateViewTo(float degrees);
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

    void captureTable();
    bool editorColor(const char* id,float* rgb,bool character=false,const char* mixed=nullptr){
        const EditorColorPicker::Target target{0,menuEpoch,revision,character?activeStyleRange(false):std::array<int,2>{}};
        return editorColors.draw(id,rgb,target,mixed);
    }
    void tableChanged();
    void finishTableColumnDrag();
    void tableCellChanged(size_t row,size_t column);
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
    static int groupCallback(ImGuiInputTextCallbackData* data);
    bool shapeGroup(GroupLayout& layout,std::array<int,2> range,float width,float em);
    std::string splitRule()const;
    ImRect splitCanvasBounds{};
    bool hasSplitFields()const;
    void replaceSplitFields(std::vector<std::array<int,2>> ranges);
    void applyPendingSplitFields();
    void replaceGroupText(size_t index,std::string_view text);
    void drawGroupFields(ImVec2 at,float width,float em,ImU32 ink,float scale,bool reference=false);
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

    bool listParagraphsManaged()const;
    void loadViewSettings(const Json& value);
    void changedView();
    void saveViewSettings(bool reset=false);

    static bool eastAsianParagraphProperty(std::string_view key);
    static bool paragraphProperty(std::string_view key);
    std::array<int,2> activeStyleRange(bool paragraph)const;

    static std::string displayStyle(std::string_view key,const Json& value);
    std::string currentStyle(const char* key)const;
    Json currentStyleOverride(const char* key)const;
    static Json parseDisplayedStyle(const std::string& key,const std::string& shown);
    Json captureStylePreset(bool paragraph)const;
    void drawStylePresets(float scale);
    void loadStyleRanges(const Json& profiles);
    void stageStyle(const char* key,Json value,bool remember=true);
    void refreshStyleEditor();
    std::array<int,2> selectedStyleBytes(int scope)const;
    Json styleChanges()const;
    void restoreList(const Json& value);
    int listMarker=0,listNumbering=0,indentCommand=0,selectionStart=0,selectionEnd=0,lastSelectionStart=0,lastSelectionEnd=0,cursorPos=0,draftBufferId=0;
    bool restoreDraftFocus=false;
    bool showCanvasSource=false;
    bool editingCanvasResult=false;
    int directTextTool=-1,textTab=0,replaceMode=0,caseMode=0,tidyMode=0,listMode=0,splitMode=0,splitLayout=0,draftGeneration=0,previewGeneration=0,resultCount=0;
    std::string pendingAction,writeProgress,planId,resultValue,resultPreview,resultKind;
    std::vector<int> resultDraftOrigins;
    std::vector<MenuControls::TextRange> textMatches;std::string matchSource;
    bool textDirty=false;double textChanged=0;
    static std::pair<int,int> pairSpan(std::string_view text,int at);
    void remapKerning();
    void remapStyleRange();
    void changedText(){if(directTextTool>=0){directTextTool=-1;textTab=0;}remapKerning();remapStyleRange();if(!scopedStyles)styleAnchor=draft;proofCurrent=false;proofAttempt.clear();sharpAttempt=sharpProofScale=1;++draftGeneration;planId.clear();resultValue.clear();resultPreview.clear();resultKind.clear();resultDraftOrigins.clear();textMatches.clear();matchSource.clear();error.clear();textDirty=true;textChanged=ImGui::GetTime();}
    void changedStyle(){
        styleBytes=selectedStyleBytes(styleScope);styleAnchor=draft;
        styleEndOfText=styleBytes[1]>int(styleAnchor.size());
        if(styleEndOfText)styleBytes[1]=int(styleAnchor.size());
        changedText();
    }
    void setDraft(const std::string& value){std::snprintf(draft,sizeof(draft),"%s",value.c_str());kerningEdits.clear();kerningFieldAt=-1;kerningFieldInvalid=false;++draftBufferId;indentCommand=selectionStart=selectionEnd=lastSelectionStart=lastSelectionEnd=cursorPos=0;restoreDraftFocus=false;changedText();}
    int draftUnits(int bytes)const{return bytes>0?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,draft,bytes,nullptr,0):0;}
    static std::vector<int> textUnitPositions(std::string_view value);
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
    std::string textStatus()const;
    Json textParams()const;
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
    void clearProof();
    bool loadPreview(const Json& result) {
        clearPreview();
        if(!result.value("available",false)){previewMessage=result.value("reason",std::string("没有可显示的内容"));return false;}
        const int w=result.value("width",0),h=result.value("height",0);
        if(w<1 || h<1 || w>128 || h>128 || !result.contains("pixels") || !result.at("pixels").is_array() || result.at("pixels").size()!=size_t(w*h*4))return false;
        std::vector<unsigned char> pixels;pixels.reserve(w*h*4);
        for(const auto& item:result.at("pixels")){if(!item.is_number_integer() || item.get<int64_t>()<0 || item.get<int64_t>()>255)return false;pixels.push_back(item.get<unsigned char>());}
        return loadPixels(w,h,pixels.data());
    }
    bool loadPixels(int w,int h,const void* pixels,ID3D11ShaderResourceView** proof=nullptr);
    static std::wstring wideText(std::string_view text);
    bool layoutLocalDraft(float width,float height,float em,bool processed=false,ImU32 bodyInk=0);
    using DraftRows=std::vector<FontSampleRaster::DraftLayout>;
    bool shapeDraftRange(std::string_view text,int start,const TextStyleDraft& styles,bool processed,
                         float width,float height,float em,ImU32 bodyInk,bool wrap,ID2D1RenderTarget& painter,DraftRows& rows);
    static int layoutByteAt(const DraftRows& rows,ImVec2 point,std::string_view text,int fallback,bool caret=true);
    int canvasByteAt(ImVec2 point,std::string_view text,bool caret=true)const;
    int canvasByteAt(ImVec2 point)const;
    // DirectWrite returns UTF-16 cluster positions. The backing input takes UTF-8 byte offsets.
    static std::array<int,2> canvasClickRange(std::string_view text,int at,int clicks);
    void beginCanvasSelection(ImVec2 point);
    static void drawGlyphs(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,
                           float width,float height,const std::vector<FontSampleRaster::DraftLayout>& layout,int skip=-1);
    void drawCanvasSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,bool focus,bool followCaret=false);
    static void drawLayoutSelection(ImDrawList& draw,const CanvasViewTransform& view,ImVec2 at,ImVec2 factor,ImU32 ink,
                                    bool focus,bool followCaret,const DraftRows& rows,float width,float clipHeight,
                                    UINT32 firstUnit,UINT32 lastUnit,UINT32 cursorUnit);
    bool loadProofPixels(BYTE* bytes,DWORD length,int width,int height,ID3D11ShaderResourceView** image);
    bool loadCanvas(const Json& value);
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
    void regroup();
    void loadFonts(const Json& rows);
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
    static int tableDimension(const char* field);
    static bool tableCellHasInk(const std::string& value);
    bool editTableCell(size_t row,size_t column,ImVec2 size,float inset,float em,ImU32 ink);
    void loadTableStyle(const Json& style);
    Json tableStyle()const;
    int tableVerticalAlign()const;
    void drawTableTypography(float scale);
    void drawTableSpacing(const char* title,int& uniform,bool& perSide,std::array<int,4>& sides,int defaultValue,float scale);
    std::array<float,9> tableEdges(float width)const;
    void selectTableCell(int index,bool edit);
    void cancelTableCellEdit();
    bool pasteTableBlock(std::string_view text);
    static ImVec2 tableDropPosition(ImVec2 pointer,ImVec2 origin,ImVec2 travel,float fit);
    bool tableReadPending()const;
    void drawTableInsertion(float scale);
    void changeTableStructure(bool rowAxis,int row,int column,int delta,bool after);
    bool drawTableStructure(bool rowAxis,int row,int col,float scale);
    void fitTableContent();
    void setTableSize(float width,float height);
    void drawTable(float scale);
    ImVec2 tableSize()const;
    void drawCanvasBackground(ImDrawList& draw,const std::array<ImVec2,4>& corners,int mode,bool showImage);
    bool tableHasPlacement()const;
    ImRect tableBackgroundBounds(ImVec2 top,ImVec2 localEnd,float fit)const;
    void drawTableCanvas(float scale,ImU32 pasteboard,bool available);
    ImRect tableControlBounds(ImVec2 top,ImVec2 document,float fit,float header)const;
    static std::array<float,4> fittedTableSides(const std::array<int,4>& sides,float width,float height,float fraction);
    static ImRect resizedTable(ImRect start,int grip,ImVec2 delta,ImVec2 limit,bool lockRatio);
    void drawTableControl(float scale,bool available,ImVec2 p,ImVec2 end,ImVec2 top,ImVec2 document,float fit,const CanvasViewTransform& view);
    void requestCanvas();
    bool draftInCanvas()const;
    bool editingOnCanvas()const;
    bool hasParagraphMetrics()const;
    std::vector<ImRect> draftContextAreas;
    bool ownsDraftContext(POINT screen)const;
    struct StyledTextClip {
        std::string text;
        TextStyleDraft::Runs styles;
        DWORD sequence;
    };
    static StyledTextClip& textClipboard();
    TextStyleDraft::Runs clipboardStyles(int first,int last,bool includeParagraphs=false)const;
    void applyClipboardStyles(const TextStyleDraft::Runs& runs,int at,int length,bool uniform);
    static std::array<int,2> clipboardSelection(int anchor,int end,int caret);
    template<class Draw>
    bool editDraftWidget(float scale,const Draw& drawInput,int group=-1);
    bool drawDraft(float height,float scale);
    void maybeProof(bool available,const std::string& key,Json args);
    std::string sourceFont()const;
    std::wstring chosenFontSample()const;
    void closeFontSamples();
    void drawFontSample(const std::string& id,const std::wstring& sample,ImVec2 at,ImVec2 end);
    void setFont(const std::string& id);
    void updateFontPreview(std::string candidate);
    void drawManualKerning(float scale);
    static float propertyValue(const char* entry,const char* inherited);
    enum class TypographyRegion { all, paragraph, character };
    void drawTypography(float scale,TypographyRegion region=TypographyRegion::all);
    bool canWriteTable(bool available)const;
    bool usesCanvasResult()const;
    bool showsCanvasResult()const;
    void continueTextResult(bool keepTool=false);
    void applyToTextFrame(int tool);
    void textFrameAction(int tool,const char* label,float scale);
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
    void drawFindBar(float scale,bool wide);
    void drawListStyle(float scale,bool unified);
    void drawText(float scale,bool available,bool pinnedAction=false);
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

#include "TypesetCanvas.h"
#include "TypesetInspector.h"
#include "TypesetSidebar.h"
#include "TablePanel.h"
