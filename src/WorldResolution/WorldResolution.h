#pragma once
#include <Windows.h>
#include <d3d9.h>
#include <detours.h>

// The character screens draw at 1024x768 (0x5C1870), and the loading screen (CLoadingSheet, 0x86FD50) puts the saved
// resolution back only when WINDOWMODE is 0 (fullscreen). In a window nothing did, so the world stayed 1024x768 while
// everything centred on the saved size (tested in game 2026-12-27, 1600x900). This does the same for the window, with the
// client's own change call (0x456950), and changes nothing saved.
namespace WorldResolution {
LONG Attach();                                // inside the caller's Detour transaction
void SetDevice(IDirect3DDevice9* device);     // from the Present hook
void SetLogger(void (*logger)(const char*));
}
