#pragma once
#include <windows.h>
#include <cwchar>

// Limits how many game clients can run on one PC at the same time.
namespace ClientLimit {

// SETTING: change this number, then rebuild novaclient.dll. 0 = no limit.
constexpr unsigned MaxClients = 2;

// Each running client holds one named mutex ("slot"). Windows frees it when the process
// closes or crashes. The handle is deliberately left open until then.
// False means every slot is taken. A slot that cannot be opened counts as taken
// (for example, a client run as administrator or by another Windows user).
inline bool Acquire(unsigned maxClients = MaxClients,
                    const wchar_t* prefix = L"Global\\NovaRohanClientSlot") {
    if (maxClients == 0) return true;
    for (unsigned slot = 1; slot <= maxClients; ++slot) {
        wchar_t name[96]{};
        swprintf_s(name, L"%ls%u", prefix, slot);
        const HANDLE mutex = CreateMutexW(nullptr, FALSE, name);
        const DWORD error = GetLastError();
        if (mutex && error != ERROR_ALREADY_EXISTS) return true;
        if (mutex) CloseHandle(mutex);
    }
    return false;
}

} // namespace ClientLimit
