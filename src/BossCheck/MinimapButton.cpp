#include "MinimapButton.h"
#include "../Bridge.h"
#include <windows.h>
#include "detours.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace MinimapButton {
namespace {
// Native window system, the same calls as the Boss Check and inspect windows; window ids 0x300..0x302 are taken.
constexpr UINT_PTR ManagerGlobal = 0x00D4C5E0;
constexpr unsigned WindowId = 0x303;
constexpr const char* LayoutPath = "\\Bitmaps\\Interface4\\UI\\boss_button.ui";
constexpr int MaxWindowId = 0x400;
// Where the button sits, relative to the minimap window: at the 9 o'clock position of the round map. The circle is centred about 103 pixels
// below the window top and its west compass marker is about 13 pixels inside the window's left edge, so the 32x32 button is centred
// vertically on the circle (103 - 16 = 87) and ends 8 pixels inside the window edge (x = window x - 24), clear of the marker.
// (The minimap draws over anything placed further inside it.)
constexpr int LeftOfMinimap = 24, BelowTop = 87;
using GameNewFn = void*(__cdecl*)(std::size_t);
using PopupCtorFn = void*(__thiscall*)(void*, int, const char*);
using PushBackFn = void(__thiscall*)(void*, void**);
using ShowWindowFn = void(__thiscall*)(void*, int, int);
using LookupWindowFn = void*(__thiscall*)(void*, int);
using DispatchFn = unsigned char(__thiscall*)(void*, int, int, int);

void* window = nullptr;
DispatchFn originalDispatch = nullptr;
ULONGLONG lastScan = 0;
int layoutState = -1;
bool placed = false;
int placedX = 0, placedY = 0;   // where ShowAtMinimap last put the button

// The window manager's close (thiscall, the window id; ret 4): calls the window's +0x50 and takes it out of the open list.
// Escape closes popups through it (the only other routine that unlinks a window is the toggle 0x0058C760).
constexpr UINT_PTR CloseAddress = 0x00585AD0;
using CloseFn = void(__thiscall*)(void*, int);
CloseFn originalClose = reinterpret_cast<CloseFn>(CloseAddress);
volatile ULONGLONG lastEscape = 0;
constexpr ULONGLONG EscapeWindowMs = 500;

bool EscapeJustPressed() {
    return (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0 || GetTickCount64() - lastEscape < EscapeWindowMs;
}

// The button is part of the HUD: Escape must not close it. Every other close (map change, character list) goes through as usual.
void __fastcall Close(void* self, void*, int id) {
    if (id == static_cast<int>(WindowId) && window && EscapeJustPressed()) return;
    originalClose(self, id);
}

// The popup base class's drag update (thiscall, no arguments, returns bool): while a pressed control is held it sets the window origin to
// the mouse position minus the grab offset (+0xE4/+0xE8). The popup mouse handler calls it directly, not through the button dispatcher.
constexpr UINT_PTR DragAddress = 0x004D2430;
using DragFn = unsigned char(__thiscall*)(void*);
DragFn originalDrag = reinterpret_cast<DragFn>(DragAddress);

// The button is fixed: the drag update is skipped for it, every other popup drags as before.
unsigned char __fastcall DragUpdate(void* self, void*) {
    if (self == window && window) return 0;
    return originalDrag(self);
}

bool LayoutInstalled() {
    if (layoutState < 0)
        layoutState = GetFileAttributesW(L"Bitmaps\\Interface4\\UI\\boss_button.ui") != INVALID_FILE_ATTRIBUTES &&
                      GetFileAttributesW(L"Bitmaps\\Interface4\\UI\\boss_check.ui") != INVALID_FILE_ATTRIBUTES ? 1 : 0;
    return layoutState == 1;
}

// The window's own button dispatcher: the only button opens Boss Check; everything else stays with the stock handler.
unsigned char __fastcall Dispatch(void* self, void*, int key, int kind, int arg) {
    // The popup base class treats button 0 as the window's drag bar (press and hold moves the window). This window's only button is
    // button 0, so it never reaches the stock handler: a completed click opens Boss Check, every other event (press, hold, drag) is ignored.
    if (self == window && key == 0) {
        if (kind == 0) Bridge::OpenBossCheck();   // a completed click
        return 1;
    }
    return originalDispatch(self, key, kind, arg);
}

// True when the object's RTTI type name is CUIMiniMap (vtable[-1] -> complete object locator -> type descriptor -> name).
bool IsMinimap(void* object) {
    __try {
        auto** vtable = *reinterpret_cast<void***>(object);
        if (!vtable || reinterpret_cast<UINT_PTR>(vtable) < 0x10000) return false;
        const auto* locator = reinterpret_cast<const UINT_PTR*>(vtable[-1]);
        if (!locator) return false;
        const auto* descriptor = reinterpret_cast<const char*>(locator[3]);
        return descriptor && std::strcmp(descriptor + 8, ".?AVCUIMiniMap@@") == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// The minimap window, or null while it does not exist.
void* FindMinimap() {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager) return nullptr;
        for (int id = 1; id < MaxWindowId; ++id) {
            void* other = reinterpret_cast<LookupWindowFn>(0x00585580)(manager, id);
            if (other && IsMinimap(other)) return other;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}

bool Alive() {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        return manager && window && reinterpret_cast<LookupWindowFn>(0x00585580)(manager, static_cast<int>(WindowId)) == window;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// True when the window is in the manager's list of open windows (head at +0x10; a node holds the next node at +0 and the window
// at +8; the window's id is at +0x34). Escape closes popups by taking them out of this list; the byte at +0x38 stays set.
bool IsOpen() {
    __try {
        const auto* manager = *reinterpret_cast<const unsigned char* const*>(ManagerGlobal);
        if (!manager) return false;
        const auto* head = *reinterpret_cast<const unsigned char* const*>(manager + 0x10);
        const auto* node = *reinterpret_cast<const unsigned char* const*>(head);
        for (int i = 0; node != head && i < 1024; ++i) {
            const auto* open = *reinterpret_cast<const unsigned char* const*>(node + 8);
            if (*reinterpret_cast<const int*>(open + 0x34) == static_cast<int>(WindowId)) return true;
            node = *reinterpret_cast<const unsigned char* const*>(node);
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// True when the window exists (built now or earlier). The stock manager drops every window when the player returns to the character list.
bool Ensure() {
    if (window && !Alive()) window = nullptr;
    if (window) return true;
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager) return false;
        void* memory = reinterpret_cast<GameNewFn>(0x00B8BACF)(0x1BC);
        if (!memory) return false;
        void* created = reinterpret_cast<PopupCtorFn>(0x00806790)(memory, static_cast<int>(WindowId), LayoutPath);
        if (!created) return false;
        // Own copy of the popup class's vtable with the button dispatcher (slot +0xB4, index 45) replaced, as the other windows do.
        static unsigned vtableStorage[49];
        const unsigned* stock = *static_cast<unsigned**>(created);
        vtableStorage[0] = stock[-1];   // the RTTI locator sits just before the vtable
        std::memcpy(&vtableStorage[1], stock, 48 * sizeof(unsigned));
        originalDispatch = reinterpret_cast<DispatchFn>(stock[45]);
        vtableStorage[1 + 45] = reinterpret_cast<unsigned>(&Dispatch);
        *static_cast<unsigned**>(created) = &vtableStorage[1];
        reinterpret_cast<PushBackFn>(0x00526B30)(manager, &created);
        window = created;
        placed = false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Shows the window if it is not shown and puts it next to the minimap. The position comes from the minimap window's own rectangle
// (x, y, width, height at +0x3C..+0x48, in the game's own coordinates), so it follows the resolution and wherever the minimap is.
void ShowAtMinimap(void* minimap) {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager || !window || !minimap) return;
        const auto* map = reinterpret_cast<const int*>(minimap);
        const int mapX = map[0x3C / 4], mapY = map[0x40 / 4], mapW = map[0x44 / 4];
        if (mapW < 100 || mapW > 400 || mapX < 0 || mapY < -50) return;   // not laid out yet
        auto* words = reinterpret_cast<int*>(window);
        // Open it while it is not in the open list (first time, or after Escape closed it).
        if (!IsOpen())
            reinterpret_cast<ShowWindowFn>(0x0058C600)(manager, static_cast<int>(WindowId), 1);
        words[0x3C / 4] = placedX = mapX - LeftOfMinimap;
        words[0x40 / 4] = placedY = mapY + BelowTop;
        placed = true;
        // The controls cache their absolute positions: 0x0056B240 (thiscall, no arguments) recomputes them from the window origin.
        reinterpret_cast<void(__thiscall*)(void*)>(0x0056B240)(window);
        static int logged = 0;
        if (logged < 5) {   // diagnostic: novaclient_minimap.log
            ++logged;
            char text[160];
            std::snprintf(text, sizeof text, "window %p visible byte=%u at %d,%d, minimap rect %d,%d,%d", window, static_cast<unsigned>(*(reinterpret_cast<const unsigned char*>(window) + 0x38)), words[0x3C / 4], words[0x40 / 4], mapX, mapY, mapW);
            HANDLE file = CreateFileW(L"novaclient_minimap.log", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                char line[200];
                const int n = std::snprintf(line, sizeof line, "%s\r\n", text);
                DWORD written = 0;
                if (n > 0) WriteFile(file, line, static_cast<DWORD>(n), &written, nullptr);
                CloseHandle(file);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
}  // namespace

void OnEscape() { lastEscape = GetTickCount64(); }

bool MatchesReference(const unsigned char* base) {
    __try {
        if (!base) return false;
        constexpr unsigned char close[] = {0x56,0x57,0x8B,0xF9,0x8B,0x47,0x10,0x8B,0x30,0x3B,0xF0};
        constexpr unsigned char drag[] = {0x56,0x8B,0xF1,0x8A,0x86,0xEC,0x00,0x00,0x00,0x84,0xC0};
        return !std::memcmp(base + CloseAddress - 0x400000, close, sizeof close) &&
               !std::memcmp(base + DragAddress - 0x400000, drag, sizeof drag);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

LONG Attach() {
    if (!MatchesReference(reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr)))) return NO_ERROR;
    LONG result = DetourAttach(&reinterpret_cast<PVOID&>(originalClose), reinterpret_cast<PVOID>(Close));
    if (result == NO_ERROR) result = DetourAttach(&reinterpret_cast<PVOID&>(originalDrag), reinterpret_cast<PVOID>(DragUpdate));
    return result;
}

void Frame() {
    if (!LayoutInstalled()) return;
    // The game closes every popup on Escape. Reopen the button on the very next frame; the window keeps its position.
    if (window && Alive() && !IsOpen()) {
        __try {
            {
                const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
                reinterpret_cast<ShowWindowFn>(0x0058C600)(manager, static_cast<int>(WindowId), 1);
                reinterpret_cast<void(__thiscall*)(void*)>(0x0056B240)(window);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    // The popup base class lets the player drag it. Put it back every frame, so it cannot be moved (the position comes from ShowAtMinimap).
    if (window && placed && Alive()) {
        __try {
            auto* words = reinterpret_cast<int*>(window);
            if (words[0x3C / 4] != placedX || words[0x40 / 4] != placedY) {
                words[0x3C / 4] = placedX;
                words[0x40 / 4] = placedY;
                reinterpret_cast<void(__thiscall*)(void*)>(0x0056B240)(window);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    const ULONGLONG now = GetTickCount64();
    if (now - lastScan < 1000) return;  // once a second: the minimap exists once the player is in the world
    lastScan = now;
    void* minimap = FindMinimap();
    if (minimap && Ensure()) ShowAtMinimap(minimap);
}
}  // namespace MinimapButton
