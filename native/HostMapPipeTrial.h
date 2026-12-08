#pragma once

// A hidden peer of the existing MenuHost stdin/stdout protocol. The fixture
// has no Photoshop target. Its command injection exists only in this runner.
class SharedMapPipeFixture {
    using Binding=SharedGradientMapDock::Binding;
    static constexpr LPARAM epoch=14;
    HWND host;
    DWORD ownerPid;
    std::string session;
    SharedGradientMapDock dock;
    std::array<std::uint64_t,8> opened{};
    size_t count=0;

    static bool number(const Json& scope,const char* key,std::uint64_t expected) {
        const auto field=scope.find(key);
        return field!=scope.end() && field->is_number_integer() && *field==expected;
    }

    Json ownerScope(HWND hwnd) const {
        return {{"session",session},{"epoch",epoch},{"owner",reinterpret_cast<std::uintptr_t>(host)},
            {"owner_pid",ownerPid},{"hwnd",reinterpret_cast<std::uintptr_t>(hwnd)}};
    }

    void scopedEvent(const Binding& binding,Json event) const {
        event["shared_dock"]=ownerScope(binding.hwnd);
        event["map_mode"]=true;
        event["map_generation"]=binding.generation;
        std::cout<<event.dump()<<std::endl;
    }

    static bool reject(const std::string& type,const char* reason) {
        std::cout<<Json{{"type","gradient.shared.rejected"},{"for",type},{"reason",reason}}.dump()<<std::endl;
        return true;
    }

public:
    SharedMapPipeFixture(HWND owner,const std::string& token):host(owner),ownerPid(GetCurrentProcessId()),session(token){}

    void ready() const {
        std::cout<<Json{{"type","gradient.shared.pipe.ready"},{"shared_dock",ownerScope(nullptr)}}.dump()<<std::endl;
    }

    bool dockOpen() const {return dock.identity().hwnd!=nullptr;}

    bool accept(const Json& event,const std::string& type) {
        // Keep one ordinary, harmless MenuHost message on the same pipe to
        // prove the main protocol survives peer close and stale packets.
        if(type=="document")return false;
        const auto scope=event.find("shared_dock");
        if(scope==event.end() || !scope->is_object() || scope->size()!=5 ||
           !scope->contains("session") || (*scope)["session"]!=session ||
           !number(*scope,"epoch",epoch) || !number(*scope,"owner_pid",ownerPid) ||
           !number(*scope,"owner",reinterpret_cast<std::uintptr_t>(host)))
            return reject(type,"session or owner");

        if(type=="gradient.shared.pipe.probe"){
            if(!number(*scope,"hwnd",0))return reject(type,"probe must address the host");
            std::cout<<Json{{"type","gradient.shared.pipe.status"},{"shared_dock",ownerScope(nullptr)},
                {"document",document},{"active_generation",dock.identity().generation},
                {"active_hwnd",reinterpret_cast<std::uintptr_t>(dock.identity().hwnd)}}.dump()<<std::endl;
            return true;
        }

        const auto generation=GradientMapDraft::generation(event);
        if(type=="gradient.open"){
            if(!number(*scope,"hwnd",0) || !generation || dockOpen() || count>=opened.size() ||
               std::find(opened.begin(),opened.begin()+count,generation)!=opened.begin()+count)
                return reject(type,"peer already open or generation consumed");
            if(!dock.open(host,epoch,session,event,SharedGradientMapDockTrial::bounds(host),hostSurface,context,
                [this](const Binding& binding,const Json& action){scopedEvent(binding,action);}))
                return reject(type,"peer could not open");
            const auto binding=dock.identity();
            const auto frame=dock.paint(true);
            if(FAILED(frame.presented) || !frame.vertices || !dock.matches(binding)){
                dock.close();
                return reject(type,"peer did not reach readiness");
            }
            opened[count++]=generation;
            scopedEvent(binding,{{"type","gradient.shared.ready"},{"vertices",frame.vertices}});
            return true;
        }

        const auto binding=dock.identity();
        if(!generation || generation!=binding.generation || !dock.matches(binding) ||
           !number(*scope,"hwnd",reinterpret_cast<std::uintptr_t>(binding.hwnd)))
            return reject(type,"stale peer");

        if(type=="gradient.close"){
            if(!dock.requestClose(binding))return reject(type,"peer already closing or awaiting terminal state");
            dock.paint(true);
            return true;
        }

        if(type=="gradient.state"){
            if(!dock.receive(binding,event))return reject(type,"state refused");
            if(!dockOpen())scopedEvent(binding,{{"type","gradient.shared.closed"},{"phase",event["phase"]}});
            else scopedEvent(binding,{{"type","gradient.shared.state"},{"phase",event["phase"]}});
            return true;
        }

        if(type=="gradient.shared.pipe.apply"){
            if(!SharedGradientMapDockTrial::apply(dock,binding))return reject(type,"peer cannot apply");
            return true;
        }

        return reject(type,"not a shared dock command");
    }
};

static SharedMapPipeFixture* sharedMapPipeFixture=nullptr;

static bool routeSharedMapPipeTrial(const Json& event,const std::string& type) {
    return sharedMapPipeFixture && sharedMapPipeFixture->accept(event,type);
}

static bool runSharedMapPipeTrial(const std::string& session) {
    const auto root=drawSharedSurfaceFrame(hostSurface,"Shared Map pipe fixture");
    if(FAILED(root.presented) || root.vertices<=0)return false;
    SharedMapPipeFixture fixture(window,session);
    sharedMapPipeFixture=&fixture;
    fixture.ready();
    std::thread(readEvents).detach();
    const auto deadline=GetTickCount64()+15000;
    while(GetTickCount64()<deadline && pumpMessages()){
        const DWORD wake=MsgWaitForMultipleObjectsEx(0,nullptr,250,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if(wake==WAIT_FAILED)break;
    }
    sharedMapPipeFixture=nullptr;
    // A peer close only retires its own HWND. EOF on the main pipe is the
    // normal way for this runner's real window/message loop to exit.
    return !IsWindow(window) && !fixture.dockOpen();
}
