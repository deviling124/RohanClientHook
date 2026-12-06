#include "HeroPanel.h"

namespace HeroPanel {
namespace {

unsigned char* Pointer(unsigned address) { return reinterpret_cast<unsigned char*>(address); }

bool Matches() noexcept {
    __try {
        for (const unsigned call : Calls)
            if (!Expected(Pointer(call - 2), call)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool Write(unsigned address) {
    DWORD protection = 0;
    if (!VirtualProtect(Pointer(address), PatchSize, PAGE_EXECUTE_READWRITE, &protection)) return false;
    std::memcpy(Pointer(address), Off, PatchSize);
    VirtualProtect(Pointer(address), PatchSize, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), Pointer(address), PatchSize);
    return true;
}

} // namespace

LONG Attach() {
    if (GetPrivateProfileIntW(L"skill_window", L"hero_panel", 0, L".\\novaclient.ini") != 0) return NO_ERROR;
    if (!Matches()) return NO_ERROR;      // all ten or none
    for (const unsigned call : Calls)
        if (!Write(call)) return ERROR_ACCESS_DENIED;
    return NO_ERROR;
}

} // namespace HeroPanel
