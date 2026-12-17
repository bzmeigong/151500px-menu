#pragma once

// Owned by the low-level input thread. Only one press can belong to a
// right-click style commit. Never wait for Photoshop in a hook callback.
struct ShapeDrawInput {
    struct Gesture {
        HWND owner=nullptr, image=nullptr;
        POINT start{},end{};
        RECT bounds{};
        bool released=false;
    } drag;
    ULONGLONG serial=0,deadline=0;
    HWND owner=nullptr;
    bool ownsUp=false;

    void cancel(){
        owner=nullptr;
        drag={};
        // If down was suppressed, its matching up still belongs to us.
    }
    Gesture update(ULONGLONG epoch,HWND workspace,bool verified,ULONGLONG now){
        if(!workspace || !epoch){cancel();return {};}
        if(epoch!=serial){
            cancel();
            serial=epoch;
            if(!verified && !ownsUp){owner=workspace;deadline=now+2500;}
            return {};
        }
        if(owner!=workspace || now>deadline){cancel();return {};}
        if(!verified)return {};
        auto gesture=drag;
        cancel();
        return gesture;
    }
    bool press(HWND image,POINT at,RECT rect){
        if(!owner || !image || drag.image || ownsUp){cancel();return false;}
        drag={owner,image,at,at,rect,false};
        ownsUp=true;
        return true;
    }
    bool release(POINT at){
        if(!ownsUp)return false;
        ownsUp=false;
        if(drag.image){drag.end=at;drag.released=true;}
        return true;
    }
};
