#include "WorldResolution.h"

#include <cstdio>
#include <cstring>

namespace WorldResolution {
namespace {

// CLoadingSheet's first virtual (thiscall, no arguments, plain ret), run when a loading screen is done.
using LoadedFn = void(__fastcall*)(void*, void*);
LoadedFn originalLoaded = reinterpret_cast<LoadedFn>(0x86FD50);

// 0x5553B0 on the settings: true when the client runs in a window (WINDOWMODE not 0).
using WindowedFn = bool(__fastcall*)(void*, void*);
// 0x456950, the client's display mode change (thiscall, ret 0x14): windowed, width, height, colour depth, save.
using ChangeFn = bool(__fastcall*)(void*, void*, int, int, int, int, int);

IDirect3DDevice9* device = nullptr;
void (*log)(const char*) = nullptr;

void Apply() {
    auto* const settings = *reinterpret_cast<char**>(0xD4B820);
    void* const display = *reinterpret_cast<void**>(0xD44A54);
    if (!settings || !display || !device) return;
    const int width = *reinterpret_cast<const int*>(settings + 0x28);
    const int height = *reinterpret_cast<const int*>(settings + 0x2C);
    const int depth = *reinterpret_cast<const int*>(settings + 0x30);
    if (width <= 0 || height <= 0 || depth <= 0) return;
    if (!reinterpret_cast<WindowedFn>(0x5553B0)(settings, nullptr)) return;  // fullscreen: the client does it

    IDirect3DSurface9* back = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
    D3DSURFACE_DESC size{};
    const bool read = SUCCEEDED(back->GetDesc(&size));
    back->Release();
    if (!read || (static_cast<int>(size.Width) == width && static_cast<int>(size.Height) == height)) return;

    const bool changed = reinterpret_cast<ChangeFn>(0x456950)(display, nullptr, 1, width, height, depth, 0);
    if (changed) {  // as 0x555D80 does after its own change
        *reinterpret_cast<int*>(0xD3D9AC) = width;
        *reinterpret_cast<int*>(0xD3D9B0) = height;
    }
    if (log) {
        char line[128];
        sprintf_s(line, "World resolution: %ux%u to %dx%d %s.", size.Width, size.Height, width, height,
                  changed ? "done" : "failed");
        log(line);
    }
}

void __fastcall Loaded(void* sheet, void* edx) {
    originalLoaded(sheet, edx);
    Apply();
}

bool Matches() noexcept {
    constexpr unsigned char loaded[] = {0x6A, 0xFF, 0x68, 0x6B, 0x86, 0xC0, 0x00, 0x64, 0xA1};
    constexpr unsigned char change[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC, 0xEC, 0x00, 0x00, 0x00};
    constexpr unsigned char windowed[] = {0x56, 0x8B, 0xF1, 0x8B, 0x0D};
    __try {
        return !std::memcmp(reinterpret_cast<void*>(0x86FD50), loaded, sizeof loaded) &&
               !std::memcmp(reinterpret_cast<void*>(0x456950), change, sizeof change) &&
               !std::memcmp(reinterpret_cast<void*>(0x5553B0), windowed, sizeof windowed);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

}  // namespace

LONG Attach() {
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    return DetourAttach(reinterpret_cast<PVOID*>(&originalLoaded), reinterpret_cast<PVOID>(Loaded));
}

void SetDevice(IDirect3DDevice9* current) { device = current; }
void SetLogger(void (*logger)(const char*)) { log = logger; }

}  // namespace WorldResolution
