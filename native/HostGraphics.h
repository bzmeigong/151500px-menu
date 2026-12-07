#pragma once

// DX11 device, render target, and renderer recovery.
static void releaseTarget() { canvasGlyphTarget.detach();if (target) { target->Release();target=nullptr; } }
static bool createTarget() {
    ID3D11Texture2D* buffer=nullptr;
    if (FAILED(swapChain->GetBuffer(0,IID_PPV_ARGS(&buffer)))) return false;
    HRESULT result=device->CreateRenderTargetView(buffer,nullptr,&target); buffer->Release();
    return SUCCEEDED(result);
}
static SIZE queuedTypesetResize{};
static void resizeTargets(UINT width,UINT height){
    if(!device || !width || !height)return;
    DXGI_SWAP_CHAIN_DESC desc{};
    if(SUCCEEDED(swapChain->GetDesc(&desc)) && desc.BufferDesc.Width==width && desc.BufferDesc.Height==height)return;
    context->OMSetRenderTargets(0,nullptr,nullptr);
    releaseTarget();
    const auto resized=swapChain->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,
        DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
    if(FAILED(resized))std::cerr<<"Menu swap chain resize failed: "<<std::hex<<resized<<std::dec<<std::endl;
    createTarget();
}
static void setOpacity(float opacity) {
    if(opacity==0.f)pieFrameOpacity=0.f;
    if (compositionVisual && opacity!=compositionOpacity) {
        compositionEffect->SetOpacity(opacity);composition->Commit();compositionOpacity=opacity;
    }
}
static bool createDevice(HWND hwnd) {
    D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0},level;
    HRESULT result=renderMode!="gpu"?E_FAIL:D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,2,D3D11_SDK_VERSION,&device,&level,&context);
    const bool hardware=SUCCEEDED(result);
    if (FAILED(result)) result=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,2,D3D11_SDK_VERSION,&device,&level,&context);
    if (FAILED(result)) return false;
    activeRenderMode=hardware?"gpu":"cpu";
    IDXGIDevice* dxgi=nullptr;IDXGIAdapter* adapter=nullptr;IDXGIFactory2* factory=nullptr;IDXGISwapChain1* chain=nullptr;
    result=device->QueryInterface(IID_PPV_ARGS(&dxgi));
    if (SUCCEEDED(result)) result=dxgi->GetAdapter(&adapter);
    if (SUCCEEDED(result)) {
        DXGI_ADAPTER_DESC info{};
        if(SUCCEEDED(adapter->GetDesc(&info))) {
            std::wstring name(info.Description);std::string ascii(name.begin(),name.end());
            renderAdapter=ascii;
            std::cerr<<"DX11 renderer: "<<(hardware?"hardware GPU":"software WARP")<<", adapter="<<ascii<<"\n";
        }
    }
    if (SUCCEEDED(result)) result=adapter->GetParent(IID_PPV_ARGS(&factory));
    RECT bounds{};GetClientRect(hwnd,&bounds);
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width=std::max<LONG>(1,bounds.right);desc.Height=std::max<LONG>(1,bounds.bottom);
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
    desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
    desc.Flags=DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (SUCCEEDED(result)) result=factory->CreateSwapChainForComposition(device,&desc,nullptr,&chain);
    if (SUCCEEDED(result)) {
        IDXGISwapChain2* lowLatency=nullptr;
        result=chain->QueryInterface(IID_PPV_ARGS(&lowLatency));
        if (SUCCEEDED(result)) {
            result=lowLatency->SetMaximumFrameLatency(1);
            if (SUCCEEDED(result)) frameLatency=lowLatency->GetFrameLatencyWaitableObject();
            lowLatency->Release();
        }
        if (SUCCEEDED(result) && !frameLatency) result=E_FAIL;
        if (FAILED(result)) {chain->Release();chain=nullptr;}
    }
    if (SUCCEEDED(result)) {swapChain=chain;result=DCompositionCreateDevice(dxgi,__uuidof(IDCompositionDevice),reinterpret_cast<void**>(&composition));}
    if (SUCCEEDED(result)) result=composition->CreateTargetForHwnd(hwnd,TRUE,&compositionTarget);
    if (SUCCEEDED(result)) result=composition->CreateVisual(&compositionVisual);
    if (SUCCEEDED(result)) result=composition->CreateEffectGroup(&compositionEffect);
    if (SUCCEEDED(result)) result=compositionEffect->SetOpacity(0.f);
    if (SUCCEEDED(result)) result=compositionVisual->SetEffect(compositionEffect);
    if (SUCCEEDED(result)) result=compositionVisual->SetContent(swapChain);
    if (SUCCEEDED(result)) result=compositionTarget->SetRoot(compositionVisual);
    if (SUCCEEDED(result)) result=composition->Commit();
    if (factory) factory->Release();if (adapter) adapter->Release();if (dxgi) dxgi->Release();
    compositionOpacity=0.f;pieFrameOpacity=0.f;
    frameGranted=false;
    if(FAILED(result) || !createTarget())return false;
    if(!menuShadow::create(device))std::cerr<<"Shadow atlas unavailable; drawing menu without shadows\n";
    return true;
}
static void releaseDevice() {
    menuShadow::release();
    canvasGlyphTarget.reset();
    simpleGradientPreview::release();
    patternThumbnails::clear();
    releaseTarget();
    if (frameLatency) {CloseHandle(frameLatency);frameLatency=nullptr;}
    frameGranted=false;
    if (compositionEffect) {compositionEffect->Release();compositionEffect=nullptr;}
    if (compositionVisual) {compositionVisual->Release();compositionVisual=nullptr;}
    if (compositionTarget) {compositionTarget->Release();compositionTarget=nullptr;}
    if (composition) {composition->Release();composition=nullptr;}
    if (swapChain) {swapChain->Release();swapChain=nullptr;}
    if (context) {context->Release();context=nullptr;}
    menuTools.clearPreview();
    if (device) {device->Release();device=nullptr;}
}
static bool prepareRendererResources() {
    if(!ImGui_ImplDX11_CreateDeviceObjects())return false;
    // Register early uploads so backend shutdown releases them before device changes.
    auto* atlas=ImGui::GetIO().Fonts;
    auto& textures=ImGui::GetPlatformIO().Textures;
    for(auto* texture:atlas->TexList) {
        texture->RefCount=static_cast<unsigned short>(atlas->RefCount);
        if(!textures.contains(texture))textures.push_back(texture);
        if(texture->Status==ImTextureStatus_Destroyed && texture->Pixels && !texture->WantDestroyNextFrame)
            texture->SetStatus(ImTextureStatus_WantCreate);
        if(texture->Status==ImTextureStatus_WantCreate || texture->Status==ImTextureStatus_WantUpdates) {
            ImGui_ImplDX11_UpdateTexture(texture);
            if(texture->Status!=ImTextureStatus_OK)return false;
        }
    }
    return true;
}
static bool recoverRenderer() {
    // A Photoshop/GPU restart can invalidate this process's D3D device too.
    // Keep the CPU font atlas and rebuild the renderer on a fresh device.
    auto& platform=ImGui::GetPlatformIO();
    const auto clipboardGet=platform.Platform_GetClipboardTextFn;
    const auto clipboardSet=platform.Platform_SetClipboardTextFn;
    const auto clipboardData=platform.Platform_ClipboardUserData;
    const auto ime=platform.Platform_SetImeDataFn;
    const auto imeData=platform.Platform_ImeUserData;
    const auto shell=platform.Platform_OpenInShellFn;
    const auto shellData=platform.Platform_OpenInShellUserData;
    ImGui_ImplDX11_Shutdown();
    // DX11 shutdown destroys platform data for ALL viewports, including the
    // main one. Reinitialize Win32 too, while retaining our owned HWND.
    ImGui_ImplWin32_Shutdown();releaseDevice();
    if (!createDevice(window)) return false;
    if (!ImGui_ImplWin32_Init(window)) return false;
    // Backend shutdown also clears core-owned OS callbacks in ImGui 1.92.
    platform.Platform_GetClipboardTextFn=clipboardGet;
    platform.Platform_SetClipboardTextFn=clipboardSet;
    platform.Platform_ClipboardUserData=clipboardData;
    platform.Platform_SetImeDataFn=ime;
    platform.Platform_ImeUserData=imeData;
    platform.Platform_OpenInShellFn=shell;
    platform.Platform_OpenInShellUserData=shellData;
    platformShowWindow=ImGui::GetPlatformIO().Platform_ShowWindow;
    ImGui::GetPlatformIO().Platform_ShowWindow=showPopupWindow;
    if (!ImGui_ImplDX11_Init(device,context)) return false;
    return prepareRendererResources();
}
