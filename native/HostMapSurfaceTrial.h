#pragma once

#include "SharedGradientMapDock.h"

// Drive the same Map panel and window procedure as the shared dock. All
// draft events are local observations; the fixture has no Photoshop bridge.
struct SharedGradientMapDockTrial {
    static RECT bounds(HWND host) {
        POINT position{};
        if(!ClientToScreen(host,&position))return {};
        return {position.x,position.y,
            position.x+LONG(std::lround((GradientPanel::minWidth+GradientPanel::pickerWidth+menuPanelGap)*scale)),
            position.y+LONG(std::lround(GradientPanel::pickerHeight*scale))};
    }

    static bool apply(SharedGradientMapDock& dock,const SharedGradientMapDock::Binding& expected) {
        if(!dock.matches(expected) || !dock.panel.editable())return false;
        dock.panel.applyRgb({64,84,112});
        dock.panel.finish(true);
        return true;
    }

    static Json run() {
        auto* parentContext=ImGui::GetCurrentContext();
        auto* atlas=ImGui::GetIO().Fonts;
        const auto atlasRefs=atlas->RefCount;
        const auto frame=bounds(window);
        if(frame.right<=frame.left)return {{"passed",false},{"stage","parent origin"}};
        constexpr char session[]="0123456789abcdef0123456789abcdef";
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
        if(!dock.open(window,epoch,session,opening(first),frame,hostSurface,context,record))
            return {{"passed",false},{"stage","first open"}};

        const auto identity=dock.identity();
        const auto hwnd=identity.hwnd;
        const auto frameA=dock.paint(true);
        const bool actualFrame=SUCCEEDED(frameA.presented) && frameA.vertices>0 && dock.ready &&
            !IsWindowVisible(hwnd) && dock.graphics.surface().target!=hostSurface.target &&
            !dock.open(window,epoch,session,opening(second),frame,hostSurface,context,record) &&
            ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs+1;
        const bool readyMatches=GetPropW(hwnd,dock.readyProperty)==reinterpret_cast<HANDLE>(first);
        dock.panel.applyRgb({64,84,112});
        dock.panel.flush(true);
        const bool update=messages.size()==1 && messages[0].value("type","")=="gradient.update" &&
            messages[0]["draft"]["fill"]["stops"][0]["rgb"]==Json({64,84,112}) &&
            identities[0].generation==first && identities[0].hwnd==hwnd && identities[0].owner==window &&
            identities[0].epoch==epoch && identities[0].ownerPid==GetCurrentProcessId() &&
            dock.receive(identity,state(first,"editing"));
        dock.arm();
        const bool applied=apply(dock,identity);
        SendMessageW(hwnd,WM_CLOSE,0,0);
        dock.paint(true);
        auto wrongEpoch=identity,wrongOwner=identity,wrongWindow=identity,wrongSession=identity;
        wrongEpoch.epoch++;
        wrongOwner.owner=nullptr;
        wrongWindow.hwnd=window;
        wrongSession.session.clear();
        const bool fenced=applied && messages.size()==2 && messages[1].value("type","")=="gradient.apply" &&
            dock.panel.phase=="applying" && IsWindow(hwnd) &&
            !dock.receive(wrongEpoch,state(first,"closed")) &&
            !dock.receive(wrongOwner,state(first,"closed")) &&
            !dock.receive(wrongWindow,state(first,"closed")) &&
            !dock.receive(wrongSession,state(first,"closed")) &&
            !dock.receive(identity,state(first,"editing"));
        EnableWindow(window,FALSE);
        const bool suspendedOwner=!IsWindowEnabled(window) && dock.matches(identity);
        const bool retired=dock.receive(identity,state(first,"closed")) && !IsWindow(hwnd) &&
            !dock.graphics.surface().swapChain && ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs;
        EnableWindow(window,TRUE);
        if(!dock.open(window,epoch,session,opening(second),frame,hostSurface,context,record))
            return {{"passed",false},{"stage","reopen"},{"first_frame",actualFrame},{"retired",retired}};

        const auto newerIdentity=dock.identity();
        const auto newer=newerIdentity.hwnd;
        const auto frameB=dock.paint(true);
        const bool lateRejected=dock.ready && SUCCEEDED(frameB.presented) && frameB.vertices>0 &&
            !dock.receive(newerIdentity,state(first,"closed")) && IsWindow(newer);
        dock.arm();
        SendMessageW(newer,WM_CLOSE,0,0);
        dock.paint(true);
        SendMessageW(newer,WM_CLOSE,0,0);
        dock.paint(true);
        const bool cancelled=messages.size()==3 && messages[2].value("type","")=="gradient.cancel" &&
            identities[2].hwnd==newer && identities[2].generation==second &&
            dock.receive(newerIdentity,state(second,"closed")) && !IsWindow(newer);
        const bool intact=IsWindow(window) && ImGui::GetCurrentContext()==parentContext && atlas->RefCount==atlasRefs;
        return {{"passed",actualFrame && readyMatches && update && fenced && suspendedOwner && retired && lateRejected && cancelled && intact},
            {"first_frame",actualFrame},{"vertices",frameA.vertices},{"ready_matches",readyMatches},
            {"owned_update",update},{"pending_apply_retained",fenced},{"suspended_owner_terminal",suspendedOwner},{"first_closed",retired},
            {"old_generation_rejected",lateRejected},{"cancel_once",cancelled},{"primary_intact",intact}};
    }
};
