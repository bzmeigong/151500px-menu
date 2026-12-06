#pragma once

#include <windows.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "TextThumbnailHit.h"

namespace TextThumbnailObserver {

inline bool foregroundWorkspace(HWND foreground,HWND owner) {
    if(!foreground || !owner)return false;
    if(foreground==owner)return true;
    if(GetAncestor(foreground,GA_ROOTOWNER)!=owner || !IsWindowEnabled(owner))return false;
    wchar_t name[32]{};
    GetClassNameW(foreground,name,32);
    if(wcscmp(name,L"OWL.Dock") && wcscmp(name,L"OWL.DocumentWindow"))return false;
    DWORD pid=0,ownerPid=0;
    GetWindowThreadProcessId(foreground,&pid);GetWindowThreadProcessId(owner,&ownerPid);
    return pid && pid==ownerPid;
}

struct Request {
    HWND owner=nullptr,panel=nullptr;
    std::uint64_t identity=0,expires=0;

    bool same(const Request& other) const {
        return owner==other.owner && panel==other.panel && identity==other.identity && expires==other.expires;
    }
};

class Observer {
    using Target=TextThumbnailGesture::Target;
    struct Region {
        HWND owner=nullptr,panel=nullptr;
        std::uint64_t identity=0,activity=0;
        POINT cursor{};
        RECT bounds{};
        UINT dpi=0;

        bool same(const Region& other) const {
            return owner==other.owner && panel==other.panel && identity==other.identity && activity==other.activity &&
                   cursor.x==other.cursor.x && cursor.y==other.cursor.y && EqualRect(&bounds,&other.bounds) && dpi==other.dpi;
        }
    };
    struct Capture {
        HDC scratch=CreateCompatibleDC(nullptr);
        HBITMAP dib=nullptr;
        HGDIOBJ original=nullptr;
        void* bytes=nullptr;
        int width=0,height=0;

        bool prepare(int w,int h) {
            if(dib && width==w && height==h)return true;
            if(!scratch)return false;
            BITMAPINFO bitmap{};
            bitmap.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            bitmap.bmiHeader.biWidth=w;bitmap.bmiHeader.biHeight=-h;
            bitmap.bmiHeader.biPlanes=1;bitmap.bmiHeader.biBitCount=32;
            void* pixels=nullptr;
            HBITMAP next=CreateDIBSection(scratch,&bitmap,DIB_RGB_COLORS,&pixels,nullptr,0);
            if(!next)return false;
            const auto previous=SelectObject(scratch,next);
            if(!previous || previous==HGDI_ERROR){DeleteObject(next);return false;}
            if(dib)DeleteObject(dib);else original=previous;
            dib=next;bytes=pixels;width=w;height=h;
            return true;
        }
        ~Capture() {
            if(dib){SelectObject(scratch,original);DeleteObject(dib);}
            if(scratch)DeleteDC(scratch);
        }
    };
    std::mutex mutex;
    std::condition_variable wake;
    std::thread worker;
    Request request{};
    Target target{};
    std::uint64_t sampledAt=0;
    std::uint64_t sampledActivity=0;
    std::atomic<std::uint64_t> activity{0};
    bool closing=false;

    static Region region(const Request& request,std::uint64_t activity) {
        if(!request.identity || !request.panel || !request.owner || GetTickCount64()>request.expires ||
           !foregroundWorkspace(GetForegroundWindow(),request.owner) || !IsWindowVisible(request.panel))return {};
        Region region{request.owner,request.panel,request.identity,activity};
        if(!GetCursorPos(&region.cursor) || !GetWindowRect(request.panel,&region.bounds) ||
           !PtInRect(&region.bounds,region.cursor) || WindowFromPoint(region.cursor)!=request.panel)return {};
        using WindowDpi=UINT(WINAPI*)(HWND);
        static const auto windowDpi=reinterpret_cast<WindowDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
        region.dpi=windowDpi?windowDpi(request.panel):0;
        return region.dpi>=96?region:Region{};
    }

    static std::optional<Target> read(const Region& region,Capture& capture) {
        const auto& cursor=region.cursor;
        const auto& panel=region.bounds;
        const int radius=std::max(164,MulDiv(82,region.dpi,96));
        const int left=std::max(static_cast<int>(panel.left),static_cast<int>(cursor.x)-radius);
        const int top=std::max(static_cast<int>(panel.top),static_cast<int>(cursor.y)-radius);
        const int right=std::min(static_cast<int>(panel.right),static_cast<int>(cursor.x)+radius);
        const int bottom=std::min(static_cast<int>(panel.bottom),static_cast<int>(cursor.y)+radius);
        const int width=right-left,height=bottom-top;
        if(width<8 || height<8)return Target{};
        if(!capture.prepare(width,height))return std::nullopt;
        const auto screen=GetDC(nullptr);
        if(!screen)return std::nullopt;
        const bool copied=BitBlt(capture.scratch,0,0,width,height,screen,left,top,SRCCOPY)!=0;
        if(copied)GdiFlush();
        ReleaseDC(nullptr,screen);
        if(!copied)return std::nullopt;
        const auto hit=TextThumbnailHit::selectedSmartThumbnail({static_cast<const std::uint32_t*>(capture.bytes),width,height},
            {static_cast<int>(cursor.x)-left,static_cast<int>(cursor.y)-top},region.dpi/96.0);
        if(!foregroundWorkspace(GetForegroundWindow(),region.owner) || WindowFromPoint(cursor)!=region.panel)return std::nullopt;
        if(!hit)return Target{};
        return Target{region.identity,reinterpret_cast<std::uintptr_t>(region.panel),left+hit->left,top+hit->top,left+hit->right,top+hit->bottom};
    }

    void run() {
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        Capture capture;
        Region previous{};
        Target captured{};
        std::unique_lock<std::mutex> lock(mutex);
        while(!closing) {
            const Request current=request;
            if(!current.identity || GetTickCount64()>current.expires) {
                previous={};captured={};
                wake.wait(lock,[&]{return closing || !request.same(current);});
                continue;
            }
            lock.unlock();
            const auto generation=activity.load(std::memory_order_acquire);
            const auto next=region(current,generation);
            if(!previous.same(next)){
                const auto result=next.panel?read(next,capture):std::optional<Target>{Target{}};
                captured=result.value_or(Target{});
                previous=result?next:Region{};
            }
            const auto completed=GetTickCount64();
            lock.lock();
            if(request.same(current)) {
                target=captured;
                sampledAt=completed;
                sampledActivity=generation;
            }
            wake.wait_for(lock,std::chrono::milliseconds(32),[&]{return closing || !request.same(current) ||
                activity.load(std::memory_order_acquire)!=generation;});
        }
    }

public:
    void start() {worker=std::thread([this]{run();});}
    void invalidate() {
        activity.fetch_add(1,std::memory_order_release);
        wake.notify_one();
    }
    void update(const Request& next) {
        std::lock_guard<std::mutex> lock(mutex);
        if(request.same(next))return;
        if(request.identity!=next.identity || request.panel!=next.panel || request.owner!=next.owner)target={};
        request=next;
        wake.notify_one();
    }
    Target current(const Request& expected,std::uint64_t now) {
        std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
        if(!lock || !request.same(expected) || sampledActivity!=activity.load(std::memory_order_acquire) ||
           now<sampledAt || now-sampledAt>95 || now>request.expires)return {};
        return target;
    }
    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            closing=true;
            wake.notify_one();
        }
        if(worker.joinable())worker.join();
    }
};

}
