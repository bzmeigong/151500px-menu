// E-1 Slow Low-Level Keyboard Hook Experiment Harness (safe: only delays VK_F23).
// Measures whether a slow downstream WH_KEYBOARD_LL hook causes Windows to silently
// drop an upstream fast hook (or the slow hook itself) at 100 / 300 / 600 / 1000 ms.
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

static constexpr DWORD kTestVk = VK_F23;
static std::atomic<int> gSleepMs{0};
static std::atomic<int> gFastHits{0};
static std::atomic<int> gSlowHits{0};
static std::atomic<int> gAnyHits{0};

static LRESULT CALLBACK fastHookProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        gAnyHits.fetch_add(1, std::memory_order_relaxed);
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        if (kb->vkCode == kTestVk) {
            gFastHits.fetch_add(1, std::memory_order_relaxed);
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

static LRESULT CALLBACK slowHookProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        if (kb->vkCode == kTestVk) {
            gSlowHits.fetch_add(1, std::memory_order_relaxed);
            const int ms = gSleepMs.load(std::memory_order_relaxed);
            if (ms > 0) Sleep(static_cast<DWORD>(ms));
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

struct HookThreadArgs {
    HOOKPROC proc;
    HANDLE ready;
    DWORD tid = 0;
    bool ok = false;
};

static DWORD WINAPI hookThread(LPVOID param) {
    auto* args = static_cast<HookThreadArgs*>(param);
    args->tid = GetCurrentThreadId();
    MSG msg{};
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, args->proc, GetModuleHandleW(nullptr), 0);
    args->ok = (hook != nullptr);
    SetEvent(args->ready);
    if (!hook) return 1;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(hook);
    return 0;
}

static UINT sendTestKey() {
    keybd_event(static_cast<BYTE>(kTestVk), 0, 0, 0x51500E1u);
    keybd_event(static_cast<BYTE>(kTestVk), 0, KEYEVENTF_KEYUP, 0x51500E1u);
    return 2;
}

static void runCase(const char* label, bool slowFirst, int sleepMs, int rounds) {
    gSleepMs.store(sleepMs, std::memory_order_relaxed);
    gFastHits.store(0, std::memory_order_relaxed);
    gSlowHits.store(0, std::memory_order_relaxed);

    HookThreadArgs first{slowFirst ? slowHookProc : fastHookProc, CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    HookThreadArgs second{slowFirst ? fastHookProc : slowHookProc, CreateEventW(nullptr, TRUE, FALSE, nullptr)};

    HANDLE t1 = CreateThread(nullptr, 0, hookThread, &first, 0, nullptr);
    WaitForSingleObject(first.ready, 3000);
    Sleep(50);
    HANDLE t2 = CreateThread(nullptr, 0, hookThread, &second, 0, nullptr);
    WaitForSingleObject(second.ready, 3000);
    Sleep(50);

    // Note: in Windows WH_KEYBOARD_LL chain, the LAST installed hook runs FIRST.
    // So slowFirst=true => fast is installed SECOND => fast runs FIRST and calls CallNextHookEx into slow!
    // slowFirst=false => slow is installed SECOND => slow runs FIRST, then calls CallNextHookEx into fast.
    UINT sentTotal = 0;
    for (int i = 0; i < rounds; ++i) {
        sentTotal += sendTestKey();
        Sleep(static_cast<DWORD>(sleepMs + 120));
    }
    (void)sentTotal;

    // Final probe with sleep=0 to check which hooks survived!
    gSleepMs.store(0, std::memory_order_relaxed);
    const int fastBeforeProbe = gFastHits.load();
    const int slowBeforeProbe = gSlowHits.load();
    sendTestKey();
    Sleep(150);
    const bool fastAlive = gFastHits.load() > fastBeforeProbe;
    const bool slowAlive = gSlowHits.load() > slowBeforeProbe;

    PostThreadMessageW(second.tid, WM_QUIT, 0, 0);
    PostThreadMessageW(first.tid, WM_QUIT, 0, 0);
    WaitForSingleObject(t2, 3000);
    WaitForSingleObject(t1, 3000);
    CloseHandle(t1); CloseHandle(t2);
    CloseHandle(first.ready); CloseHandle(second.ready);

    std::printf("{\"case\":\"%s\",\"order\":\"%s\",\"sleep_ms\":%d,\"rounds\":%d,\"hooks_ok\":[%s,%s],\"any_hits\":%d,\"fast_hits\":%d,\"slow_hits\":%d,\"fast_alive\":%s,\"slow_alive\":%s}\n",
                label, slowFirst ? "fast_upstream_of_slow" : "slow_upstream_of_fast",
                sleepMs, rounds, first.ok ? "true" : "false", second.ok ? "true" : "false",
                gAnyHits.load(), fastBeforeProbe, slowBeforeProbe,
                fastAlive ? "true" : "false", slowAlive ? "true" : "false");
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    int rounds = 3;
    if (argc >= 2) rounds = std::max(1, std::atoi(argv[1]));
    HKEY key = nullptr;
    DWORD timeoutVal = 0, type = 0, size = sizeof(timeoutVal);
    bool hasTimeout = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        if (RegQueryValueExW(key, L"LowLevelHooksTimeout", nullptr, &type, reinterpret_cast<LPBYTE>(&timeoutVal), &size) == ERROR_SUCCESS && type == REG_DWORD) {
            hasTimeout = true;
        }
        RegCloseKey(key);
    }
    std::printf("{\"low_level_hooks_timeout_configured\":%s,\"value_ms\":%lu}\n",
                hasTimeout ? "true" : "false", static_cast<unsigned long>(timeoutVal));
    for (int ms : {100, 300, 600, 1000}) {
        runCase("downstream_slow", true, ms, rounds);
        runCase("upstream_slow", false, ms, rounds);
    }
    return 0;
}
