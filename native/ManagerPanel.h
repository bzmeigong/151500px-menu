#pragma once
#include <shobjidl.h>
#include <string_view>
#include "ManagerDiagnosticClock.h"

static std::string shortcut(const std::string& raw);

namespace ManagerPanel {
inline constexpr wchar_t title[]=L"151500px-menu — 后台管理";
inline constexpr float minWidth=560, minHeight=320;
inline constexpr char shortcutCheckAction[]="settings.shortcuts.validate";

struct Label {
    const char* chinese;
    const char* english;
    const char* get(bool englishMode)const{return englishMode?english:chinese;}
};
enum class Page { Overview, Shortcuts, Plugins, Settings, Updates, Logs, Diagnostics, Tasks, Stability };
inline constexpr Label groups[]={{"概览","Overview"},{"快捷键","Shortcuts"},{"插件","Plugins"},{"设置","Settings"},{"更新","Updates"},{"日志","Logs"}};
inline constexpr Label logTabs[]={{"日志","Logs"},{"诊断","Diagnostics"},{"最近任务","Tasks"},{"稳定性测试","Stability"}};

inline IFileDialog* activeDialog=nullptr;
inline void cancelDialog(){if(activeDialog)activeDialog->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));}

inline std::string chooseFile(HWND owner,bool save,const wchar_t* extension,const wchar_t* suggested) {
    if(GetForegroundWindow()!=owner)return {};
    IFileDialog* dialog=nullptr;
    const CLSID& cls=save?CLSID_FileSaveDialog:CLSID_FileOpenDialog;
    if(FAILED(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return {};
    auto release=[](auto* object){if(object)object->Release();};
    std::unique_ptr<IFileDialog,decltype(release)> owned(dialog,release);
    const std::wstring pattern=L"*."+std::wstring(extension);
    const COMDLG_FILTERSPEC filter{extension,pattern.c_str()};
    FILEOPENDIALOGOPTIONS options=0;
    if(FAILED(dialog->GetOptions(&options)) || FAILED(dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|
        FOS_NOCHANGEDIR|FOS_STRICTFILETYPES|(save?FOS_OVERWRITEPROMPT:FOS_FILEMUSTEXIST))) ||
        FAILED(dialog->SetFileTypes(1,&filter)) || FAILED(dialog->SetDefaultExtension(extension)))return {};
    if(save && FAILED(dialog->SetFileName(suggested)))return {};
    activeDialog=dialog;
    const HRESULT result=dialog->Show(owner);
    activeDialog=nullptr;
    if(FAILED(result) || !IsWindow(owner))return {};
    IShellItem* item=nullptr;
    if(FAILED(dialog->GetResult(&item)))return {};
    std::unique_ptr<IShellItem,decltype(release)> selection(item,release);
    PWSTR name=nullptr;
    if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&name)))return {};
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> filename(name,&CoTaskMemFree);
    return std::filesystem::path(name).u8string();
}

inline const Json& valueAt(const Json& base,std::initializer_list<const char*> keys){
    static const Json missing;
    const Json* cursor=&base;
    for(const char* key:keys){
        if(!cursor->is_object())return missing;
        const auto at=cursor->find(key);
        if(at==cursor->end())return missing;
        cursor=&*at;
    }
    return *cursor;
}
inline std::string text(const Json& value){
    return value.is_string()?value.get<std::string>():value.is_primitive() && !value.is_null()?value.dump():std::string{};
}
inline bool yes(const Json& value){return value.is_boolean() && value.get<bool>();}

class Pipe {
    static constexpr DWORD maxRequest=32768;
    static constexpr size_t maxResponse=8*1024*1024;
    const HANDLE input=GetStdHandle(STD_INPUT_HANDLE),output=GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD parent;
    unsigned requestId=0;
    std::string buffer;
public:
    bool failed=false;
    explicit Pipe(DWORD parent):parent(parent){failed=GetFileType(input)!=FILE_TYPE_PIPE || GetFileType(output)!=FILE_TYPE_PIPE;}

    bool send(const std::string& action,const Json& args){
        if(failed)return false;
        const std::string request=Json{{"id",requestId+1},{"action",action},{"args",args}}.dump()+'\n';
        if(request.size()>maxRequest)return false;
        ++requestId;
        DWORD wrote=0;
        if(!WriteFile(output,request.data(),DWORD(request.size()),&wrote,nullptr) || wrote!=request.size()){
            failed=true;
            return false;
        }
        return true;
    }

    Json poll(){
        if(failed)return {};
        DWORD available=0;
        if(!PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)){failed=true;return {};}
        if(!available)return {};
        std::array<char,16384> incoming{};
        DWORD read=0;
        if(!ReadFile(input,incoming.data(),std::min(available,DWORD(incoming.size())),&read,nullptr)){
            failed=true;return {};
        }
        buffer.append(incoming.data(),read);
        if(buffer.size()>maxResponse){failed=true;return {};}
        const size_t end=buffer.find('\n');
        if(end==std::string::npos)return {};
        Json response=Json::parse(buffer.begin(),buffer.begin()+end,nullptr,false);
        if(end+1!=buffer.size() || !response.is_object() || valueAt(response,{"pid"})!=parent ||
            valueAt(response,{"id"})!=requestId || !valueAt(response,{"ok"}).is_boolean()){
            failed=true;return {};
        }
        buffer.clear();
        return response;
    }
};

class Panel {
    using Rows=std::vector<std::pair<std::string,std::string>>;
    using Clock=std::chrono::steady_clock;
    HWND owner;
    DWORD backendPid;
    Pipe pipe;
    float scale=1.f;
    Json state=Json::object(),draft=Json::object();
    Json requestedShortcuts,checkedShortcuts,shortcutRowIssues;
    int group=0,tab=0,diagnosticScope=0,testProfile=0;
    std::string pending,notice,photoshopPath,logText,packageToken,packageKind,packageDescription,taskId,comId,comDetails,comDefaultName,comDefaultPath;
    std::string releaseNotesVersion,lastUpdatePhase,queuedAction;
    Json queuedArgs=Json::object();
    Rows comVersions;
    Clock::time_point refresh{},sent{},shortcutCheckAfter{};
    ManagerDiagnosticClock diagnosticClock;
    int lastDiagnosticSeconds=0;
    bool isEnglish=false,taskSelectionInitialized=false,reportedTransportFailure=false,slow=false;
    bool showDiagnosticDetails=false,showComDetails=false,showUxpDetails=false,showFilterDetails=false,showCanvasDetails=false;
    bool comCanRestore=false,comLoaded=false,logsLoaded=false,expectingDisconnect=false;

