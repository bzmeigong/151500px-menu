#pragma once

#include "SharedGradientMapDock.h"

// Drive the same Map panel and window procedure as the shared dock. All
// draft events are local observations; the fixture has no Photoshop bridge.
struct SharedGradientMapDockTrial {
    static Json run() {
        auto* parentContext=ImGui::GetCurrentContext();
        auto* atlas=ImGui::GetIO().Fonts;
        const auto atlasRefs=atlas->RefCount;
        POINT position{};
        if(!ClientToScreen(window,&position))return {{"passed",false},{"stage","parent origin"}};
        RECT frame{position.x,position.y,
            position.x+LONG(std::lround((GradientPanel::minWidth+GradientPanel::pickerWidth+menuPanelGap)*scale)),
            position.y+LONG(std::lround(GradientPanel::pickerHeight*scale))};
        const Json draft={{"revision","map-trial"},{"fill",{{"kind","gradient"},{"reverse",false},
            {"stops",Json::array({{{"location",0},{"midpoint",50},{"rgb",{22,44,96}}},
                                 {{"location",4096},{"midpoint",50},{"rgb",{244,216,138}}}})},
            {"opacity_stops",Json::array()}}},{"stroke",{{"kind","solid"},{"enabled",false}}}};
        SharedGradientMapDock dock;
        std::vector<Json> messages;
        std::vector<SharedGradientMapDock::Binding> identities;
        const auto record=[&](const auto& binding,const Json& event){
            identities.push_back(binding);messages.push_back(event);
        };
        constexpr LPARAM epoch=14;
        constexpr std::uint64_t first=27,second=28;
        const auto opening=[&](std::uint64_t generation){
            return Json{{"type","gradient.open"},{"phase","editing"},{"map_mode",true},
                        {"map_generation",generation},{"draft",draft},{"base",draft}};
        };
        const auto state=[](std::uint64_t generation,const char* phase){
            return Json{{"type","gradient.state"},{"phase",phase},{"map_mode",true},
                        {"map_generation",generation},{"ack",true}};
        };
        if(!dock.open(window,epoch,opening(first),frame,hostSurface,context,record))
            return {{"passed",false},{"stage","first open"}};

        const auto hwnd=dock.identity().hwnd;
        const auto frameA=dock.paint(true);
        const bool actualFrame=SUCCEEDED(frameA.presented) && frameA.vertices>0 && dock.ready &&
            !IsWindowVisible(hwnd) && dock.graphics.surface().target!=hostSurface.target &&
            !dock.open(window,epoch,opening(second),frame,hostSurface,context,record) &&
            ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs+1;
        const bool readyMatches=GetPropW(hwnd,dock.readyProperty)==reinterpret_cast<HANDLE>(first);
        dock.panel.applyRgb({64,84,112});
        dock.panel.flush(true);
        const bool update=messages.size()==1 && messages[0].value("type","")=="gradient.update" &&
            messages[0]["draft"]["fill"]["stops"][0]["rgb"]==Json({64,84,112}) &&
            identities[0].generation==first && identities[0].hwnd==hwnd && identities[0].owner==window &&
            identities[0].epoch==epoch && identities[0].ownerPid==GetCurrentProcessId() &&
            dock.receive(hwnd,window,epoch,state(first,"editing"));
        dock.panel.finish(true);
        SendMessageW(hwnd,WM_CLOSE,0,0);
        dock.paint(true);
        const bool fenced=messages.size()==2 && messages[1].value("type","")=="gradient.apply" &&
            dock.panel.phase=="applying" && IsWindow(hwnd) &&
            !dock.receive(hwnd,window,epoch+1,state(first,"closed")) &&
            !dock.receive(hwnd,nullptr,epoch,state(first,"closed")) &&
            !dock.receive(window,window,epoch,state(first,"closed")) &&
            !dock.receive(hwnd,window,epoch,state(first,"editing"));
        const bool retired=dock.receive(hwnd,window,epoch,state(first,"closed")) && !IsWindow(hwnd) &&
            !dock.graphics.surface().swapChain && ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs;
        if(!dock.open(window,epoch,opening(second),frame,hostSurface,context,record))
            return {{"passed",false},{"stage","reopen"},{"first_frame",actualFrame},{"retired",retired}};

        const auto newer=dock.identity().hwnd;
        const auto frameB=dock.paint(true);
        const bool lateRejected=dock.ready && SUCCEEDED(frameB.presented) && frameB.vertices>0 &&
            !dock.receive(newer,window,epoch,state(first,"closed")) && IsWindow(newer);
        SendMessageW(newer,WM_CLOSE,0,0);
        dock.paint(true);
        SendMessageW(newer,WM_CLOSE,0,0);
        dock.paint(true);
        const bool cancelled=messages.size()==3 && messages[2].value("type","")=="gradient.cancel" &&
            identities[2].hwnd==newer && identities[2].generation==second &&
            dock.receive(newer,window,epoch,state(second,"closed")) && !IsWindow(newer);
        const bool intact=IsWindow(window) && ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs;
        return {{"passed",actualFrame && readyMatches && update && fenced && retired && lateRejected && cancelled && intact},
            {"first_frame",actualFrame},{"vertices",frameA.vertices},{"ready_matches",readyMatches},
            {"owned_update",update},{"pending_apply_retained",fenced},{"first_closed",retired},
            {"old_generation_rejected",lateRejected},{"cancel_once",cancelled},{"primary_intact",intact}};
    }
};
