#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <imm.h>
#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <shellapi.h>
#include <array>
#include <string>
#include <string_view>
#include <cstdlib>
#include <map>
#include <thread>
#include <iostream>
#include <memory>
#include <algorithm>
#include <cmath>
#include <vector>
#include <functional>
#include <sstream>
#include <regex>
#include <fstream>
#include <filesystem>
#include <chrono>
#include "vendor/json/json.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include "MenuGlyphs.h"
#include "FigmaMenuIcons.h"
#include "StyledMenuIcons.h"
#include "MenuUiMetrics.h"
#include "GradientNavigation.h"
#include "InputContextTsf.h"
#include "CapsMenuKeys.h"
#include "MenuShadow.h"
static constexpr int pieRightInset=int(menuQuickGroupOffset+menuQuickGroupMaxCount*figmaDisplayIconWidth+menuShadow::extent);
static std::string uiFontSize="small";
static bool managerAppearance=false;
#include "MenuTypography.h"
static void requireText(const std::string& text);
#include "MenuControls.h"
#include "ActivityIndicator.h"

using Json=nlohmann::json;
#include "ManagerPanel.h"
#include "LegacyListGlyphs.h"
#include "DiagnosticHint.h"
#include "IsolationHintPanel.h"
#include "PreviewPendingHint.h"
static HWND window;
static void (*platformShowWindow)(ImGuiViewport*)=nullptr;
static void showPopupWindow(ImGuiViewport* viewport) {
    if (IsWindowVisible(window)) platformShowWindow(viewport);
}
static DWORD backendParent=0;
static ID3D11Device* device;
static ID3D11DeviceContext* context;
static std::string renderMode="cpu",activeRenderMode="",renderAdapter,benchmarkRenderMode="cpu";
static bool rendererDirty=false;
static bool benchmarkRenderCompletion=false,benchmarkMenuOnly=false;
static Json graphicsInfo(){return Json{{"requested",renderMode},{"active",activeRenderMode},{"adapter",renderAdapter}};}
static IDXGISwapChain* swapChain;
static HANDLE frameLatency=nullptr;
static bool frameGranted=false;
static IDCompositionDevice* composition;
static IDCompositionTarget* compositionTarget;
static IDCompositionVisual* compositionVisual;
static IDCompositionEffectGroup* compositionEffect;
static float compositionOpacity=-1,pieFrameOpacity=0;
static ID3D11RenderTargetView* target;
static bool running=true,opened=false,contextMode=false,focusSearch=false;
static bool allowed=false,capable=false,rightHide=false;
static std::string document="连接中…",notice;
static int renderedHit=-1,pendingHit=-1;
static bool stabilityInspection=false,stabilityObserveBusy=false;
static int lastVisibleVertices=0;
static bool taskBusy=false,taskFailed=false,taskHasResult=false;
static bool maskPreviewStarted=false,shapeDraftOnly=false;
static bool busyFeedback=false;
static bool retainTypesetOnCompletion=false;
static bool showingTextProof();
// Only a Caps menu explicitly opened while a task was running requests wakeup.
// Ordinary submitted-action feedback keeps its existing close behavior.
static bool busyMenuWake=false;
static bool hoverReturnConfirmed=false;
static ULONGLONG feedbackStarted=0;
static ULONGLONG completionStarted=0;
static ULONGLONG taskStarted=0;
static std::string taskName,taskError,taskRecovery;
static int taskQueueCount=0;
struct PreviewProgress {
    bool active=false;std::string stage,phase,operation;int done=0,total=0,frame=0;float displayed=0;
    ULONGLONG changedAt=0;
    void clear(){*this=PreviewProgress{};}
    void update(const Json& v){
        const auto next=v.value("stage",std::string());const int f=v.value("frame",0),n=v.value("total",0);
        if(stage!=next || frame!=f || total!=n)displayed=0;
        active=true;stage=next;phase=v.value("phase",std::string());operation=v.value("operation",std::string());frame=f;total=n;done=v.value("done",0);changedAt=GetTickCount64();
    }
    std::string label() const {
        std::string text=stage=="read"?"读取图层":stage=="write"?"写入调整":stage=="verify"?"核验图层":
            stage=="redraw"?"正在刷新画布":stage=="restore"?"正在恢复原值":stage=="restore-verify"?"核验恢复结果":
            stage=="restore-redraw"?"正在刷新恢复后的画布":stage=="cancel-wait"?"已请求取消 · 等待当前步骤返回":
            stage=="move"?"正在移动图层":stage=="latest"?"正在应用最新调整":stage=="commit"?"正在确认调整":stage=="ready"?"当前预览已更新":"正在准备预览";
        if(total>0)text+=" · "+std::to_string(done)+"/"+std::to_string(total);
        if(stage!="ready" && GetTickCount64()-changedAt>3000)text+=" · 等待 Photoshop";
        return operation.empty()?text:operation+" · "+text;
    }
    float advance(float dt){
        float actual=total>0?std::min(1.f,float(done)/total):0.f;
        displayed=std::min(actual,displayed+(actual-displayed)*std::min(1.f,dt/0.09f));return displayed;
    }
};
static PreviewProgress previewProgress;
static std::string taskStatus() {
    if(previewProgress.active && taskRecovery.empty())return previewProgress.label();
    if(maskPreviewStarted && !taskBusy)return "预览中：填充／描边／蒙版";
    if (!taskRecovery.empty()) return taskRecovery;
    if (taskBusy) return "执行中："+(taskName.empty()?std::string("Photoshop 操作"):taskName)+
        " · "+std::to_string((GetTickCount64()-taskStarted)/1000)+" 秒"+
        (taskQueueCount>0?" · 等待 "+std::to_string(taskQueueCount)+" 项":"");
    if(shapeDraftOnly)return "本地草稿 · 确认后生效（兼容模式）";
    if (taskHasResult && taskFailed && taskError.find("背景图层")!=std::string::npos)
        return "背景图层请先解锁，再设置标签";
    if (taskHasResult && taskFailed) return std::string("操作失败：")+
        (taskName.empty()?std::string("Photoshop 操作"):taskName);
    return "";
}
static void updateBusy(bool busy,bool queueReady=false,int queueCount=0) {
    if(stabilityInspection && !stabilityObserveBusy)busy=false;
    if (busy && !taskBusy) taskStarted=GetTickCount64();
    if (busy && window && IsWindowVisible(window) && !showingTextProof()) busyFeedback=true;
    if(!busy && taskBusy && taskHasResult && !taskFailed)completionStarted=GetTickCount64();
    taskBusy=busy;taskQueueCount=0;allowed=capable&&!busy;
}
static std::array<std::string,4> shortcuts={"CapsLock + A","CapsLock + C","CapsLock + W","CapsLock + S"};
static const char* actions[]={"select","color","moveToTop","moveToBottom"};
static const char* labels[]={"选择组内图层","橙色图层标签","移到顶部","移到底部"};
static const char* keywords[]={"select group layers","orange color tag","move top","move bottom"};
static char search[256]{};
static int selection=0;
static bool holdMode=false;
static bool holdFinished=false;
static bool completionReady() {
    return busyFeedback && !retainTypesetOnCompletion && !taskBusy && taskHasResult && !taskFailed && taskRecovery.empty() &&
        completionStarted && GetTickCount64()-completionStarted>=450;
}
static std::array<RECT,4> holdRows{};
static POINT holdOrigin{};
static bool holdMoved=false;
static ImVec2 pieCenter{};
static int pieAnchorX=-1;
static bool shapePanelRight=false;
static bool pieReady=false;
static bool pinned=false;
static LPARAM menuEpoch=0;
struct ShapeExpansion {
    LPARAM epoch=0;
    int entry=-1;
    RECT bounds{};
    bool left=false;
};
static ShapeExpansion shapeExpansion;
static ULONGLONG pieStarted=0;
static bool pieAnimating=false;
static bool frameDirty=true;
static ULONGLONG inputAnimationUntil=0;
// Presentation-only timing: never participates in hover hits or dispatch.
struct HoverTipState {
    int shown=-1,group=-1,pending=-1;
    ULONGLONG pendingSince=0,lastSeen=0;
    void reset() {*this=HoverTipState{};}
    int update(int action,int family,ULONGLONG now,bool inGap,bool enabled) {
        if(!enabled) {reset();return -1;}
        if(action<0) {
            pending=-1;
            if(inGap && shown>=0 && now-lastSeen<=90)return shown;
            reset();return -1;
        }
        if(group!=family) {reset();group=family;}
        lastSeen=now;
        if(action==shown) {pending=action;pendingSince=now;return shown;}
        if(pending!=action) {pending=action;pendingSince=now;}
        if(now-pendingSince>=ULONGLONG(shown<0?150:60))shown=action;
        return shown;
    }
};
static HoverTipState hoverTip;
// Continuous backdrop and crossfaded text; no widgets or hit rectangles.
struct TipVisual {
    bool ready=false;int family=-1;
    ImVec4 bounds{},from{},to{};
    std::string text,previous;
    ULONGLONG began=0;
    float blend=1;
    void reset() {*this=TipVisual{};}
    void sample(ULONGLONG now) {
        if(!ready)return;
        const float t=std::clamp(float(now-began)/120.f,0.f,1.f);
        blend=1.f-(1.f-t)*(1.f-t)*(1.f-t);
        bounds={from.x+(to.x-from.x)*blend,from.y+(to.y-from.y)*blend,
            from.z+(to.z-from.z)*blend,from.w+(to.w-from.w)*blend};
        if(t>=1)previous.clear();
    }
    void update(const std::string& next,ImVec4 target,int nextFamily,ULONGLONG now) {
        sample(now);
        if(!ready || family!=nextFamily) {
            ready=true;family=nextFamily;bounds=from=to=target;
            text=next;previous.clear();began=now>=120?now-120:0;blend=1;
        } else if(next!=text || target.x!=to.x || target.y!=to.y || target.z!=to.z || target.w!=to.w) {
            from=bounds;to=target;previous=text;text=next;began=now;blend=0;
        }
    }
};
static TipVisual tipVisual;


static float ringAngle=0;
static bool ringAngleReady=false;
static float followAngle(float current,float desired,float seconds) {
    constexpr float tau=6.28318530718f;
    return current+std::remainder(desired-current,tau)*(1.f-std::exp(-std::max(0.f,seconds)/.032f));
}
static float previewAnimationMs=-1;
static float pieAnimation(float elapsedMs,bool reduced=false) {
    return reduced?1.f:std::clamp(elapsedMs/60.f,0.f,1.f);
}
struct LabelColor {const char* id;const char* name;ImU32 color;ImU32 disabled=0;};
static const std::array<LabelColor,12> defaultLabelColors={{{"none","无颜色 / 清除标签",IM_COL32(105,109,117,255)},
    {"red","红色",IM_COL32(224,91,88,255)},{"orange","橙色",IM_COL32(229,151,63,255)},
    {"yellowColor","黄色",IM_COL32(226,201,83,255)},{"grain","绿色",IM_COL32(110,176,99,255)},
    {"blue","蓝色",IM_COL32(88,144,213,255)},{"violet","紫色",IM_COL32(169,125,207,255)},
    {"gray","灰色",IM_COL32(169,172,180,255)},
    {"seafoam","海沫色",IM_COL32(93,171,164,255)},{"indigo","靛蓝",IM_COL32(112,111,188,255)},
    {"magenta","洋红",IM_COL32(189,91,157,255)},{"fuchsia","紫红",IM_COL32(211,120,184,255)}}};
static auto labelColors=defaultLabelColors;
static bool applyLabelColors(const Json& values) {
    labelColors=defaultLabelColors;
    if(!values.is_array() || (values.size()!=8 && values.size()!=12))return false;
    auto next=defaultLabelColors;
    for(size_t i=0;i<values.size();++i) {
        const auto& value=values[i];
        if(!value.is_object() || !value.contains("id") || !value["id"].is_string() || value["id"]!=next[i].id)return false;
        for(const char* field:{"rgb","disabled_rgb"}) {
            if(!value.contains(field)){if(std::string(field)=="disabled_rgb")continue;return false;}
            const auto& rgb=value[field];
            if(!rgb.is_array() || rgb.size()!=3)return false;
            for(const auto& channel:rgb)if(!channel.is_number_integer() || channel.get<int64_t>()<0 || channel.get<int64_t>()>255)return false;
            auto color=IM_COL32(rgb[0].get<int>(),rgb[1].get<int>(),rgb[2].get<int>(),255);
            if(std::string(field)=="rgb")next[i].color=color;else next[i].disabled=color;
        }
    }
    labelColors=next;return true;
}
static std::array<RECT,12> labelRows{};
static int labelCount=8;
static int labelColumns(){return 4;}
static int labelRowCount(){return labelCount/labelColumns();}
static int supportedLabelCount(const Json& ps) {
    int host=0,hostMinor=0,major=0,minor=0,patch=0;
    std::sscanf(ps.value("photoshop_version",std::string()).c_str(),"%d.%d",&host,&hostMinor);
    std::sscanf(ps.value("uxp_version",std::string()).c_str(),"%d.%d.%d",&major,&minor,&patch);
    return (host>25 || host==25 && hostMinor>=2) && ps.value("uxp_ready",false) && ps.value("extended_label_colors",false) && (major>0 || minor>3 || minor==3 && patch>=79)?12:8;
}
static constexpr int recentActionBase=16;
struct RecentPreset {std::string id,name,size,detail;bool available=true;};
static std::vector<RecentPreset> recentPresets,shownPresets;
static std::vector<RECT> recentRows;
static std::vector<std::string> recentTips;
static RECT recentPanelBounds{};
static std::string recentMessage="等待读取最近预设";
static bool recentReady=false;

