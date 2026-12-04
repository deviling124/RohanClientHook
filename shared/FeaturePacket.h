#ifndef NOVA_FEATURE_PACKET_H
#define NOVA_FEATURE_PACKET_H
// Feature packets (RohanMapServ_Hook/docs/FEATURE_PACKETS_DESIGN.md). Mirrored byte for byte in both hook projects.
// One opcode per direction; the body is an 8 byte header and a payload, little endian. No Win32 or game types.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace FeatureWire {

inline constexpr std::uint16_t RequestOpcode = 0x3F10; // client -> server
inline constexpr std::uint16_t ReplyOpcode = 0x3F11;   // server -> client

// The server advertises support in the stock key frame (opcode 0x2001, 0xAC bytes), after the channel offer
// (44..47) and the Unique ID request (48).
inline constexpr std::uint16_t KeyFrameOpcode = 0x2001;
inline constexpr std::size_t KeyFrameBytes = 0xAC, KeyStringBytes = 40, MarkerOffset = 52, MarkerBytes = 4;
inline constexpr std::uint8_t Marker[MarkerBytes] = {'N', 'F', 'P', 1};
inline constexpr std::size_t ChannelOfferOffset = 44;

inline constexpr std::size_t HeaderBytes = 8, MaxRequestBytes = 1024, MaxReplyBytes = 8176;

enum Feature : std::uint8_t {
    Control = 0, BossCheck = 1, Inspect = 2, DropBuff = 3, CostumeEffect = 4,
    EventShop = 5, CollectionBook = 6, QuestBoard = 7, EventManager = 8
};
enum ControlMessage : std::uint8_t { Hello = 1, Welcome = 2 };
enum BossMessage : std::uint8_t { BossList = 1, BossMove = 2, BossRows = 3, BossMoved = 4, BossError = 5 };

using Bytes = std::vector<std::uint8_t>;

struct Header {
    std::uint8_t feature = 0, version = 0, message = 0;
    std::uint32_t request = 0;
};
struct Message {
    Header header;
    Bytes payload;
};

inline Bytes Build(const Header& h, const Bytes& payload = {}) {
    Bytes out{h.feature, h.version, h.message, 0};
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(h.request >> (8 * i)));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}
inline bool Parse(const std::uint8_t* body, std::size_t n, std::size_t maxBytes, Message& out) {
    if (!body || n < HeaderBytes || n > maxBytes || body[3] != 0) return false;
    out.header.feature = body[0];
    out.header.version = body[1];
    out.header.message = body[2];
    out.header.request = 0;
    for (int i = 0; i < 4; ++i) out.header.request |= static_cast<std::uint32_t>(body[4 + i]) << (8 * i);
    out.payload.assign(body + HeaderBytes, body + n);
    return true;
}
inline bool HasMarker(const std::uint8_t* body, std::size_t n) {
    if (!body || n != KeyFrameBytes) return false;
    for (std::size_t i = 0; i < MarkerBytes; ++i)
        if (body[MarkerOffset + i] != Marker[i]) return false;
    return true;
}

// Hello and Welcome payload: u8 count, then count x { u8 feature, u8 version }.
struct Supported { std::uint8_t feature, version; };
inline constexpr std::size_t MaxFeatures = 32;
inline Bytes BuildFeatures(const std::vector<Supported>& list) {
    Bytes out{static_cast<std::uint8_t>(list.size())};
    for (const Supported& s : list) { out.push_back(s.feature); out.push_back(s.version); }
    return out;
}
inline bool ParseFeatures(const Bytes& payload, std::vector<Supported>& out) {
    out.clear();
    if (payload.empty() || payload[0] > MaxFeatures || payload.size() != 1u + 2u * payload[0]) return false;
    for (std::size_t i = 1; i < payload.size(); i += 2) out.push_back({payload[i], payload[i + 1]});
    return true;
}

