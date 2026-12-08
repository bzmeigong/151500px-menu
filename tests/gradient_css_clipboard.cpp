#include "../native/GradientCssClipboard.h"

#include <array>
#include <cassert>
#include <vector>

namespace {
struct Fixture {
    HWND owner = reinterpret_cast<HWND>(1);
    std::array<wchar_t, 128> buffer{};
    std::vector<std::string_view> calls;
    bool allocate = true, lock = true, open = true, empty = true, set = true, close = true;

    HGLOBAL block() { return reinterpret_cast<HGLOBAL>(buffer.data()); }
} state;

HGLOBAL WINAPI allocate(UINT mode, SIZE_T bytes) {
    state.calls.push_back("allocate");
    assert(mode == GMEM_MOVEABLE && bytes <= sizeof(state.buffer));
    return state.allocate ? state.block() : nullptr;
}
LPVOID WINAPI lock(HGLOBAL block) {
    state.calls.push_back("lock");
    assert(block == state.block());
    return state.lock ? state.buffer.data() : nullptr;
}
BOOL WINAPI unlock(HGLOBAL block) {
    state.calls.push_back("unlock");
    assert(block == state.block());
    return FALSE;
}
HGLOBAL WINAPI release(HGLOBAL block) {
    state.calls.push_back("free");
    assert(block == state.block());
    return nullptr;
}
BOOL WINAPI open(HWND owner) {
    state.calls.push_back("open");
    assert(owner == state.owner);
    return state.open;
}
BOOL WINAPI empty() {
    state.calls.push_back("empty");
    return state.empty;
}
HANDLE WINAPI set(UINT format, HANDLE value) {
    state.calls.push_back("set");
    assert(format == CF_UNICODETEXT && value == state.block());
    assert(std::wstring_view(state.buffer.data()) == L"linear-gradient(red, blue) /* \x8272 */");
    return state.set ? value : nullptr;
}
BOOL WINAPI close() {
    state.calls.push_back("close");
    return state.close;
}
}

int main() {
    const GradientCssClipboard::ClipboardApi mock{open, empty, set, close, allocate, lock, unlock, release};
    constexpr std::string_view css = "linear-gradient(red, blue) /* \xe8\x89\xb2 */";
    const auto copy = [&] { return GradientCssClipboard::write(state.owner, css, mock); };
    const auto calls = [](std::initializer_list<std::string_view> expected) {
        assert(state.calls == std::vector<std::string_view>(expected));
        state = {};
    };

    assert(!GradientCssClipboard::write(nullptr, css, mock));
    assert(!GradientCssClipboard::write(state.owner, {}, mock));
    assert(!GradientCssClipboard::write(state.owner, {"A\0B", 3}, mock));
    assert(!GradientCssClipboard::write(state.owner, "\xc0\xaf", mock));
    calls({});

    state.allocate = false;
    assert(!copy());
    calls({"allocate"});

    state.lock = false;
    assert(!copy());
    calls({"allocate", "lock", "free"});

    state.open = false;
    assert(!copy());
    calls({"allocate", "lock", "unlock", "open", "free"});

    state.empty = false;
    assert(!copy());
    calls({"allocate", "lock", "unlock", "open", "empty", "close", "free"});

    state.set = false;
    assert(!copy());
    calls({"allocate", "lock", "unlock", "open", "empty", "set", "close", "free"});

    state.close = false;
    assert(!copy()); // The successfully stored block still belongs to the OS.
    calls({"allocate", "lock", "unlock", "open", "empty", "set", "close"});

    assert(copy());
    calls({"allocate", "lock", "unlock", "open", "empty", "set", "close"});
}
