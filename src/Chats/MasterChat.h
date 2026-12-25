#pragma once
#include <windows.h>
#include <cstring>

// Guild master chat (/m, 0x1F22). The client's writer (0x401370) sends length + 6 bytes of a 16 byte header and the
// text, so the last 10 characters never leave the client; the 0x1F08 writer (0x401340) adds 0x10. One byte is
// changed in memory, 0x40137F 06 -> 10. The same writer serves 0x1F23 and 0x1F29, which have the same header.
// Evidence: projectAlphaROHAN docs/GUILD_MASTER_CHAT_PLAN.md section 5.
// novaclient.ini: [chat] master_chat_fix=1 turns it on.
namespace MasterChat {

constexpr unsigned Writer = 0x00401370;
constexpr unsigned PatchOffset = 0x0F;  // the immediate of "add eax, 6"
constexpr unsigned char Fixed = 0x10;
constexpr unsigned char Original[] = {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04, 0x50, 0x0F, 0xBF, 0x40, 0x0E,
                                      0x83, 0xC0, 0x06, 0x50, 0xE8, 0x3A, 0x42, 0x6A, 0x00, 0x33, 0xC0, 0xC3};

inline bool Expected(const unsigned char* code) noexcept { return !std::memcmp(code, Original, sizeof Original); }

LONG Attach();

} // namespace MasterChat
