#pragma once
#include <windows.h>
#include <cstring>

// Merged Inventory (Mall 0xF7, Event 0xF6). After each page request the client disables the X and the page buttons of
// both tabs (0x68FDA0 -> 0x68FB30) until [window+0x120] seconds have passed. That wait is 1 when the Mall has items and
// 10 when it is empty; it is set by the page total (0x68FD10) and by an error reply (0x68F9A0).
// Three bytes are changed in memory so that both always store 1. See docs/MALL_WINDOW_WAIT.md.
// Always on: no novaclient.ini setting (user decision, 2026-12-25).
namespace MallWait {

constexpr unsigned ErrorWait = 0x0068F9A0;  // SetWait(bool empty): (empty ? 9 : 0) + 1
constexpr unsigned char ErrorOriginal[] = {0x8A, 0x44, 0x24, 0x04, 0xF6, 0xD8, 0x1B, 0xC0, 0x83, 0xE0, 0x09,
                                           0x40, 0x89, 0x81, 0x20, 0x01, 0x00, 0x00, 0xC2, 0x04, 0x00};
constexpr unsigned TotalWait = 0x0068FD66;  // in 0x68FD10: edx = total < 1 ? 0 : -1; (edx & -9) + 10
constexpr unsigned char TotalOriginal[] = {0x33, 0xD2, 0x85, 0xFF, 0x0F, 0x9E, 0xC2, 0x4A, 0x83, 0xE2,
                                           0xF7, 0x83, 0xC2, 0x0A, 0x89, 0x96, 0x20, 0x01, 0x00, 0x00};

struct Patch {
    unsigned address;
    unsigned char value;
};
constexpr Patch Patches[] = {
    {ErrorWait + 10, 0x00},  // and eax, 9   -> and eax, 0
    {TotalWait + 10, 0x00},  // and edx, -9  -> and edx, 0
    {TotalWait + 13, 0x01},  // add edx, 10  -> add edx, 1
};

inline bool Expected(const unsigned char* error, const unsigned char* total) noexcept {
    return !std::memcmp(error, ErrorOriginal, sizeof ErrorOriginal) &&
           !std::memcmp(total, TotalOriginal, sizeof TotalOriginal);
}

LONG Attach();

} // namespace MallWait