// Backend resolves editor identity outside the hook and sends it synchronously
// before showing the popup: 0 generic, 1 canvas, 2 layers, 3 text input, 4 Home.
static int panelKind=0;
// Home is authorized by the fresh Win32 workspace/context check at popup
// preparation. COM can reject status reads while New Document is closing;
// that cached connection result must not disable the native Ctrl+N entry.
static bool homepageCapable=true;
static bool layerAware=false,layerBackground=false,layerLocked=false,layerCrossParents=false;
static unsigned layerMask=15;
static int layerKind=0,layerCount=0;
static bool textSourceLayer=false;
static bool tableSourceLayer=false;
static unsigned quickMask=0;
static const std::array<const char*,7> quickActions={"layer.new","layer.solid","layer.group","adjustment.curves","adjustment.hueSaturation","adjustment.colorBalance","adjustment.blackWhite"};
static const std::array<const char*,7> quickLabels={"新建空白图层","新建纯色填充图层","选中图层打组","新建曲线调整图层","新建色相饱和度调整图层","新建色彩平衡调整图层","新建黑白调整图层"};
static std::array<RECT,7> quickRows{};
static std::array<RECT,11> capsRows{};
static const char* capsActions[]={"copyStyle","pasteStyle","editStyle","selectAbove","selectBelow","moveUp","moveDown","moveDocumentTop","moveDocumentBottom","convertSmartObjectsIndividually","convertSmartObject"};
static const char* capsKeys[]={"c","v","f","w","s","上移","下移","文档顶","文档底","多层智能对象","单层智能对象"};
static const char* capsLabels[]={"复制图层样式","粘贴图层样式","打开图层样式","单选上一个图层（Shift扩展多选）","单选下一个图层（Shift扩展多选）","上移一层","下移一层","移到文档顶部（移出当前组）","移到文档底部（移出当前组）","各自转为智能对象（一次撤销整批）","转换为一个智能对象（多选合并）"};
static bool capsReady=false;
static bool documentSortReady=false;
static bool individualSmartReady=false;
static bool layerSearchReady=false,textSplitReady=false,layerPreviewReady=false;
static RECT toolRow{},tableToolRow{},newTextToolRow{};
static constexpr int tableToolAction=102;
static constexpr int shapeToolFirst=72;
static constexpr std::array<const char*,5> shapeToolActions={"tool.rectangle","tool.ellipse","tool.triangle","tool.polygon","tool.line"};
static constexpr std::array<const char*,5> shapeToolLabels={"矩形工具","椭圆工具","三角形工具","多边形工具","直线工具"};
static std::array<RECT,shapeToolActions.size()> shapeToolRows{};
static constexpr int canvasPieRightInset=int(menuQuickGroupOffset+shapeToolRows.size()*figmaDisplayIconWidth+menuShadow::extent);
static bool shapeToolsReady=false;
static bool menuToolsVisible();
static int capsCount() {return panelKind==2?9:5;}
static int capsBottomCount() {return 5;}

static constexpr float quickGroupGap=4;
static float quickGroupY(bool lower);
static const char* rowAction(int i) {return panelKind==4?"document.new":actions[i];}
static const char* rowLabel(int i) {return panelKind==4?"新建文档":i==2?"置顶":i==3?"置底":i==0 && layerAware && layerKind!=3?"选择相邻图层":labels[i];}
static const char* rowShortcut(int i) {return panelKind==4?"Ctrl + N":shortcuts[i].c_str();}
static bool inputFocused=false;
static bool returnInputsIdle() {
    return !inputFocused && panelKind==2 && !maskPreviewStarted &&
        !(GetAsyncKeyState(VK_CAPITAL)&0x8000) && !(GetAsyncKeyState(VK_LBUTTON)&0x8000) &&
        !(GetAsyncKeyState(VK_RBUTTON)&0x8000) && !(GetAsyncKeyState(VK_MBUTTON)&0x8000);
}
static bool canExecute() {return !menuToolsVisible() && !maskPreviewStarted && (panelKind==4?homepageCapable && !taskBusy:allowed) && !busyFeedback && !inputFocused && panelKind!=3;}
static bool hasTextToolTarget(){return layerAware && (layerKind==4 || (layerKind==5 && textSourceLayer)) && layerCount==1;}
static const char* textToolLabel(){return layerKind==5?(tableSourceLayer?"编辑表格":"文字源"):"画布排版";}
static bool toolEnabled(int i) {return canExecute() && panelKind!=4 && (i==0?layerSearchReady:textSplitReady && hasTextToolTarget() && !layerLocked);}
static bool shapeToolsEnabled() {return panelKind==1 && shapeToolsReady && layerAware && layerCount && layerKind && canExecute();}
static bool capsEnabled(int i) {
    if(i==9 || i==10)return (i!=9 || layerCount>1) && (i==9 || !layerCrossParents) && individualSmartReady && capsReady && canExecute() && panelKind!=3 && panelKind!=4 && layerAware && layerCount && layerKind && !layerLocked && !layerBackground;
    if(i>=capsCount() || i>=7 && !documentSortReady)return false;
    if(!capsReady || !canExecute() || panelKind==4 || !layerAware || !layerCount || !layerKind)return false;
    if((i==0 || i==2) && layerCount!=1)return false;
    return !(i==1 || i==2 || i>=5) || (!layerLocked && !layerBackground && !layerCrossParents);
}

