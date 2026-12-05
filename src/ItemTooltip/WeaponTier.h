#pragma once
// Pure logic of the weapon tier stat bonus (docs/WEAPON_TIER.md): reads weapontier.ini and gives the bonus of one item copy.
// Same parser as the server's src/CombatStats/WeaponTier.h (keep them identical); the client uses it for display only.
#include <cstdlib>
#include <istream>
#include <map>
#include <string>
#include <utility>

namespace WeaponTier {

inline constexpr int kTierOption = 69;   // item option holding the tier; the client reads the same number (TierName.h)
inline constexpr int kMaxTier = 3;
inline constexpr int kMaxValue = 500;

// Percent per stat. The stat numbers of the file are the item attribute numbers of the combat stats.
struct Bonus {
    int pvpAttack = 0, pveAttack = 0, skillDamage = 0, pvpDefense = 0, pveDefense = 0, skillDefense = 0;
    void Add(const Bonus& other) {
        pvpAttack += other.pvpAttack;
        pveAttack += other.pveAttack;
        skillDamage += other.skillDamage;
        pvpDefense += other.pvpDefense;
        pveDefense += other.pveDefense;
        skillDefense += other.skillDefense;
    }
};

inline int* Stat(Bonus& bonus, long number) {
    switch (number) {
    case 181: return &bonus.pvpAttack;
    case 182: return &bonus.pveAttack;
    case 183: return &bonus.skillDamage;
    case 204: return &bonus.pvpDefense;
    case 203: return &bonus.pveDefense;
    case 179: return &bonus.skillDefense;
    default: return nullptr;
    }
}

class Table {
public:
    // Sections named by a weapon item ID with tier1..tier3 = stat:value,stat:value. Other sections are ignored.
    // Returns the number of lines that could not be understood; such a line gives no bonus.
    int Load(std::istream& in) {
        bonuses_.clear();
        int bad = 0;
        unsigned long item = 0;
        std::string line;
        while (std::getline(in, line)) {
            std::string text;
            for (char c : line) if (c != ' ' && c != '\t' && c != '\r') text += c;
            if (text.empty() || text[0] == ';') continue;
            if (text[0] == '[') {
                char* end = nullptr;
                item = std::strtoul(text.c_str() + 1, &end, 10);
                if (!end || *end != ']') item = 0;
                continue;
            }
            if (!item) continue;
            Bonus bonus;
            const bool key = text.size() > 6 && text.compare(0, 4, "tier") == 0 && text[4] >= '1' && text[4] <= '0' + kMaxTier && text[5] == '=';
            if (key && Values(text.c_str() + 6, bonus)) bonuses_[{static_cast<unsigned>(item), text[4] - '0'}] = bonus;
            else ++bad;
        }
        return bad;
    }
    Bonus Find(unsigned item, int tier) const {
        const auto found = bonuses_.find({item, tier});
        return found == bonuses_.end() ? Bonus{} : found->second;
    }
    bool Empty() const { return bonuses_.empty(); }

private:
    static bool Values(const char* at, Bonus& out) {
        while (true) {
            char* end = nullptr;
            int* stat = Stat(out, std::strtol(at, &end, 10));
            if (!stat || *end != ':') return false;
            at = end + 1;
            const long value = std::strtol(at, &end, 10);
            if (end == at || value < 0 || value > kMaxValue) return false;
            *stat = static_cast<int>(value);
            if (!*end) return true;
            if (*end != ',') return false;
            at = end + 1;
        }
    }
    std::map<std::pair<unsigned, int>, Bonus> bonuses_;
};

}  // namespace WeaponTier
