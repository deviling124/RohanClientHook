#include "MasterChat.h"

namespace MasterChat {
namespace {

unsigned char* Pointer(unsigned address) { return reinterpret_cast<unsigned char*>(address); }

bool Matches() noexcept {
    __try {
        return Expected(Pointer(Writer));
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

} // namespace

LONG Attach() {
    if (GetPrivateProfileIntW(L"chat", L"master_chat_fix", 0, L".\\novaclient.ini") != 1) return NO_ERROR;
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    DWORD protection = 0;
    unsigned char* at = Pointer(Writer + PatchOffset);
    if (!VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &protection)) return ERROR_ACCESS_DENIED;
    *at = Fixed;
    VirtualProtect(at, 1, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    return NO_ERROR;
}

} // namespace MasterChat
