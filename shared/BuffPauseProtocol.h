#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

// Identical in projectAlphaROHAN\server\src\custom\wire and RohanClient_Hook\shared.
// The server has stopped the time of one of the player's own effects (the Lucky Drop Scroll in a safe zone), so the
// client holds its icon at the time left. The event-notice envelope on packet 0x1F0A with marker kind 5; a client hook
// without this feature rejects the unknown marker and ignores the packet.
// Text: "<skill>|<milliseconds left>" = stopped (repeated while stopped), "<skill>|off" = runs again.
namespace BuffPauseWire {
inline constexpr std::size_t HeaderSize = 13, MaxText = 32;
inline constexpr unsigned char Marker[] = {'R','O','H','E','V','T',5,0,0,0};
inline constexpr unsigned RefreshMs = 2000;
inline constexpr unsigned ExpiryMs = 7000;  // a client lets the time run on when the server stopped repeating
inline constexpr std::uint32_t MaxLeftMs = 100000000;  // the client replaces a longer time by the skill row's (0x8F3660)

struct Message {
    std::uint16_t skill = 0;
    bool paused = false;
    std::uint32_t left = 0;
};

inline bool Encode(const Message& message, unsigned char* out, std::size_t capacity, std::size_t& written) {
    written = 0;
    if (!out || !message.skill || (message.paused && (!message.left || message.left > MaxLeftMs))) return false;
    char text[MaxText + 1];
    const int length = message.paused
        ? std::snprintf(text, sizeof text, "%u|%u", static_cast<unsigned>(message.skill), static_cast<unsigned>(message.left))
        : std::snprintf(text, sizeof text, "%u|off", static_cast<unsigned>(message.skill));
    if (length <= 0 || static_cast<std::size_t>(length) > MaxText ||
        capacity < HeaderSize + static_cast<std::size_t>(length)) return false;
    out[0] = 0;
    const auto size = static_cast<std::uint16_t>(length);
    std::memcpy(out + 1, &size, 2);
    std::memcpy(out + 3, Marker, sizeof Marker);
    std::memcpy(out + HeaderSize, text, size);
    written = HeaderSize + size;
    return true;
}

// True when the body carries this marker, whether or not the rest is valid.
inline bool IsPausePacket(const unsigned char* body, std::size_t bytes) {
    return body && bytes >= HeaderSize && body[0] == 0 && !std::memcmp(body + 3, Marker, sizeof Marker);
}

inline bool Number(std::string_view text, std::uint32_t most, std::uint32_t& value) {
    if (text.empty() || text.size() > 10) return false;
    std::uint64_t sum = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        sum = sum * 10 + static_cast<unsigned>(c - '0');
    }
    if (!sum || sum > most) return false;
    value = static_cast<std::uint32_t>(sum);
    return true;
}

inline bool Decode(const unsigned char* body, std::size_t bytes, Message& message) {
    message = {};
    if (!IsPausePacket(body, bytes)) return false;
    std::uint16_t size = 0;
    std::memcpy(&size, body + 1, 2);
    if (!size || size > MaxText || bytes != HeaderSize + size) return false;
    const std::string_view text(reinterpret_cast<const char*>(body + HeaderSize), size);
    const auto bar = text.find('|');
    std::uint32_t skill = 0, left = 0;
    if (bar == std::string_view::npos || !Number(text.substr(0, bar), 0xFFFF, skill)) return false;
    const auto rest = text.substr(bar + 1);
    const bool paused = rest != "off";
    if (paused && !Number(rest, MaxLeftMs, left)) return false;
    message.skill = static_cast<std::uint16_t>(skill);
    message.paused = paused;
    message.left = left;
    return true;
}
}