// Boss Check, version 1. Rows payload: u8 count, then count x { u8 index, u8 alive, u8 name length, name }.
inline constexpr std::uint8_t BossVersion = 1;
inline constexpr std::size_t MaxBossRows = 32, MaxBossName = 32;
struct BossRow { std::uint8_t index; bool alive; std::string name; };
inline Bytes BuildBossRows(const std::vector<BossRow>& rows) {
    const std::size_t count = rows.size() < MaxBossRows ? rows.size() : MaxBossRows;
    Bytes out{static_cast<std::uint8_t>(count)};
    for (std::size_t i = 0; i < count; ++i) {
        const std::string name = rows[i].name.substr(0, MaxBossName);
        out.push_back(rows[i].index);
        out.push_back(rows[i].alive ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(name.size()));
        out.insert(out.end(), name.begin(), name.end());
    }
    return out;
}
inline bool ParseBossRows(const Bytes& p, std::vector<BossRow>& out) {
    out.clear();
    if (p.empty() || p[0] > MaxBossRows) return false;
    std::size_t at = 1;
    for (unsigned i = 0; i < p[0]; ++i) {
        if (p.size() - at < 3) return false;
        const std::uint8_t index = p[at], alive = p[at + 1], length = p[at + 2];
        at += 3;
        if (index >= MaxBossRows || alive > 1 || !length || length > MaxBossName || p.size() - at < length) return false;
        out.push_back({index, alive == 1, std::string(p.begin() + at, p.begin() + at + length)});
        at += length;
    }
    return at == p.size();
}

// Line features, version 1: the payload is the text the chat route used, without a terminator. Message 1 is one
// command (client to server), message 2 one reply line (server to client). The request field is 0: the lines
// carry their own nonce. The command prefix and the sender and prefix of reply lines are fixed per feature.
inline constexpr std::uint8_t LineVersion = 1;
enum LineMessage : std::uint8_t { LineCommand = 1, LineReply = 2 };
inline constexpr std::size_t MaxCommandBytes = 160, MaxLineBytes = 213;
struct LineFeature {
    std::uint8_t feature;
    const char* name;    // for logs and the ini switch
    const char* command; // every command starts with this; `exact`: it is the whole command
    bool exact;
    const char* sender;  // chat sender of the reply lines; empty: there are no reply lines
    const char* reply;   // every reply line starts with this
};
inline constexpr LineFeature LineFeatures[] = {
    {Inspect, "inspect", ".ins1 ", false, "[Inspect]", "INS1 "},
    {DropBuff, "drop_buff", ".dbf1", true, "[DropBuff]", "DBF1 "},
    {CostumeEffect, "costume_effect", ".cos1 ", false, "[Costume]", "COS1 "},
    {EventShop, "event_shop", ".eps1 ", false, "[EventShop]", "EPS1 "},
    {CollectionBook, "collection_book", ".cbk1 ", false, "[CollectionBook]", "CBK1 "},
    {QuestBoard, "quest_board", ".qst1 ", false, "[QuestBoard]", "QST1 "},
    {EventManager, "event_manager", ".evm1 join ", false, "", ""},
};
inline const LineFeature* FindLineFeature(std::uint8_t feature) {
    for (const LineFeature& f : LineFeatures)
        if (f.feature == feature) return &f;
    return nullptr;
}
// Printable ASCII only, within `max`.
inline bool PlainText(const std::uint8_t* text, std::size_t n, std::size_t max) {
    if (!text || !n || n > max) return false;
    for (std::size_t i = 0; i < n; ++i)
        if (text[i] < 0x20 || text[i] > 0x7E) return false;
    return true;
}
inline bool IsCommandOf(const LineFeature& f, const std::string& text) {
    const std::string prefix = f.command;
    return f.exact ? text == prefix : text.size() > prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}
inline const LineFeature* FeatureOfCommand(const std::string& text) {
    for (const LineFeature& f : LineFeatures)
        if (IsCommandOf(f, text)) return &f;
    return nullptr;
}

} // namespace FeatureWire
#endif
