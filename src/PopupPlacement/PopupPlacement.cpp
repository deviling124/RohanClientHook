#include "PopupPlacement.h"

#include <intrin.h>
#include <cstring>

namespace PopupPlacement {
namespace {

// The popup's "move to" (thiscall, ret 0xC): x, y, layout flags. It lays out the frame, text and button again.
using MoveFn = void(__fastcall*)(void*, void*, int, int, DWORD);
MoveFn originalMove = reinterpret_cast<MoveFn>(0x616380);

// Behind the call to it in the creation screen's popup function (0x8758A8 in 0x8757F0). Its other callers keep their place.
constexpr unsigned CreationCall = 0x008758A8;
constexpr unsigned CreationReturn = CreationCall + 5;

IDirect3DDevice9* device = nullptr;

// The size of the picture being drawn.
bool DrawnSize(int& width, int& height) {
    if (!device) return false;
    IDirect3DSurface9* back = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return false;
    D3DSURFACE_DESC size{};
    const bool read = SUCCEEDED(back->GetDesc(&size));
    back->Release();
    width = static_cast<int>(size.Width);
    height = static_cast<int>(size.Height);
    return read && width > 0 && height > 0;
}

void __fastcall Move(void* popup, void* edx, int x, int y, DWORD flags) {
    int width = 0, height = 0;
    if (reinterpret_cast<ULONG_PTR>(_ReturnAddress()) == CreationReturn && popup && DrawnSize(width, height)) {
        const auto* const bytes = static_cast<const char*>(popup);
        x = width / 2 - *reinterpret_cast<const int*>(bytes + 0x44) / 2;   // as 0x8757F0, with the drawn size
        y = height / 2 - *reinterpret_cast<const int*>(bytes + 0x48) / 2;
    }
    originalMove(popup, edx, x, y, flags);
}

bool Matches() noexcept {
    constexpr unsigned char move[] = {0x8B, 0x44, 0x24, 0x04, 0x8B, 0x54, 0x24, 0x08, 0x89, 0x41, 0x3C};
    constexpr unsigned char call[] = {0xE8, 0xD3, 0x0A, 0xDA, 0xFF};
    __try {
        return !std::memcmp(reinterpret_cast<void*>(0x616380), move, sizeof move) &&
               !std::memcmp(reinterpret_cast<void*>(CreationCall), call, sizeof call);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

}  // namespace

LONG Attach() {
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    return DetourAttach(reinterpret_cast<PVOID*>(&originalMove), reinterpret_cast<PVOID>(Move));
}

void SetDevice(IDirect3DDevice9* current) { device = current; }

}  // namespace PopupPlacement
