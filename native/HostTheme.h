#pragma once

// Photoshop theme colors and shared ImGui style.
static int photoshopThemeIndex() {
    return uiTheme=="light"?0:uiTheme=="light-gray"?1:uiTheme=="dark-gray"?2:3;
}
static ImU32 photoshopPasteboardColor() {
    // CanvasColor in Photoshop's shipped UIColors.txt.
    static constexpr int values[]={147,108,40,25};
    const int gray=values[photoshopThemeIndex()];
    return IM_COL32(gray,gray,gray,255);
}
static ImU32 healthToneColor(const std::string& tone) {
    const int idx=photoshopThemeIndex();
    const bool dark=(managerAppearance?idx:(idx==0?1:idx-1))>=2;
    if(tone=="green" || tone=="ok")return dark?IM_COL32(76,209,122,255):IM_COL32(34,158,82,255);
    if(tone=="yellow" || tone=="warn")return dark?IM_COL32(238,186,62,255):IM_COL32(196,132,12,255);
    if(tone=="red" || tone=="fail")return dark?IM_COL32(242,102,102,255):IM_COL32(198,48,58,255);
    return dark?IM_COL32(138,144,154,255):IM_COL32(132,138,148,255);
}
static ImU32 healthToneTextColor(const std::string& tone) {
    const int idx=photoshopThemeIndex();
    const bool dark=(managerAppearance?idx:(idx==0?1:idx-1))>=2;
    if(tone=="green" || tone=="ok")return dark?IM_COL32(108,224,148,255):IM_COL32(20,126,62,255);
    if(tone=="yellow" || tone=="warn")return dark?IM_COL32(245,204,96,255):IM_COL32(158,98,8,255);
    if(tone=="red" || tone=="fail")return dark?IM_COL32(255,156,156,255):IM_COL32(168,34,44,255);
    return ImGui::GetColorU32(ImGuiCol_PlotLines);
}
static void theme() {
    // Menu controls use the next brighter palette; when PS is on its lightest skin,
    // use light-gray instead of wrapping to dark.
    // Pasteboard and layer label colors still follow the actual host theme.
    const int psIdx=photoshopThemeIndex();
    const int i=managerAppearance?psIdx:(psIdx==0?1:psIdx-1);
    auto& style=ImGui::GetStyle();style=ImGuiStyle();
    if (i<2) ImGui::StyleColorsLight();else ImGui::StyleColorsDark();
    auto gray=[](int v){float f=v/255.f;return ImVec4(f,f,f,1);};
    auto rgb=[](int r,int g,int b){return ImVec4(r/255.f,g/255.f,b/255.f,1);};
    const int background[]={240,184,83,50},field[]={252,209,69,41};
    const int text[]={41,15,240,225},muted[]={84,56,214,173},disabled[]={190,150,112,90};
    const int border[]={204,148,102,71},divider[]={217,153,62,38};
    const int scrollTrack[]={231,175,77,45},scrollGrab[]={174,128,111,82},
        scrollHover[]={151,108,132,104},scrollActive[]={126,91,154,126};
    // Less saturated blue on light themes; subdued blue on dark themes.
    // Keep the theme's normal text readable on every hover surface.
    const ImVec4 hover[]={ImVec4(220/255.f,238/255.f,1,1),ImVec4(168/255.f,199/255.f,226/255.f,1),
        ImVec4(53/255.f,79/255.f,108/255.f,1),ImVec4(46/255.f,64/255.f,84/255.f,1)};
    const ImVec4 active[]={ImVec4(195/255.f,221/255.f,248/255.f,1),ImVec4(146/255.f,183/255.f,216/255.f,1),
        ImVec4(44/255.f,68/255.f,96/255.f,1),ImVec4(39/255.f,56/255.f,76/255.f,1)};
    const ImVec4 selected[]={rgb(205,229,253),rgb(156,190,224),rgb(62,88,119),rgb(54,77,104)};
    const ImVec4 confirm[]={rgb(27,86,163),rgb(24,77,148),rgb(34,90,167),rgb(39,91,169)};
    const ImVec4 confirmHover[]={rgb(35,100,183),rgb(36,94,176),rgb(45,105,185),rgb(48,106,186)};
    const ImVec4 confirmActive[]={rgb(19,72,143),rgb(18,65,126),rgb(26,76,144),rgb(32,76,146)};
    const ImVec4 warning[]={rgb(153,36,50),rgb(122,28,43),rgb(255,190,188),rgb(251,166,167)};
    auto& c=style.Colors;
    c[ImGuiCol_WindowBg]=c[ImGuiCol_PopupBg]=c[ImGuiCol_Button]=gray(background[i]);
    c[ImGuiCol_Text]=gray(text[i]);c[ImGuiCol_TextDisabled]=gray(disabled[i]);
    c[ImGuiCol_Border]=gray(border[i]);c[ImGuiCol_Separator]=gray(divider[i]);
    c[ImGuiCol_FrameBg]=gray(field[i]);
    c[ImGuiCol_FrameBgHovered]=c[ImGuiCol_ButtonHovered]=c[ImGuiCol_HeaderHovered]=hover[i];
    c[ImGuiCol_FrameBgActive]=c[ImGuiCol_ButtonActive]=c[ImGuiCol_HeaderActive]=active[i];
    c[ImGuiCol_Header]=selected[i];c[ImGuiCol_TextSelectedBg]=hover[i];
    // Reuse PlotLines for secondary labels; all hand-drawn UI uses this palette.
    c[ImGuiCol_PlotLines]=gray(muted[i]);
    c[MenuControls::warningText]=warning[i];
    c[MenuControls::primaryFill]=confirm[i];
    c[MenuControls::primaryHover]=confirmHover[i];
    c[MenuControls::primaryActive]=confirmActive[i];
    c[MenuControls::primaryText]=gray(255);
    c[ImGuiCol_ScrollbarBg]=gray(scrollTrack[i]);c[ImGuiCol_ScrollbarGrab]=gray(scrollGrab[i]);
    c[ImGuiCol_ScrollbarGrabHovered]=gray(scrollHover[i]);c[ImGuiCol_ScrollbarGrabActive]=gray(scrollActive[i]);
    c[ImGuiCol_CheckMark]=c[ImGuiCol_NavHighlight]=i<2?ImVec4(.08f,.45f,.90f,1):ImVec4(.30f,.65f,1,1);
    c[ImGuiCol_SliderGrab]=c[ImGuiCol_SliderGrabActive]=c[ImGuiCol_CheckMark];
    style.WindowPadding={figmaPadding,figmaPadding};style.FramePadding={figmaPadding,figmaPadding};style.ItemSpacing={figmaGap,figmaGap};
    style.WindowRounding=style.PopupRounding=style.ChildRounding=style.FrameRounding=
        style.TabRounding=style.GrabRounding=style.ScrollbarRounding=figmaCornerRadius;
    style.WindowBorderSize=1;
    style.ScrollbarSize=menuScrollbarSize;
    style.ScaleAllSizes(scale);
}
