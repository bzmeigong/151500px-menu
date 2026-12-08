#pragma once

static bool surfaceUsesDevice(const HostWindowSurface& surface,ID3D11Device* expected) {
    ID3D11Device* actual=nullptr;
    const HRESULT result=surface.swapChain->GetDevice(IID_PPV_ARGS(&actual));
    const bool matched=SUCCEEDED(result) && actual==expected;
    if(actual)actual->Release();
    return matched;
}

static bool drawSharedSurfaceFrame(HostWindowSurface& surface,const char* label) {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ImGui::GetBackgroundDrawList()->AddText({8,8},IM_COL32_WHITE,label);
    ImGui::Render();
    auto* drawData=ImGui::GetDrawData();
    const float clear[]={0,0,0,0};
    context->OMSetRenderTargets(1,&surface.target,nullptr);
    context->ClearRenderTargetView(surface.target,clear);
    ImGui_ImplDX11_RenderDrawData(drawData);
    const HRESULT presented=surface.swapChain->Present(0,0);
    context->OMSetRenderTargets(0,nullptr,nullptr);
    return SUCCEEDED(presented) && drawData->TotalVtxCount>0;
}

static bool runSharedSurfaceTrial() {
    auto* primary=ImGui::GetCurrentContext();
    auto* atlas=ImGui::GetIO().Fonts;
    const bool primaryBefore=drawSharedSurfaceFrame(hostSurface,"Primary surface / Secondary surface");
    if(!primaryBefore)return false;
    const auto texture=atlas->TexRef.GetTexID();
    const int atlasRefs=atlas->RefCount;
    const unsigned atlasBuilds=fontBuilds;
    const auto primaryTarget=hostSurface.target;
    const auto primaryChain=hostSurface.swapChain;
    constexpr wchar_t className[]=L"PhotoshopMenuSurfaceTrial";
    WNDCLASSW trialClass{};
    trialClass.lpfnWndProc=DefWindowProcW;
    trialClass.hInstance=GetModuleHandleW(nullptr);
    trialClass.lpszClassName=className;
    if(!RegisterClassW(&trialClass)){
        std::cerr<<"Shared surface trial could not register its peer window\n";
        return false;
    }
    // Both HWNDs stay hidden. The peer is independent of the Caps wndproc,
    // so destroying it cannot post WM_QUIT for the shared UI thread.
    const HWND peer=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_NOREDIRECTIONBITMAP,
        className,L"",WS_POPUP,100,100,320,200,nullptr,nullptr,trialClass.hInstance,nullptr);
    HostWindowRenderer peerRenderer;
    DWORD peerPid=0;
    const DWORD peerThread=peer?GetWindowThreadProcessId(peer,&peerPid):0;
    const bool sameOwner=peer && peer!=window && peerPid==GetCurrentProcessId() && peerThread==GetCurrentThreadId();
    const bool opened=sameOwner && peerRenderer.open(peer,hostSurface,context,ImGuiConfigFlags_NoMouse);
    const auto& peerSurface=peerRenderer.surface();
    const bool distinct=opened && peerSurface.target!=primaryTarget && peerSurface.swapChain!=primaryChain &&
        peerSurface.frameLatency!=hostSurface.frameLatency;
    const bool sharedDevice=distinct && surfaceUsesDevice(hostSurface,device) && surfaceUsesDevice(peerSurface,device);
    bool sharedAtlas=false,peerFrame=false;
    if(sharedDevice){
        const auto frame=peerRenderer.render([&]{
            sharedAtlas=ImGui::GetCurrentContext()!=primary && ImGui::GetIO().Fonts==atlas && atlas->RefCount==atlasRefs+1;
            ImGui::GetBackgroundDrawList()->AddText({8,8},IM_COL32_WHITE,"Secondary surface");
        });
        peerFrame=SUCCEEDED(frame.presented) && frame.vertices>0 && ImGui::GetCurrentContext()==primary;
    }
    peerRenderer.close();
    const bool released=!peerSurface.swapChain && !peerSurface.target && !peerSurface.frameLatency &&
        atlas->TexRef.GetTexID()==texture && atlas->RefCount==atlasRefs;
    const bool reopened=released && peerRenderer.open(peer,hostSurface,context,ImGuiConfigFlags_NavEnableKeyboard);
    bool reusedFrame=false;
    if(reopened){
        bool keyboard=false;
        const auto frame=peerRenderer.render([&]{
            keyboard=(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard)!=0;
            ImGui::GetBackgroundDrawList()->AddText({8,8},IM_COL32_WHITE,"Secondary surface");
        });
        reusedFrame=keyboard && SUCCEEDED(frame.presented) && frame.vertices>0 && ImGui::GetCurrentContext()==primary;
    }
    peerRenderer.close();
    const bool peerClosed=peer && DestroyWindow(peer) && !IsWindow(peer);
    UnregisterClassW(className,trialClass.hInstance);
    const bool primaryIntact=IsWindow(window) && ImGui::GetCurrentContext()==primary &&
        hostSurface.target==primaryTarget && hostSurface.swapChain==primaryChain &&
        ImGui::GetIO().Fonts==atlas && atlas->RefCount==atlasRefs && fontBuilds==atlasBuilds;
    MSG quit{};
    const bool noQuit=!PeekMessageW(&quit,nullptr,WM_QUIT,WM_QUIT,PM_NOREMOVE);
    const bool primaryFrame=primaryIntact && noQuit && drawSharedSurfaceFrame(hostSurface,"Primary surface");
    const bool passed=sharedDevice && sharedAtlas && peerFrame && released && reusedFrame && peerClosed && primaryFrame;
    std::cout<<Json{{"type","shared-surfaces.self-test"},{"passed",passed},{"graphics",graphicsInfo()},
        {"same_owner",sameOwner},{"distinct_surfaces",distinct},{"shared_device",sharedDevice},
        {"shared_atlas",sharedAtlas},{"secondary_frame",peerFrame},{"secondary_released",released},
        {"secondary_reopened",reusedFrame},{"secondary_closed",peerClosed},
        {"primary_frame_after_close",primaryFrame}}.dump()<<std::endl;
    return passed;
}
