#include "BuffPause.h"
#include "BuffPauseStore.h"
#include "detours.h"
#include <mmsystem.h>
#include <cstring>
#pragma comment(lib, "winmm.lib")

namespace BuffPause {
namespace {
// The effect manager's turn: takes out every effect with timeGetTime() - start > whole time. Its icons
// (0x005C6BF0) and tooltip (0x008F68C0) read the same record.
constexpr unsigned ExpireAddress = 0x008F4800;
constexpr unsigned FindAddress = 0x00ADA2E0;          // record* __thiscall(manager, skill), 0 for none
constexpr unsigned PlayerPointer = 0x00D3FFC0, ManagerOffset = 0x1B4;
using ExpireFn = void(__thiscall*)(void*);
using FindFn = unsigned char*(__thiscall*)(void*, unsigned);
ExpireFn originalExpire = reinterpret_cast<ExpireFn>(ExpireAddress);

void HoldPaused(void* manager) {
    __try {
        const auto* player = *reinterpret_cast<unsigned char* const*>(PlayerPointer);
        if (!player || manager != player + ManagerOffset) return;  // the player's own effects only
        const auto paused = Paused.Current(GetTickCount64());
        if (!paused.skill) return;
        auto* record = reinterpret_cast<FindFn>(FindAddress)(manager, paused.skill);
        if (record) Hold(record, paused.left, timeGetTime());
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void __fastcall Expire(void* manager, void*) {
    HoldPaused(manager);
    originalExpire(manager);
}
}

bool MatchesReference(const unsigned char* base) {
    __try {
        if (!base) return false;
        constexpr unsigned char expire[] = {0x51,0x57,0x8B,0xF9,0x8B,0x47,0x24,0x85,0xC0,0x74,0x53,0x53,0xFF,0x15,0x74,0x56,0xC2,0x00};
        constexpr unsigned char find[] = {0x51,0x53,0x56,0x57,0x8B,0xF1,0x8D,0x7E,0x40,0x57,0xFF,0x15,0xD4,0x51,0xC2,0x00};
        return !std::memcmp(base + ExpireAddress - 0x400000, expire, sizeof expire) &&
               !std::memcmp(base + FindAddress - 0x400000, find, sizeof find);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

LONG Attach() {
    if (!MatchesReference(reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr)))) return NO_ERROR;
    return DetourAttach(&reinterpret_cast<PVOID&>(originalExpire), reinterpret_cast<PVOID>(Expire));
}
}
