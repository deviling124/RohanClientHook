#ifndef NOVA_DEVICE_ID_PROTOCOL_H
#define NOVA_DEVICE_ID_PROTOCOL_H
// Unique ID, phase 1 (see docs/UNIQUE_ID.md). Mirrored in both hook projects
// (RohanClient_Hook/shared and RohanMapServ_Hook/shared). No Win32 or game types.
//
// The client hashes a few machine values SEPARATELY and sends them in one sealed channel frame right
// after ChannelReady. Raw values never leave the PC. Everything here is reported by the player's own
// computer, so a modified client can send anything: treat it as a hint, never as proof.
//
// Frame body: u8 version, u8 count, then count x { u8 kind, u8 hash[16] }, kinds ascending, no repeats.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace DeviceIdWire {

inline constexpr std::uint16_t Opcode = 0x3F05; // client -> server, always sealed, never reaches the game
// A server that wants the frame sets this bit in the byte after the 4-byte channel offer in the stock key
// frame. A client never sends the frame without it: an older server would pass it to the game, which drops
// the connection on an unknown opcode.
inline constexpr std::size_t RequestOffset = 48;
inline constexpr std::uint8_t RequestBit = 0x01;

inline constexpr std::uint8_t FormatVersion = 1;
enum Kind : std::uint8_t {
    MachineGuid = 1,  // Windows install id
    SystemUuid = 2,   // motherboard UUID (SMBIOS type 1)
    BoardSerial = 3,  // motherboard serial (SMBIOS type 2)
    DriveSerial = 4,  // serial of the drive Windows is on
};
inline constexpr std::size_t KindCount = 4;
inline constexpr std::size_t HashBytes = 16;
inline constexpr std::size_t MaxBodyBytes = 2 + KindCount * (1 + HashBytes);
inline constexpr char HashDomain[] = "NovaDevice1";

using Hash = std::array<std::uint8_t, HashBytes>;

struct Device {
    std::array<Hash, KindCount> hash{}; // index = kind - 1; all zero = not available
    static bool Empty(const Hash& h) {
        for (const std::uint8_t b : h)
            if (b) return false;
        return true;
    }
    bool Has(Kind kind) const { return !Empty(hash[kind - 1]); }
    std::size_t Count() const {
        std::size_t n = 0;
        for (const Hash& h : hash) n += !Empty(h);
        return n;
    }
};

// Upper case without spaces or control bytes. Returns "" for values that do not identify a machine:
// too short, one character repeated (all zero / all F UUIDs), or a known factory placeholder.
inline std::string Normalize(const std::string& raw) {
    std::string value;
    for (const char c : raw) {
        const auto u = static_cast<unsigned char>(c);
        if (u <= 0x20 || u >= 0x7F) continue;
        value.push_back(u >= 'a' && u <= 'z' ? static_cast<char>(u - 'a' + 'A') : c);
    }
    std::string core;
    for (const char c : value)
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) core.push_back(c);
    if (core.size() < 4 || core.find_first_not_of(core[0]) == std::string::npos) return {};
    static const char* const placeholders[] = {
        "TOBEFILLEDBYOEM", "DEFAULTSTRING", "NONE", "NOTAPPLICABLE", "NOTSPECIFIED", "NOTAVAILABLE", "UNKNOWN",
        "SYSTEMSERIALNUMBER", "BASEBOARDSERIALNUMBER", "BOARDSERIALNUMBER", "CHASSISSERIALNUMBER", "SERIALNUMBER",
        "OEM", "INVALID", "123456789", "0123456789", "1234567890",
        "03000200040005000006000700080009", // a sample UUID many boards ship with
    };
    for (const char* p : placeholders)
        if (core == p) return {};
    return value;
}

// The bytes that get hashed for one value: domain, kind, normalized text. Empty if the value is unusable.
inline std::vector<std::uint8_t> HashInput(Kind kind, const std::string& raw) {
    const std::string value = Normalize(raw);
    if (value.empty()) return {};
    std::vector<std::uint8_t> out(HashDomain, HashDomain + sizeof HashDomain - 1);
    out.push_back(kind);
    out.insert(out.end(), value.begin(), value.end());
    return out;
}

// Empty result when the device has no usable value at all.
inline std::vector<std::uint8_t> Build(const Device& device) {
    const std::size_t count = device.Count();
    if (!count) return {};
    std::vector<std::uint8_t> out;
    out.push_back(FormatVersion);
    out.push_back(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < KindCount; ++i) {
        if (Device::Empty(device.hash[i])) continue;
        out.push_back(static_cast<std::uint8_t>(i + 1));
        out.insert(out.end(), device.hash[i].begin(), device.hash[i].end());
    }
    return out;
}

inline bool Parse(const std::uint8_t* body, std::size_t n, Device& out) {
    out = Device{};
    if (!body || n < 2 || body[0] != FormatVersion) return false;
    const std::size_t count = body[1];
    if (count < 1 || count > KindCount || n != 2 + count * (1 + HashBytes)) return false;
    Device device;
    std::uint8_t previous = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t* entry = body + 2 + i * (1 + HashBytes);
        const std::uint8_t kind = entry[0];
        if (kind <= previous || kind > KindCount) return false;
        previous = kind;
        Hash& h = device.hash[kind - 1];
        std::memcpy(h.data(), entry + 1, HashBytes);
        if (Device::Empty(h)) return false;
    }
    out = device;
    return true;
}

struct SmbiosValues { std::string systemUuid, boardSerial; };

// Reads the SMBIOS structure table (the data after the RawSMBIOSData header). Bounds checked: a
// malformed table just yields fewer values.
inline SmbiosValues ReadSmbios(const std::uint8_t* table, std::size_t n) {
    SmbiosValues out;
    std::size_t at = 0;
    while (table && at + 4 <= n) {
        const std::uint8_t type = table[at], length = table[at + 1];
        if (length < 4 || at + length > n || type == 127) break;
        // The strings follow the formatted area; the set ends with a double zero byte.
        std::size_t end = at + length;
        while (end + 1 < n && (table[end] || table[end + 1])) ++end;
        if (end + 1 >= n) break;
        if (type == 1 && length >= 0x18 && out.systemUuid.empty()) {
            static const char digits[] = "0123456789ABCDEF";
            for (std::size_t i = 0; i < 16; ++i) {
                out.systemUuid.push_back(digits[table[at + 8 + i] >> 4]);
                out.systemUuid.push_back(digits[table[at + 8 + i] & 15]);
            }
        } else if (type == 2 && length >= 8 && out.boardSerial.empty()) {
            const std::uint8_t wanted = table[at + 7]; // 1-based string number, 0 = none
            std::size_t s = at + length;
            for (std::uint8_t number = 1; wanted && s < end; ++number) {
                std::size_t e = s;
                while (e < n && table[e]) ++e;
                if (number == wanted) {
                    out.boardSerial.assign(reinterpret_cast<const char*>(table + s), e - s);
                    break;
                }
                s = e + 1;
            }
        }
        at = end + 2;
    }
    return out;
}

} // namespace DeviceIdWire
#endif
