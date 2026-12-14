#pragma once
// Win64 lab only. A single writer publishes the latest angle, never an
// operation, a commit or a cancellation. Photoshop only maps read access.
#include <windows.h>
#include <cstdio>

namespace AngleChannel {
struct Target {
    DWORD pid;
    int session, fixture, document, layer;
    bool valid() const {return pid && session>0 && fixture>0 && document>0 && layer>0;}
    bool name(wchar_t (&out)[128]) const {
        return valid() && swprintf_s(out,L"Local\\PX8LI-Angle-v1-%lu-%d-%d-%d-%d",
            pid,session,fixture,document,layer)>0;
    }
};
struct alignas(8) Page {
    volatile LONG generation;
    volatile LONG angle;
    volatile ULONGLONG tick;
};
static_assert(sizeof(void*)==8 && sizeof(Page)==16);
struct Frame {int sequence, angle;};
constexpr int maxSequence=0x3fffffff;
constexpr ULONGLONG lifetime=1000;
inline bool validAngle(int value){return value>=-18000 && value<=18000;}

// Single writer. The publisher owns a fresh mapping for this fixture and
// never reuses a sequence. An odd generation means a frame is in flight.
inline bool publish(Page& p,int seq,int angle){
    if(seq<=0 || seq>maxSequence || seq<=p.generation/2 || !validAngle(angle))return false;
    InterlockedExchange(&p.generation,2*seq-1);
    p.angle=angle;
    p.tick=GetTickCount64();
    InterlockedExchange(&p.generation,2*seq);
    return true;
}
inline bool snapshot(const Page& p,int after,Frame& out){
    const LONG g=p.generation;
    if(g<=0 || (g&1) || after<0 || g/2<=after)return false;
    MemoryBarrier();
    const int angle=p.angle;
    const auto tick=p.tick;
    MemoryBarrier();
    if(g!=p.generation || !validAngle(angle) || GetTickCount64()-tick>lifetime)return false;
    out={g/2,angle};
    return true;
}
// A racing frame is skipped. Never block, wait for the editor, or retain
// the mapping or Photoshop suites after returning from the callback.
inline bool read(const Target& target,int after,Frame& out){
    wchar_t name[128];
    if(!target.name(name))return false;
    const auto handle=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    if(!handle)return false;
    const auto page=static_cast<const Page*>(MapViewOfFile(handle,FILE_MAP_READ,0,0,sizeof(Page)));
    const bool ok=page && snapshot(*page,after,out);
    if(page)UnmapViewOfFile(page);
    CloseHandle(handle);
    return ok;
}
struct Publisher {
    HANDLE handle=nullptr;
    Page* page=nullptr;
    Publisher(const Publisher&)=delete;
    Publisher& operator=(const Publisher&)=delete;
    explicit Publisher(const Target& target){
        wchar_t name[128];
        if(!target.name(name))return;
        handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),name);
        if(!handle || GetLastError()==ERROR_ALREADY_EXISTS)return;
        page=static_cast<Page*>(MapViewOfFile(handle,FILE_MAP_WRITE,0,0,sizeof(Page)));
    }
    ~Publisher(){if(page)UnmapViewOfFile(page);if(handle)CloseHandle(handle);}
};
}
