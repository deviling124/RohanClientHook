#include "MallWait.h"

namespace MallWait {
namespace {

unsigned char* Pointer(unsigned address) { return reinterpret_cast<unsigned char*>(address); }

bool Matches() noexcept {
    __try {
        return Expected(Pointer(ErrorWait), Pointer(TotalWait));
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

} // namespace

LONG Attach() {
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    // One range over both places, so either all three bytes change or none.
    unsigned char* const begin = Pointer(ErrorWait);
    constexpr SIZE_T size = TotalWait + sizeof TotalOriginal - ErrorWait;
    DWORD protection = 0;
    if (!VirtualProtect(begin, size, PAGE_EXECUTE_READWRITE, &protection)) return ERROR_ACCESS_DENIED;
    for (const Patch& patch : Patches) *Pointer(patch.address) = patch.value;
    VirtualProtect(begin, size, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), begin, size);
    return NO_ERROR;
}

} // namespace MallWait
