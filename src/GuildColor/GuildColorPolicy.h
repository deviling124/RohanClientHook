#pragma once
#include <cstdint>

// Colors of the <Guild name> line over a character on normal maps (0xAARRGGBB, keep AA = FF).
// Edit these and rebuild the client DLL. Siege/war maps and character names are not affected.
namespace GuildColor {
constexpr std::uint32_t Own = 0xFF00FF00;      // Your own guild. Stock: green.
constexpr std::uint32_t Other = 0xFFFF6060;    // Any unrelated guild. Stock: green.
constexpr std::uint32_t Alliance = 0xFFF0FF00; // Allied guild. Stock: yellow.
constexpr std::uint32_t Enemy = 0xFFF8A269;    // War/hostile guild. Stock: peach.

// Same priority as the client: alliance first, then enemy.
constexpr std::uint32_t Pick(bool alliance, bool enemy, bool own) {
    return alliance ? Alliance : enemy ? Enemy : own ? Own : Other;
}
}
