#pragma once
#include <windows.h>
#include <cstring>

// Removes the HERO / Ultimate column of the skill window. The client only builds those pages when content flag
// 0x15 is on, and every check of that flag is in the skill window, so each check is answered "off".
// Client side only: the server still accepts hero skill requests.
// novaclient.ini: [skill_window] hero_panel=1 shows the column again.
namespace HeroPanel {

// "push 0x15 / call 0x00B85340" (a __thiscall that pops its argument); these are the addresses of the calls.
constexpr unsigned Calls[] = {0x00601A8D, 0x006040FD, 0x0060677D, 0x00606AED, 0x00609B3D,
                              0x00609EFD, 0x0060C4DD, 0x00611BC9, 0x00611C05, 0x0061542D};
constexpr unsigned FlagCheck = 0x00B85340;
constexpr unsigned PatchSize = 5;
// pop eax (drop the argument); xor eax,eax (answer "off"); nop; nop
constexpr unsigned char Off[PatchSize] = {0x58, 0x31, 0xC0, 0x90, 0x90};

// `code` points at the two bytes of the push followed by the call that is at `address`.
inline bool Expected(const unsigned char* code, unsigned address) {
    int relative = 0;
    std::memcpy(&relative, code + 3, sizeof relative);
    return code[0] == 0x6A && code[1] == 0x15 && code[2] == 0xE8 &&
        address + PatchSize + static_cast<unsigned>(relative) == FlagCheck;
}

LONG Attach();

} // namespace HeroPanel
