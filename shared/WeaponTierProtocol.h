#ifndef NOVA_WEAPON_TIER_PROTOCOL_H
#define NOVA_WEAPON_TIER_PROTOCOL_H
// The weapon tier bonus table as feature packets (feature FeatureWire::TierTable). Mirrored byte for byte in both hook
// projects. The client asks once; the server answers with its weapontier.ini in one or more parts. Little endian.
// Table payload: u8 flags (1 = first part, 2 = last part), u8 max enhance, u16 count, count x { u32 item, u8 tier, u8 refine,
// u8 stat, u16 value }. refine 0 is the tier's own bonus; M is added on top once the weapon is refined to +M or more. With
// bit 0x80 of refine the value is given for every level from +M up to the weapon's level (at most max enhance).
// stat: an item option number (1..98, e.g. 7 weapon attack %, 70 all status) or a combat stat (179, 181..183, 203, 204).
#include <cstddef>
#include <cstdint>
#include <vector>

namespace TierWire {

inline constexpr std::uint8_t Version = 3;
enum Message : std::uint8_t { Request = 1, Table = 2 };
inline constexpr int MaxTier = 3, MaxRefine = 30, DefaultMaxEnhance = 15, MaxValue = 10000, MaxOption = 98;
enum Flag : std::uint8_t { First = 1, Last = 2 };
inline constexpr std::size_t EntryBytes = 9, PerPart = 800, MaxEntries = 20000;

inline bool IsCombatStat(int stat) { return stat == 179 || (stat >= 181 && stat <= 183) || stat == 203 || stat == 204; }
// Option 69 is the tier itself and the item markers are not stats.
inline bool IsOptionStat(int stat) {
    return stat >= 1 && stat <= MaxOption && stat != 69 && stat != 75 && stat != 76 && stat != 79 && stat != 85 && stat != 86;
}

inline constexpr std::uint8_t EachBit = 0x80;   // in Entry::refine
// How many times a per level value counts: +M itself is one, levels above the maximum add nothing.
inline int EachCount(int refine, int from, int maxEnhance) {
    const int level = refine < maxEnhance ? refine : maxEnhance;
    return level >= from ? level - from + 1 : 0;
}

struct Entry {
    std::uint32_t item = 0;
    std::uint8_t tier = 0, refine = 0, stat = 0;
    std::uint16_t value = 0;
};

// The payloads for `entries` (at most MaxEntries of them); an empty table is one empty part.
inline std::vector<std::vector<std::uint8_t>> Build(const std::vector<Entry>& entries, int maxEnhance = DefaultMaxEnhance) {
    const std::size_t total = entries.size() < MaxEntries ? entries.size() : MaxEntries;
    std::vector<std::vector<std::uint8_t>> parts;
    std::size_t at = 0;
    do {
        const std::size_t count = total - at < PerPart ? total - at : PerPart;
        const std::uint8_t flags = static_cast<std::uint8_t>((at == 0 ? First : 0) | (at + count == total ? Last : 0));
        std::vector<std::uint8_t> out{flags, static_cast<std::uint8_t>(maxEnhance), static_cast<std::uint8_t>(count), static_cast<std::uint8_t>(count >> 8)};
        for (std::size_t i = at; i < at + count; ++i) {
            const Entry& e = entries[i];
            for (int b = 0; b < 4; ++b) out.push_back(static_cast<std::uint8_t>(e.item >> (8 * b)));
            out.push_back(e.tier);
            out.push_back(e.refine);
            out.push_back(e.stat);
            out.push_back(static_cast<std::uint8_t>(e.value));
            out.push_back(static_cast<std::uint8_t>(e.value >> 8));
        }
        parts.push_back(std::move(out));
        at += count;
    } while (at < total);
    return parts;
}

// One part. False (and nothing in `out`) for anything malformed.
inline bool Parse(const std::vector<std::uint8_t>& p, std::uint8_t& flags, int& maxEnhance, std::vector<Entry>& out) {
    out.clear();
    if (p.size() < 4 || (p[0] & ~(First | Last)) || p[1] < 1 || p[1] > MaxRefine) return false;
    const std::size_t count = p[2] | (p[3] << 8);
    if (count > PerPart || p.size() != 4 + count * EntryBytes) return false;
    std::size_t at = 4;
    for (std::size_t i = 0; i < count; ++i, at += EntryBytes) {
        Entry e;
        for (int b = 0; b < 4; ++b) e.item |= static_cast<std::uint32_t>(p[at + b]) << (8 * b);
        e.tier = p[at + 4];
        e.refine = p[at + 5];
        e.stat = p[at + 6];
        e.value = static_cast<std::uint16_t>(p[at + 7] | (p[at + 8] << 8));
        if (!e.item || e.tier < 1 || e.tier > MaxTier || (e.refine & ~EachBit) > MaxRefine || e.refine == EachBit || e.value > MaxValue ||
            !(IsCombatStat(e.stat) || IsOptionStat(e.stat))) {
            out.clear();
            return false;
        }
        out.push_back(e);
    }
    flags = p[0];
    maxEnhance = p[1];
    return true;
}

}  // namespace TierWire
#endif
