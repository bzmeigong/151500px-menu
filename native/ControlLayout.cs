using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows.Forms;

sealed partial class ControlHost
{
    readonly Dictionary<string,Panel> sections = new Dictionary<string,Panel>();
    readonly FlowLayoutPanel header = Strip(), secondary = Strip();
    readonly Dictionary<string,Button> primaryLinks = new Dictionary<string,Button>();
    Dictionary<string,string[]> themes;
    string currentPage="overview", activeTheme, lastKnownTheme="dark";
    Font headingFont;
    Button versionLink, startButton, updateDownload, updateInstall;
    string startupNotice="";
    Label connection, document, shortcut, photoshopVersion, pluginVersion, renderer, component;
    static FlowLayoutPanel Strip() { return new FlowLayoutPanel { Dock=DockStyle.Top, AutoSize=true, WrapContents=true, Padding=new Padding(6,3,6,3) }; }
    Label Caption(string text,bool heading=false)
    {
        return new Label { Text=T(text), AutoSize=true, Margin=new Padding(4,6,6,4), Font=heading?headingFont:Font };
    }
    Button Link(Control bar,string text,Action action)
    {
        var b=new Button { Text=T(text), AutoSize=true, AutoSizeMode=AutoSizeMode.GrowAndShrink, FlatStyle=FlatStyle.Flat,
            Padding=new Padding(5,2,5,2), Margin=new Padding(2), Tag="link" };
        b.Paint+=(s,e)=>{if(Equals(b.Tag,"selected"))using(var pen=new Pen(b.FlatAppearance.BorderColor,2))e.Graphics.DrawLine(pen,0,b.Height-2,b.Width,b.Height-2);};
        b.Click+=(s,e)=>action();bar.Controls.Add(b);return b;
    }
    void InitializeNavigation()
    {
        headingFont=new Font(Font,FontStyle.Bold);
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("management.theme.json"))
        using(var reader=new StreamReader(stream))
            themes=client.Json.Deserialize<Dictionary<string,string[]>>(reader.ReadToEnd());
        Controls.Add(secondary);Controls.Add(header);
        header.SizeChanged+=(s,e)=>AlignHeader();
    }
    static void ClearChildren(Control control)
    {
        while(control.Controls.Count>0)control.Controls[0].Dispose();
    }
    string Group(string page)
    {
        if(page=="overview")return page;
        if(page=="settings" || page=="behavior" || page=="advanced")return "settings";
        return page=="plugins" || page=="packages" || page=="com"?"plugins":"updates";
    }
    void AlignHeader()
    {
        if(versionLink==null || versionLink.IsDisposed || !header.Controls.Contains(versionLink))return;
        int used=header.Padding.Horizontal+header.Controls.Cast<Control>().Sum(c=>c.PreferredSize.Width+c.Margin.Horizontal)-versionLink.Margin.Left;
        int space=Math.Max(4,header.ClientSize.Width-used-6);
        if(versionLink.Margin.Left!=space)versionLink.Margin=new Padding(space,2,2,2);
    }
    void BuildNavigation()
    {
        ClearChildren(header);primaryLinks.Clear();
        var icon=new PictureBox { Image=Icon.ToBitmap(), SizeMode=PictureBoxSizeMode.Zoom, Size=new Size(20,20), Margin=new Padding(2,5,0,0) };
        icon.Disposed+=(s,e)=>icon.Image.Dispose();header.Controls.Add(icon);
        header.Controls.Add(Caption("151500px-menu",true));
        foreach(var item in new[]{new[]{"overview","概览"},new[]{"settings","菜单设置"},new[]{"plugins","插件管理"},new[]{"updates","维护"}}){
            var id=item[0];primaryLinks[id]=Link(header,item[1],()=>ShowSection(id));
        }
        versionLink=Link(header,"v"+S("version"),()=>ShowSection("updates"));
        header.Controls.Add(Caption("后台在线"));
        var language=Link(header,english?"简体中文":"English",()=>{});
        language.Click+=async(s,e)=>await Act(async()=>{await client.Call("language.set",new { language=english?"zh-CN":"en-US" });});
        conditions[language]=()=>edited.Count==0;AlignHeader();
    }
    void ShowSection(string page)
    {
        if(!sections.ContainsKey(page))page="overview";
        currentPage=page;
        if(page!="overview" && notice.Text==startupNotice)notice.Text="";
        SuspendLayout();
        try {
            foreach(var item in sections)item.Value.Visible=item.Key==page;
            ClearChildren(secondary);
            string group=Group(page);
            foreach(var item in primaryLinks)item.Value.Tag=item.Key==group?"selected":"link";
            bool hasTabs=group!="overview";
            secondary.Visible=hasTabs;
            if(hasTabs){
                foreach(var item in sections.Where(x=>Group(x.Key)==group)){
                    string id=item.Key;Link(secondary,item.Value.AccessibleName,()=>ShowSection(id)).Tag=id==page?"selected":"link";
                }
            }
            activeTheme=null;ApplyPalette();
        } finally { ResumeLayout(true); }
        if(!loading)PaintState();
    }
    void BuildOverview()
    {
        var page=Page("overview","概览");reports["overview"].Visible=false;
        var toolbar=actions;page.Controls.Remove(toolbar);
        var scroll=new Panel { Dock=DockStyle.Fill, AutoScroll=true };page.Controls.Add(scroll);
        var stack=new TableLayoutPanel { Dock=DockStyle.Top, ColumnCount=1, AutoSize=true, Padding=new Padding(4) };
        stack.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));scroll.Controls.Add(stack);
        var card=new TableLayoutPanel { ColumnCount=1, Dock=DockStyle.Fill, AutoSize=true, Padding=new Padding(10), Tag="card" };
        card.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));stack.Controls.Add(card);
        var title=Strip();title.Controls.Add(Caption("Photoshop 连接",true));connection=Caption("");title.Controls.Add(connection);
        toolbar.Dock=DockStyle.None;toolbar.Margin=Padding.Empty;toolbar.Padding=Padding.Empty;title.Controls.Add(toolbar);card.Controls.Add(title);
        Button("启动 Photoshop",OpenOrStartPhotoshop,CanOpenOrStartPhotoshop);
        startButton=(Button)toolbar.Controls[0];
        Command("刷新连接状态","status",()=>!busy,()=>new {refresh=true});Command("重启后台","service.restart",()=>Idle);
        var file=Strip();document=Caption("",true);shortcut=Caption("");file.Controls.Add(document);file.Controls.Add(shortcut);card.Controls.Add(file);
        var stats=new TableLayoutPanel { ColumnCount=3, RowCount=2, AutoSize=true, Dock=DockStyle.Top };
        foreach(var name in new[]{"Photoshop","执行插件","操作菜单"}){
            stats.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,33.333f));stats.Controls.Add(Caption(name));
        }
        photoshopVersion=Caption("",true);pluginVersion=Caption("",true);renderer=Caption("",true);
        stats.Controls.Add(photoshopVersion);stats.Controls.Add(pluginVersion);stats.Controls.Add(renderer);card.Controls.Add(stats);
        var components=Strip();components.Controls.Add(Caption("组件安装",true));component=Caption("");components.Controls.Add(component);
        Link(components,"插件管理",()=>ShowSection("plugins"));stack.Controls.Add(components);
        var quick=Strip();Link(quick,"设置快捷键",()=>ShowSection("settings"));Link(quick,"切换 Photoshop 版本",()=>ShowSection("com"));
        Link(quick,"查看日志",()=>ShowSection("logs"));actions=quick;Command("退出后台服务","service.quit",()=>Idle);stack.Controls.Add(quick);
    }
    bool CanOpenOrStartPhotoshop()
    {
        return !Flag("photoshop","busy") && (!Flag("photoshop_start","active") ||
            (Flag("photoshop","connected") && S("photoshop_start","phase")=="unknown"));
    }
    string PhotoshopStartMessage()
    {
        string phase=S("photoshop_start","phase");
        if(phase=="" || phase=="idle" || phase=="ready" || phase=="already-running")return "";
        if(phase=="started" && (!Flag("photoshop","connected") || Flag("photoshop","uxp_ready")))return "";
        return S("photoshop_start","message");
    }
    async Task OpenOrStartPhotoshop()
    {
        if(WaitForSingleObject(parent,0)==258 && GetForegroundWindow()==Handle)
            AllowSetForegroundWindow(backendPid);
        var result=await client.Call("photoshop.start");
        if(IsDisposed)return;
        var startup=ControlClient.Get(result,"photoshop_start");
        if(startup!=null)state["photoshop_start"]=startup;
        var message=Convert.ToString(ControlClient.Get(result,"message"));
        notice.Text=startup!=null && message==S("photoshop_start","message")?"":T(message);
    }
    string ShortInstallStatus(string section)
    {
        var inst=S(section,"installation");
        if(inst=="installed")return T("已安装");
        if(inst=="partial")return T("待更新");
        if(inst=="missing")return T("未安装");
        var phase=S(section,"phase");
        if(phase=="current" || phase=="installed")return T("已安装");
        if(phase=="waiting")return T("待关闭 PS");
        if(phase=="permission" || phase=="authorizing")return T("待授权");
        return T("待检查");
    }
    void RefreshOverview()
    {
        bool connected=Flag("photoshop","connected");
        var phase=S("photoshop_start","phase");
        bool starting=Flag("photoshop_start","active") && (phase=="starting" || phase=="waiting-uxp");
        SetText(startButton,T(connected?"打开 Photoshop":starting?"正在启动…":"启动 Photoshop"));
        var previousStartupNotice=startupNotice;
        startupNotice=T(PhotoshopStartMessage());
        if(notice.Text=="" || notice.Text==previousStartupNotice)SetText(notice,startupNotice);
        SetText(connection,T(!connected?"未连接":Flag("photoshop","busy")?"操作进行中":Flag("photoshop","uxp_ready")?"已就绪":"等待插件加载"));
        var doc=S("photoshop","document");if(doc=="")doc=T("Photoshop 首页");
        SetText(document,doc);
        SetText(shortcut,T("唤出菜单")+"   "+S("settings","shortcuts","toggle"));
        SetText(photoshopVersion,S("photoshop","photoshop_version"));SetText(pluginVersion,S("photoshop","uxp_version"));
        SetText(renderer,T(!Flag("settings","enabled")?"已暂停":Flag("menu","ready")?"已启用":"准备中"));
        SetText(component,T("UXP 执行插件")+"   v"+S("uxp","version")+"     "+T("诊断滤镜")+"   "+ShortInstallStatus("filter_install")+"     "+T("画布背景")+"   "+ShortInstallStatus("canvas_install"));
    }
    bool UpdateInProgress()
    {
        var phase=S("application_update","phase");
        return phase=="checking" || phase=="downloading" || phase=="installing";
    }
    bool HasStagedUpdate() { return S("application_update","staged","version")!=""; }
    static string DisplayVersion(string value) { return value==""?"—":"v"+value; }
    void RefreshApplicationUpdate()
    {
        var current=S("application_update","current");
        if(current=="")current=S("version");
        var available=S("application_update","available_version");
        var release=S("application_update","release","version");
        var message=T(S("application_update","message"));
        var error=T(S("application_update","error"));
        var lines=new List<string>{T("当前版本")+"    "+DisplayVersion(current)};
        if(available!="" || release!="")
            lines.Add(T(available!=""?"可更新至":"上次查到的正式版")+"    "+DisplayVersion(available!=""?available:release));
        if(message!="")lines.Add(message);
        if(error!="" && error!=message)lines.Add(error);
        SetReport("updates",String.Join(Environment.NewLine,lines));
        updateDownload.Visible=updateInstall.Visible=Flag("application_update","available") || HasStagedUpdate();
    }
    void TestPhotoshopAndUpdateState()
    {
        var ps=new Dictionary<string,object>{{"connected",false},{"busy",false}};
        var start=new Dictionary<string,object>{{"phase","starting"},{"active",true},{"message","正在通过桌面 COM 助手启动 Photoshop"}};
        state["photoshop"]=ps;
        state["photoshop_start"]=start;
        RefreshOverview();
        if(startButton.Text!="正在启动…" || CanOpenOrStartPhotoshop() || startupNotice!=S("photoshop_start","message"))
            throw new InvalidOperationException("Cold startup UI is invalid");
        start["phase"]="unknown";
        RefreshOverview();
        if(startButton.Text!="启动 Photoshop" || CanOpenOrStartPhotoshop())throw new InvalidOperationException("Unknown startup should remain protected");
        ps["connected"]=true;
        RefreshOverview();
        if(startButton.Text!="打开 Photoshop" || !CanOpenOrStartPhotoshop())throw new InvalidOperationException("Existing Photoshop should open");
        ps["busy"]=true;
        if(CanOpenOrStartPhotoshop())throw new InvalidOperationException("Busy Photoshop should remain protected");
        english=true;
        RefreshOverview();
        if(startButton.Text!="Open Photoshop")throw new InvalidOperationException("Open Photoshop translation is missing");
        english=false;
        ps["connected"]=false;
        ps["busy"]=false;
        start["phase"]="ready";
        start["active"]=false;
        start["message"]="Photoshop 已启动，UXP 已就绪";
        startupNotice=notice.Text=S("photoshop_start","message");
        RefreshOverview();
        if(connection.Text!="未连接" || notice.Text!="" || startButton.Text!="启动 Photoshop")
            throw new InvalidOperationException("Disconnected Photoshop must not show an old successful startup");
        ps["connected"]=true;
        start["phase"]="started";
        start["message"]="Photoshop 已启动，但 UXP 尚未就绪；请检查插件管理";
        RefreshOverview();
        if(notice.Text!=S("photoshop_start","message"))throw new InvalidOperationException("Live UXP wait guidance is missing");
        ps["uxp_ready"]=true;
        RefreshOverview();
        if(connection.Text!="已就绪" || notice.Text!="")throw new InvalidOperationException("Ready Photoshop must not repeat startup status");
        start["phase"]="failed";
        start["message"]="Photoshop 启动失败";
        RefreshOverview();
        if(notice.Text!=S("photoshop_start","message"))throw new InvalidOperationException("Startup failure evidence was hidden");
        state["application_update"]=new Dictionary<string,object>{{"current","0.4.615"},{"available_version",""},
            {"release",new Dictionary<string,object>{{"version","0.4.611"}}},{"message","当前版本高于最新正式版"}};
        RefreshApplicationUpdate();
        var report=reports["updates"].Text;
        if(!report.Contains("v0.4.615") || !report.Contains("v0.4.611") || !report.Contains("当前版本高于最新正式版"))
            throw new InvalidOperationException("Current and stable release relationship is missing");
        state.Remove("photoshop"); state.Remove("photoshop_start"); state.Remove("application_update");
    }
    void ApplyPalette()
    {
        string theme=S("photoshop","ui_theme");
        if(!themes.ContainsKey(theme))theme=lastKnownTheme;
        else lastKnownTheme=theme;
        if(theme==activeTheme)return;
        activeTheme=theme;
        var colors=Array.ConvertAll(themes[theme],ColorTranslator.FromHtml);
        Style(this,colors,colors[0]);
    }
    void Style(Control c,Color[] p,Color surface)
    {
        var button=c as Button;
        string role=c.Tag as string;
        if(c==header || role=="card")surface=p[1];
        c.ForeColor=p[2];c.BackColor=surface;
        if(button!=null){
            button.FlatStyle=FlatStyle.Flat;button.UseVisualStyleBackColor=false;
            button.FlatAppearance.BorderSize=role=="link" || role=="selected"?0:1;
            button.FlatAppearance.BorderColor=role=="selected"?p[9]:p[5];
            button.FlatAppearance.MouseOverBackColor=p[7];
            button.BackColor=role=="selected" || role=="link"?surface:p[1];
        } else if(c is TextBoxBase || c is ComboBox || c is NumericUpDown)c.BackColor=p[1];
        foreach(Control child in c.Controls)Style(child,p,surface);
    }
}
