#ifndef LOGIN_TCP_PROTOCOL_H
#define LOGIN_TCP_PROTOCOL_H
// Login over TCP: opcodes and request bodies. See projectAlphaROHAN docs/TCP_LOGIN_PLAN.md.
//
// Mirrored: projectAlphaROHAN/server/src/channel and RohanClient_Hook/shared. Edit both together.
//
// Frame: u16 opcode, u16 body length, body, little endian. A connection carries the NovaChannel
// hello and reply, then one encrypted request and its encrypted answer.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace LoginTcp {

inline constexpr std::size_t HeaderBytes = 4;

inline constexpr std::uint16_t OpcodeLogin = 0x0101;
inline constexpr std::uint16_t OpcodeServerList = 0x0102;
inline constexpr std::uint16_t OpcodeSendCode = 0x0103;
inline constexpr std::uint16_t OpcodeLoginRemove = 0x0104;
// The answer to any request: the text the client would have read from the web page.
inline constexpr std::uint16_t OpcodeReply = 0x0201;

inline constexpr std::size_t MaxFields = 7;

struct Page {
    std::uint16_t opcode;
    const char* path;  // lower case
    const char* fields[MaxFields];
    std::size_t count;
};

// The first entry of an opcode is the path the server uses for it.
inline constexpr Page Pages[] = {
    {OpcodeLogin, "/rohanauth/login5.asp", {"id", "passwd", "nation", "ver", "test", "code", "pcode"}, 7},
    {OpcodeServerList, "/rohanauth/serverlist5.asp", {"id", "nation", "test", "ver"}, 4},
    {OpcodeSendCode, "/rohanauth/sendcode3.asp", {"id", "passwd"}, 2},
    {OpcodeLoginRemove, "/rohanauth/loginremove.asp", {"id", "passwd"}, 2},
    {OpcodeLoginRemove, "/rohanauth/loginremove2.asp", {"id", "passwd"}, 2},
    {OpcodeLoginRemove, "/rohanauth/loginremoveus.asp", {"id", "passwd"}, 2},
};

inline const Page* FindByPath(const std::string& path) {
    for (const Page& page : Pages)
        if (path == page.path) return &page;
    return nullptr;
}

inline const Page* FindByOpcode(std::uint16_t opcode) {
    for (const Page& page : Pages)
        if (page.opcode == opcode) return &page;
    return nullptr;
}

inline void PutHeader(std::uint8_t out[HeaderBytes], std::uint16_t opcode, std::size_t bodyBytes) {
    out[0] = static_cast<std::uint8_t>(opcode);
    out[1] = static_cast<std::uint8_t>(opcode >> 8);
    out[2] = static_cast<std::uint8_t>(bodyBytes);
    out[3] = static_cast<std::uint8_t>(bodyBytes >> 8);
}

inline std::uint16_t GetOpcode(const std::uint8_t header[HeaderBytes]) {
    return static_cast<std::uint16_t>(header[0] | (header[1] << 8));
}

inline std::size_t GetBodyBytes(const std::uint8_t header[HeaderBytes]) {
    return static_cast<std::size_t>(header[2] | (header[3] << 8));
}

// Each value as u16 length and bytes. False if one is too long for its length field.
inline bool Encode(const std::vector<std::string>& values, std::vector<std::uint8_t>& out) {
    out.clear();
    for (const std::string& value : values) {
        if (value.size() > 0xFFFF) return false;
        out.push_back(static_cast<std::uint8_t>(value.size()));
        out.push_back(static_cast<std::uint8_t>(value.size() >> 8));
        out.insert(out.end(), value.begin(), value.end());
    }
    return true;
}

// False unless the body holds exactly `count` values and nothing else.
inline bool Decode(const std::uint8_t* data, std::size_t n, std::size_t count,
                   std::vector<std::string>& values) {
    values.clear();
    std::size_t at = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (n - at < 2) return false;
        const std::size_t length = static_cast<std::size_t>(data[at] | (data[at + 1] << 8));
        at += 2;
        if (n - at < length) return false;
        values.emplace_back(reinterpret_cast<const char*>(data) + at, length);
        at += length;
    }
    return at == n;
}

} // namespace LoginTcp
#endif
