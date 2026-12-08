#pragma once

#include <windows.h>
#include <climits>
#include <limits>
#include <string_view>

namespace GradientCssClipboard {

struct ClipboardApi {
    decltype(&::OpenClipboard) open = ::OpenClipboard;
    decltype(&::EmptyClipboard) empty = ::EmptyClipboard;
    decltype(&::SetClipboardData) set = ::SetClipboardData;
    decltype(&::CloseClipboard) close = ::CloseClipboard;
    decltype(&::GlobalAlloc) allocate = ::GlobalAlloc;
    decltype(&::GlobalLock) lock = ::GlobalLock;
    decltype(&::GlobalUnlock) unlock = ::GlobalUnlock;
    decltype(&::GlobalFree) free = ::GlobalFree;
};

inline bool write(HWND owner, std::string_view text, const ClipboardApi& api = {}) {
    if (!owner || text.empty() || text.size() > INT_MAX || text.find('\0') != text.npos) return false;
    const int bytes = static_cast<int>(text.size());
    const int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, nullptr, 0);
    if (units <= 0 || static_cast<SIZE_T>(units) >= (std::numeric_limits<SIZE_T>::max)() / sizeof(wchar_t))
        return false;

    // Prepare the complete clipboard object before replacing any existing data.
    const HGLOBAL block = api.allocate(GMEM_MOVEABLE, (static_cast<SIZE_T>(units) + 1) * sizeof(wchar_t));
    if (!block) return false;
    auto* output = static_cast<wchar_t*>(api.lock(block));
    if (!output) {
        api.free(block);
        return false;
    }
    const bool converted = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, output, units) == units;
    output[units] = L'\0';
    SetLastError(NO_ERROR);
    const bool unlocked = !api.unlock(block) && GetLastError() == NO_ERROR;
    if (!converted || !unlocked || !api.open(owner)) {
        api.free(block);
        return false;
    }

    // EmptyClipboard assigns the supplied window as owner. Passing nullptr
    // leaves no owner and prevents SetClipboardData from succeeding.
    const bool stored = api.empty() && api.set(CF_UNICODETEXT, block) != nullptr;
    const bool closed = api.close();
    if (!stored) api.free(block); // Windows takes ownership only on a successful set.
    return stored && closed;
}

} // namespace GradientCssClipboard
