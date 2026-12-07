#pragma once
#include <shobjidl.h>

namespace ManagerPanel {
inline constexpr wchar_t title[]=L"151500px-menu — 后台管理";
inline constexpr float minWidth=560, minHeight=320;

struct Label {
    const char* chinese;
    const char* english;
    const char* get(bool englishMode)const{return englishMode?english:chinese;}
};
enum class Page { Overview, Shortcuts, Behavior, Advanced, Plugins, Packages, Com, Updates, Diagnostics, Stability, Tasks, Logs };
inline constexpr Label groups[]={{"概览","Overview"},{"菜单设置","Menu settings"},{"插件管理","Plugins"},{"维护","Maintenance"}};
inline constexpr Label settingsTabs[]={{"快捷键","Shortcuts"},{"菜单行为","Menu behavior"},{"高级设置","Advanced"}};
inline constexpr Label pluginTabs[]={{"组件安装","Components"},{"离线安装包","Offline packages"},{"Photoshop COM 默认版本","Default Photoshop COM version"}};
inline constexpr Label maintenanceTabs[]={{"应用更新","App updates"},{"诊断","Diagnostics"},{"自动稳定性测试","Stability tests"},{"最近任务","Recent tasks"},{"日志","Logs"}};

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
        const std::string request=Json{{"id",++requestId},{"action",action},{"args",args}}.dump()+'\n';
        DWORD wrote=0;
        if(request.size()>maxRequest || !WriteFile(output,request.data(),DWORD(request.size()),&wrote,nullptr) || wrote!=request.size()){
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
    Pipe pipe;
    float scale=1.f;
    Json state=Json::object(),draft=Json::object();
    int group=0,tab=0,diagnosticScope=0,testProfile=0;
    std::string pending,notice,photoshopPath,logText,packageToken,packageKind,packageDescription,taskId,comId,comDetails;
    Rows comVersions;
    Clock::time_point refresh{},sent{};
    bool isEnglish=false,taskSelectionInitialized=false,reportedTransportFailure=false,slow=false;

    const char* t(Label label)const{return label.get(isEnglish);}
    auto value(std::initializer_list<const char*> keys)const->const Json&{return valueAt(state,keys);}
    std::string s(std::initializer_list<const char*> keys)const{return text(value(keys));}
    bool flag(std::initializer_list<const char*> keys)const{return yes(value(keys));}
    bool connected()const{return !state.empty() && !pipe.failed;}
    bool canAct()const{return connected() && pending.empty();}
    bool idle()const{return !flag({"photoshop","busy"}) && !flag({"photoshop_start","active"});}
    bool uxp()const{return value({"photoshop","execution_backend"})=="uxp-local-files";}
    Page page()const{
        return group==0?Page::Overview:group==1?static_cast<Page>(int(Page::Shortcuts)+tab):
            group==2?static_cast<Page>(int(Page::Plugins)+tab):static_cast<Page>(int(Page::Updates)+tab);
    }
    bool navigation(Label name,int toGroup,int toTab){
        if(!button(name))return false;
        group=toGroup;tab=toTab;return true;
    }
    template<size_t N> bool tabs(const char* id,const Label (&labels)[N],int& selected){
        const char* names[N];
        for(size_t i=0;i<N;++i)names[i]=t(labels[i]);
        for(const char* name:names)requireText(name);
        return MenuControls::segments(id,names,selected,scale);
    }
    bool button(Label label,bool enabled=true){
        const char* name=t(label);requireText(name);
        ImGui::BeginDisabled(!enabled);
        const bool pressed=MenuControls::button(name,scale);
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
    void fieldLine(Label label,const std::string& value){line(std::string(t(label))+"  "+(value.empty()?"—":value));}
    void action(Label label,const char* command,bool enabled=true,const Json& args=Json::object()){
        if(button(label,enabled && canAct()))submit(command,args);
    }
    void submit(const char* action,const Json& args=Json::object()){
        if(!pending.empty() || !pipe.send(action,args))return;
        pending=action;
        sent=Clock::now();
        if(pending!="status")notice=t({"正在处理…","Working…"});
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
        refresh=Clock::now()+std::chrono::milliseconds(action=="status"?2500:0);
        if(!yes(valueAt(response,{"ok"}))){notice=text(valueAt(response,{"error"}));return;}
        const auto& data=valueAt(response,{"data"});
        if(action=="status"){
            if(!data.is_object())return;
            state=data;
            if(draft.empty())isEnglish=s({"language"}).rfind("en",0)==0;
            return;
        }
        notice=text(valueAt(data,{"message"}));
        if(notice.empty())notice=t({"操作完成","Done"});
        if(action=="settings.patch")draft.clear();
        if(action=="package.preview" || action=="plugin.download")rememberPackage(data);
        if(action=="logs.read")logText=text(valueAt(data,{"text"}));
        if(action=="photoshop.com.status"){
            comVersions.clear();
            const auto& versions=valueAt(data,{"versions"});
            if(versions.is_array())for(const auto& item:versions){
                const auto id=text(valueAt(item,{"id"}));
                if(!id.empty())comVersions.emplace_back(text(valueAt(item,{"name"}))+"  "+text(valueAt(item,{"version"})),id);
            }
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
    void exportReport(Label label,const char* reportName){
        if(!button(label,canAct()))return;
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
    void edit(const char* key,Label label,const char* binding=nullptr){
        ImGui::PushID(key);
        const auto current=text(field(key,binding));
        auto edited=current;
        editField("##setting",label,edited);
        if(current!=edited)draft[key]=std::move(edited);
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

    void overview(){
        const bool active=flag({"photoshop","connected"});
        line(t(connected()?Label{"后台在线","Service online"}:Label{"正在连接后台…","Connecting to service…"}),MenuTextRole::Secondary);
        fieldLine({"Photoshop 连接","Photoshop connection"},t(!active?Label{"未连接","Disconnected"}:
            flag({"photoshop","busy"})?Label{"操作进行中","Working"}:
            flag({"photoshop","uxp_ready"})?Label{"已就绪","Ready"}:Label{"等待插件加载","Waiting for plugin"}));
        if(!active)action({"启动 Photoshop","Start Photoshop"},"photoshop.start",idle());
        action({"刷新连接状态","Refresh status"},"status",true,{{"refresh",true}});
        action({"重启后台","Restart service"},"service.restart",idle());
        ImGui::Spacing();
        const auto path=s({"photoshop","document"});
        line(path.empty()?t({"Photoshop 首页","Photoshop home"}):path);
        fieldLine({"唤出菜单","Open menu"},s({"settings","shortcuts","toggle"}));
        fieldLine({"Photoshop","Photoshop"},s({"photoshop","photoshop_version"}));
        fieldLine({"执行插件","Execution plugin"},s({"photoshop","uxp_version"}));
        fieldLine({"操作菜单","Action menu"},t(!flag({"settings","enabled"})?Label{"已暂停","Paused"}:
            flag({"menu","ready"})?Label{"已启用","Enabled"}:Label{"准备中","Starting"}));
        fieldLine({"UXP 执行插件","UXP execution plugin"},s({"uxp","version"}));
        fieldLine({"诊断滤镜","Diagnostic filter"},s({"filter_install","message"}));
        navigation(groups[2],2,0);ImGui::SameLine();navigation({"设置快捷键","Set shortcuts"},1,0);
        navigation({"切换 Photoshop 版本","Switch Photoshop version"},2,2);ImGui::SameLine();
        navigation({"查看日志","View logs"},3,4);
        action({"退出后台服务","Quit service"},"service.quit",idle());
    }
    void settings(Page selected){
        if(button({"保存","Save"},!draft.empty() && canAct()))submit("settings.patch",{{"settings",draft}});
        ImGui::SameLine();
        if(button({"取消","Cancel"},!draft.empty() && (pending.empty() || pending=="status")))draft.clear();
        ImGui::BeginDisabled(!connected() || (!pending.empty() && pending!="status"));
        if(selected==Page::Shortcuts){
            struct Shortcut{const char* key;Label caption;};
            constexpr Shortcut shortcuts[]={
                {"toggle",{"按住唤出 / 松开执行","Hold to open / release to run"}},{"hide",{"收起菜单","Close menu"}},
                {"select",{"选择组内图层","Select layers in group"}},{"color",{"橙色图层标签","Orange layer label"}},
                {"moveToTop",{"移到顶部","Move to top"}},{"moveToBottom",{"移到底部","Move to bottom"}},
                {"selectAbove",{"单选上一个图层","Select previous layer"}},{"selectBelow",{"单选下一个图层","Select next layer"}},
                {"extendAbove",{"向上扩展多选","Extend selection up"}},{"extendBelow",{"向下扩展多选","Extend selection down"}},
                {"copyStyle",{"复制图层样式","Copy layer style"}},{"pasteStyle",{"粘贴图层样式","Paste layer style"}},
                {"editStyle",{"打开图层样式","Open layer style"}},{"convertSmartObject",{"转换为智能对象","Convert to smart object"}},
                {"cutMove",{"剪切移动图层","Cut and move layers"}},
            };
            for(const auto& item:shortcuts)edit((std::string("shortcuts.")+item.key).c_str(),item.caption,item.key);
        }else if(selected==Page::Behavior){
            editToggle("enabled",{"启用菜单与快捷键","Enable menu and shortcuts"});
            editToggle("ime_hook",{"启用输入法钩子","Enable IME hook"});
            editToggle("right_click_hide",{"在菜单内右键收起","Right-click to dismiss menu"});
            editToggle("remote_compatibility",{"远程操作兼容","Remote control compatibility"});
            editToggle("open_control_on_start",{"启动时打开后台管理","Open management on launch"});
        }else{
            line(t({"菜单渲染","Menu rendering"}),MenuTextRole::Control);
            const Label modes[]={{"CPU","CPU"},{"自动","Automatic"},{"GPU","GPU"}};
            const char* values[]={"cpu","auto","gpu"};
            const auto& mode=field("render_mode");
            int selectedMode=mode=="gpu"?2:mode=="auto"?1:0;
            if(tabs("##render",modes,selectedMode))draft["render_mode"]=values[selectedMode];
            edit("gradient_layer_tint",{"渐变图层高亮颜色","Gradient layer highlight"});
            edit("update_url",{"更新清单 HTTPS 地址","HTTPS update manifest address"});
            editNumber("menu_width",{"菜单宽度","Menu width"},360,300,1200);
            editNumber("menu_height",{"菜单高度","Menu height"},300,240,1000);
        }
        ImGui::EndDisabled();
    }
    void plugins(){
        editField("##photoshop-path",{"Photoshop.exe 完整路径","Full Photoshop.exe path"},photoshopPath);
        action({"安装内置插件","Install built-in plugin"},"uxp.install",idle() && uxp(),{{"photoshop_exe",photoshopPath}});
        const bool enabled=flag({"uxp","enabled"});
        action(enabled?Label{"禁用插件","Disable plugin"}:Label{"启用插件","Enable plugin"},
            enabled?"uxp.disable":"uxp.enable",idle() && uxp() && flag({"uxp","installed"}));
        action({"修复并启用加载登记","Repair and enable registration"},"uxp.repair-registration",idle() && uxp() && flag({"uxp","registration","needs_repair"}));
        action({"应用插件名称语言","Apply plugin name language"},"uxp.apply-language",idle() && uxp() && flag({"uxp","language_pending"}));
        action({"回退上次安装","Roll back installation"},uxp()?"uxp.rollback":"plugin.rollback",idle());
        action({"卸载","Uninstall"},uxp()?"uxp.uninstall":"plugin.uninstall",idle());
        const bool autoUxp=flag({"uxp_auto_update","enabled"}),autoFilter=flag({"filter_install","enabled"});
        action(autoUxp?Label{"关闭 UXP 自动更新","Turn off UXP auto-update"}:Label{"开启 UXP 自动更新","Turn on UXP auto-update"},
            "uxp.auto",true,{{"enabled",!autoUxp}});
        action(autoFilter?Label{"关闭滤镜自动安装","Turn off filter auto-install"}:Label{"开启滤镜自动安装","Turn on filter auto-install"},
            "filter.auto",true,{{"enabled",!autoFilter}});
        action({"授权安装滤镜","Authorize filter installation"},"filter.authorize",idle());
        action({"卸载输入法服务（管理员）","Remove input service (administrator)"},"input.service.remove",idle() && flag({"input_service","registered"}));
        fieldLine({"UXP 执行插件","UXP execution plugin"},s({"uxp","version"})+"  "+t(enabled?Label{"已启用","Enabled"}:Label{"已暂停","Paused"}));
        line(s({"uxp","plugin_dir"}),MenuTextRole::Secondary);
        fieldLine({"诊断滤镜","Diagnostic filter"},s({"filter_install","message"}));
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
        choose("##com-versions",comVersions,comId);
        action({"刷新","Refresh"},"photoshop.com.status");
        action({"设为默认","Set as default"},"photoshop.com.switch",idle() && !comId.empty(),{{"id",comId}});
        action({"恢复原设置","Restore original default"},"photoshop.com.restore",idle());
        report("##com-report",comDetails);
    }
    void updates(){
        action({"检查应用更新","Check for app updates"},"application.update.check");
        action({"下载更新","Download update"},"application.update.download",flag({"application_update","available"}));
        action({"安装更新","Install update"},"application.update.install",idle() && value({"application_update","staged"}).is_object());
        const bool daily=flag({"application_update","auto_check"});
        action(daily?Label{"关闭每日检查","Turn off daily checks"}:Label{"开启每日检查","Turn on daily checks"},
            "application.update.auto",true,{{"enabled",!daily}});
        fieldLine({"当前版本","Current version"},s({"version"}));
        fieldLine({"可用版本","Available version"},s({"application_update","available_version"}));
        line(s({"application_update","message"}));
        line(s({"application_update","error"}));
    }
    void diagnostics(){
        const Label scopes[]={{"综合检测","Full check"},{"菜单与快捷键","Menu and shortcuts"},{"UXP安装与加载","UXP installation and loading"},
            {"运行与图层读取","Runtime and layer reads"}};
        const char* scopeIds[]={"all","menu","uxp","runtime"};
        tabs("##diagnostics-scope",scopes,diagnosticScope);
        action({"开始只读诊断","Run read-only diagnostics"},"diagnostics.start",!flag({"stability","active"}),{{"scope",scopeIds[diagnosticScope]}});
        exportReport({"导出统一报告","Export diagnostics report"},"diagnostics.export");
        exportReport({"导出自检报告","Export health report"},"version.health.export");
        action({"标为已读","Mark as read"},"version.health.acknowledge");
        report("##diagnostic-report",details({"diagnostics","input_diagnostics","version_health"}));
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
        action({"核对 UXP 任务结果","Reconcile UXP task results"},"tasks.reconcile",uxp());
        exportReport({"导出任务诊断","Export task diagnostics"},"tasks.list");
        if(selected)report("##task-report",selected->dump(2));
    }
    void logs(){
        action({"刷新日志","Refresh logs"},"logs.read");
        report("##log-report",logText);
    }
public:
    explicit Panel(HWND window,DWORD parent):owner(window),pipe(parent){}
    bool tick(bool visible){
        bool changed=false;
        const auto response=pipe.poll();
        if(!response.is_null()){handle(response);changed=true;}
        if(pipe.failed && !reportedTransportFailure){
            reportedTransportFailure=true;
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
        if(visible && !pipe.failed && pending.empty() && Clock::now()>=refresh)submit("status");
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
        if(tabs("##manager-groups",groups,group))tab=0;
        const char* languageButton=isEnglish?"简体中文":"English";
        continueRow(languageButton);
        action({languageButton,languageButton},"language.set",draft.empty(),{{"language",isEnglish?"zh-CN":"en-US"}});
        const std::string version=s({"version"});
        if(!version.empty()){
            const std::string label="v"+version;
            continueRow(label.c_str());
            navigation({label.c_str(),label.c_str()},3,0);
        }
        if(group==1)tabs("##manager-settings",settingsTabs,tab);
        else if(group==2)tabs("##manager-plugins",pluginTabs,tab);
        else if(group==3)tabs("##manager-maintenance",maintenanceTabs,tab);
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
        case Page::Shortcuts:case Page::Behavior:case Page::Advanced: settings(selected);break;
        case Page::Plugins: plugins();break;
        case Page::Packages: packages();break;
        case Page::Com: com();break;
        case Page::Updates: updates();break;
        case Page::Diagnostics: diagnostics();break;
        case Page::Stability: stability();break;
        case Page::Tasks: tasks();break;
        case Page::Logs: logs();break;
        }
        ImGui::EndChild();
        ImGui::PopID();
        line(notice,MenuTextRole::Secondary);
        ImGui::End();
    }
};
} // namespace ManagerPanel
