#pragma once

#include "HostWindowSurface.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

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
// A peer HWND owns its presentation and ImGui backends. The host still owns
// the font atlas and graphics configuration. Open, render and close on the UI
// thread between host frames, and close before rebuilding the atlas or device.
class HostWindowRenderer {
    class ContextScope {
        ImGuiContext* previous=ImGui::GetCurrentContext();
    public:
        explicit ContextScope(ImGuiContext* next){ImGui::SetCurrentContext(next);}
        ~ContextScope(){ImGui::SetCurrentContext(previous);}
        ContextScope(const ContextScope&)=delete;
        ContextScope& operator=(const ContextScope&)=delete;
    };

    HostWindowSurface presentation;
    HWND targetWindow=nullptr;
    ImGuiContext* imgui=nullptr;
    ID3D11DeviceContext* immediate=nullptr;
    bool platform=false;
    bool renderer=false;

public:
    struct Frame {
        HRESULT presented=E_FAIL;
        int vertices=0;
    };

    HostWindowRenderer()=default;
    HostWindowRenderer(const HostWindowRenderer&)=delete;
    HostWindowRenderer& operator=(const HostWindowRenderer&)=delete;
    ~HostWindowRenderer(){close();}

    bool open(HWND hwnd,const HostWindowSurface& primary,ID3D11DeviceContext* context,ImGuiConfigFlags flags) {
        if(imgui || !ImGui::GetCurrentContext() || !primary.swapChain || !context ||
           context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE ||
           GetWindowThreadProcessId(hwnd,nullptr)!=GetCurrentThreadId() ||
           !(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasTextures))return false;

        ID3D11Device* contextDevice=nullptr;
        context->GetDevice(&contextDevice);
        ID3D11Device* device=nullptr;
        const HRESULT sourceDevice=primary.swapChain->GetDevice(IID_PPV_ARGS(&device));
        const bool opened=SUCCEEDED(sourceDevice) && device && device==contextDevice && presentation.open(hwnd,device);
        if(contextDevice)contextDevice->Release();
        if(device)device->Release();
        if(!opened)return false;

        auto* atlas=ImGui::GetIO().Fonts;
        auto* font=ImGui::GetIO().FontDefault;
        const auto style=ImGui::GetStyle();
        imgui=ImGui::CreateContext(atlas);
        bool prepared=false;
        {
            const ContextScope active(imgui);
            auto& io=ImGui::GetIO();
            io.IniFilename=nullptr;io.LogFilename=nullptr;io.FontDefault=font;
            io.ConfigFlags|=flags;
            ImGui::GetStyle()=style;
            platform=ImGui_ImplWin32_Init(hwnd);
            renderer=platform && ImGui_ImplDX11_Init(device,context);
            prepared=renderer && prepareRendererResources();
        }
        if(!prepared){close();return false;}
        immediate=context;
        targetWindow=hwnd;
        return true;
    }

    LRESULT windowMessage(HWND candidate,UINT message,WPARAM key,LPARAM value) {
        if(!imgui || candidate!=targetWindow)return 0;
        const ContextScope active(imgui);
        return ImGui_ImplWin32_WndProcHandler(candidate,message,key,value);
    }

    bool wantsTextInput() const {
        if(!imgui)return false;
        const ContextScope active(imgui);
        return ImGui::GetIO().WantTextInput;
    }

    template<typename Draw>
    Frame render(Draw draw,UINT flags=0) {
        if(!immediate || !presentation.target)return {};
        const ContextScope active(imgui);
        ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        draw();
        ImGui::Render();
        auto* data=ImGui::GetDrawData();
        const float clear[]={0,0,0,0};
        immediate->OMSetRenderTargets(1,&presentation.target,nullptr);
        immediate->ClearRenderTargetView(presentation.target,clear);
        ImGui_ImplDX11_RenderDrawData(data);
        const HRESULT presented=presentation.swapChain->Present(0,flags);
        immediate->OMSetRenderTargets(0,nullptr,nullptr);
        return {presented,data->TotalVtxCount};
    }

    void close() {
        if(imgui){
            auto* previous=ImGui::GetCurrentContext();
            ImGui::SetCurrentContext(imgui);
            if(renderer)ImGui_ImplDX11_Shutdown();
            if(platform)ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(imgui);
            if(previous!=imgui)ImGui::SetCurrentContext(previous);
        }
        renderer=platform=false;
        imgui=nullptr;
        targetWindow=nullptr;
        immediate=nullptr;
        presentation.close();
    }

    void setOpacity(float opacity){presentation.setOpacity(opacity);}
    const HostWindowSurface& surface() const {return presentation;}
};
