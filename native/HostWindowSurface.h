#pragma once

// Each HWND owns its buffers and DComposition tree. Render surfaces borrow a
// device; destroying a surface never shuts down the renderer or font atlas.
class HostWindowSurface {
    IDCompositionDevice* composition=nullptr;
    IDCompositionTarget* compositionTarget=nullptr;
    IDCompositionVisual* compositionVisual=nullptr;
    IDCompositionEffectGroup* compositionEffect=nullptr;

public:
    IDXGISwapChain* swapChain=nullptr;
    ID3D11RenderTargetView* target=nullptr;
    HANDLE frameLatency=nullptr;
    bool frameGranted=false;
    float opacity=-1.f;

    HostWindowSurface()=default;
    HostWindowSurface(const HostWindowSurface&)=delete;
    HostWindowSurface& operator=(const HostWindowSurface&)=delete;
    ~HostWindowSurface(){close();}

    void releaseTarget() {
        if(target){target->Release();target=nullptr;}
    }

    bool createTarget(ID3D11Device* device) {
        if(!swapChain || target)return false;
        ID3D11Texture2D* buffer=nullptr;
        if(FAILED(swapChain->GetBuffer(0,IID_PPV_ARGS(&buffer))))return false;
        const HRESULT result=device->CreateRenderTargetView(buffer,nullptr,&target);
        buffer->Release();
        return SUCCEEDED(result);
    }

    void setOpacity(float value) {
        if(compositionVisual && value!=opacity){
            compositionEffect->SetOpacity(value);
            composition->Commit();
            opacity=value;
        }
    }

    bool open(HWND hwnd,ID3D11Device* device,std::string* adapterName=nullptr) {
        if(!device || swapChain || !IsWindow(hwnd))return false;
        IDXGIDevice* dxgi=nullptr;IDXGIAdapter* adapter=nullptr;IDXGIFactory2* factory=nullptr;IDXGISwapChain1* chain=nullptr;
        HRESULT result=device->QueryInterface(IID_PPV_ARGS(&dxgi));
        if (SUCCEEDED(result)) result=dxgi->GetAdapter(&adapter);
        if (SUCCEEDED(result) && adapterName) {
            DXGI_ADAPTER_DESC info{};
            if(SUCCEEDED(adapter->GetDesc(&info))) {
                std::wstring name(info.Description);
                adapterName->assign(name.begin(),name.end());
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
        opacity=0.f;
        frameGranted=false;
        if(SUCCEEDED(result) && createTarget(device))return true;
        close();
        return false;
    }

    void close() {
        releaseTarget();
        if(frameLatency){CloseHandle(frameLatency);frameLatency=nullptr;}
        frameGranted=false;
        if(compositionEffect){compositionEffect->Release();compositionEffect=nullptr;}
        if(compositionVisual){compositionVisual->Release();compositionVisual=nullptr;}
        if(compositionTarget){compositionTarget->Release();compositionTarget=nullptr;}
        if(composition){composition->Release();composition=nullptr;}
        if(swapChain){swapChain->Release();swapChain=nullptr;}
        opacity=-1.f;
    }
};