static bool rowEnabled(int i) {return !((panelKind==0 || panelKind==1) && i>=2) && canExecute() && (panelKind==4 || !layerAware || (layerMask & (1u<<i)));}
static bool quickEnabled(int i) {return layerAware && panelKind!=4 && canExecute() && (quickMask & (1u<<i));}
static std::string layerTitle() {
    const char* names[]={"图层识别待更新","背景图层","像素图层","图层组","文字图层","智能对象","形状／填充图层","调整图层","混合类型","其他图层"};
    std::string name=names[std::clamp(layerKind,0,9)];
    if(layerCount>1)name="多选 "+std::to_string(layerCount)+" · "+name;
    if(layerLocked)name+="（位置锁定）";
    return name;
}
static const char* panelTitle() {
    return panelKind==4?"Photoshop 首页":panelKind==1?"画布操作":panelKind==2?"图层操作":panelKind==3?"输入控件":"通用操作";
}
static bool rowVisible(int i) {return panelKind==4?i==0:panelKind!=3 && ((panelKind!=1 && panelKind!=0) || i<2);}
static float scale=1;
static std::string uiTheme="dark";
static bool shapeToolHit(int index,POINT point) {
    const auto& rect=shapeToolRows[index];
    return PtInRect(&rect,point) && (index==0 || point.x>=rect.left+scale) &&
        (index+1==int(shapeToolRows.size()) || point.x<rect.right-scale);
}
#include "PerceptualPicker.h"
#include "PaintHistoryPanel.h"
static std::string shapeHex(const Json& rgb);
static bool parseShapeHex(const std::string& text,Json& rgb);
static void copyShapeHex(const Json& rgb);
#include "GradientPanel.h"
#include "GradientCanvasPanel.h"
#include "GradientLayerTint.h"
#include "LayerMovePanel.h"
static bool gradientWindow=false;
static bool gradientLaunching=false;
static bool gradientOffered=false,gradientAwaitingPointer=false,gradientPointerWasOutside=false;
static bool gradientOfferFailed=false;
static GradientPanel gradientPanel;
static GradientCanvasPanel gradientCanvas;
static GradientLayerTint gradientLayerTint;
static COLORREF gradientLayerColor=CLR_INVALID;
static ULONGLONG gradientLayerVerifiedUntil=0;
static HWND gradientAnchor=nullptr;
static constexpr UINT_PTR gradientOwnerTimer=1;
static int gradientDockRegion=-1;
static bool gradientFramePresented=false;
static LPARAM gradientLoadingEpoch=0;
static bool gradientDockMoving=false,gradientDockMoved=false;
static POINT gradientDockOffset{};
static RECT gradientWorkArea(RECT clip){
    MONITORINFO monitor{sizeof(monitor)};
    if(GetMonitorInfoW(MonitorFromRect(&clip,MONITOR_DEFAULTTONEAREST),&monitor))return monitor.rcWork;
    return clip;
}
static void positionGradientDock(RECT& frame,POINT point,RECT work){
    const LONG x=std::clamp(point.x,work.left,std::max(work.left,work.right-(frame.right-frame.left)));
    const LONG y=std::clamp(point.y,work.top,std::max(work.top,work.bottom-(frame.bottom-frame.top)));
    OffsetRect(&frame,x-frame.left,y-frame.top);
}
static bool updateGradientDockRegion(bool hide){
    const int visible=hide?0:gradientLoadingEpoch?1:2;
    if(gradientDockRegion==visible)return true;
    RECT client{};
    if(!GetClientRect(window,&client))return false;
    const UINT dpi=std::lround(96*(gradientLoadingEpoch?ImGui_ImplWin32_GetDpiScaleForHwnd(window):gradientCanvas.view.dpi));
    const RECT bottom=hide?RECT{}:GradientPanel::dockTimeline(client,dpi,visible==1);
    HRGN region=CreateRectRgnIndirect(&bottom);
    if(!region)return false;
    if(visible==2){
        const RECT picker=GradientPanel::dockPicker(client,dpi);
        HRGN above=CreateRectRgnIndirect(&picker);
        const bool joined=above && CombineRgn(region,region,above,RGN_OR)!=ERROR;
        if(above)DeleteObject(above);
        if(!joined){DeleteObject(region);return false;}
    }
    if(!SetWindowRgn(window,region,TRUE)){DeleteObject(region);return false;}
    gradientDockRegion=visible;
    return true;
}
static int gradientViewSerial=0;
static ULONGLONG gradientRefreshAt=0;
static ULONGLONG gradientNavigationUntil=0;
static ULONGLONG gradientViewRetryUntil=0;
static constexpr ULONGLONG gradientViewRetryWindow=8000;
static bool gradientViewDirty=false;
static bool gradientGeometryCheck=false;
static bool gradientPassiveView=false;
static bool gradientFocusing=false;
static GradientNavigation::FocusRecovery gradientFocusRecovery;
static void stopGradientSample();
static void endGradientNavigation(){
    RemovePropW(window,GradientNavigation::ownerProperty);
    RemovePropW(window,GradientNavigation::imageProperty);
    RemovePropW(window,GradientNavigation::editorIdleProperty);
    gradientFocusRecovery={};
}
static void requestGradientView(bool refresh,bool tracking=false){
    if(gradientPanel.viewWaiting || gradientPanel.terminal)return;
    gradientRefreshAt=0;
    gradientPanel.viewWaiting=true;
    gradientPassiveView=refresh && !tracking && gradientPanel.overlay && !gradientViewDirty;
    std::cout<<Json{{"type","gradient.view"},{"serial",++gradientViewSerial},{"refresh",refresh},
        {"tracking",tracking},{"entering",!gradientPanel.overlay},
        {"focus_return",gradientPassiveView}}.dump()<<std::endl;
}
static void hideGradientEditor(){
    gradientLayerTint.hide();
    stopGradientSample();
    gradientCanvas.hide();
    gradientRefreshAt=gradientNavigationUntil=gradientViewRetryUntil=0;
    endGradientNavigation();
    ShowWindow(window,SW_HIDE);
}
static void cancelGradientEditor(){
    gradientPanel.finish(false);
    hideGradientEditor();
}
static void failGradientOverlay(const std::string& message){
    if(gradientPanel.terminal)return;
    gradientPanel.message=message;
    gradientLayerTint.hide();stopGradientSample();gradientCanvas.hide();endGradientNavigation();
    gradientRefreshAt=gradientNavigationUntil=gradientViewRetryUntil=0;
    gradientPanel.terminal=true;
    std::cout<<Json{{"type","gradient.unavailable"},{"message",message},{"draft",gradientPanel.draft}}.dump()<<std::endl;
}
static void startGradientOverlay(){
    gradientViewRetryUntil=GetTickCount64()+gradientViewRetryWindow;
    requestGradientView(gradientViewDirty);
}
static void invalidateGradientView(bool geometryOnly=false){
    if(gradientPanel.terminal || gradientPanel.phase=="error")return;
    stopGradientSample();
    gradientViewDirty=true;
    gradientGeometryCheck=geometryOnly;
    if(gradientPanel.overlay || gradientPanel.viewWaiting){
        if(gradientPanel.overlay){
            if(geometryOnly)gradientCanvas.suspendPointer();
            else gradientCanvas.hide();
            gradientPanel.gesture=GradientPanel::none;
            if(GetCapture()==window)ReleaseCapture();
            if(ImGui::GetCurrentContext())ImGui::ClearActiveID();
        }
        const auto now=GetTickCount64();
        gradientNavigationUntil=now+120;
        gradientViewRetryUntil=now+gradientViewRetryWindow;
        if(!gradientPanel.terminal && (!gradientRefreshAt || !geometryOnly))
            gradientRefreshAt=now+(geometryOnly?120:20);
    }
}
static void stackGradientWindows(HWND editor,HWND workspace,HWND visual,HWND hit,bool active){
    const auto externalAbove=[editor](HWND group){
        HWND above=GetWindow(group,GW_HWNDPREV);
        const auto topmost=GetWindowLongPtrW(group,GWL_EXSTYLE)&WS_EX_TOPMOST;
        while(above){
            if((GetWindowLongPtrW(above,GWL_EXSTYLE)&WS_EX_TOPMOST)!=topmost)return static_cast<HWND>(nullptr);
            if(IsWindowVisible(above) && !IsIconic(above) && GetAncestor(above,GA_ROOTOWNER)!=editor)break;
            above=GetWindow(above,GW_HWNDPREV);
        }
        return above;
    };
    const HWND above=externalAbove(workspace);
    const bool topmost=(GetWindowLongPtrW(workspace,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
    constexpr UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
    // Photoshop raises its document repeatedly while regaining focus. Keep the active
    // editor above ordinary windows but below existing topmost windows and dialogs.
    if(active && !topmost){
        RECT dock{},canvas{},overlap{};
        GetWindowRect(editor,&dock);if(visual)GetWindowRect(visual,&canvas);
        bool covered=false;
        for(HWND at=GetWindow(workspace,GW_HWNDPREV);at;at=GetWindow(at,GW_HWNDPREV)){
            RECT bounds{};
            if(GetAncestor(at,GA_ROOTOWNER)!=editor && IsWindowVisible(at) && !IsIconic(at) &&
               GetWindowRect(at,&bounds) && (IntersectRect(&overlap,&bounds,&dock) || IntersectRect(&overlap,&bounds,&canvas))){
                DWORD cloaked=0;DwmGetWindowAttribute(at,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
                if(cloaked)continue;
                covered=true;break;
            }
        }
        if(!covered){
            for(HWND member:{editor,visual,hit})
                if(member && IsWindowVisible(member) && !(GetWindowLongPtrW(member,GWL_EXSTYLE)&WS_EX_TOPMOST))
                    SetWindowPos(member,HWND_TOPMOST,0,0,0,0,flags);
            return;
        }
    }
    if(bool(GetWindowLongPtrW(editor,GWL_EXSTYLE)&WS_EX_TOPMOST)!=topmost)
        SetWindowPos(editor,topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,flags);
    // Keep the group above Photoshop and beneath the windows covering it.
    for(HWND member:{editor,visual,hit}){
        if(!member || !IsWindowVisible(member))continue;
        const bool memberTopmost=(GetWindowLongPtrW(member,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        if(memberTopmost==topmost && externalAbove(member)==above)continue;
        const HWND after=above?above:topmost?HWND_TOPMOST:memberTopmost?HWND_NOTOPMOST:HWND_TOP;
        SetWindowPos(member,after,0,0,0,0,flags);
    }
}
static struct GradientOwner {
    HWND hwnd=nullptr;
    HWND previousForeground=nullptr;
    HWND stackedWorkspace=nullptr,workspaceAbove=nullptr;
    RECT stackedWorkArea{},stackedWorkspaceBounds{},stackedDock{};
    unsigned stackedVisibility=0;
    bool stackedActive=false;
    HANDLE process=nullptr;
    HWINEVENTHOOK foregroundHook=nullptr;
    DWORD pid=0;
    bool hidden=false,closeRequested=false;
    ULONGLONG noForegroundSince=0;

    ~GradientOwner(){if(foregroundHook)UnhookWinEvent(foregroundHook);if(process)CloseHandle(process);}
    static void CALLBACK foregroundChanged(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD){
        if(window && gradientPanel.overlay && !gradientPanel.terminal)
            PostMessageW(window,WM_TIMER,gradientOwnerTimer,0);
    }
    bool bind(){
        if(!hwnd)return true;
        wchar_t name[32]{};
        if(!GetClassNameW(hwnd,name,32) || std::wstring_view(name)!=L"Photoshop")return false;
        GetWindowThreadProcessId(hwnd,&pid);
        if(!pid || !(process=OpenProcess(SYNCHRONIZE,FALSE,pid)))return false;
        foregroundHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,
            foregroundChanged,0,0,WINEVENT_OUTOFCONTEXT);
        return true; // The owner timer also reconciles foreground and stacking.
    }
    bool alive() const{
        DWORD current=0;GetWindowThreadProcessId(hwnd,&current);
        return current==pid && WaitForSingleObject(process,0)==WAIT_TIMEOUT;
    }
    bool usable() const{return !IsIconic(hwnd) && IsWindowVisible(hwnd);}
    bool foreground(HWND foreground) const{
        DWORD foregroundPid=0;GetWindowThreadProcessId(foreground,&foregroundPid);
        if(foregroundPid==GetCurrentProcessId())return true;
        if(foregroundPid!=pid)return false;
        const HWND top=GetAncestor(foreground,GA_ROOT);
        if(top==hwnd)return true;
        wchar_t name[32]{};
        GetClassNameW(top,name,32);
        const std::wstring_view kind(name);
        return (kind==L"OWL.DocumentWindow" || kind==L"OWL.Dock") && GetAncestor(top,GA_ROOTOWNER)==hwnd;
    }
    void update(HWND editor){
        const HWND front=GetForegroundWindow();
        const auto now=GetTickCount64();
        if(front!=previousForeground)frameDirty=true;
        if(!alive()){
            gradientLayerTint.hide();
            gradientCanvas.hide();
            if(IsWindowVisible(editor))ShowWindow(editor,SW_HIDE);
            if(!closeRequested && !gradientPanel.terminal){
                closeRequested=true;cancelGradientEditor();
            }
            return;
        }
        if(gradientLayerColor!=CLR_INVALID && now<gradientLayerVerifiedUntil && gradientPanel.overlay &&
           gradientPanel.editable() && !gradientFocusing &&
           usable() && foreground(front))
            gradientLayerTint.update(editor,hwnd,uiTheme,gradientLayerColor,gradientPanel.phase=="preview");
        else gradientLayerTint.hide();
        const bool workspaceVisible=usable(),active=foreground(front);
        // Windows can briefly report no foreground during activation. Suspend
        // hit testing immediately but let one owner timer elapse before hiding.
        if(!front && workspaceVisible && !hidden && gradientPanel.overlay && foreground(previousForeground)){
            if(!noForegroundSince)noForegroundSince=now;
            if(now-noForegroundSince<80){gradientCanvas.suspendPointer();return;}
        }else noForegroundSince=0;
        if(!workspaceVisible || gradientPanel.overlay && !active){
            if(!hidden){
                hidden=true;
                if(!workspaceVisible)invalidateGradientView();
                stopGradientSample();gradientPanel.compare(false);
                gradientCanvas.hide();
                if(IsWindowVisible(editor))ShowWindow(editor,SW_HIDE);
            }
            // The backend saves this draft before checking its foreground write guard.
            gradientPanel.flush();
        }else if(!gradientPanel.terminal){
            if(hidden){
                hidden=false;
                SetWindowPos(editor,nullptr,0,0,0,0,
                    SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER|SWP_SHOWWINDOW);
            }
            if(front!=previousForeground && foreground(front) && !foreground(previousForeground) &&
               gradientPanel.overlay && !gradientViewDirty && !gradientPanel.viewWaiting && !gradientRefreshAt){
                gradientViewRetryUntil=now+gradientViewRetryWindow;
                gradientRefreshAt=now+120;
            }
            if(!active){
                stopGradientSample();
                gradientCanvas.suspendPointer();
                if(front!=previousForeground)gradientPanel.flush(true);
            }
            {
                HWND workspace=gradientPanel.overlay?GetAncestor(gradientCanvas.view.canvas,GA_ROOT):hwnd;
                if(!workspace)workspace=hwnd;
                RECT workspaceBounds{},dock{};
                GetWindowRect(workspace,&workspaceBounds);GetWindowRect(editor,&dock);
                const RECT workArea=gradientWorkArea(workspaceBounds);
                const bool stackActive=gradientPanel.overlay && active && IsWindowEnabled(hwnd);
                const unsigned visibility=unsigned(IsWindowVisible(gradientCanvas.visual)!=0) |
                    (unsigned(IsWindowVisible(gradientCanvas.hit)!=0)<<1) | (unsigned(IsWindowVisible(editor)!=0)<<2);
                if(front!=previousForeground || stackedWorkspace!=workspace || stackedActive!=stackActive ||
                   stackedVisibility!=visibility || workspaceAbove!=GetWindow(workspace,GW_HWNDPREV) ||
                   !EqualRect(&stackedWorkArea,&workArea) || !EqualRect(&stackedWorkspaceBounds,&workspaceBounds) ||
                   !EqualRect(&stackedDock,&dock)){
                    stackGradientWindows(editor,workspace,gradientCanvas.visual,gradientCanvas.hit,stackActive);
                    stackedWorkspace=workspace;stackedActive=stackActive;stackedVisibility=visibility;
                    workspaceAbove=GetWindow(workspace,GW_HWNDPREV);
                    stackedWorkArea=workArea;stackedWorkspaceBounds=workspaceBounds;stackedDock=dock;
                }
            }
        }
        previousForeground=front;
        if(!hidden && gradientPanel.overlay){
            const bool current=gradientCanvas.view.current();
            if(gradientGeometryCheck && current){
                gradientGeometryCheck=gradientViewDirty=false;
                gradientRefreshAt=0;
                frameDirty=true;
            }else if(!gradientViewDirty && !current){
                invalidateGradientView(true);
            }
        }
        if(!hidden && !gradientFocusing && foreground(front) && gradientRefreshAt && now>=gradientRefreshAt && gradientPanel.editable() && !gradientPanel.viewWaiting){
            const bool tracking=gradientPanel.overlay && (now<gradientNavigationUntil || GradientNavigation::held() ||
                ((GetAsyncKeyState(VK_LBUTTON)|
                    GetAsyncKeyState(VK_MBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000));
            if(tracking && gradientPanel.phase!="preview"){
                gradientRefreshAt=now+80;return;
            }
            gradientGeometryCheck=false;
            requestGradientView(true,tracking);
            if(tracking)gradientRefreshAt=now+80;
        }
    }
} gradientOwner;
static bool capsDividerAt(int i,POINT point) {
    if(i>=9)return layerCount>1 && (i==9?point.y<capsRows[i].top+scale:point.y>=capsRows[i].bottom-scale);
    const int first=i>=9?9:i>=7?7:panelKind==2 && i>=5?5:0;
    const int last=i>=9?10:i>=7?8:panelKind==2 && i>=5?6:capsBottomCount()-1;
    return ((i>first || panelKind==2 && i==5) && point.x<capsRows[i].left+scale) ||
           (i<last && point.x>=capsRows[i].right-scale);
}

static bool fontDirty=false;
static ImFontGlyphRangesBuilder requiredGlyphs;

static unsigned fontBuilds=0;
static void requireText(const std::string& text) {
    const char* p=text.c_str();
    while (*p) {
        unsigned int c=0;int n=ImTextCharFromUtf8(&c,p,nullptr);
        if (n<=0) break;p+=n;
        if (c<=IM_UNICODE_CODEPOINT_MAX && !requiredGlyphs.GetBit(c)) {
            requiredGlyphs.AddChar(static_cast<ImWchar>(c));fontDirty=true;
        }
    }
}
static void theme();
static ImU32 tint(ImGuiCol role) {return ImGui::GetColorU32(role);}
static bool knownTheme(const std::string& value) {
    return value=="light" || value=="light-gray" || value=="dark-gray" || value=="dark";
}
static unsigned renderedFrames=0;
static std::wstring preview;
static std::string previewKind="menu";
static int previewRecentHover=-1;
static int previewQuickHover=-1,previewActionHover=-1,previewCapsHover=-1,previewShapeHover=-1;
static bool previewOwningEditor=false,previewOrdinary=false,previewExitEditor=false;
static float previewShapeHeight=0;
static bool previewLifecycle=false;
static bool previewLive=false;
static bool previewShape=false;
static std::string previewTool;
static int previewTextTab=0;
static std::string previewProgressStage;
static std::wstring shapeBenchmarkOutput;
static bool selfTest=false;
static std::vector<std::string> testedActions;
static Json testedMenuToolRequest;
static Json testedGradientOpen;
static size_t labelTestActionCount=0;
static ImVec2 bottomRow;
static void send(const char* action,const Json& params=Json()) {
    if(stabilityInspection)return;
    for(int i:{9,10})if(std::string(action)==capsActions[i] && !capsEnabled(i))return;
    if((panelKind==0 || panelKind==1) && (std::string(action)=="moveToTop" || std::string(action)=="moveToBottom" ||
                       std::string(action)=="moveUp" || std::string(action)=="moveDown" || std::string(action)=="moveDocumentTop" || std::string(action)=="moveDocumentBottom"))return;
    for(int i=0;i<7;++i)if(std::string(action)==quickActions[i] && !quickEnabled(i))return;
    for(const char* tool:shapeToolActions)if(std::string_view(action)==tool && !shapeToolsEnabled())return;
    if(layerAware && panelKind!=4) {
        int row=std::string(action).rfind("label.",0)==0?1:-1;
        for(int i=0;i<4;++i)if(std::string(action)==actions[i])row=i;
        if(row>=0 && !rowEnabled(row))return;
    }
    if (selfTest) {testedActions.emplace_back(action);if(!params.is_null())testedGradientOpen=params;return;}
    // The foreground menu grants its own backend permission to return focus
    // to PS when it hides. Do not loosen foreground restrictions globally.
    if (backendParent) AllowSetForegroundWindow(backendParent);
    Json event={{"type","action"},{"action",action},{"session",menuEpoch}};
    if(!params.is_null())event["params"]=params;
    std::cout<<event.dump()<<std::endl;
}
static std::string normalized(std::string value) {
    std::string result;
    for (unsigned char c:value) if (!isspace(c)) result+=static_cast<char>(tolower(c));
    return result;
}
static ImVec2 basicLabelExtent(int index);
static float basicTextOffset();
#include "ShapeColorEditor.h"
static void drawMenuRingBackground(ImDrawList* draw,ImVec2 center,float scale) {
    draw->AddCircle(center,15.5f*scale,tint(ImGuiCol_WindowBg),40,7*scale);
}
static void drawMenuRingDirection(ImDrawList* draw,ImVec2 center,float scale,POINT cursor,bool selected) {
    const float dx=float(cursor.x)-center.x,dy=float(cursor.y)-center.y;
    if(dx*dx+dy*dy<12*12*scale*scale)return;
    const float desired=atan2f(dy,dx);
    ringAngle=ringAngleReady?followAngle(ringAngle,desired,ImGui::GetIO().DeltaTime):desired;
    ringAngleReady=true;
    draw->PathArcTo(center,15.5f*scale,ringAngle-.785398f,ringAngle+.785398f,10);
    draw->PathStroke(tint(selected?ImGuiCol_CheckMark:ImGuiCol_PlotLines),0,7*scale);
}
static void drawMenuRingOutline(ImDrawList* draw,ImVec2 center,float scale) {
    const float radius=19*scale;
    menuShadow::draw(draw,{center.x-radius,center.y-radius},{center.x+radius,center.y+radius},radius,scale);
    draw->AddCircle(center,12*scale,tint(ImGuiCol_Border),40,scale);
    draw->AddCircle(center,radius,tint(ImGuiCol_Border),40,scale);
}
#include "ClipboardChoicePanel.h"
static ClipboardChoicePanel clipboardChoice;
#include "GlobalSettingsPanel.h"
static GlobalSettingsPanel globalSettings;
static void publishCapsMenuKeys(bool enabled) {
    static bool published=false;
    if(enabled==published)return;
    if(enabled)published=SetPropW(window,capsMenuKeysProperty,window)!=FALSE;
    else {RemovePropW(window,capsMenuKeysProperty);published=false;}
}
static void updateCapsMenuKeys() {
    publishCapsMenuKeys(!gradientWindow && holdMode && !holdFinished && !clipboardChoice.waiting && !clipboardChoice.active &&
        !globalSettings.visible && !shapeEyedropActive && !gradientLaunching && !shapeEditor.dirty &&
        !stabilityInspection && panelKind!=4 && canExecute() && GImGui &&
        !ImGui::IsAnyItemActive() && !GImGui->IO.WantTextInput && !GImGui->PlatformImeData.WantTextInput &&
        GImGui->OpenPopupStack.empty());
}
static void stopGradientSample(){
    if(!GradientNavigation::sampling(window))return;
    RemovePropW(window,GradientNavigation::sampleProperty);
    if(gradientPanel.message=="点击画布取色，Esc 取消")gradientPanel.message.clear();
}
static void sendMenuTool(const char* action,const Json& params) {
    if(stabilityInspection)return;
    if(selfTest){testedActions.emplace_back(action);if(std::strcmp(action,"menu.tools.request")==0)testedMenuToolRequest=params;return;}
    if(backendParent)AllowSetForegroundWindow(backendParent);
    std::cout<<Json{{"type","action"},{"action",action},{"session",menuEpoch},{"params",params}}.dump()<<std::endl;
}
#include "MenuToolsPanel.h"
static bool menuToolsVisible(){return menuTools.active || menuTools.opening;}
static bool showingTextProof(){return menuTools.active && menuTools.pending && menuTools.pendingAction=="text.proof";}
static bool matches(int i,const std::string& query) {
    std::string haystack=normalized(std::string(rowLabel(i))+" "+(panelKind==4?"新建 文档 new document create":keywords[i])+" "+rowShortcut(i));
    std::istringstream words(query);std::string word;
    while (words>>word) if (haystack.find(normalized(word))==std::string::npos) return false;
    return true;
}
#include "HostGraphics.h"

static void resetMenu() {
    hoverTip.reset();tipVisual.reset();
    busyFeedback=taskBusy;
    retainTypesetOnCompletion=false;
    feedbackStarted=0;
    renderedHit=pendingHit=-1;
    search[0]=0;selection=0;focusSearch=!contextMode;
    capsRows={};
    holdRows={};
    labelRows={};
    quickRows={};
    shapeToolRows={};
    toolRow={};tableToolRow={};newTextToolRow={};menuTools.reset();
    recentRows.clear();
    pieReady=false;
    if (ImGui::GetCurrentContext()) { ImGui::GetCurrentContext()->OpenPopupStack.clear(); }
}
static void closePopups() {
    hoverTip.reset();tipVisual.reset();
    if (!ImGui::GetCurrentContext()) return;
    ImGui::GetCurrentContext()->OpenPopupStack.clear();
    // Destroy only secondary viewports. Their handles must be recreated when
    // the same submenu is opened again; preserve the main Win32 backend data.
    auto& platform=ImGui::GetPlatformIO();
    for (int i=1;i<platform.Viewports.Size;++i) {
        ImGui::DestroyPlatformWindow(static_cast<ImGuiViewportP*>(platform.Viewports[i]));
    }
}
static void finishPlatformFrame() {
    // This is mandatory for EVERY ended frame, even if ShowWindow hid the
    // main HWND during Present. Skipping it asserts on the next NewFrame.
    ImGui::UpdatePlatformWindows();
    // Keep the preheated PS sizes alive under the upstream baked-font cache.
    for(auto* cached:menuFonts)if(cached)cached->GetFontBaked(cached->LegacySize);
    if (IsWindowVisible(window)) ImGui::RenderPlatformWindowsDefault();
    if (!IsWindowVisible(window)) closePopups();
}
#include "HostProtocol.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
static bool quickDividerAt(int i,POINT point) {
    return (i!=0 && i!=3 && point.x<quickRows[i].left+scale) ||
        (i!=2 && i!=6 && point.x>=quickRows[i].right-scale);
}
static int holdActionAt(POINT point) {
    if(menuToolsVisible() || globalSettings.visible || clipboardChoice.active)return -1;
    if (shapeEyedropActive || !holdMode || !pieReady || holdFinished || pieAnimating || (!canExecute() && !shapeEditor.ready())) return -1;
    float dx=point.x-pieCenter.x,dy=point.y-pieCenter.y;
    float ox=static_cast<float>(point.x-holdOrigin.x),oy=static_cast<float>(point.y-holdOrigin.y);
    // Edge clamping may put the invocation point on top of a swatch. Protect
    // an untouched press, but don't leave an invisible hole after a gesture.
    if (ox*ox+oy*oy>=12*12*scale*scale) holdMoved=true;
    if (dx*dx+dy*dy<12*12*scale*scale || (!pinned && !holdMoved)) return -1;
    RECT bounds{};GetWindowRect(window,&bounds);
    if (!PtInRect(&bounds,point)) return -1;
    if(shapeToolsEnabled() && !shapeExclusiveEditor()){
        for(int i=0;i<int(shapeToolRows.size());++i)if(PtInRect(&shapeToolRows[i],point))
            return shapeToolHit(i,point)?shapeToolFirst+i:-1;
    }
    if(panelKind==1 && canExecute() && PtInRect(&newTextToolRow,point))return 103;
    if(panelKind==1 && canExecute() && PtInRect(&tableToolRow,point))return tableToolAction;
    if(toolEnabled(1) && PtInRect(&toolRow,point))return 71;
    for(int i=0;i<int(capsRows.size());++i)if(capsEnabled(i) && PtInRect(&capsRows[i],point)){
        if(capsDividerAt(i,point))return -1;
        return 40+i;
    }
    if(canExecute() && !shapeEditor.dirty && PtInRect(&gradientPasteBounds,point))return 101;
    if(shapeEditor.ready() && shapeEditor.hit(point))return 100;
    for(int i=0;i<7;++i)if(quickEnabled(i) && PtInRect(&quickRows[i],point)) {
        if(quickDividerAt(i,point))return -1;
        return 32+i;
    }
    for (int i=0;i<labelCount;++i) if (!pieAnimating && rowVisible(1) && rowEnabled(1) && PtInRect(&labelRows[i],point)) return 4+i;
    if (panelKind==4 && recentReady && !pieAnimating) for (size_t i=0;i<recentRows.size();++i)
        if(shownPresets[i].available && PtInRect(&recentRows[i],point))return recentActionBase+static_cast<int>(i);
    for (int i=0;i<4;++i) if (rowVisible(i) && rowEnabled(i) && PtInRect(&holdRows[i],point)) {
        if(i==2 && point.x>=holdRows[2].right-scale || i==3 && (point.x<holdRows[3].left+scale || panelKind==2 && capsReady && layerAware && point.x>=holdRows[3].right-scale))return -1;
        return i==1?-1:i;
    }
    // Only visible cards/swatches commit. Blank radial sectors are neutral.
    return -1;
}
static void setHoldMode(bool enabled) {
    globalSettings.visible=globalSettings.pending=globalSettings.saved=false;
    gradientOffered=gradientLaunching=gradientOfferFailed=false;
    busyMenuWake=enabled && taskBusy && panelKind==2 && !inputFocused;
    holdMode=enabled;holdFinished=false;pinned=false;holdMoved=false;resetMenu();focusSearch=false;
    if(ImGui::GetCurrentContext())ImGui::ClearActiveID();
    pieStarted=0;pieAnimating=enabled;
    stopShapeEyedrop();
    ringAngleReady=false;shapeReturning=false;hoverReturnConfirmed=false;shapeHoverReady=false;shapeHoverBounds={};shapePanelOpen=shapeAutoExpanded=false;shapeModeBounds={};shapeModeRows={};
    shapeHoverEntry=shapeHoverMode=shapePressedEntry=-1;
    clipboardChoice={};
    shapeExpansion={};
    gradientPasteBounds={};
    shapeDirectHoverSince=0;
    shownPresets=recentPresets;
    // The compositor retains the last presented surface while hidden. Never
    // expose that old, fully expanded pie before the new zero-alpha frame.
    setOpacity(enabled || busyFeedback?0.f:1.f);
    if (enabled) GetCursorPos(&holdOrigin);
    updateCapsMenuKeys();
}
static void applyMenuOpenFlags(WPARAM wp,LPARAM lp) {
    pieAnchorX=static_cast<int>((wp>>40)&0xffff)-1;shapePanelRight=(wp&(1ull<<56))!=0;
    shapeDirectGradient=(wp&(1ull<<57))!=0;
    panelKind=(wp&32)?4:static_cast<int>(wp&3);inputFocused=(wp&4)!=0;
    layerAware=(wp&64)!=0;layerMask=(wp>>8)&15;layerKind=(wp>>12)&15;
    layerBackground=(wp&(1u<<16))!=0;layerCount=(wp>>17)&255;
    layerLocked=(wp&(1u<<25))!=0;layerCrossParents=(wp&(1u<<26))!=0;
    textSourceLayer=(wp&(1ull<<58))!=0;
    tableSourceLayer=textSourceLayer && (wp&(1ull<<60))!=0;
    quickMask=static_cast<unsigned>((wp>>32)&127);
    contextMode=(wp&8)!=0;menuEpoch=lp;setHoldMode((wp&16)!=0);
    if(wp&(1ull<<59)){
        clipboardChoice.waiting=true;
        shapeEditor.prepare(Json{{"available",false}});
        updateCapsMenuKeys();
    }
}
static void finishHold(POINT point,bool requireHighlight=false,const POINT* currentOverride=nullptr) {
    if (!holdMode || holdFinished || pinned) return;
    if(gradientLaunching || (gradientOffered && !shapeAutoExpanded)){pinned=true;return;}
    int chosen=holdActionAt(point);
    const int frozenHit=chosen;
    if (requireHighlight && chosen!=renderedHit) chosen=-1;
    POINT current=point;int currentHit=-1;
    if (requireHighlight) {
        bool sampled=currentOverride!=nullptr;
        if (sampled) current=*currentOverride;
        else sampled=GetCursorPos(&current)!=0;
        if (sampled) currentHit=holdActionAt(current);
        // A late position may veto a frozen release, never select a new item.
        // Moving out while the release travels through IPC cancels immediately.
        if (!sampled || currentHit!=chosen) chosen=-1;
    }
    if (requireHighlight && !selfTest) std::cout<<Json({{"type","selection"},{"session",menuEpoch},
        {"cursor",{point.x,point.y}},{"frozen_hit",frozenHit},{"current_cursor",{current.x,current.y}},
        {"current_hit",currentHit},{"highlight",renderedHit},{"chosen",chosen}}).dump()<<std::endl;
    if(shapeEyedropActive){stopShapeEyedrop();chosen=-1;}
    if(chosen==103){pinned=true;pieReady=false;menuTools.open("new-text");return;}
    if(chosen==tableToolAction){pinned=true;pieReady=false;menuTools.open("table");return;}
    if(chosen==71){pinned=true;pieReady=false;menuTools.open("typeset");return;}
    if(chosen==100){commitShapeDraft();holdFinished=true;pieReady=false;setOpacity(0.f);return;}
    holdFinished=true;pieReady=false;
    setOpacity(0.f);
    if(chosen==101)send("gradient.pasteLayers");
    else if(chosen>=shapeToolFirst && chosen<shapeToolFirst+int(shapeToolActions.size()))send(shapeToolActions[chosen-shapeToolFirst]);
    else if(chosen>=40 && chosen<40+int(capsRows.size()))send(capsActions[chosen-40]);
    else if (chosen>=32 && chosen<39)send(quickActions[chosen-32]);
    else if (chosen>=recentActionBase) send((std::string("document.recent.")+shownPresets.at(chosen-recentActionBase).id).c_str());
    else if (chosen>=4) send((std::string("label.")+labelColors[chosen-4].id).c_str());
    else send(chosen<0?"hide":rowAction(chosen));
}
#include "HostWindow.h"

#include "HostTheme.h"
#include "HostFonts.h"

#include "HostManagerWindow.h"

#include "CapsPieView.h"

// Long diagnostic loops must service the same queue as the normal renderer.
static bool pumpMessages() {
    MSG msg;
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
        TranslateMessage(&msg);DispatchMessageW(&msg);
        if(msg.message==WM_QUIT)running=false;
    }
    return running;
}
static bool waitMessages(DWORD milliseconds) {
    const auto until=GetTickCount64()+milliseconds;
    while(pumpMessages()) {
        const auto now=GetTickCount64();if(now>=until)return true;
        if(MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(until-now),QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED)
            throw std::runtime_error("Diagnostic message wait failed");
    }
    return false;
}
static void benchmarkShapeEditor(const Json& fixture) {
    if(shapeBenchmarkOutput.empty())return;
    Json report={{"scope",benchmarkRenderCompletion?"warm CPU build/submission plus DX11 EVENT completion (includes queue/driver/query wait); no Present/vsync or physical key latency":"warm native CPU frame build + DX11 command submission; no Present/vsync, physical key latency or PS IPC"},{"graphics",graphicsInfo()},{"samples_per_case",200},{"font","large"},{"dpi_scale",scale},{"cases",Json::array()}};
    ID3D11Query* completion=nullptr;
    if(benchmarkRenderCompletion){D3D11_QUERY_DESC desc={D3D11_QUERY_EVENT,0};if(FAILED(device->CreateQuery(&desc,&completion)))throw std::runtime_error("Unable to create render completion query");}
    const auto releaseQuery=[](ID3D11Query* p){if(p)p->Release();};
    std::unique_ptr<ID3D11Query,decltype(releaseQuery)> queryOwner(completion,releaseQuery);
    auto& io=ImGui::GetIO();uiFontSize="large";io.FontDefault=menuFont(MenuTextRole::Body);layerAware=true;layerKind=6;layerCount=1;layerMask=15;quickMask=127;panelKind=2;capsReady=documentSortReady=true;
    const auto actionsBefore=testedActions.size();
    std::cout<<Json{{"type","benchmark.started"},{"hwnd",reinterpret_cast<uintptr_t>(window)}}.dump()<<std::endl;
    for(const char* themeName:{"light","light-gray","dark-gray","dark"}){
        if(benchmarkMenuOnly && std::string(themeName)!="light-gray")continue;
        uiTheme=themeName;theme();
        for(const char* kind:{"plain","solid","gradient","pattern"}){
            if(benchmarkMenuOnly && std::string(kind)!="plain")continue;
            shapeEditor.prepare(fixture);setHoldMode(true);shapePanelOpen=true;
            if(std::string(kind)=="plain")shapeEditor.available=false;
            else if(std::string(kind)=="gradient")shapeEditor.mode(1);
            else if(std::string(kind)=="pattern")shapeEditor.mode(2);
            std::vector<double> values,completed;int vertices=0,commands=0;
            for(int frame=0;frame<221;++frame){
                if(!pumpMessages() || frame==20 && !waitMessages(250))return;
                ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();io.DeltaTime=1.f/60;
                const auto start=std::chrono::steady_clock::now();
                ImGui::NewFrame();
            if (!io.Fonts->IsBuilt()) throw std::runtime_error("Font atlas unavailable after core NewFrame");
            drawMenu();ImGui::Render();
            lastVisibleVertices=ImGui::GetDrawData()->TotalVtxCount;
                context->OMSetRenderTargets(1,&target,nullptr);const float clear[]={0,0,0,0};context->ClearRenderTargetView(target,clear);
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
                const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                if(completion){
                    context->End(completion);context->Flush();HRESULT done;
                    while((done=context->GetData(completion,nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){
                        if(std::chrono::steady_clock::now()-start>std::chrono::seconds(2))throw std::runtime_error("Render completion timed out");
                        if(!pumpMessages())return;
                        SwitchToThread();
                    }
                    if(FAILED(done))throw std::runtime_error("Render device failed during completion benchmark");
                    if(frame>=21)completed.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                }
                vertices=ImGui::GetDrawData()->TotalVtxCount;commands=0;for(auto* list:ImGui::GetDrawData()->CmdLists)commands+=list->CmdBuffer.Size;finishPlatformFrame();
                if(frame>=21)values.push_back(elapsed);
                if(frame==0 || frame==20)report["render_transitions"].push_back({{"theme",themeName},{"kind",kind},{"phase",frame==0?"initial-render":"idle-250ms-render"},{"samples",Json::array({elapsed})}});
            }
            const auto raw=values,rawCompleted=completed;
            std::sort(values.begin(),values.end());
            report["cases"].push_back({{"theme",themeName},{"kind",kind},{"phase","warm-render"},{"samples",raw},{"maximum_ms",values.back()},{"median_ms",values[100]},{"p95_ms",values[189]},{"vertices",vertices},{"draw_commands",commands}});
            if(completion){std::sort(completed.begin(),completed.end());report["cases"].back()["completion_median_ms"]=completed[100];report["cases"].back()["completion_p95_ms"]=completed[189];report["cases"].back()["completion_maximum_ms"]=completed.back();report["cases"].back()["completion_samples"]=rawCompleted;}
        }
    }
    report["shadow_enabled"]=menuShadow::enabled;
    if(testedActions.size()!=actionsBefore)throw std::runtime_error("Rendering benchmark submitted an operation");
    std::ofstream output{std::filesystem::path(shapeBenchmarkOutput)};output<<report.dump(2);
}
static void screenshot(const std::wstring& path) {
    ID3D11Texture2D *buffer=nullptr,*staging=nullptr;
    // Capture the texture actually bound for this frame. A flip-chain buffer
    // queried separately can expose a different alias from the rendered RTV.
    ID3D11Resource* rendered=nullptr;
    if(target)target->GetResource(&rendered);
    HRESULT sourceResult=rendered?rendered->QueryInterface(IID_PPV_ARGS(&buffer)):E_FAIL;
    if(rendered)rendered->Release();
    if (FAILED(sourceResult)) throw std::runtime_error("Preview render texture unavailable");
    D3D11_TEXTURE2D_DESC desc;buffer->GetDesc(&desc);
    // Re-render the completed draw data into a dedicated non-flip texture.
    // Flip-chain aliases can return partially updated contents during capture;
    // this preview-only pass does not change the production display path.
    D3D11_TEXTURE2D_DESC captureDesc=desc;
    captureDesc.Usage=D3D11_USAGE_DEFAULT;captureDesc.BindFlags=D3D11_BIND_RENDER_TARGET;
    captureDesc.CPUAccessFlags=0;captureDesc.MiscFlags=0;
    ID3D11Texture2D* capture=nullptr;ID3D11RenderTargetView* captureTarget=nullptr;
    HRESULT captureResult=device->CreateTexture2D(&captureDesc,nullptr,&capture);
    if(SUCCEEDED(captureResult))captureResult=device->CreateRenderTargetView(capture,nullptr,&captureTarget);
    if(FAILED(captureResult)) {if(capture)capture->Release();buffer->Release();throw std::runtime_error("Preview offscreen target failed");}
    const float transparent[]={0,0,0,0};
    context->OMSetRenderTargets(1,&captureTarget,nullptr);
    context->ClearRenderTargetView(captureTarget,transparent);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    context->OMSetRenderTargets(1,&target,nullptr);
    captureTarget->Release();buffer->Release();buffer=capture;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
    HRESULT result=device->CreateTexture2D(&desc,nullptr,&staging);
    if (FAILED(result)) {buffer->Release();throw std::runtime_error("Preview staging failed");}
    context->CopyResource(staging,buffer);buffer->Release();D3D11_MAPPED_SUBRESOURCE pixels;
    if (FAILED(context->Map(staging,0,D3D11_MAP_READ,0,&pixels))) {staging->Release();throw std::runtime_error("Preview read failed");}
    IWICImagingFactory* factory=nullptr;IWICStream* stream=nullptr;IWICBitmapEncoder* encoder=nullptr;IWICBitmapFrameEncode* frame=nullptr;
    result=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result)) result=factory->CreateStream(&stream);
    if (SUCCEEDED(result)) result=stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE);
    if (SUCCEEDED(result)) result=factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder);
    if (SUCCEEDED(result)) result=encoder->Initialize(stream,WICBitmapEncoderNoCache);
    if (SUCCEEDED(result)) result=encoder->CreateNewFrame(&frame,nullptr);
    if (SUCCEEDED(result)) result=frame->Initialize(nullptr);
    if (SUCCEEDED(result)) result=frame->SetSize(desc.Width,desc.Height);
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppRGBA;
    if (SUCCEEDED(result)) result=frame->SetPixelFormat(&format);
    std::vector<BYTE> converted;
    UINT stride=pixels.RowPitch;BYTE* data=static_cast<BYTE*>(pixels.pData);
    if (SUCCEEDED(result)) {
        stride=desc.Width*4;converted.resize(stride*desc.Height);
        for (UINT y=0;y<desc.Height;++y) for (UINT x=0;x<desc.Width;++x) {
            BYTE* source=data+y*pixels.RowPitch+x*4;BYTE* output=converted.data()+y*stride+x*4;
            bool bgra=IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA);
            // DComposition buffers are premultiplied BGRA; PNG stores straight alpha.
            const int alpha=source[3];
            auto straight=[&](int channel)->BYTE {return alpha?BYTE(std::min(255,(int(source[channel])*255+alpha/2)/alpha)):0;};
            output[0]=straight(bgra?0:2);output[1]=straight(1);output[2]=straight(bgra?2:0);
            output[3]=BYTE(alpha);
        }
        data=converted.data();
    } else if (SUCCEEDED(result) && !IsEqualGUID(format,GUID_WICPixelFormat32bppRGBA)) result=E_FAIL;
    if (SUCCEEDED(result)) result=frame->WritePixels(desc.Height,stride,stride*desc.Height,data);
    if (SUCCEEDED(result)) result=frame->Commit();
    if (SUCCEEDED(result)) result=encoder->Commit();
    if (frame) frame->Release();if (encoder) encoder->Release();if (stream) stream->Release();if (factory) factory->Release();
    context->Unmap(staging,0);staging->Release();
    if (FAILED(result)) throw std::runtime_error("Preview PNG encoding failed");
}
static void readEvents() {
    try {
        std::string line;
        while (std::getline(std::cin,line)) {
            auto event=std::make_unique<Json>(Json::parse(line));
            if (!PostMessageW(window,WM_APP,0,reinterpret_cast<LPARAM>(event.get()))) break;
            event.release();
        }
    } catch (...) {}
    PostMessageW(window,gradientWindow?WM_APP+32:WM_CLOSE,0,0);
}
// This test exits before creating a window, taking capture or connecting to Photoshop.
static bool editorColorSelfTest() {
    using Picker=EditorColorPicker;
    using RGB=Picker::RGB;
    const RGB known{0xa0,0x05,0xff};
    char canonical[8]{};
    Picker::format(canonical,known);
    if(std::string(canonical)!="#A005FF" || Picker::parse(canonical)!=known || Picker::parse("a005ff")!=known)return false;
    for(const auto* invalid:{"", "#000", " #123456", "#12345G", "1234567", "-12345"})
        if(Picker::parse(invalid))return false;

    Picker picker;
    for(int i=0;i<9;++i)picker.remember(RGB{i,0,0});
    if(picker.recentCount!=8 || picker.recent.front()[0]!=8 || picker.recent.back()[0]!=1)return false;
    picker.remember(RGB{3,0,0});
    const std::array<int,8> expected{3,8,7,6,5,4,2,1};
    for(int i=0;i<8;++i)if(picker.recent[i][0]!=expected[i])return false;
    const Picker::Target source{1,2,"rev1",{4,8}};
    auto staged=[&](){picker.sampleTarget=source;picker.sampled=known;picker.sampleFrame=5;};
    staged();
    auto other=source;other.id=2;
    if(picker.takeSample(other,true,6) || picker.takeSample(source,true,6)!=known || picker.takeSample(source,true,6))return false;
    for(int change=0;change<3;++change){
        auto updated=source;
        if(change==0)++updated.epoch;
        if(change==1)updated.revision="rev2";
        if(change==2)++updated.range[1];
        staged();
        if(picker.takeSample(updated,true,6) || picker.takeSample(source,true,6))return false;
    }
    staged();if(picker.takeSample(source,false,6) || picker.takeSample(source,true,6))return false;
    staged();if(picker.takeSample(source,true,7))return false;
    staged();picker.discard();
    return !picker.takeSample(source,true,6) && picker.recentCount==8;
}
#include "HostInteractionSelfTest.h"
#include "HostFrames.h"

int main() {
    // Report CRT assertions to overlay.log rather than a blocking OS dialog.
    _set_error_mode(_OUT_TO_STDERR);
    int argc;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv && argc==2 && std::wstring(argv[1])==L"--self-test-editor-color"){
        LocalFree(argv);
        return editorColorSelfTest()?0:1;
    }
    if(argv && argc==2 && std::wstring_view(argv[1])==L"--legacy-list-glyphs"){
        LocalFree(argv);
        const HRESULT apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(FAILED(apartment))return 2;
        const int code=LegacyListGlyphs::run();
        CoUninitialize();return code;
    }
    std::wstring iconPath;DWORD parent=0;POINT testOrigin{100,100};bool managerWindow=false;
    for (int i=1;i<argc;++i) {
        std::wstring arg=argv[i];
        if (arg==L"--gradient-window") gradientWindow=true;
        else if (arg==L"--manager-window") managerWindow=true;
        else if(i+1<argc && arg==L"--paint-history")PaintHistory::path=argv[++i];
        else if (i+1<argc && arg==L"--gradient-anchor") gradientAnchor=reinterpret_cast<HWND>(std::stoull(argv[++i]));
        else if (i+1<argc && arg==L"--gradient-owner") gradientOwner.hwnd=reinterpret_cast<HWND>(std::stoull(argv[++i]));
        else if (arg==L"--preview-lifecycle") previewLifecycle=true;
        else if (arg==L"--preview-live") previewLive=true;
        else if (arg==L"--self-test") selfTest=true;
        else if (i+2<argc && arg==L"--self-test-origin") {
            testOrigin.x=std::stol(argv[++i]);testOrigin.y=std::stol(argv[++i]);
        }
        else if (arg==L"--benchmark-menu-only") benchmarkMenuOnly=true;
        else if (arg==L"--benchmark-no-menu-shadow") menuShadow::enabled=false;
        else if (arg==L"--benchmark-render-completion") benchmarkRenderCompletion=true;
        else if (i+1<argc && arg==L"--render-mode") {
            std::wstring value=argv[++i];std::string mode(value.begin(),value.end());
            if(mode=="auto" || mode=="gpu" || mode=="cpu")renderMode=benchmarkRenderMode=mode;
        }
        else if (i+1<argc && arg==L"--benchmark-shape-output") {shapeBenchmarkOutput=argv[++i];selfTest=true;}
        else if (i+1<argc && arg==L"--preview-output") preview=argv[++i];
        else if (i+1<argc && arg==L"--preview-kind") {
            std::wstring kind=argv[++i];previewKind=kind==L"context"?"context":kind==L"hold"?"hold":kind==L"busy"?"busy":"menu";
        }
        else if(i+1<argc && arg==L"--preview-text-tab") {std::wstring value=argv[++i];previewTextTab=value==L"replace"?1:value==L"tidy"?2:value==L"split"?3:value==L"list"?4:0;}
        else if(i+1<argc && arg==L"--preview-tool") {std::wstring value=argv[++i];if(value==L"search" || value==L"split")previewTool=std::string(value.begin(),value.end());}
        else if (i+1<argc && arg==L"--preview-theme") {
            std::wstring value=argv[++i];std::string name(value.begin(),value.end());
            if (knownTheme(name)) uiTheme=name;
        }
        else if (i+1<argc && arg==L"--preview-animation-ms") previewAnimationMs=std::stof(argv[++i]);
        else if (i+1<argc && arg==L"--preview-recent-hover") previewRecentHover=std::stoi(argv[++i]);
        else if (i+1<argc && arg==L"--preview-action-hover") previewActionHover=std::stoi(argv[++i]);
        else if (i+1<argc && arg==L"--preview-caps-hover") previewCapsHover=std::stoi(argv[++i]);
        else if (i+1<argc && arg==L"--preview-quick-hover") previewQuickHover=std::stoi(argv[++i]);
        else if (i+1<argc && arg==L"--preview-progress") previewProgressStage=std::filesystem::path(argv[++i]).u8string();
        else if (i+1<argc && arg==L"--preview-shape-hover") previewShapeHover=std::stoi(argv[++i]);
        else if (arg==L"--preview-owning-editor") previewOwningEditor=true;
        else if (arg==L"--preview-ordinary") previewOrdinary=true;
        else if (arg==L"--preview-exit-editor") previewExitEditor=true;
        else if (i+1<argc && arg==L"--preview-shape-height") previewShapeHeight=std::clamp(std::stof(argv[++i]),440.f,620.f);
        else if (i+1<argc && arg==L"--preview-shape") {
            std::ifstream source(std::filesystem::path(argv[++i]));Json data;source>>data;
            shapeEditor.prepare(data);previewShape=true;previewKind="hold";
            layerAware=true;layerKind=6;layerCount=shapeEditor.batchMask?shapeEditor.batchCount:1;layerMask=15;quickMask=127;panelKind=2;
        }
        else if (i+1<argc && arg==L"--preview-layer-context") {
            std::ifstream source(std::filesystem::path(argv[++i]));Json data;source>>data;
            if(data.contains("photoshop"))labelCount=supportedLabelCount(data.at("photoshop"));
            if(data.contains("label_colors"))applyLabelColors(data["label_colors"]);
            capsReady=data.value("caps_ready",false);
            individualSmartReady=data.value("individual_smart_ready",false);
            layerSearchReady=textSplitReady=data.value("tools_ready",false);
            shapeToolsReady=data.value("shape_tools_ready",false);
            layerAware=true;layerMask=data.value("mask",0);
            quickMask=data.value("quick_mask",0);
            const std::string kind=data.value("kind","unknown");
            const char* names[]={"unknown","background","pixel","group","text","smart","shape-fill","adjustment","mixed","other"};
            layerKind=0;for(int n=0;n<10;++n)if(kind==names[n])layerKind=n;
            layerCount=int(data.value("layer_ids",Json::array()).size());
            layerBackground=data.value("background",false);layerLocked=data.value("locked",false);
            layerCrossParents=!data.value("same_parent",true);
        }
        else if (i+1<argc && arg==L"--preview-font-size") {
            std::wstring value=argv[++i];
            if (value==L"small" || value==L"medium" || value==L"large") uiFontSize=std::string(value.begin(),value.end());
        }
        else if (i+1<argc && arg==L"--preview-panel") {
            std::wstring kind=argv[++i];panelKind=kind==L"canvas"?1:kind==L"layers"?2:kind==L"text"?3:kind==L"home"?4:0;
        }
        else if (i+1<argc && arg==L"--preview-recents") {
            std::ifstream source(std::filesystem::path(argv[++i]));Json data;source>>data;
            for(const auto& item:data.at("items")) {
                recentPresets.push_back({item.at("id"),item.at("name"),item.at("size"),item.at("detail")});
                requireText(recentPresets.back().name);requireText(recentPresets.back().size);requireText(recentPresets.back().detail);
            }
            recentReady=true;
        }
        else if (i+1<argc && arg==L"--icon") iconPath=argv[++i];
        else if (i+1<argc && arg==L"--parent") parent=std::stoul(argv[++i]);
    }
    LocalFree(argv);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    backendParent=parent;
    managerAppearance=managerWindow;
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc{sizeof(WNDCLASSEXW)};wc.style=CS_CLASSDC;
    wc.lpfnWndProc=managerWindow?managerWindowProcedure:procedure;wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=managerWindow?L"151500pxMenuManagerImGui":gradientWindow?L"PhotoshopGradientImGui":L"PhotoshopMenuImGui";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    HICON iconHandle=iconPath.empty()?nullptr:static_cast<HICON>(LoadImageW(nullptr,iconPath.c_str(),IMAGE_ICON,32,32,LR_LOADFROMFILE));
    wc.hIcon=wc.hIconSm=iconHandle;RegisterClassExW(&wc);
    contextMode=previewKind=="context";
    RECT bounds={100,100,100+(contextMode?260:360),100+(contextMode?240:300)};
    if(managerWindow){
        if(gradientWindow || selfTest || !preview.empty() || !parent)return 2;
        managerParent=OpenProcess(SYNCHRONIZE,FALSE,parent);
        if(!managerParent || WaitForSingleObject(managerParent,0)!=WAIT_TIMEOUT)return 2;
        POINT cursor{};GetCursorPos(&cursor);
        const auto monitor=MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(monitor,&info))return 2;
        const float dpi=ImGui_ImplWin32_GetDpiScaleForMonitor(monitor);
        const auto& work=info.rcWork;
        const LONG width=std::min<LONG>(work.right-work.left,LONG(760*dpi));
        const LONG height=std::min<LONG>(work.bottom-work.top,LONG(520*dpi));
        const LONG x=work.left+(work.right-work.left-width)/2,y=work.top+(work.bottom-work.top-height)/2;
        bounds={x,y,x+width,y+height};
    }else if(gradientWindow){
        if(!gradientOwner.bind()){std::cerr<<"Photoshop gradient owner unavailable\n";return 1;}
        POINT cursor{};GetCursorPos(&cursor);
        const auto monitor=gradientAnchor?MonitorFromWindow(gradientAnchor,MONITOR_DEFAULTTONEAREST):MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(monitor,&info))return 1;
        bounds=gradientWindowBounds(info.rcWork,UINT(std::lround(96*ImGui_ImplWin32_GetDpiScaleForMonitor(monitor))));
    }
    window=CreateWindowExW(managerWindow?WS_EX_APPWINDOW|WS_EX_NOREDIRECTIONBITMAP:gradientWindow?gradientExStyle:WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP,
        wc.lpszClassName,managerWindow?L"":gradientWindow?L"151500px-menu — 渐变编辑":preview.empty()?L"151500px-menu - Actions":L"151500px-menu - Preview",
        managerWindow?WS_OVERLAPPEDWINDOW:gradientWindow?gradientStyle:WS_POPUP,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,nullptr,nullptr,wc.hInstance,nullptr);
    if(window && gradientWindow){
        const COLORREF border=DWMWA_COLOR_NONE;
        const DWM_WINDOW_CORNER_PREFERENCE corners=DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(window,DWMWA_BORDER_COLOR,&border,sizeof(border));
        DwmSetWindowAttribute(window,DWMWA_WINDOW_CORNER_PREFERENCE,&corners,sizeof(corners));
        SetWindowPos(window,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    if (!window || !createDevice(window)) {std::cerr<<"DirectX 11 initialization failed\n";return 1;}
    IMGUI_CHECKVERSION();ImGui::CreateContext();auto& io=ImGui::GetIO();
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    if(!managerWindow)io.ConfigFlags|=ImGuiConfigFlags_ViewportsEnable;
    io.IniFilename=nullptr;io.LogFilename=nullptr;
    // Photoshop owns its tool cursor. The visible overlay must never replace
    // the desktop cursor during renderer frames/status updates. Our window
    // class supplies its arrow on ordinary client WM_SETCURSOR messages.
    // The standalone typeset editor handles its resize cursor inside its HWND.
    io.ConfigFlags|=ImGuiConfigFlags_NoMouseCursorChange;
    updateMenuIconContent(window);scale=ImGui_ImplWin32_GetDpiScaleForHwnd(window);theme();
    if (!preview.empty() || selfTest) SetWindowPos(window,nullptr,testOrigin.x,testOrigin.y,
        static_cast<int>((previewShape?920:contextMode?260:360)*scale),static_cast<int>((previewShape?menuShapeWindowHeight:contextMode?240:300)*scale),SWP_NOZORDER|SWP_NOACTIVATE);
    io.ConfigViewportsNoTaskBarIcon=true;
    HostFontAtlas fontAtlas(io);
    auto loadFont=[&fontAtlas]{fontAtlas.load();};
    ImGui_ImplWin32_Init(window);ImGui_ImplDX11_Init(device,context);
    loadFont();
    if(managerWindow){
        const int result=prepareRendererResources()?runManagerWindow(parent,loadFont):1;
        if(IsWindow(window))DestroyWindow(window);
        ImGui_ImplDX11_Shutdown();ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();
        releaseDevice();CloseHandle(managerParent);if(iconHandle)DestroyIcon(iconHandle);
        UnregisterClassW(wc.lpszClassName,wc.hInstance);CoUninitialize();
        return result;
    }
    platformShowWindow=ImGui::GetPlatformIO().Platform_ShowWindow;
    ImGui::GetPlatformIO().Platform_ShowWindow=showPopupWindow;
    if (!prepareRendererResources()) {
        std::cerr<<"Unable to initialize menu renderer resources\n";return 1;
    }
    if (preview.empty() && !selfTest) {
        std::cout<<Json({{"type","ready"},{"hwnd",reinterpret_cast<uintptr_t>(window)},{"pid",GetCurrentProcessId()},{"graphics",graphicsInfo()},{"pie_right_inset",pieRightInset},{"canvas_pie_right_inset",canvasPieRightInset}}).dump()<<std::endl;
        std::thread(readEvents).detach();
        if (parent) std::thread([parent]{HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,parent);if (process){WaitForSingleObject(process,INFINITE);CloseHandle(process);}PostMessageW(window,gradientWindow?WM_APP+32:WM_CLOSE,0,0);}).detach();
    } else {
        allowed=true;document="示例文档.psd";
        if (selfTest) {
            const auto focusPacket=[](uint32_t epoch,DWORD expires){return LPARAM((uint64_t(epoch)<<32)|expires);};
            const HWND menu=reinterpret_cast<HWND>(1),other=reinterpret_cast<HWND>(2);
            const auto packet=focusPacket(7,1500);
            if(!cutMoveFocusCurrent(packet,7,1000,menu,menu,false,false) ||
               cutMoveFocusCurrent(packet,7,1000,menu,other,false,false) ||
               cutMoveFocusCurrent(packet,7,1000,menu,menu,true,false) ||
               cutMoveFocusCurrent(packet,7,1000,menu,menu,false,true) ||
               cutMoveFocusCurrent(packet,8,1000,menu,menu,false,false) ||
               cutMoveFocusCurrent(packet,7,1500,menu,menu,false,false))
                throw std::runtime_error("Cut move restored an expired, visible, editing or foreign popup");
            if(!focusRequestCurrent(focusPacket(7,1500),7,1000) || !focusRequestCurrent(focusPacket(7,1001),7,1000) ||
               !focusRequestCurrent(focusPacket(7,32),7,0xfffffff0) || focusRequestCurrent(focusPacket(7,1000),7,1000) ||
               focusRequestCurrent(focusPacket(7,999),7,1000) || focusRequestCurrent(focusPacket(7,1501),7,1000) ||
               focusRequestCurrent(focusPacket(7,1500),8,1000) || focusRequestCurrent(0,7,1000))
                throw std::runtime_error("Focus request epoch/expiry/wrap validation failed");
            if(!menuShadow::texture)throw std::runtime_error("Prewarmed shadow atlas missing");
            for(double radius:{double(figmaCornerRadius),19.}){
                if(menuShadow::alpha(0,0,radius) || menuShadow::alpha(0,radius+1+menuShadow::extent,radius) || !menuShadow::alpha(0,radius+2,radius))
                    throw std::runtime_error("Shadow atlas lost transparent centre, fade or lower shadow");
                auto previous=menuShadow::alpha(0,radius+2,radius);
                for(double d=2.125;d<=1+menuShadow::extent;d+=.125){
                    const auto next=menuShadow::alpha(0,radius+d,radius);
                    if(next>previous || previous-next>2)throw std::runtime_error("Shadow profile contains contour bands");
                    previous=next;
                }
            }
            DiagnosticHint::selfTest();
            for(int themeIndex=0;themeIndex<4;++themeIndex) {
                Json palette=Json::array();
                for(const auto& color:defaultLabelColors)
                    palette.push_back({{"id",color.id},{"rgb",{11+themeIndex,31+themeIndex,51}},
                                       {"disabled_rgb",{41+themeIndex,61+themeIndex,81}}});
                if(!applyLabelColors(palette) || labelColors[1].color!=IM_COL32(11+themeIndex,31+themeIndex,51,255) ||
                   labelColors[1].disabled!=IM_COL32(41+themeIndex,61+themeIndex,81,255))
                    throw std::runtime_error("Host theme label colors lost normal/disabled state");
                palette[1]["rgb"][0]=256;
                if(applyLabelColors(palette) || labelColors[0].color!=defaultLabelColors[0].color)
                    throw std::runtime_error("Invalid host label colors partly applied");
                palette[1]["id"]=1;
                if(applyLabelColors(palette))throw std::runtime_error("Invalid label identity accepted");
            }
            applyLabelColors(Json());
            std::cout<<"Host label palette passed: four themes, normal/disabled, enum order and atomic invalid fallback\n";
            for(const char* name:{"light","light-gray","dark-gray","dark"}) {
                uiTheme=name;theme();PreviewPendingHint::selfTest(name);
            }
            SetWindowPos(window,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            SetCapture(window);
            if(GetCapture()!=window)throw std::runtime_error("Capture-close regression did not acquire test capture");
            ShowWindow(window,SW_HIDE);
            if(GetCapture()==window)throw std::runtime_error("Hidden menu retained mouse capture");
            if (!(io.ConfigFlags&ImGuiConfigFlags_NoMouseCursorChange))
                throw std::runtime_error("Menu renderer must preserve the Photoshop tool cursor");
            for (int kind=0;kind<5;++kind) for (int input=0;input<2;++input) {
                procedure(window,WM_APP+17,(kind==4?32:kind)|(input<<2)|16,73);
                if (panelKind!=kind || inputFocused!=bool(input) || !holdMode || contextMode || menuEpoch!=73)
                    throw std::runtime_error("Atomic pie preparation lost context/input/session");
            }
            auto openPacket=[&](const Json& value){
                auto bytes=value.dump();
                COPYDATASTRUCT packet{0x4d4f504e,static_cast<DWORD>(bytes.size()+1),bytes.data()};
                return SendMessageW(window,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&packet));
            };
            Json menuOpen={{"epoch",74},{"flags",uint64_t(16|2|4)|(uint64_t(250)<<40)},
                           {"origin",{-120,640}},{"shape",{{"available",false}}}};
            if(!openPacket(menuOpen) || menuEpoch!=74 || panelKind!=2 || !inputFocused || !holdMode ||
               holdOrigin.x!=-120 || holdOrigin.y!=640 || pieAnchorX!=249 || clipboardChoice.waiting)
                throw std::runtime_error("Packaged open lost origin, context, input or layout");
            menuOpen["flags"]=0;
            if(openPacket(menuOpen) || !holdMode || menuEpoch!=74)
                throw std::runtime_error("Duplicate packaged open changed the active menu");
            menuOpen["epoch"]=75;menuOpen["flags"]=16;menuOpen["origin"][0]=UINT64_MAX;
            if(openPacket(menuOpen) || menuEpoch!=74 || holdOrigin.x!=-120)
                throw std::runtime_error("Out-of-range origin changed the active menu");
            if(!openPacket(Json{{"epoch",75},{"flags",(1ull<<59)|16}}) || !clipboardChoice.waiting ||
               menuEpoch!=75 || !holdMode || inputFocused)
                throw std::runtime_error("Clipboard-only open retained a stale context");
            // Start with a stale fully opaque surface, as on a repeated tap.
            // Each prepare/show must stay transparent until its new animation.
            for (int cycle=0;cycle<100;++cycle) {
                setOpacity(1.f);
                procedure(window,WM_APP+17,16,cycle);
                if (compositionOpacity!=0.f) throw std::runtime_error("Pie prepare exposed previous frame");
                procedure(window,WM_SHOWWINDOW,TRUE,0);
                if (compositionOpacity!=0.f) throw std::runtime_error("Pie show exposed previous frame");
                procedure(window,WM_SHOWWINDOW,FALSE,0);
                if (compositionOpacity!=0.f || !holdFinished)
                    throw std::runtime_error("Pie hide retained visible content");
            }
            procedure(window,WM_APP+17,8,74);
            if (holdMode || !contextMode || inputFocused || panelKind || menuEpoch!=74)
                throw std::runtime_error("Atomic regular preparation retained pie state");
            procedure(window,WM_APP+17,0,0);
            // Capabilities share the existing prepare message, keeping slots fixed.
            procedure(window,WM_APP+17,16|2|64|(1u<<8)|(1u<<12)|(1u<<16)|(1u<<17),75);
            if(!layerAware || layerKind!=1 || !rowEnabled(0) || rowEnabled(1) || rowEnabled(2) || rowEnabled(3) || !rowVisible(3))
                throw std::runtime_error("Background capabilities removed slots or enabled writes");
            auto disabledCount=testedActions.size();send("label.red");send("moveToTop");
            if(testedActions.size()!=disabledCount)throw std::runtime_error("Disabled layer action dispatched");
            procedure(window,WM_APP+17,16|2|64|(15u<<8)|(4u<<12)|(1u<<17),76);
            if(layerTitle()!="文字图层" || !rowEnabled(1) || !rowEnabled(3) || std::string(rowLabel(0))!="选择相邻图层")
                throw std::runtime_error("Text type/common capabilities lost");
            procedure(window,WM_APP+17,16|2|64,77);
            if(rowEnabled(0) || rowEnabled(1) || rowEnabled(2) || rowEnabled(3))
                throw std::runtime_error("Unknown layer metadata enabled actions");
            procedure(window,WM_APP+17,16|32|64,78);
            if(!rowEnabled(0))throw std::runtime_error("Layer metadata disabled Home New");
            procedure(window,WM_APP+17,0,0);
            if (pieAnimation(0)!=0 || pieAnimation(30)!=.5f || pieAnimation(60)!=1 || pieAnimation(120)!=1 || pieAnimation(0,true)!=1)
                throw std::runtime_error("Blender pie animation timing failed");
            const float savedScale=scale;const float padding=ImGui::GetStyle().WindowPadding.x;
            const struct { const char* name; int fill; } themeCases[]={
                {"dark",83},{"dark-gray",184},{"light-gray",240},{"light",50},
            };
            for (const auto& preset:themeCases) {
                const char* name=preset.name;
                Json testSettings={{"enabled",true},{"shortcuts",Json::object()}};
                accept({{"type","status"},{"data",{{"photoshop",{{"ui_theme",name}}},{"settings",testSettings}}}});
                const auto& c=ImGui::GetStyle().Colors;
                const auto expected=IM_COL32(preset.fill,preset.fill,preset.fill,255);
                for(const ImGuiCol role:{ImGuiCol_WindowBg,ImGuiCol_PopupBg,ImGuiCol_Button}) {
                    if(ImGui::ColorConvertFloat4ToU32(c[role])!=expected)
                        throw std::runtime_error("Menu panel and button fills must match the next Photoshop swatch");
                }
                auto luminance=[](const ImVec4& color) {
                    auto linear=[](float channel){return channel<=.04045f?channel/12.92f:powf((channel+.055f)/1.055f,2.4f);};
                    return .2126f*linear(color.x)+.7152f*linear(color.y)+.0722f*linear(color.z);
                };
                auto contrast=[&](const ImVec4& foreground,const ImVec4& background) {
                    float a=luminance(foreground),b=luminance(background);
                    return (std::max(a,b)+.05f)/(std::min(a,b)+.05f);
                };
                if(contrast(c[ImGuiCol_Text],c[ImGuiCol_Header])<4.5f ||
                   contrast(c[ImGuiCol_Text],c[ImGuiCol_HeaderActive])<4.5f ||
                   contrast(c[ImGuiCol_Text],c[ImGuiCol_ButtonActive])<4.5f ||
                   contrast(c[ImGuiCol_Text],c[ImGuiCol_WindowBg])<4.5f ||
                   contrast(c[ImGuiCol_Text],c[ImGuiCol_HeaderHovered])<4.5f ||
                   contrast(c[ImGuiCol_PlotLines],c[ImGuiCol_Button])<4.5f)
                    throw std::runtime_error("Theme preset text contrast failed");
                for(const ImGuiCol fill:{MenuControls::primaryFill,MenuControls::primaryHover,MenuControls::primaryActive})
                    if(contrast(c[MenuControls::primaryText],c[fill])<4.5f)
                        throw std::runtime_error("Primary button contrast failed");
                if(contrast(c[MenuControls::warningText],c[ImGuiCol_WindowBg])<4.5f ||
                   ImGui::GetStyle().ScrollbarSize!=std::floor(menuScrollbarSize*scale))
                    throw std::runtime_error("Warning contrast or scrollbar DPI metric failed");
                const bool light=uiTheme=="dark-gray" || uiTheme=="light-gray";
                if (uiTheme!=name || (c[ImGuiCol_Text].x<c[ImGuiCol_WindowBg].x)!=light ||
                    scale!=savedScale || ImGui::GetStyle().WindowPadding.x!=padding)
                    throw std::runtime_error("Theme update lost contrast or accumulated DPI scale");
            }
            Json settings={{"enabled",true},{"shortcuts",Json::object()}};
            settings["shortcuts"]={{"select","capslock+a"},{"color","capslock+c"},{"moveToTop","capslock+w"},{"moveToBottom","capslock+s"}};
            accept({{"type","status"},{"data",{{"photoshop",{{"connected",true},{"document","test.psd"}}},{"settings",settings}}}});
            accept({{"type","status"},{"data",{{"photoshop",{{"busy",true}}},{"settings",settings}}}});
            accept({{"type","operation"},{"busy",false}});
            resetMenu();
            if (!canExecute()) throw std::runtime_error("Menu readiness lost after busy status");
            accept({{"type","operation"},{"busy",true},{"action","select"}});
            auto started=taskStarted;resetMenu();
            accept({{"type","status"},{"data",{{"photoshop",{{"busy",true}}},{"settings",settings}}}});
            { PreviewProgress progress;progress.update({{"stage","write"},{"done",12},{"total",32},{"frame",1}});
              for(int n=0;n<40;n++){float x=progress.advance(.016f);if(x<0 || x>12.f/32)throw std::runtime_error("Progress invented unverified work");}
              if(progress.displayed<.37f)throw std::runtime_error("Progress failed to approach evidence");
              progress.update({{"stage","verify"},{"done",0},{"total",32},{"frame",1}});
              if(progress.displayed!=0)throw std::runtime_error("Progress phase was not reset");
              progress.update({{"stage","restore"},{"done",0},{"total",0},{"frame",1}});
              if(progress.label().find("恢复")==std::string::npos)throw std::runtime_error("Missing restoration status");
              accept({{"type","preview.progress"},{"epoch",menuEpoch+1},{"stage","write"}});
              if(previewProgress.active)throw std::runtime_error("Stale menu progress accepted"); }
            if (canExecute() || taskStarted!=started || taskStatus().find("选择组内图层")==std::string::npos)
                throw std::runtime_error("Running task status lost on reopen/status refresh");
            accept({{"type","operation"},{"busy",true},{"queue_ready",true},{"queue_count",2}});
            if (canExecute())
                throw std::runtime_error("Busy actions accepted despite deterministic policy");
            accept({{"type","operation"},{"busy",true},{"queue_ready",false},{"queue_count",0}});
            if (canExecute()) throw std::runtime_error("Unknown target bypassed busy protection");
            accept({{"type","notice"},{"scope","operation"},{"ok",false},{"message","Operation timed out"}});
            if (taskStatus().find("执行中")==std::string::npos)
                throw std::runtime_error("Timeout must not imply COM task stopped");
            accept({{"type","operation"},{"busy",false}});resetMenu();
            if (taskStatus().find("失败")==std::string::npos || notice.empty())
                throw std::runtime_error("Failure status lost after reopening");
            accept({{"type","operation"},{"busy",true},{"action","select"}});
            accept({{"type","notice"},{"scope","operation"},{"ok",true},{"message","Completed"}});
            accept({{"type","operation"},{"busy",false}});resetMenu();
            if (!canExecute() || !taskStatus().empty() || !taskHasResult || taskFailed)
                throw std::runtime_error("Completion state failed");
            notice.clear();taskFailed=false;taskHasResult=false;
            accept({{"type","notice"},{"scope","interaction"},{"ok",false},{"message","Focus changed"}});
            if (taskStatus().find("失败")!=std::string::npos || taskHasResult)
                throw std::runtime_error("Menu interaction error must not become a task failure");
            accept({{"type","operation"},{"busy",true},{"action","label.gray"}});
            accept({{"type","notice"},{"scope","operation"},{"ok",false},{"message","Verification failed"}});
            accept({{"type","operation"},{"busy",false}});resetMenu();
            if (taskStatus().find("操作失败：灰色标签")==std::string::npos)
                throw std::runtime_error("Historical failure must identify its action");
            auto previousResult=taskStatus();
            accept({{"type","notice"},{"scope","interaction"},{"ok",false},{"message","Menu cancelled"}});
            if (taskStatus()!=previousResult) throw std::runtime_error("Interaction overwrote task result");
            accept({{"type","notice"},{"scope","operation"},{"ok",false},{"message","背景图层不支持颜色标签"}});
            if (taskStatus().find("请先解锁")==std::string::npos)
                throw std::runtime_error("Background rejection must have an actionable menu message");
            previousResult=taskStatus();
            accept({{"type","notice"},{"scope","interaction"},{"ok",false},{"message","Menu cancelled"}});
            if (taskStatus()!=previousResult) throw std::runtime_error("Background rejection overwritten by cancel");
            notice.clear();taskFailed=false;taskHasResult=false;
            panelKind=1;if (!rowVisible(0) || rowVisible(2)) throw std::runtime_error("Canvas panel routing failed");
            panelKind=3;if (rowVisible(0)) throw std::runtime_error("Text panel routing failed");
            panelKind=2;if (!rowVisible(3)) throw std::runtime_error("Layer panel routing failed");
            panelKind=2;
            {
                const auto p=menuSplitPreview("猫😀\r第二\r末","1,2,3");
                if(!p.error.empty() || p.breaks!=Json({4,7,8}) || p.count!=3 || p.text.find("猫😀")==std::string::npos)
                    throw std::runtime_error("Caps text split lost UTF-16 offsets");
                const auto blank=menuSplitPreview("A\r\rB\r","1,2,3,4");
                if(!blank.error.empty() || blank.count!=2 || blank.breaks!=Json({2,3,5}))throw std::runtime_error("Caps split blank-line preservation failed");
                for(const char* invalid:{"", "1,3", "1,2,", "2,3", "1-4", "1,1,2", "999999999999999999999"})
                    if(menuSplitPreview("a\rb\rc",invalid).error.empty())throw std::runtime_error("Invalid Caps split grouping accepted");
                const auto comma=menuSplitPreview("a\rb\rc","1-2，3");
                if(!comma.error.empty() || comma.breaks!=Json({4,5}) || comma.count!=2)throw std::runtime_error("Caps split merged lines failed");
                std::string many="a";for(int i=1;i<200;++i)many+="\ra";
                const auto bounded=menuSplitPreview(many,menuDefaultGroups(many));
                if(!bounded.error.empty() || bounded.count>64)throw std::runtime_error("Caps split default exceeded group limit");
                const std::string words="甲乙，Test_12!\nA😀B";
                auto pick=[&](int at,int clicks){
                    const auto range=MenuToolsPanel::canvasClickRange(words,at,clicks);
                    return words.substr(range[0],range[1]-range[0]);
                };
                if(pick(3,2)!="甲乙" || pick(6,2)!="，" || pick(12,2)!="Test_12" ||
                   pick(19,2)!="😀" || pick(12,3)!="甲乙，Test_12!" || pick(19,3)!="A😀B")
                    throw std::runtime_error("Canvas word and paragraph selection failed");
                const auto nested=menuIndentLines("甲\n乙😀\n丙",4,15,15,1);
                if(!nested.error.empty() || nested.text!="甲\n\t乙😀\n\t丙" || nested.start!=5 || nested.end!=17)
                    throw std::runtime_error("List indentation lost selected UTF-8 lines or selection");
                const auto reduced=menuIndentLines(nested.text,nested.end,nested.start,nested.start,-1);
                if(reduced.text!="甲\n乙😀\n丙")throw std::runtime_error("Reverse list selection did not outdent the same lines");
                const auto boundary=menuIndentLines("a\nb\nc",0,4,4,1);
                if(boundary.text!="\ta\n\tb\nc")throw std::runtime_error("List indentation included the unselected next line");
                const auto maximum=menuIndentLines("a\n\t\t\t\t\tb",0,8,8,1);
                if(maximum.error.empty() || maximum.text!="a\n\t\t\t\t\tb")throw std::runtime_error("List depth limit partly changed selected text");
            }
            if (!matches(2,"CapsLock+w") || !matches(0,"组内") || !matches(1,"orange color") || matches(3,"top") || matches(0,"missing"))
                throw std::runtime_error("Search self-test failed");
        }
        if (previewLifecycle) {
            ShowWindow(window,SW_MINIMIZE);ShowWindow(window,SW_HIDE);
            for (int i=0;i<3;++i) {ShowWindow(window,SW_RESTORE);ShowWindow(window,SW_HIDE);}
        }
    if (!selfTest && !gradientWindow) {ShowWindow(window,preview.empty()?SW_SHOWNORMAL:SW_SHOWNOACTIVATE);UpdateWindow(window);}
        resetMenu();
        if (previewKind=="hold" || previewKind=="busy") {
            SetWindowPos(window,nullptr,testOrigin.x,testOrigin.y,static_cast<int>((!previewTool.empty()?(previewTool=="search"?432:632):previewShape?920:panelKind==4?820:620)*scale),static_cast<int>((!previewTool.empty()?(previewTool=="search"?304:780):previewShape?(previewShapeHeight>0?previewShapeHeight:menuShapeWindowHeight):500)*scale),SWP_NOZORDER|SWP_NOACTIVATE);
            setHoldMode(true);shapePanelOpen=previewShape && !previewOrdinary;
            if(!previewTool.empty()) {
                layerSearchReady=textSplitReady=true;holdFinished=false;pinned=true;capable=allowed=true;
                menuTools.receive(Json{{"type","menu.tools.opened"},{"epoch",menuEpoch},{"mode",previewTool}});
                if(previewTool=="split")menuTools.receive(Json{{"type","menu.tools.result"},{"epoch",menuEpoch},{"request",menuTools.request},{"action","text.read"},{"ok",true},
                    {"result",{{"name","标题与说明"},{"text","作品标题\r第一段说明文字。这是一段用于核对自动折行与中文显示的长文字，不需要先手动换行，修改后自动预览。Lorem ipsum dolor sit amet, consectetur adipiscing elit.\r第二段说明文字"},{"revision","preview"}}}});
                if(previewTool=="split"){
                    menuTools.textTab=previewTextTab;std::snprintf(menuTools.find,sizeof(menuTools.find),"文字");std::snprintf(menuTools.replacement,sizeof(menuTools.replacement),"内容");
                    if(previewTextTab==1){
                        Json matches=Json::array();std::string output=menuTools.sourceDisplay;size_t offset=0;
                        while((offset=output.find("文字",offset))!=std::string::npos){matches.push_back(Json::array({offset,offset+strlen("文字")}));output.replace(offset,strlen("文字"),"内容");offset+=strlen("内容");}
                        menuTools.textDirty=false;menuTools.submit("text.preview",menuTools.textParams());
                        menuTools.receive(Json{{"type","menu.tools.result"},{"epoch",menuEpoch},{"request",menuTools.request},{"action","text.preview"},{"ok",true},{"result",{{"plan_id","preview-only"},{"value",output},{"preview",output},{"kind","replace"},{"count",matches.size()},{"matches",matches}}}});
                    }
                    if(previewTextTab==4){
                        std::string output="• "+menuTools.sourceDisplay;size_t offset=0;
                        while((offset=output.find('\n',offset))!=std::string::npos){output.insert(++offset,"• ");offset+=strlen("• ");}
                        menuTools.textDirty=false;menuTools.submit("text.preview",menuTools.textParams());
                        menuTools.receive(Json{{"type","menu.tools.result"},{"epoch",menuEpoch},{"request",menuTools.request},{"action","text.preview"},{"ok",true},{"result",{{"plan_id","preview-only"},{"value",output},{"preview",output},{"kind","replace"},{"count",1},{"matches",Json::array()}}}});
                    }
                }
                else {menuTools.searchDirty=false;menuTools.submit("layers.search",Json::object());menuTools.receive(Json{{"type","menu.tools.result"},{"epoch",menuEpoch},{"request",menuTools.request},{"action","layers.search"},{"ok",true},
                    {"result",{{"search_id","preview"},{"scanned",24},{"items",Json::array({Json{{"name","产品标题"},{"type","text"},{"document_name","商品详情.psd"}},Json{{"name","产品说明"},{"type","smart-object"},{"document_name","商品详情.psd"}}})}}}});}
            }
            if (previewKind=="busy") accept({{"type","operation"},{"busy",true},{"action","select"}});
            if(!previewProgressStage.empty())accept({{"type","preview.progress"},{"epoch",menuEpoch},{"phase","preview"},{"stage",previewProgressStage},{"done",12},{"total",previewProgressStage=="redraw"?0:32},{"frame",2}});
        }
    }
    if (runHostFrames(io,testOrigin,fontAtlas)!=0) return 1;
    ImGui_ImplDX11_Shutdown();ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();releaseTarget();
    releaseDevice();
    DiagnosticHint::shutdown();
    LayerMovePanel::clear();
    IsolationHintPanel::clear();
    PreviewPendingHint::shutdown();
    if (IsWindow(window)) DestroyWindow(window);UnregisterClassW(wc.lpszClassName,wc.hInstance);
    if (iconHandle) DestroyIcon(iconHandle);CoUninitialize();return 0;
}
