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
    Control = 0, BossCheck = 1, Inspect = 2, DropBuff = 3 /* retired, do not reuse */, CostumeEffect = 4,
    EventShop = 5, CollectionBook = 6, QuestBoard = 7, EventManager = 8, HunterKit = 9,
    TierTable = 10 /* shared/WeaponTierProtocol.h */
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

// Line features, version 2. Message 1 is one command (client to server), message 2 one reply line (server to
// client). The request field is 0: the lines carry their own nonce. The payload is binary: the fields of the
// line after its first word (`.ins1`, `INS1`, ...), which the feature id already says. See EncodeFields.
// Both ends keep the text form in memory for the handlers, parsers and windows.
inline constexpr std::uint8_t LineVersion = 2;
enum LineMessage : std::uint8_t { LineCommand = 1, LineReply = 2 };
inline constexpr std::size_t MaxCommandBytes = 160, MaxLineBytes = 213; // as text
inline constexpr std::size_t MaxFieldBytes = 256;                       // as a packet payload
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
    {CostumeEffect, "costume_effect", ".cos1 ", false, "[Costume]", "COS1 "},
    {EventShop, "event_shop", ".eps1 ", false, "[EventShop]", "EPS1 "},
    {CollectionBook, "collection_book", ".cbk1 ", false, "[CollectionBook]", "CBK1 "},
    {QuestBoard, "quest_board", ".qst1 ", false, "[QuestBoard]", "QST1 "},
    {EventManager, "event_manager", ".evm1 join ", false, "", ""},
    {HunterKit, "hunter_kit", ".ahkui1 ", false, "[AdvancedHK]", "AHKUI1 "},
};
inline const LineFeature* FindLineFeature(std::uint8_t feature) {
    for (const LineFeature& f : LineFeatures)
        if (f.feature == feature) return &f;
    return nullptr;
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

// Binary fields. Each starts with a type byte:
//   0 word    u8 index into Words
//   1 number  varint (7 bits a byte, low first)
//   2 number  varint, negative
//   3 bytes   u8 length, raw bytes (written as lower case hex in the text form: names, item records)
//   4 id      16 bytes (a GUID)
//   5 text    u8 length, printable ASCII without spaces (anything else, rarely used)
// Only add to the end of Words.
inline constexpr const char* Words[] = {
    "list", "view", "info", "reg", "eq", "act", "up", "claim", "dlist", "dis", "mine", "poll", "make", "buy",
    "open", "pass", "all", "join", "head", "attr", "stat", "vit", "res", "rec", "done", "error", "err", "row",
    "prog", "rw", "pend", "wait", "state", "set", "items", "fx", "own", "dstate", "ditem", "dgot", "opened",
    "detail", "recipe", "copy", "result", "-"};
inline constexpr std::size_t WordCount = sizeof Words / sizeof Words[0];
enum FieldType : std::uint8_t { FieldWord = 0, FieldNumber = 1, FieldNegative = 2, FieldRaw = 3, FieldId = 4, FieldText = 5 };

namespace detail {
inline int Nibble(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
inline bool HexBytes(const std::string& text, Bytes& out) {
    if (text.empty() || text.size() % 2) return false;
    for (std::size_t i = 0; i < text.size(); i += 2) {
        const int high = Nibble(text[i]), low = Nibble(text[i + 1]);
        if (high < 0 || low < 0) return false;
        out.push_back(static_cast<std::uint8_t>(high * 16 + low));
    }
    return true;
}
inline void AppendHex(std::string& out, std::uint8_t byte) {
    out += "0123456789abcdef"[byte >> 4];
    out += "0123456789abcdef"[byte & 15];
}
inline bool IsDash(std::size_t i) { return i == 8 || i == 13 || i == 18 || i == 23; }
// A number exactly as std::to_string writes it (no sign for zero, no leading zeros).
inline bool Decimal(const std::string& text, bool& negative, std::uint64_t& value) {
    negative = !text.empty() && text[0] == '-';
    const std::size_t from = negative ? 1 : 0, digits = text.size() - from;
    if (!digits || digits > 19 || (text[from] == '0' && (digits > 1 || negative))) return false;
    value = 0;
    for (std::size_t i = from; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        value = value * 10 + static_cast<unsigned>(text[i] - '0');
    }
    return true;
}
inline bool EncodeWord(const std::string& word, Bytes& out) {
    if (word.empty() || word.size() > 255) return false;
    for (const char c : word)
        if (c < 0x21 || c > 0x7E) return false;
    for (std::size_t i = 0; i < WordCount; ++i)
        if (word == Words[i]) {
            out.push_back(FieldWord);
            out.push_back(static_cast<std::uint8_t>(i));
            return true;
        }
    bool negative = false;
    std::uint64_t value = 0;
    if (Decimal(word, negative, value)) {
        out.push_back(negative ? FieldNegative : FieldNumber);
        do {
            out.push_back(static_cast<std::uint8_t>((value & 0x7F) | (value > 0x7F ? 0x80 : 0)));
            value >>= 7;
        } while (value);
        return true;
    }
    Bytes raw;
    if (word.size() == 36 && word[8] == '-' && word[13] == '-' && word[18] == '-' && word[23] == '-') {
        std::string hex;
        for (std::size_t i = 0; i < word.size(); ++i)
            if (!IsDash(i)) hex += word[i];
        if (hex.size() == 32 && HexBytes(hex, raw)) {
            out.push_back(FieldId);
            out.insert(out.end(), raw.begin(), raw.end());
            return true;
        }
        raw.clear();
    }
    if (HexBytes(word, raw)) {
        out.push_back(FieldRaw);
        out.push_back(static_cast<std::uint8_t>(raw.size()));
        out.insert(out.end(), raw.begin(), raw.end());
        return true;
    }
    out.push_back(FieldText);
    out.push_back(static_cast<std::uint8_t>(word.size()));
    out.insert(out.end(), word.begin(), word.end());
    return true;
}
inline std::string FirstWord(const char* prefix) {
    const std::string text = prefix;
    return text.substr(0, text.find(' '));
}
// `line` is `first` alone or `first` and single-space separated words.
inline bool Encode(const std::string& first, const std::string& line, std::size_t maxText, Bytes& out) {
    out.clear();
    if (line.size() > maxText || line.compare(0, first.size(), first) != 0) return false;
    std::size_t at = first.size();
    while (at < line.size()) {
        if (line[at] != ' ') return false;
        std::size_t end = line.find(' ', ++at);
        if (end == std::string::npos) end = line.size();
        if (!EncodeWord(line.substr(at, end - at), out)) return false;
        at = end;
    }
    return out.size() <= MaxFieldBytes;
}
// Everything here comes from the other end: every length is checked, and a field can never add a space.
inline bool Decode(const std::string& first, const Bytes& in, std::size_t maxText, std::string& line) {
    line.clear();
    if (in.size() > MaxFieldBytes) return false;
    std::string out = first;
    std::size_t at = 0;
    while (at < in.size()) {
        const std::uint8_t type = in[at++];
        out += ' ';
        if (type == FieldWord) {
            if (at >= in.size() || in[at] >= WordCount) return false;
            out += Words[in[at++]];
        } else if (type == FieldNumber || type == FieldNegative) {
            std::uint64_t value = 0;
            unsigned shift = 0;
            for (;;) {
                if (at >= in.size() || shift > 56) return false;
                const std::uint8_t byte = in[at++];
                value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
                if (!(byte & 0x80)) break;
                shift += 7;
            }
            if (type == FieldNegative) out += '-';
            out += std::to_string(value);
        } else if (type == FieldId) {
            if (in.size() - at < 16) return false;
            for (std::size_t i = 0; i < 16; ++i) {
                if (i == 4 || i == 6 || i == 8 || i == 10) out += '-';
                AppendHex(out, in[at++]);
            }
        } else if (type == FieldRaw || type == FieldText) {
            if (at >= in.size()) return false;
            const std::size_t length = in[at++];
            if (!length || in.size() - at < length) return false;
            for (std::size_t i = 0; i < length; ++i) {
                const std::uint8_t byte = in[at++];
                if (type == FieldRaw) AppendHex(out, byte);
                else if (byte >= 0x21 && byte <= 0x7E) out += static_cast<char>(byte);
                else return false;
            }
        } else return false;
        if (out.size() > maxText) return false;
    }
    line = std::move(out);
    return true;
}
} // namespace detail

// The hidden Say commands older clients send. The server swallows them: they run nothing and are never shown.
// Commands people type (.epshop, .ahk, .dropbuff) are not among them.
inline bool IsRetiredChatCommand(const char* text, std::size_t n) {
    std::string word;
    for (std::size_t i = 0; text && i < n && i < 10 && text[i] && text[i] != ' ' && text[i] != '\r' && text[i] != '\n'; ++i)
        word += text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] + 32) : text[i];
    for (const char* retired : {".ahkui1", ".bos1", ".cbk1", ".cos1", ".dbf1", ".eps1", ".evm1", ".ins1", ".qst1"})
        if (word == retired) return true;
    return false;
}

// A command or reply line of `f` as a payload, and back. False: not representable or malformed.
inline bool EncodeCommand(const LineFeature& f, const std::string& command, Bytes& payload) {
    return IsCommandOf(f, command) && detail::Encode(detail::FirstWord(f.command), command, MaxCommandBytes, payload);
}
inline bool DecodeCommand(const LineFeature& f, const Bytes& payload, std::string& command) {
    return detail::Decode(detail::FirstWord(f.command), payload, MaxCommandBytes, command) && IsCommandOf(f, command);
}
inline bool IsReplyOf(const LineFeature& f, const std::string& line) {
    const std::string prefix = f.reply;
    return !prefix.empty() && line.compare(0, prefix.size(), prefix) == 0;
}
inline bool EncodeReply(const LineFeature& f, const std::string& line, Bytes& payload) {
    return IsReplyOf(f, line) && detail::Encode(detail::FirstWord(f.reply), line, MaxLineBytes, payload);
}
inline bool DecodeReply(const LineFeature& f, const Bytes& payload, std::string& line) {
    return !std::string(f.reply).empty() && detail::Decode(detail::FirstWord(f.reply), payload, MaxLineBytes, line) &&
           IsReplyOf(f, line);
}

} // namespace FeatureWire
#endif