    const char* t(Label label)const{return label.get(isEnglish);}
    auto value(std::initializer_list<const char*> keys)const->const Json&{return valueAt(state,keys);}
    std::string s(std::initializer_list<const char*> keys)const{return text(value(keys));}
    bool flag(std::initializer_list<const char*> keys)const{return yes(value(keys));}
    bool connected()const{return !state.empty() && !pipe.failed;}
    bool canAct()const{return connected() && (pending.empty() || pending=="status" || pending==shortcutCheckAction) && queuedAction.empty();}
    bool idle()const{return !flag({"photoshop","busy"}) && !flag({"photoshop_start","active"});}
    bool canQuit()const{return (!flag({"photoshop","busy"}) || flag({"photoshop","uxp_recovery","active"})) && !flag({"photoshop_start","active"});}
    bool canOpenOrStartPhotoshop()const{
        return !flag({"photoshop","busy"}) && (!flag({"photoshop_start","active"}) ||
            (flag({"photoshop","connected"}) && value({"photoshop_start","phase"})=="unknown"));
    }
    std::string startupMessage()const{
        const auto phase=s({"photoshop_start","phase"});
        if(phase.empty() || phase=="idle" || phase=="ready" || phase=="already-running")return {};
        if(phase=="started" && (!flag({"photoshop","connected"}) || flag({"photoshop","uxp_ready"})))return {};
        return s({"photoshop_start","message"});
    }
    bool uxp()const{return value({"photoshop","execution_backend"})=="uxp-local-files";}
    Page page()const{
        if(group==0)return Page::Overview;
        if(group==1)return Page::Shortcuts;
        if(group==2)return Page::Plugins;
        if(group==3)return Page::Settings;
        if(group==4)return Page::Updates;
        return static_cast<Page>(int(Page::Logs)+tab);
    }
    bool navigation(Label name,int toGroup,int toTab){
        if(!button(name))return false;
        group=toGroup;tab=toTab;return true;
    }
    template<size_t N> bool tabs(const char* id,const Label (&labels)[N],int& selected,bool inlineGroup=false){
        const char* names[N];
        for(size_t i=0;i<N;++i)names[i]=t(labels[i]);
        for(const char* name:names)requireText(name);
        return MenuControls::segments(id,names,selected,scale,inlineGroup);
    }
    bool button(Label label,bool enabled=true){
        const char* name=t(label);requireText(name);
        ImGui::BeginDisabled(!enabled);
        const bool pressed=MenuControls::button(name,scale);
        ImGui::EndDisabled();
        return pressed && enabled;
    }
    bool primaryButton(Label label,bool enabled=true){
        const char* name=t(label);requireText(name);
        ImGui::BeginDisabled(!enabled);
        ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(MenuControls::primaryFill));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImGui::GetStyleColorVec4(MenuControls::primaryHover));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImGui::GetStyleColorVec4(MenuControls::primaryActive));
        ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(MenuControls::primaryText));
        const bool pressed=MenuControls::button(name,scale);
        ImGui::PopStyleColor(4);
        ImGui::EndDisabled();
        return pressed && enabled;
    }
    void continueRow(const char* label){
        const auto& style=ImGui::GetStyle();
        const float width=ImGui::CalcTextSize(label).x+2*style.FramePadding.x+style.ItemSpacing.x;
        if(ImGui::GetCurrentWindow()->WorkRect.Max.x-ImGui::GetItemRectMax().x>=width)ImGui::SameLine();
    }

    void line(const std::string& value,MenuTextRole role=MenuTextRole::Body){
        if(value.empty())return;
        requireText(value);
        MenuTextStyle typography(role);
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(value.c_str());
        ImGui::PopTextWrapPos();
    }
    void fieldLine(Label label,const std::string& value,MenuTextRole role=MenuTextRole::Body){
        line(std::string(t(label))+"  "+(value.empty()?"—":value),role);
    }
    void action(Label label,const char* command,bool enabled=true,const Json& args=Json::object()){
        if(button(label,enabled && canAct()))submit(command,args);
    }
    void primaryAction(Label label,const char* command,bool enabled=true,const Json& args=Json::object()){
        if(primaryButton(label,enabled && canAct()))submit(command,args);
    }
    template<class Body>
    void extensionCard(const char* id,Label title,const std::string& statusText,bool warnStatus,Label description,Body&& body){
        ImGui::PushID(id);
        if(ImGui::BeginChild(id,{0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding)){
            const char* titleText=t(title);
            requireText(titleText);
            requireText(statusText);
            {
                MenuTextStyle typography(MenuTextRole::Body);
                ImGui::TextUnformatted(titleText);
            }
            if(!statusText.empty()){
                MenuTextStyle typography(MenuTextRole::Control);
                const float badgeWidth=ImGui::CalcTextSize(statusText.c_str()).x;
                const float avail=ImGui::GetContentRegionAvail().x;
                if(avail>badgeWidth+ImGui::GetStyle().ItemSpacing.x)
                    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x-badgeWidth);
                if(warnStatus)ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(MenuControls::warningText));
                ImGui::TextUnformatted(statusText.c_str());
                if(warnStatus)ImGui::PopStyleColor();
            }
            line(t(description),MenuTextRole::Secondary);
            ImGui::Spacing();
            body();
        }
        ImGui::EndChild();
        ImGui::PopID();
        ImGui::Spacing();
    }
    void submit(const char* action,const Json& args=Json::object()){
        if(!pending.empty()){
            const std::string_view req(action);
            if((pending=="status" || pending==shortcutCheckAction) &&
               req!="status" && req!=shortcutCheckAction && queuedAction.empty()){
                queuedAction=action;
                queuedArgs=args;
            }
            return;
        }
        if(std::string_view(action)=="photoshop.start" && backendPid && GetForegroundWindow()==owner)
            AllowSetForegroundWindow(backendPid);
        if(!pipe.send(action,args)){
            if(!pipe.failed && std::string_view(action)!=shortcutCheckAction)
                notice=t({"管理请求超出长度限制","Management request is too large"});
            return;
        }
        pending=action;
        sent=Clock::now();
        if(pending!="status" && pending!=shortcutCheckAction)notice=t({"正在处理…","Working…"});
    }
    void rememberPackage(const Json& data){
        packageToken=text(valueAt(data,{"token"}));
        packageDescription=packageToken.empty()?t({"未取得包预览","Package preview unavailable"}):
            std::string(t({"待安装","Ready to install"}))+"  "+text(valueAt(data,{"manifest","id"}))+"  "+
            text(valueAt(data,{"manifest","version"}));
        notice=packageDescription;
    }
    void handle(const Json& response){
        std::string action=std::move(pending);
        pending.clear();
        if(action==shortcutCheckAction){
            if(requestedShortcuts.is_null() || requestedShortcuts!=shortcutDraft()){
                requestedShortcuts=Json{};
                return;
            }
            const auto& issues=valueAt(response,{"data","issues"});
            if(yes(valueAt(response,{"ok"})) && issues.is_object()){
                checkedShortcuts=requestedShortcuts;
                shortcutRowIssues=issues;
            }
            return;
        }
        const auto now=Clock::now();
        refresh=now+std::chrono::milliseconds(action=="status"?2500:0);
        if(!yes(valueAt(response,{"ok"}))){notice=text(valueAt(response,{"error"}));return;}
        const auto& data=valueAt(response,{"data"});
        if(action=="status"){
            if(!data.is_object())return;
            state=data;
            const auto updatePhase=s({"application_update","phase"});
            if((lastUpdatePhase=="checking" || lastUpdatePhase=="downloading") &&
                updatePhase!="checking" && updatePhase!="downloading")
                notice.clear();
            lastUpdatePhase=updatePhase;
            updateDiagnosticClock(now);
            if(page()==Page::Diagnostics && value({"diagnostics","phase"})=="collecting")
                refresh=now+std::chrono::milliseconds(500);
            if(draft.empty())isEnglish=value({"language"})=="en";
            return;
        }
        if(action=="diagnostics.start" && data.is_object()){
            state["diagnostics"]=data;
            updateDiagnosticClock(now);
            notice.clear();
            return;
        }
        notice=text(valueAt(data,{"message"}));
        if(action=="photoshop.start"){
            const auto& startup=valueAt(data,{"photoshop_start"});
            if(startup.is_object())state["photoshop_start"]=startup;
            if(startup.is_object() && !notice.empty() && notice==s({"photoshop_start","message"})){
                notice.clear();
                return;
            }
        }
        if(notice.empty())notice=t({"操作完成","Done"});
        if(action=="settings.patch")draft.clear();
        if(action=="package.preview" || action=="plugin.download")rememberPackage(data);
        if(action=="logs.read")logText=text(valueAt(data,{"text"}));
        if(action=="service.quit" || action=="service.restart" || action=="service.restart.desktop" || action=="application.update.install")
            expectingDisconnect=true;
        if(action=="photoshop.com.status"){
            comVersions.clear();
            const auto& versions=valueAt(data,{"versions"});
            if(versions.is_array())for(const auto& item:versions){
                const auto id=text(valueAt(item,{"id"}));
                if(!id.empty())comVersions.emplace_back(text(valueAt(item,{"name"}))+"  "+text(valueAt(item,{"version"})),id);
            }
            const auto defName=text(valueAt(data,{"default","name"}));
            const auto defVer=text(valueAt(data,{"default","version"}));
            comDefaultName=defName.empty()?std::string{}:(defVer.empty()?defName:defName+"  "+defVer);
            comDefaultPath=text(valueAt(data,{"default","path"}));
            comCanRestore=yes(valueAt(data,{"can_restore"}));
            const auto defId=text(valueAt(data,{"default","id"}));
            if(!defId.empty() && comId.empty())comId=defId;
            if(!comVersions.empty() && std::none_of(comVersions.begin(),comVersions.end(),[&](const auto& item){return item.second==comId;}))
                comId=comVersions.front().second;
            comDetails=data.dump(2);
        }
    }
    void report(const char* id,const std::string& content){
        if(content.empty())return;
        requireText(content);
        if(button({"复制内容","Copy contents"}))ImGui::SetClipboardText(content.c_str());
        MenuControls::textPreview(id,content.c_str(),std::max(ImGui::GetFrameHeight(),ImGui::GetContentRegionAvail().y));
    }
    std::string details(std::initializer_list<const char*> keys)const{
        Json data=Json::object();
        for(const char* key:keys)if(!value({key}).is_null())data[key]=value({key});
        return data.empty()?std::string{}:data.dump(2);
    }
    void exportReport(Label label,const char* reportName,bool enabled=true){
        if(!button(label,enabled && canAct()))return;
        const std::string suggestion=std::string(reportName)+".json";
        const auto path=chooseFile(owner,true,L"json",std::wstring(suggestion.begin(),suggestion.end()).c_str());
        if(!path.empty())submit("report.export",{{"report",reportName},{"path",path}});
    }
    void choose(const char* id,const Rows& rows,std::string& selected){
        const auto current=std::find_if(rows.begin(),rows.end(),[&](const auto& item){return item.second==selected;});
        const char* label=current==rows.end()?t({"未选择","Select an item"}):current->first.c_str();
        requireText(label);
        const int result=MenuControls::listChoice(id,label,rows,nullptr,nullptr,nullptr,{},scale,t({"无可用项目","No items available"}),
            t({"筛选","Filter"}),selected.c_str());
        if(result>=0)selected=rows[size_t(result)].second;
    }
    const Json& field(const char* key,const char* binding=nullptr)const{
        const auto found=draft.find(key);
        if(found!=draft.end())return *found;
        return binding?value({"settings","shortcuts",binding}):value({"settings",key});
    }
    void editField(const char* id,Label label,std::string& value){
        line(t(label),MenuTextRole::Control);
        std::array<char,8193> buffer{};
        value.copy(buffer.data(),buffer.size()-1);
        MenuControls::input(id,"",buffer.data(),buffer.size());
        if(ImGui::IsItemEdited())value=buffer.data();
    }
    void editInline(const char* key,const char* binding=nullptr){
        ImGui::PushID(key);
        const auto current=text(field(key,binding));
        auto edited=current;
        std::array<char,8193> buffer{};
        edited.copy(buffer.data(),buffer.size()-1);
        MenuControls::input("##setting","",buffer.data(),buffer.size());
        if(ImGui::IsItemEdited()){
            edited=buffer.data();
            if(current!=edited){
                draft[key]=std::move(edited);
                if(binding)shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(180);
            }
        }
        ImGui::PopID();
    }
    void edit(const char* key,Label label,const char* binding=nullptr){
        ImGui::PushID(key);
        const auto current=text(field(key,binding));
        auto edited=current;
        editField("##setting",label,edited);
        if(current!=edited){
            draft[key]=std::move(edited);
            if(binding)shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(180);
        }
        ImGui::PopID();
    }
    Json shortcutDraft()const{
        static constexpr std::string_view prefix="shortcuts.";
        Json shortcuts;
        for(const auto& item:draft.items()){
            const auto& key=item.key();
            if(key.compare(0,prefix.size(),prefix)!=0)continue;
            if(shortcuts.is_null()){
                shortcuts=value({"settings","shortcuts"});
                if(!shortcuts.is_object())return {};
                shortcuts.erase("moveUp");
                shortcuts.erase("moveDown");
            }
            shortcuts[key.substr(prefix.size())]=item.value();
        }
        return shortcuts;
    }
    bool shortcutDraftAllowsSave(const Json& shortcuts)const{
        return shortcuts.is_null() || (shortcuts==checkedShortcuts && shortcutRowIssues.empty());
    }
    void shortcutIssueLine(Label label){
        ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(MenuControls::warningText));
        line(t(label),MenuTextRole::Secondary);
        ImGui::PopStyleColor();
    }
    void shortcutRowIssue(const char* binding){
        const auto& issue=valueAt(shortcutRowIssues,{binding});
        if(issue=="conflict")shortcutIssueLine({"快捷键不能重复","Shortcut already assigned"});
        else if(issue=="required")shortcutIssueLine({"唤出与收起快捷键不能为空","Open and close shortcuts are required"});
        else if(issue=="incomplete")shortcutIssueLine({"请选择触发键","Choose a trigger key"});
        else if(issue=="invalid")shortcutIssueLine({"快捷键包含不支持的按键或组合","Unsupported shortcut key or combination"});
    }
    void compactSwitchCell(const char* key,Label label){
        const bool on=flag({"settings",key});
        ImGui::PushID(key);
        if(on){
            primaryAction({"开","On"},"settings.patch",draft.empty(),{{"settings",{{key,false}}}});
        }else{
            action({"关","Off"},"settings.patch",draft.empty(),{{"settings",{{key,true}}}});
        }
        ImGui::SameLine();
        line(t(label),MenuTextRole::Control);
        ImGui::PopID();
    }
    void instantSwitchRow(const char* key,Label label,Label hint={"",""}){
        const bool on=flag({"settings",key});
        ImGui::TableNextRow();
        ImGui::PushID(key);
        ImGui::TableSetColumnIndex(0);
        line(t(label),MenuTextRole::Control);
        if(t(hint)[0])line(t(hint),MenuTextRole::Secondary);
        ImGui::TableSetColumnIndex(1);
        if(on){
            primaryAction({"已开启","On"},"settings.patch",draft.empty(),{{"settings",{{key,false}}}});
        }else{
            action({"已关闭","Off"},"settings.patch",draft.empty(),{{"settings",{{key,true}}}});
        }
        ImGui::PopID();
    }
    void editToggle(const char* key,Label label){
        ImGui::PushID(key);
        line(t(label),MenuTextRole::Control);
        const Label choices[]={{"关闭","Off"},{"开启","On"}};
        int selected=yes(field(key))?1:0;
        if(tabs("##toggle",choices,selected))draft[key]=selected!=0;
        ImGui::PopID();
    }
    void editNumber(const char* key,Label label,int fallback,double low,double high){
        ImGui::PushID(key);
        line(t(label),MenuTextRole::Control);
        const auto& current=field(key);
        double number=current.is_number()?current.get<double>():fallback;
        if(MenuControls::number("##number",number,ImGui::GetContentRegionAvail().x,1,low,high,"%.0f"))draft[key]=int(number);
        ImGui::PopID();
    }

    static Label installationStatus(const std::string& status){
        if(status=="installed")return {"已安装","Installed"};
        if(status=="missing" || status=="not_installed")return {"未安装","Not installed"};
        if(status=="invalid" || status=="partial")return {"安装不完整","Installation incomplete"};
        if(status=="outdated")return {"待更新","Update needed"};
        if(status=="unsupported")return {"不适用","Unsupported"};
        return {"尚未核实","Unverified"};
    }
    void uxpStatus(bool showDetails){
        if(!uxp())return;
        const auto installation=s({"uxp","installation"});
        auto status=std::string(t(installationStatus(installation)));
        if(installation=="installed"){
            const auto version=s({"uxp","version"});
            if(!version.empty())status+="  "+version;
            status+="  ";
            status+=t(flag({"uxp","enabled"})?Label{"已启用","Enabled"}:Label{"已暂停","Paused"});
        }
        fieldLine({"UXP 执行插件","UXP execution plugin"},status,MenuTextRole::Control);
        if(showDetails){
            line(s({"uxp","plugin_dir"}),MenuTextRole::Secondary);
            const auto error=s({"uxp","error"});
            if(!error.empty())line(error,MenuTextRole::Secondary);
            if(installation=="missing" || installation=="invalid")
                line(t({"关闭 Photoshop 后可安装内置插件。","Close Photoshop to install the built-in plugin."}),MenuTextRole::Secondary);
        }
    }
    void componentSection(Label title){
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        line(t(title),MenuTextRole::Control);
    }
    void hostList(const char* sectionKey){
        const auto detail=s({sectionKey,"detail"});
        if(!detail.empty())line(detail,MenuTextRole::Secondary);
        const auto& hosts=value({sectionKey,"hosts"});
        if(!hosts.is_array() || hosts.empty())return;
        for(const auto& host:hosts){
            const auto path=text(valueAt(host,{"path"}));
            const auto name=text(valueAt(host,{"name"}));
            if(name.empty() && path.empty())continue;
            const auto status=installationStatus(text(valueAt(host,{"installation"})));
            line("· "+(name.empty()?path:name)+"  "+t(status),MenuTextRole::Secondary);
            if(!name.empty() && !path.empty())line("  "+path,MenuTextRole::Secondary);
        }
    }
    void filterStatus(bool showHosts){
        const auto installation=s({"filter_install","installation"});
        fieldLine({"诊断滤镜","Diagnostic filter"},t(installationStatus(installation)),MenuTextRole::Control);
        const auto phase=s({"filter_install","phase"});
        if(phase=="waiting")line(t({"保存并关闭 Photoshop 以继续安装。","Save and close Photoshop to continue installation."}),MenuTextRole::Secondary);
        else if(phase=="permission")line(t({"安装需要管理员授权。","Installation requires administrator approval."}),MenuTextRole::Secondary);
        else if(phase=="authorizing")line(t({"请在 Windows 授权窗口确认。","Confirm in the Windows approval dialog."}),MenuTextRole::Secondary);
        else if(phase=="error")line(t({"滤镜安装未完成。","Filter installation did not complete."}),MenuTextRole::Secondary);
        else if(phase=="disabled")line(t({"已关闭自动安装。","Auto-install is off."}),MenuTextRole::Secondary);
        if(showHosts)hostList("filter_install");
    }
    void canvasStatus(bool showHosts){
        const auto installation=s({"canvas_install","installation"});
        fieldLine({"画布背景组件","Canvas background"},t(installationStatus(installation)),MenuTextRole::Control);
        const auto phase=s({"canvas_install","phase"});
        if(phase=="waiting")line(t({"保存并关闭 Photoshop 以继续安装画布组件。","Save and close Photoshop to install the canvas component."}),MenuTextRole::Secondary);
        else if(phase=="permission")line(t({"画布组件安装需要管理员授权。","Canvas installation requires administrator approval."}),MenuTextRole::Secondary);
        else if(phase=="authorizing")line(t({"请在 Windows 授权窗口确认。","Confirm in the Windows approval dialog."}),MenuTextRole::Secondary);
        else if(phase=="error")line(t({"画布组件安装未完成。","Canvas installation did not complete."}),MenuTextRole::Secondary);
        else if(phase=="disabled")line(t({"已关闭画布组件自动安装。","Canvas auto-install is off."}),MenuTextRole::Secondary);
        if(showHosts)hostList("canvas_install");
    }
    void uxpRecovery(){
        if(!uxp())return;
        if(!flag({"photoshop","uxp_recovery","active"})){
            line(s({"photoshop","uxp_recovery","message"}),MenuTextRole::Secondary);
            return;
        }
        const bool invalid=s({"photoshop","uxp_recovery","state"})=="invalid";
        line(t(invalid?Label{"UXP 待核对记录异常","UXP recovery record is invalid"}:
            Label{"UXP 结果待核对","UXP result needs verification"}),MenuTextRole::Control);
        if(invalid)line(s({"photoshop","uxp_recovery","message"}),MenuTextRole::Secondary);
        else if(flag({"photoshop","uxp_recovery","execution_exited"}))
            line(t({"原脚本已退出。","The original script has exited."}),MenuTextRole::Secondary);
        else if(!flag({"photoshop","uxp_recovery","session_current"}))
            line(t({"原 UXP 会话当前无法核验。","The original UXP session cannot be verified."}),MenuTextRole::Secondary);
        line(t({"仅核对原请求，期间暂停插件写入。","Verifies the original request while plugin writes remain paused."}),MenuTextRole::Secondary);
        action({"核对 UXP 任务结果","Reconcile UXP task result"},"tasks.reconcile");
        if(invalid || !flag({"photoshop","uxp_recovery","session_current"})){
            ImGui::SameLine();
            action({"归档并解除锁定","Archive and unlock"},"tasks.reconcile.dismiss");
        }
    }
    void overview(){
        const bool active=flag({"photoshop","connected"});
        const bool uxpReady=flag({"photoshop","uxp_ready"});
        const bool busy=flag({"photoshop","busy"});
        const bool paused=!flag({"settings","enabled"});
        std::string connection=t(paused?Label{"扩展已暂停","Extension paused"}:
            !active?Label{"未连接","Disconnected"}:
            busy?Label{"操作进行中","Working"}:
            uxpReady?Label{"已就绪","Ready"}:Label{"等待插件加载","Waiting for plugin"});
        const auto message=startupMessage();
        if(!paused && !message.empty() && message!=connection)connection+=" · "+message;
        const auto phase=s({"photoshop_start","phase"});
        const bool starting=flag({"photoshop_start","active"}) && (phase=="starting" || phase=="waiting-uxp");

        // 1. Photoshop 运行状态卡片（紧凑 2 行信息 + 单行操作栏）
        extensionCard("##card-ps",{"Photoshop 状态","Photoshop Status"},connection,paused || !active || !uxpReady,
            !connected()?Label{"正在连接后台服务…","Connecting to background service…"}:
                paused?Label{"扩展已暂停，后台保持运行","Extension paused while service stays running."}:Label{"",""},
            [&]{
                if(ImGui::BeginTable("##ps-grid",2,ImGuiTableFlags_SizingStretchSame)){
                    const auto doc=s({"photoshop","document"});
                    const auto psVer=s({"photoshop","photoshop_version"});
                    const auto uxpVer=s({"photoshop","uxp_version"});
                    const auto toggleKey=s({"settings","shortcuts","toggle"});
                    std::string versions=psVer.empty()?std::string("-"):("PS "+psVer);
                    if(!uxpVer.empty())versions+=" · UXP "+uxpVer;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);fieldLine({"文档","Doc"},doc.empty()?t({"首页","Home"}):doc,MenuTextRole::Control);
                    ImGui::TableSetColumnIndex(1);fieldLine({"唤出键","Trigger"},toggleKey,MenuTextRole::Control);
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);fieldLine({"版本","Version"},versions,MenuTextRole::Control);
                    ImGui::TableSetColumnIndex(1);fieldLine({"服务","Service"},t(connected()?Label{"在线","Online"}:Label{"连接中","Connecting"}),MenuTextRole::Control);
                    ImGui::EndTable();
                }
                if(s({"settings","shortcuts","toggle"})=="capslock"){
                    ImGui::Spacing();
                    shortcutIssueLine({"提示：当前唤出键为旧版 capslock，新版默认为 tab。",
                        "Note: Open key is legacy 'capslock' (default is 'tab')."});
                    primaryAction({"一键改为 Tab","Switch to Tab"},"settings.patch",draft.empty(),
                        {{"settings",{{"shortcuts.toggle","tab"}}}});
                }
                ImGui::Spacing();
                primaryAction(active?Label{"打开 Photoshop","Open Photoshop"}:starting?Label{"正在启动…","Starting…"}:
                    Label{"启动 Photoshop","Start Photoshop"},"photoshop.start",canOpenOrStartPhotoshop());
                ImGui::SameLine();
                action({"刷新","Refresh"},"status",true,{{"refresh",true}});
                ImGui::SameLine();
                action({"重启后台","Restart"},"service.restart",idle());
                ImGui::SameLine();
                action({"退出后台","Quit"},"service.quit",canQuit());
            });

        // 2. 常用开关（2x2 紧凑网格，点击即生效）
        extensionCard("##card-toggles",{"常用开关","Quick Toggles"},
            t(paused?Label{"已暂停","Paused"}:Label{"已启用","Active"}),paused,{"",""},
            [&]{
                if(ImGui::BeginTable("##toggles-grid",2,ImGuiTableFlags_SizingStretchSame)){
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);compactSwitchCell("enabled",{"菜单与快捷键","Menu & shortcuts"});
                    ImGui::TableSetColumnIndex(1);compactSwitchCell("ime_hook",{"输入法防干扰","IME hook"});
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);compactSwitchCell("remote_compatibility",{"远程操作兼容","Remote compatibility"});
                    ImGui::TableSetColumnIndex(1);compactSwitchCell("shortcut_corner_tip",{"CapsLock 提示","CapsLock tip"});
                    ImGui::EndTable();
                }
            });

        // 3. 扩展组件一览卡片
        const auto uxpInst=s({"uxp","installation"});
        const auto filterInst=s({"filter_install","installation"});
        const auto filterPhase=s({"filter_install","phase"});
        const auto canvasInst=s({"canvas_install","installation"});
        const auto canvasPhase=s({"canvas_install","phase"});
        const bool allReady=(!uxp() || (uxpInst=="installed" && flag({"uxp","enabled"}))) &&
            filterInst=="installed" && canvasInst=="installed" && !flag({"photoshop","uxp_recovery","active"});
        extensionCard("##card-ext",{"扩展组件","Extensions"},
            t(allReady?Label{"全部就绪","All ready"}:Label{"待处理","Action needed"}),!allReady,{"",""},
            [&]{
                uxpRecovery();
                if(ImGui::BeginTable("##ext-grid",3,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerH)){
                    ImGui::TableSetupColumn("name",ImGuiTableColumnFlags_WidthFixed,130*scale);
                    ImGui::TableSetupColumn("status",ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("act",ImGuiTableColumnFlags_WidthFixed,100*scale);
                    if(uxp()){
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);line(t({"UXP 执行插件","UXP Plugin"}),MenuTextRole::Control);
                        ImGui::TableSetColumnIndex(1);
                        std::string st=t(installationStatus(uxpInst));
                        if(uxpInst=="installed"){
                            const auto v=s({"uxp","version"});
                            if(!v.empty())st+=" · v"+v;
                            st+=" · ";st+=t(flag({"uxp","enabled"})?Label{"已启用","Enabled"}:Label{"已暂停","Paused"});
                        }
                        line(st,MenuTextRole::Secondary);
                        ImGui::TableSetColumnIndex(2);
                        ImGui::PushID("ov-uxp");
                        navigation({"管理","Manage"},2,0);
                        ImGui::PopID();
                    }
                    {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);line(t({"诊断滤镜","Diagnostic Filter"}),MenuTextRole::Control);
                        ImGui::TableSetColumnIndex(1);
                        std::string st=t(installationStatus(filterInst));
                        if(filterPhase=="permission")st+=" · "+std::string(t({"需要管理员授权","Approval needed"}));
                        else if(filterPhase=="waiting")st+=" · "+std::string(t({"关闭 PS 后完成","Close PS to finish"}));
                        line(st,MenuTextRole::Secondary);
                        ImGui::TableSetColumnIndex(2);
                        ImGui::PushID("ov-filter");
                        if(flag({"filter_install","enabled"}) && filterPhase=="permission")
                            primaryAction({"授权安装","Authorize"},"filter.authorize",idle());
                        else navigation({"查看","View"},2,0);
                        ImGui::PopID();
                    }
                    {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);line(t({"画布背景组件","Canvas Background"}),MenuTextRole::Control);
                        ImGui::TableSetColumnIndex(1);
                        std::string st=t(installationStatus(canvasInst));
                        if(canvasPhase=="permission")st+=" · "+std::string(t({"需要管理员授权","Approval needed"}));
                        else if(canvasPhase=="waiting")st+=" · "+std::string(t({"关闭 PS 后完成","Close PS to finish"}));
                        line(st,MenuTextRole::Secondary);
                        ImGui::TableSetColumnIndex(2);
                        ImGui::PushID("ov-canvas");
                        if(canvasPhase=="permission")
                            primaryAction({"授权安装","Authorize"},"canvas.authorize",idle());
                        else navigation({"查看","View"},2,0);
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
            });
    }
    void settings(Page selected){
        const auto shortcuts=shortcutDraft();
        const bool checked=!shortcuts.is_null() && shortcuts==checkedShortcuts;
        const bool editingAllowed=pending.empty() || pending=="status" || pending==shortcutCheckAction;
        const bool canSave=!draft.empty() && canAct() && shortcutDraftAllowsSave(shortcuts);
        bool save=false;
        if(selected==Page::Shortcuts){
            const auto currentToggle=text(field("shortcuts.toggle","toggle"));
            save=canSave?primaryButton({"保存","Save"},true):button({"保存","Save"},false);
            ImGui::SameLine();
            if(button({"取消","Cancel"},!draft.empty() && editingAllowed)){
                draft.clear();
                checkedShortcuts=requestedShortcuts=Json{};
            }
            ImGui::BeginDisabled(!connected() || !editingAllowed);
            ImGui::SameLine();
            if(currentToggle=="capslock"){
                if(primaryButton({"设为 Tab","Use Tab"})){
                    draft["shortcuts.toggle"]="tab";
                    shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(50);
                }
            }else{
                if(button({"设为 Tab","Use Tab"},currentToggle!="tab")){
                    draft["shortcuts.toggle"]="tab";
                    shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(50);
                }
            }
            ImGui::SameLine();
            if(button({"设为 CapsLock","Use CapsLock"},currentToggle!="capslock")){
                draft["shortcuts.toggle"]="capslock";
                shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(50);
            }
            ImGui::SameLine();
            if(button({"恢复默认","Reset defaults"})){
                static constexpr std::pair<const char*,const char*> defaults[]={
                    {"shortcuts.toggle","tab"},{"shortcuts.hide","esc"},{"shortcuts.select","capslock+a"},
                    {"shortcuts.color",""},{"shortcuts.moveToTop",""},{"shortcuts.moveToBottom",""},
                    {"shortcuts.selectAbove","capslock+w"},{"shortcuts.selectBelow","capslock+s"},
                    {"shortcuts.extendAbove","shift+capslock+w"},{"shortcuts.extendBelow","shift+capslock+s"},
                    {"shortcuts.copyShapeFill","capslock+d"},{"shortcuts.copyStyle","capslock+c"},
                    {"shortcuts.pasteStyle","capslock+v"},{"shortcuts.editStyle","capslock+f"},
                    {"shortcuts.convertSmartObject","f5"},{"shortcuts.cutMove","capslock+x"},
                };
                for(const auto& item:defaults)draft[item.first]=item.second;
                shortcutCheckAfter=Clock::now()+std::chrono::milliseconds(50);
            }
            if(currentToggle=="capslock"){
                shortcutIssueLine({"当前唤出键为旧版 capslock，建议切换为默认 tab（CapsLock 作为组合前缀）。",
                    "Open key is legacy 'capslock'. Recommended default is 'tab' (CapsLock as combo prefix)."});
            }
            if(!draft.empty() && !shortcutDraftAllowsSave(shortcuts)){
                if(checked)shortcutIssueLine({"保存前请修正标黄快捷键","Fix highlighted shortcuts before saving"});
                else if(shortcuts==requestedShortcuts && pending!=shortcutCheckAction){
                    shortcutIssueLine({"未能检查快捷键，请缩短或修正后重试","Could not check shortcuts. Shorten or fix them and retry."});
                    if(button({"重试检查","Retry check"},canAct()))requestedShortcuts=Json{};
                }else line(t({"正在检查快捷键…","Checking shortcuts…"}),MenuTextRole::Secondary);
            }
            ImGui::Spacing();
            struct Shortcut{const char* key;Label caption;};
            constexpr Shortcut items[]={
                {"toggle",{"按住唤出 / 松开执行","Hold to open / release"}},
                {"hide",{"收起菜单","Close menu"}},
                {"selectAbove",{"单选上一个图层","Select previous layer"}},
                {"selectBelow",{"单选下一个图层","Select next layer"}},
                {"extendAbove",{"向上扩展多选","Extend selection up"}},
                {"extendBelow",{"向下扩展多选","Extend selection down"}},
                {"moveToTop",{"移到顶部","Move to top"}},
                {"moveToBottom",{"移到底部","Move to bottom"}},
                {"select",{"选择组内图层","Select layers in group"}},
                {"color",{"橙色图层标签","Orange layer label"}},
                {"copyStyle",{"复制图层样式","Copy layer style"}},
                {"pasteStyle",{"粘贴样式 / 填充","Paste style / fill"}},
                {"editStyle",{"打开图层样式","Open layer style"}},
                {"copyShapeFill",{"复制形状填充","Copy shape fill"}},
                {"convertSmartObject",{"转换为智能对象","Convert to smart object"}},
                {"cutMove",{"剪切移动图层","Cut and move layers"}},
            };
            const bool twoPairs=ImGui::GetContentRegionAvail().x>=640*scale;
            if(twoPairs){
                if(ImGui::BeginTable("##shortcuts-grid",4,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerH)){
                    ImGui::TableSetupColumn("lbl-l",ImGuiTableColumnFlags_WidthStretch,1.1f);
                    ImGui::TableSetupColumn("in-l",ImGuiTableColumnFlags_WidthFixed,165*scale);
                    ImGui::TableSetupColumn("lbl-r",ImGuiTableColumnFlags_WidthStretch,1.1f);
                    ImGui::TableSetupColumn("in-r",ImGuiTableColumnFlags_WidthFixed,165*scale);
                    for(size_t i=0;i<std::size(items);i+=2){
                        ImGui::TableNextRow();
                        for(size_t side=0;side<2 && i+side<std::size(items);++side){
                            const auto& item=items[i+side];
                            ImGui::TableSetColumnIndex(int(side*2));
                            ImGui::AlignTextToFramePadding();
                            line(t(item.caption),MenuTextRole::Control);
                            ImGui::TableSetColumnIndex(int(side*2+1));
                            editInline((std::string("shortcuts.")+item.key).c_str(),item.key);
                            if(checked && !draft.empty())shortcutRowIssue(item.key);
                        }
                    }
                    ImGui::EndTable();
                }
            }else{
                if(ImGui::BeginTable("##shortcuts-list",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerH)){
                    ImGui::TableSetupColumn("lbl",ImGuiTableColumnFlags_WidthStretch,1.f);
                    ImGui::TableSetupColumn("in",ImGuiTableColumnFlags_WidthFixed,185*scale);
                    for(const auto& item:items){
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::AlignTextToFramePadding();
                        line(t(item.caption),MenuTextRole::Control);
                        ImGui::TableSetColumnIndex(1);
                        editInline((std::string("shortcuts.")+item.key).c_str(),item.key);
                        if(checked && !draft.empty())shortcutRowIssue(item.key);
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndDisabled();
        }else{
            if(!draft.empty()){
                save=canSave?primaryButton({"保存","Save"},true):button({"保存","Save"},false);
                ImGui::SameLine();
                if(button({"取消","Cancel"},editingAllowed)){
                    draft.clear();
                    checkedShortcuts=requestedShortcuts=Json{};
                }
                ImGui::Spacing();
            }
            ImGui::BeginDisabled(!connected() || !editingAllowed);
            extensionCard("##card-behavior-core",{"核心开关","Core Toggles"},
                t(flag({"settings","enabled"})?Label{"已启用","Enabled"}:Label{"已暂停","Paused"}),!flag({"settings","enabled"}),
                {"点击开关即时生效","Changes apply immediately."},
                [&]{
                    if(ImGui::BeginTable("##beh-core",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerH)){
                        ImGui::TableSetupColumn("label",ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("switch",ImGuiTableColumnFlags_WidthFixed,84*scale);
                        instantSwitchRow("enabled",{"操作菜单与快捷键","Menu & shortcuts"});
                        instantSwitchRow("ime_hook",{"输入法防干扰","IME hook"});
                        instantSwitchRow("remote_compatibility",{"远程操作兼容","Remote control compatibility"});
                        instantSwitchRow("shortcut_corner_tip",{"CapsLock 角落提示","CapsLock corner tip"});
                        instantSwitchRow("right_click_hide",{"在菜单内右键收起","Right-click to dismiss menu"});
                        instantSwitchRow("open_control_on_start",{"启动时打开后台管理","Open management on launch"});
                        ImGui::EndTable();
                    }
                });
            extensionCard("##card-advanced",{"显示与高级","Display & Advanced"},
                t({"修改后点保存","Save after editing"}),!draft.empty(),{"",""},
                [&]{
                    line(t({"菜单渲染","Menu rendering"}),MenuTextRole::Control);
                    const Label modes[]={{"CPU","CPU"},{"自动","Automatic"},{"GPU","GPU"}};
                    const char* values[]={"cpu","auto","gpu"};
                    const auto& mode=field("render_mode");
                    int selectedMode=mode=="gpu"?2:mode=="auto"?1:0;
                    if(tabs("##render",modes,selectedMode))draft["render_mode"]=values[selectedMode];
                    edit("gradient_layer_tint",{"渐变图层高亮颜色","Gradient layer highlight"});
                    edit("update_url",{"更新清单 HTTPS 地址","HTTPS update manifest address"});
                    if(ImGui::BeginTable("##menu-dims",2,ImGuiTableFlags_SizingStretchSame)){
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        editNumber("menu_width",{"菜单宽度","Menu width"},360,300,1200);
                        ImGui::TableSetColumnIndex(1);
                        editNumber("menu_height",{"菜单高度","Menu height"},300,240,1000);
                        ImGui::EndTable();
                    }
                });
            ImGui::EndDisabled();
        }
        if(save && !draft.empty() && canAct() && shortcutDraftAllowsSave(shortcutDraft()))
            submit("settings.patch",{{"settings",draft}});
    }
    void plugins(){
        // 1. UXP 执行插件卡片
        if(uxp()){
            const auto installation=s({"uxp","installation"});
            const bool installed=flag({"uxp","installed"});
            const bool enabled=flag({"uxp","enabled"});
            const bool matchesBuiltin=flag({"uxp","matches_builtin"});
            const bool autoUxp=flag({"uxp_auto_update","enabled"});
            const bool needsRepair=flag({"uxp","registration","needs_repair"});
            const bool langPending=flag({"uxp","language_pending"});
            std::string badge=t(installationStatus(installation));
            if(installed){
                const auto version=s({"uxp","version"});
                if(!version.empty())badge+=" · v"+version;
                badge+=" · ";
                badge+=t(enabled?Label{"已启用","Enabled"}:Label{"已暂停","Paused"});
            }
            const bool warn=!installed || !enabled || needsRepair || flag({"photoshop","uxp_recovery","active"});
            extensionCard("##card-uxp",{"UXP 执行插件","UXP Execution Plugin"},badge,warn,
                {"负责菜单命令执行、图层读取与样式操作（核心扩展）","Handles menu commands, layer reading, and style actions (core extension)."},
                [&]{
                    uxpRecovery();
                    const auto error=s({"uxp","error"});
                    if(!error.empty())line(error,MenuTextRole::Secondary);
                    if(installation=="missing" || installation=="invalid")
                        line(t({"请先关闭 Photoshop，再点击安装。","Close Photoshop before installing."}),MenuTextRole::Secondary);
                    if(!installed || !matchesBuiltin)
                        primaryAction(installed?Label{"更新至内置版本","Update to built-in"}:Label{"安装插件","Install plugin"},
                            "uxp.install",idle(),{{"photoshop_exe",photoshopPath}});
                    else
                        action({"重新安装","Reinstall"},"uxp.install",idle(),{{"photoshop_exe",photoshopPath}});
                    ImGui::SameLine();
                    action(enabled?Label{"暂停使用","Pause"}:Label{"启用插件","Enable"},
                        enabled?"uxp.disable":"uxp.enable",idle() && installed);
                    ImGui::SameLine();
                    action(autoUxp?Label{"自动更新：开","Auto-update: On"}:Label{"自动更新：关","Auto-update: Off"},
                        "uxp.auto",true,{{"enabled",!autoUxp}});
                    if(needsRepair){
                        ImGui::SameLine();
                        primaryAction({"修复登记","Repair registration"},"uxp.repair-registration",idle());
                    }
                    if(langPending){
                        ImGui::SameLine();
                        action({"应用语言","Apply language"},"uxp.apply-language",idle());
                    }
                    ImGui::SameLine();
                    if(button(showUxpDetails?Label{"收起更多","Less"}:Label{"更多","More"}))
                        showUxpDetails=!showUxpDetails;
                    if(showUxpDetails){
                        ImGui::Spacing();
                        const auto dir=s({"uxp","plugin_dir"});
                        if(!dir.empty())fieldLine({"安装目录","Directory"},dir,MenuTextRole::Secondary);
                        editField("##photoshop-path",{"自定义 Photoshop.exe 路径（留空自动检测）","Custom Photoshop.exe path (optional)"},photoshopPath);
                        action({"回退上次安装","Roll back"},"uxp.rollback",idle() && flag({"uxp","can_rollback"}));
                        ImGui::SameLine();
                        action({"卸载插件","Uninstall"},"uxp.uninstall",idle() && installed);
                    }
                });
        }

        // 2. 诊断滤镜卡片
        {
            const auto installation=s({"filter_install","installation"});
            const auto phase=s({"filter_install","phase"});
            const bool autoFilter=flag({"filter_install","enabled"});
            const bool needAuth=autoFilter && phase=="permission";
            std::string badge=t(installationStatus(installation));
            if(phase=="waiting")badge+=" · "+std::string(t({"等待关闭 PS","Close PS to finish"}));
            else if(phase=="permission")badge+=" · "+std::string(t({"需要管理员授权","Approval needed"}));
            else if(phase=="authorizing")badge+=" · "+std::string(t({"等待授权确认","Authorizing"}));
            extensionCard("##card-filter",{"诊断滤镜","Diagnostic Filter"},badge,
                installation!="installed" || phase=="error" || needAuth,
                {"辅助读取图层像素与画布状态，安装后自动静默工作","Assists with pixel and canvas sampling silently once installed."},
                [&]{
                    if(phase=="waiting")line(t({"保存并关闭 Photoshop 后将自动完成安装。","Save and close Photoshop to complete installation."}),MenuTextRole::Secondary);
                    else if(phase=="permission")line(t({"需要一次 Windows 管理员授权写入插件目录。","Requires Windows administrator approval to install."}),MenuTextRole::Secondary);
                    else if(phase=="authorizing")line(t({"请在弹出的 Windows 授权窗口中确认。","Confirm in the Windows approval dialog."}),MenuTextRole::Secondary);
                    else if(phase=="error")line(t({"安装未完成，可展开详情查看原因。","Installation did not complete. Open details to inspect."}),MenuTextRole::Secondary);
                    if(installation!="installed" || phase=="error" || needAuth){
                        primaryAction(needAuth?Label{"授权安装","Authorize install"}:Label{"立即安装","Install now"},
                            "filter.authorize",idle());
                    }else{
                        action({"检查 / 重装","Check / Reinstall"},"filter.authorize",idle());
                    }
                    ImGui::SameLine();
                    action(autoFilter?Label{"自动安装：开","Auto-install: On"}:Label{"自动安装：关","Auto-install: Off"},
                        "filter.auto",true,{{"enabled",!autoFilter}});
                    ImGui::SameLine();
                    if(button(showFilterDetails?Label{"收起详情","Hide details"}:Label{"详情","Details"}))
                        showFilterDetails=!showFilterDetails;
                    if(showFilterDetails){
                        ImGui::Spacing();
                        hostList("filter_install");
                    }
                });
        }

        // 3. 画布背景组件卡片
        {
            const auto installation=s({"canvas_install","installation"});
            const auto phase=s({"canvas_install","phase"});
            const bool autoCanvas=flag({"canvas_install","enabled"});
            const bool needAuth=phase=="permission";
            std::string badge=t(installationStatus(installation));
            if(phase=="waiting")badge+=" · "+std::string(t({"等待关闭 PS","Close PS to finish"}));
            else if(phase=="permission")badge+=" · "+std::string(t({"需要管理员授权","Approval needed"}));
            else if(phase=="authorizing")badge+=" · "+std::string(t({"等待授权确认","Authorizing"}));
            extensionCard("##card-canvas",{"画布背景组件","Canvas Background"},badge,
                installation!="installed" || phase=="error" || needAuth,
                {"提供实时画布背景图与缩略图预览支持（Generator 扩展）","Provides live canvas background and preview support (Generator)."},
                [&]{
                    if(phase=="waiting")line(t({"保存并关闭 Photoshop 后将自动完成安装。","Save and close Photoshop to complete installation."}),MenuTextRole::Secondary);
                    else if(phase=="permission")line(t({"需要一次 Windows 管理员授权写入 Generator 目录。","Requires Windows administrator approval to install."}),MenuTextRole::Secondary);
                    else if(phase=="authorizing")line(t({"请在弹出的 Windows 授权窗口中确认。","Confirm in the Windows approval dialog."}),MenuTextRole::Secondary);
                    else if(phase=="error")line(t({"安装未完成，可展开详情查看原因。","Installation did not complete. Open details to inspect."}),MenuTextRole::Secondary);
                    if(installation!="installed" || phase=="error" || needAuth){
                        primaryAction(needAuth?Label{"授权安装","Authorize install"}:Label{"立即安装","Install now"},
                            "canvas.authorize",idle());
                    }else{
                        action({"检查 / 重装","Check / Reinstall"},"canvas.authorize",idle());
                    }
                    ImGui::SameLine();
                    action(autoCanvas?Label{"自动安装：开","Auto-install: On"}:Label{"自动安装：关","Auto-install: Off"},
                        "canvas.auto",true,{{"enabled",!autoCanvas}});
                    ImGui::SameLine();
                    if(button(showCanvasDetails?Label{"收起详情","Hide details"}:Label{"详情","Details"}))
                        showCanvasDetails=!showCanvasDetails;
                    if(showCanvasDetails){
                        ImGui::Spacing();
                        hostList("canvas_install");
                    }
                });
        }

        // 4. Photoshop COM 默认版本卡片（同级展示）
        extensionCard("##card-com",{"Photoshop 默认版本 (COM)","Default Photoshop (COM)"},
            comDefaultName.empty()?std::string(t({"读取中","Loading"})):comDefaultName,false,{"",""},
            [&]{ com(); });

        // 5. 离线安装包卡片（同级展示）
        extensionCard("##card-packages",{"离线安装包","Offline Packages"},
            s({"uxp","bundled_version"}).empty()?std::string{}:("v"+s({"uxp","bundled_version"})),false,{"",""},
            [&]{ packages(); });

        // 6. 旧版输入法服务（仅残留注册时显示）
        if(flag({"input_service","registered"})){
            extensionCard("##card-input-service",{"旧版输入法服务","Legacy Input Service"},t({"可清理","Removable"}),true,
                {"检测到旧版遗留的系统输入法服务，建议移除以保持环境整洁","A legacy system input service registration was found and can be removed."},
                [&]{
                    action({"移除旧版服务（管理员）","Remove legacy service (admin)"},"input.service.remove",idle());
                });
        }
    }
    void packages(){
        if(button({"导入离线包","Import offline package"},canAct())){
            const auto path=chooseFile(owner,false,L"zip",nullptr);
            if(!path.empty()){
                packageToken.clear();packageDescription.clear();packageKind=uxp()?"uxp":"plugins";
                submit("package.preview",{{"kind",packageKind},{"path",path}});
            }
        }
        if(button({"安装已核验的包","Install verified package"},canAct() && idle() && !packageToken.empty())){
            submit(packageKind=="uxp"?"uxp.install":"plugin.install",{{"token",packageToken},{"photoshop_exe",photoshopPath}});
            packageToken.clear();packageDescription.clear();
        }
        if(button({"导出安装包","Export package"},canAct())){
            const auto path=chooseFile(owner,true,L"zip",L"PhotoshopMenu.zip");
            if(!path.empty())submit("package.export",{{"kind",uxp()?"uxp":"plugins"},{"path",path}});
        }
        action({"检查脚本更新","Check script updates"},"plugin.check",!uxp() && !s({"settings","update_url"}).empty());
        if(button({"下载并预览","Download and preview"},canAct() && !uxp())){
            packageToken.clear();packageDescription.clear();packageKind="plugins";submit("plugin.download");
        }
        fieldLine({"内置版本","Bundled version"},s({"uxp","bundled_version"}));
        fieldLine({"已安装版本","Installed version"},s({"uxp","version"}));
        line(packageDescription);
    }
    void com(){
        fieldLine({"当前默认版本","Current default"},comDefaultName,MenuTextRole::Control);
        if(!comDefaultPath.empty())line(comDefaultPath,MenuTextRole::Secondary);
        choose("##com-versions",comVersions,comId);
        action({"刷新","Refresh"},"photoshop.com.status");
        ImGui::SameLine();
        action({"设为默认","Set as default"},"photoshop.com.switch",idle() && !comId.empty(),{{"id",comId}});
        ImGui::SameLine();
        action({"恢复原设置","Restore original default"},"photoshop.com.restore",idle() && comCanRestore);
        if(!comDetails.empty()){
            if(button(showComDetails?Label{"收起详情","Hide details"}:Label{"查看详情","Show details"}))
                showComDetails=!showComDetails;
            if(showComDetails)report("##com-report",comDetails);
        }
    }
    static Label updateStatus(const std::string& phase){
        if(phase=="checking")return {"正在检查","Checking"};
        if(phase=="downloading")return {"正在下载","Downloading"};
        if(phase=="available")return {"有可用更新","Update available"};
        if(phase=="ready")return {"已下载并核验","Downloaded and verified"};
        if(phase=="current")return {"已是最新版本","Up to date"};
        if(phase=="installing")return {"正在退出后台以安装更新","Closing service to install update"};
        if(phase=="completed")return {"更新完成","Update complete"};
        if(phase=="rolled-back")return {"已回退上次更新","Update rolled back"};
        if(phase=="error")return {"更新未完成","Update incomplete"};
        return {"等待检查","Ready to check"};
    }
    void updates(){
        const auto phase=s({"application_update","phase"});
        const bool updating=phase=="checking" || phase=="downloading" || phase=="installing";
        const bool supported=flag({"application_update","supported"});
        const auto available=s({"application_update","available_version"});
        const auto release=s({"application_update","release","version"});
        const auto stagedVersion=s({"application_update","staged","version"});
        const bool staged=value({"application_update","staged","version"}).is_string() && !stagedVersion.empty();
        const auto current=s({"application_update","current"});
        const auto message=s({"application_update","message"});
        const auto error=s({"application_update","error"});
        std::string status=phase=="ready" && !staged?t({"需要重新下载","Download needed"}):
            message.empty()?t(updateStatus(phase)):message=="当前版本高于最新正式版"?
            t({"当前版本高于最新正式版","The current version is newer than the latest stable release"}):message;
        const auto& progress=value({"application_update","progress"});
        if(phase=="downloading" && progress.is_number_integer() && progress>=0 && progress<=100)
            status+="  "+progress.dump()+"%";
        const bool hasAvailable=flag({"application_update","available"});
        const bool daily=flag({"application_update","auto_check"});

        extensionCard("##card-update",{"应用版本与更新","Application Updates"},status,phase=="error" || hasAvailable,
            {"检查并安装 GitHub 正式版本更新，更新期间保持 Photoshop 运行","Check and install official GitHub releases while Photoshop stays open."},
            [&]{
                if(ImGui::BeginTable("##upd-grid",2,ImGuiTableFlags_SizingStretchSame)){
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);fieldLine({"当前版本","Current version"},current.empty()?s({"version"}):current);
                    ImGui::TableSetColumnIndex(1);
                    if(!available.empty())fieldLine({"可更新至","Available"},available);
                    else if(!release.empty())fieldLine({"最新正式版","Latest release"},release);
                    if(staged){
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        if(staged)fieldLine({"待安装版本","Downloaded"},stagedVersion,MenuTextRole::Control);
                    }
                    ImGui::EndTable();
                }
                if(staged && !supported)line(t({"当前启动方式不支持安装更新。","Updates cannot be installed from this launch mode."}),MenuTextRole::Secondary);
                if(staged && !draft.empty())line(t({"安装前请保存或取消设置改动。","Save or cancel settings changes before installing."}),MenuTextRole::Secondary);
                if(error!=message)line(error,MenuTextRole::Secondary);
                ImGui::Spacing();
                if(staged || hasAvailable){
                    if(staged){
                        primaryAction({"安装并重启后台","Install & restart"},"application.update.install",
                            !updating && supported && staged && draft.empty() && idle() && !flag({"menu","visible"})
                            && !flag({"photoshop","uxp_recovery","active"}));
                        ImGui::SameLine();
                    }else{
                        primaryAction({"下载并校验","Download & verify"},"application.update.download",!updating && hasAvailable);
                        ImGui::SameLine();
                    }
                }
                if(!hasAvailable && !staged)
                    primaryAction({"检查应用更新","Check for updates"},"application.update.check",!updating);
                else
                    action({"重新检查","Recheck"},"application.update.check",!updating);
                ImGui::SameLine();
                action(daily?Label{"每日检查：开","Daily check: On"}:Label{"每日检查：关","Daily check: Off"},
                    "application.update.auto",phase!="installing",{{"enabled",!daily}});
            });

        const auto& notes=value({"application_update","release","notes"});
        if(release.empty() || !notes.is_string() || notes.get_ref<const std::string&>().empty()){
            releaseNotesVersion.clear();
            return;
        }
        const bool expanded=releaseNotesVersion==release;
        if(button(expanded?Label{"收起发行说明","Hide release notes"}:Label{"查看发行说明","Release notes"}))
            releaseNotesVersion=expanded?std::string{}:release;
        if(releaseNotesVersion==release)line(notes.get_ref<const std::string&>(),MenuTextRole::Secondary);
    }
    static int diagnosticCount(const Json& value,int maximum){
        return value.is_number_integer() && value>=0 && value<=maximum?value.get<int>():-1;
    }
    void updateDiagnosticClock(Clock::time_point now){
        diagnosticClock.observe(value({"diagnostics","phase"})=="collecting",
            diagnosticCount(value({"diagnostics","remaining_ms"}),30000),now);
    }
    static Label diagnosticStatus(const Json& phase,const Json& stage,bool partial){
        if(phase=="collecting"){
            if(stage=="prepare")return {"准备切回 Photoshop","Get ready to switch to Photoshop"};
            if(stage=="sampling")return {"正在采集按键与窗口状态","Collecting shortcut and window activity"};
            if(stage=="processing")return {"正在整理诊断报告","Preparing the diagnostic report"};
            if(stage=="uxp")return {"正在检查 UXP 安装与加载","Checking UXP installation and loading"};
            if(stage=="runtime")return {"正在检查运行状态和图层读取","Checking runtime and layer reads"};
            return {"正在准备只读诊断","Preparing read-only checks"};
        }
        if(phase=="completed")return partial?Label{"部分检测未完成，可导出已有报告","Some checks did not complete. Report available."}:
            Label{"诊断完成，可导出报告","Diagnostics complete. Report available."};
        if(phase=="failed")return {"诊断未完成，请查看运行日志","Diagnostics failed. Check the service log."};
        if(phase=="cancelled")return {"诊断已取消","Diagnostics cancelled"};
        return {"尚未采集诊断","No diagnostics collected"};
    }
    static Label diagnosticFinding(const Json& value){
        if(value=="uxp_loaded")return {"UXP 已连接","UXP is connected"};
        if(value=="uxp_files_missing")return {"未找到当前用户的 UXP 插件文件","UXP plugin files for this user were not found"};
        if(value=="uxp_registration_missing")return {"缺少插件加载登记，请保存并关闭 Photoshop 后修复",
            "Plugin registration is missing. Save and close Photoshop before repairing it."};
        if(value=="uxp_registration_disabled")return {"插件加载登记已禁用，可在插件管理中修复并启用",
            "Plugin registration is disabled. Repair and enable it in Plugins."};
        if(value=="uxp_registration_invalid")return {"插件加载登记异常，已保留原文件，请在插件管理中核对",
            "Plugin registration is invalid. Review it in Plugins. Existing files were retained."};
        if(value=="uxp_registration_outdated")return {"插件加载登记待同步，请保存并关闭 Photoshop 后修复",
            "Plugin registration needs updating. Save and close Photoshop before repairing it."};
        if(value=="uxp_current_host_logs_unavailable")return {"未取得本次 Photoshop 启动后的加载日志",
            "Plugin loading logs since the current Photoshop launch are unavailable"};
        if(value=="uxp_user_external_scan_not_observed")return {"本次启动日志未记录 External 目录扫描，加载原因待核对",
            "The launch log has no External folder scan entry. The loading cause remains unconfirmed."};
        return {"插件加载尚待核对，请查看报告","Plugin loading is unconfirmed. Review the report."};
    }
    void diagnostics(){
        const Label scopes[]={{"综合检测","Full check"},{"菜单与快捷键","Menu and shortcuts"},{"UXP安装与加载","UXP installation and loading"},
            {"运行与图层读取","Runtime and layer reads"}};
        const char* scopeIds[]={"all","menu","uxp","runtime"};
        const auto& phase=value({"diagnostics","phase"});
        const auto& stage=value({"diagnostics","stage"});
        const bool collecting=phase=="collecting";
        const bool mayStart=!collecting && !flag({"stability","active"});
        ImGui::BeginDisabled(!mayStart || !canAct());
        tabs("##diagnostics-scope",scopes,diagnosticScope);
        ImGui::EndDisabled();

        const auto scope=collecting?s({"diagnostics","scope"}):std::string(scopeIds[diagnosticScope]);
        if((scope=="all" || scope=="menu") && (!collecting || stage=="prepare" || stage=="starting" || stage=="sampling")){
            line(t(collecting?Label{"切回 Photoshop，点击画布或图层列表，采集时依次按下方两个键。",
                "Switch to Photoshop and click the canvas or Layers panel. Press these keys in order during sampling."}:
                Label{"开始后有 5 秒切回 Photoshop。点击画布或图层列表，采集时依次按下方两个键。",
                "After starting, you have 5 seconds to switch to Photoshop. Click the canvas or Layers panel, then press these keys during sampling."}),
                MenuTextRole::Secondary);
            const auto trigger=::shortcut(s({"settings","shortcuts","toggle"}));
            if(!trigger.empty())line(trigger+"  /  F",MenuTextRole::Shortcut);
        }
        std::string summary=t(diagnosticStatus(phase,stage,flag({"diagnostics","partial"})));
        const int seconds=diagnosticClock.seconds(Clock::now());
        if(seconds>0)summary+="  "+std::to_string(seconds)+t({" 秒"," s"});
        line(summary,MenuTextRole::Control);
        if(collecting && stage=="sampling"){
            const int total=diagnosticCount(value({"diagnostics","samples_total"}),10);
            const int done=diagnosticCount(value({"diagnostics","samples_done"}),total);
            if(total>0 && done>=0)fieldLine({"采样","Samples"},std::to_string(done)+" / "+std::to_string(total),
                MenuTextRole::Secondary);
        }
        struct Component{const char* id;Label label;};
        const Component components[]={{"menu",scopes[1]},{"uxp",scopes[2]},{"runtime",scopes[3]},
            {"input",{"Hook 与输入保护","Hook and input protection"}}};
        const auto& states=value({"diagnostics","components"});
        for(const auto& component:components){
            const auto& result=valueAt(states,{component.id});
            if(result.is_string())fieldLine(component.label,t(result=="collecting"?Label{"检测中","Checking"}:
                result=="completed"?Label{"已完成","Completed"}:result=="failed"?Label{"未完成","Incomplete"}:
                Label{"待核对","Unconfirmed"}),MenuTextRole::Secondary);
        }
        const auto& findings=value({"diagnostics","findings"});
        if(findings.is_array())for(const auto& finding:findings)
            if(finding.is_string())line(t(diagnosticFinding(finding)),MenuTextRole::Secondary);
        if(flag({"input_diagnostics","integrity","mismatch"})){
            const auto msg=s({"input_diagnostics","integrity","message"});
            if(!msg.empty())line(msg,MenuTextRole::Control);
            if(!flag({"input_diagnostics","integrity","elevated_photoshop"}))
                action({"通过桌面重新启动后台","Restart via Desktop"},"service.restart.desktop");
        } else if(flag({"input_diagnostics","hook_blocked"})){
            line(t({"快捷键通道被系统阻止，请检查权限并通过桌面重启后台。","Shortcut hook is blocked by Windows; restart from desktop."}),MenuTextRole::Control);
            action({"通过桌面重新启动后台","Restart via Desktop"},"service.restart.desktop");
        }
        if(flag({"input_diagnostics","slow_external_hook","active"})){
            const auto slowMsg=s({"input_diagnostics","slow_external_hook","message"});
            if(!slowMsg.empty())line(slowMsg,MenuTextRole::Control);
            line(t({"排查建议：逐个退出输入法以外的常驻工具（远程控制、截图、键鼠驱动、宏工具、游戏覆盖层），对照提示是否消失。",
                "Tip: Exit non-IME resident tools one by one (remote control, screenshot, input drivers, macro tools, overlays) and check whether the warning clears."}),
                MenuTextRole::Secondary);
        }
        const auto& hookHealth=value({"input_diagnostics","health"});
        if(hookHealth.is_object() && hookHealth.contains("hook_thread_gap_ms")){
            const auto hookGap=text(valueAt(hookHealth,{"hook_thread_gap_ms"}));
            const auto ctrlGap=hookHealth.contains("control_thread_gap_ms")?text(valueAt(hookHealth,{"control_thread_gap_ms"})):"-";
            fieldLine({"钩子 / 控制线程间隔","Hook / Control thread gap"},hookGap+" ms / "+ctrlGap+" ms",MenuTextRole::Secondary);
        }
        if(value({"input_diagnostics","second_channel_attached"}).is_boolean())
            fieldLine({"PS 第二通道","PS second channel"},
                t(flag({"input_diagnostics","second_channel_attached"})?Label{"已附着（只观察）","Attached (observe-only)"}:Label{"未附着","Unavailable"}),
                MenuTextRole::Secondary);
        const auto& lastMissed=value({"input_diagnostics","last_missed_in_ps"});
        if(lastMissed.is_object())
            fieldLine({"最近 PS 内漏键","Last PS missed Caps"},
                text(valueAt(lastMissed,{"window_class"}))+" · PID "+text(valueAt(lastMissed,{"pid"})),MenuTextRole::Secondary);
        const auto& lastDeaf=value({"input_diagnostics","last_deaf"});
        if(lastDeaf.is_object())
            fieldLine({"最近 Hook 失聪","Last hook deafness"},
                "L"+text(valueAt(lastDeaf,{"level"}))+" · "+text(valueAt(lastDeaf,{"duration_ms"}))+" ms",MenuTextRole::Secondary);
        const auto& lastRec=value({"input_diagnostics","last_reconciled"});
        if(lastRec.is_object())
            fieldLine({"最近键态自愈","Last key reconcile"},
                text(valueAt(lastRec,{"reason"}))+" · "+text(valueAt(lastRec,{"count"})),MenuTextRole::Secondary);

        action({"开始只读诊断","Run read-only diagnostics"},"diagnostics.start",mayStart,{{"scope",scopeIds[diagnosticScope]}});
        exportReport({"导出统一报告","Export diagnostics report"},"diagnostics.export",flag({"diagnostics","ready"}));
        exportReport({"导出自检报告","Export health report"},"version.health.export",flag({"version_health","ready"}));
        if(flag({"version_health","attention"}) && !flag({"version_health","acknowledged"}))
            action({"标为已读","Mark as read"},"version.health.acknowledge");
        if(button(showDiagnosticDetails?Label{"收起诊断详情","Hide diagnostic details"}:
            Label{"诊断详情","Diagnostic details"}))showDiagnosticDetails=!showDiagnosticDetails;
        if(showDiagnosticDetails)report("##diagnostic-report",details({"diagnostics","input_diagnostics","version_health"}));
    }
    void stability(){
        const Label profiles[]={{"标准：3轮，24次新增图层","Standard: 3 rounds, 24 new layers"},
            {"持续：10轮，80次新增图层","Extended: 10 rounds, 80 new layers"}};
        tabs("##stability-profile",profiles,testProfile);
        action({"开始测试","Start tests"},"stability.start",idle() && !flag({"stability","active"}),{{"profile",testProfile?"extended":"standard"}});
        action({"停止后续测试","Stop further tests"},"stability.stop",flag({"stability","active"}));
        action({"清理测试文档","Clean up test documents"},"stability.cleanup",flag({"stability","cleanup_available"}));
        exportReport({"导出测试报告","Export stability report"},"stability.export");
        line(t({"使用临时文档测试菜单和图层操作。测试期间请勿操作 Photoshop。",
            "The tests use temporary documents. Leave Photoshop idle while they run."}),MenuTextRole::Secondary);
        report("##stability-report",details({"stability"}));
    }
    void tasks(){
        Rows rows;
        const auto& tasks=value({"tasks","items"});
        if(tasks.is_array())for(const auto& task:tasks){
            const auto id=text(valueAt(task,{"id"}));
            if(!id.empty())rows.emplace_back(text(valueAt(task,{"label"}))+"  "+text(valueAt(task,{"state_label"})),id);
        }
        if(!taskSelectionInitialized && !rows.empty()){taskId=rows.front().second;taskSelectionInitialized=true;}
        choose("##task-list",rows,taskId);
        const Json* selected=nullptr;
        if(tasks.is_array())for(const auto& task:tasks)if(valueAt(task,{"id"})==taskId){selected=&task;break;}
        action({"取消任务","Cancel task"},"tasks.cancel",selected!=nullptr,{{"id",taskId}});
        uxpRecovery();
        exportReport({"导出任务诊断","Export task diagnostics"},"tasks.list");
        if(selected)report("##task-report",selected->dump(2));
    }
    void logs(){
        action({"刷新日志","Refresh logs"},"logs.read");
        report("##log-report",logText);
    }
public:
    explicit Panel(HWND window,DWORD parent):owner(window),backendPid(parent),pipe(parent){}
    bool tick(bool visible){
        bool changed=false;
        const auto response=pipe.poll();
        if(!response.is_null()){handle(response);changed=true;}
        if(pipe.failed && !reportedTransportFailure){
            reportedTransportFailure=true;
            if(expectingDisconnect){
                PostMessageW(owner,WM_CLOSE,0,0);
                return false;
            }
            notice=t({"后台连接已断开，请核对操作结果后重新打开管理窗口。",
                      "The service connection closed. Verify the result before reopening management."});
            return true;
        }
        if(!pending.empty() && Clock::now()-sent>std::chrono::seconds(52) && !slow){
            slow=true;
            notice=t({"仍在等候结果，请勿重复执行。","Still waiting for the result. Avoid repeating the action."});
            return true;
        }
        if(pending.empty())slow=false;
        const auto now=Clock::now();
        if(visible && page()==Page::Diagnostics){
            const int seconds=diagnosticClock.seconds(now);
            if(seconds!=lastDiagnosticSeconds){
                changed=true;
                lastDiagnosticSeconds=seconds;
            }
        }
        if(visible && !pipe.failed && pending.empty()){
            if(!queuedAction.empty()){
                const std::string act=std::move(queuedAction);
                const Json args=std::move(queuedArgs);
                queuedAction.clear();queuedArgs=Json::object();
                submit(act.c_str(),args);
                changed=true;
            }else if(now>=refresh)submit("status");
            else if(connected() && page()==Page::Plugins && !comLoaded){
                comLoaded=true;
                submit("photoshop.com.status");
                changed=true;
            }else if(connected() && page()==Page::Logs && !logsLoaded){
                logsLoaded=true;
                submit("logs.read");
                changed=true;
            }else if(now>=shortcutCheckAfter){
                const auto shortcuts=shortcutDraft();
                if(!shortcuts.is_null() && shortcuts!=checkedShortcuts && shortcuts!=requestedShortcuts){
                    requestedShortcuts=shortcuts;
                    submit(shortcutCheckAction,{{"shortcuts",shortcuts}});
                    changed=true;
                }
            }
        }
        return changed;
    }
    std::string currentTheme()const{return s({"photoshop","ui_theme"});}
    std::string fontSize()const{return s({"photoshop","ui_font_size"});}
    void render(ImVec2 size,float dpi){
        scale=dpi;
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(size);
        MenuControls::PanelStyle controls(scale);
        ImGui::Begin("##manager",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
        if(tabs("##manager-groups",groups,group,true))tab=0;
        const char* languageButton=isEnglish?"中文":"EN";
        const std::string version=s({"version"});
        const std::string verLabel=version.empty()?std::string{}:("v"+version);
        {
            const auto& style=ImGui::GetStyle();
            const float langW=ImGui::CalcTextSize(languageButton).x+2*style.FramePadding.x;
            const float verW=verLabel.empty()?0.f:(ImGui::CalcTextSize(verLabel.c_str()).x+2*style.FramePadding.x+style.ItemSpacing.x);
            const float rightTotal=langW+verW;
            const float targetX=ImGui::GetWindowContentRegionMax().x-rightTotal;
            if(targetX>ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+style.ItemSpacing.x)
                ImGui::SameLine(targetX);
            else ImGui::SameLine();
            if(!verLabel.empty()){
                navigation({verLabel.c_str(),verLabel.c_str()},4,0);
                ImGui::SameLine();
            }
            action({languageButton,languageButton},"language.set",draft.empty(),{{"language",isEnglish?"zh-CN":"en"}});
        }
        if(group==5)tabs("##manager-logs",logTabs,tab);
        float footer=0;
        if(!notice.empty()){
            MenuTextStyle typography(MenuTextRole::Secondary);
            footer=ImGui::CalcTextSize(notice.c_str(),nullptr,false,ImGui::GetContentRegionAvail().x).y+ImGui::GetStyle().ItemSpacing.y;
        }
        const auto selected=page();
        ImGui::PushID(int(selected));
        ImGui::BeginChild("##management-page",{0,footer>0?-footer:0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
        switch(selected){
        case Page::Overview: overview();break;
        case Page::Shortcuts:case Page::Settings: settings(selected);break;
        case Page::Plugins: plugins();break;
        case Page::Updates: updates();break;
        case Page::Logs: logs();break;
        case Page::Diagnostics: diagnostics();break;
        case Page::Tasks: tasks();break;
        case Page::Stability: stability();break;
        }
        ImGui::EndChild();
        ImGui::PopID();
        line(notice,MenuTextRole::Secondary);
        ImGui::End();
    }
};
} // namespace ManagerPanel
