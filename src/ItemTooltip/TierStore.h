#pragma once
// The tier bonus table received from the server (shared/WeaponTierProtocol.h). Nothing of it is on the player's disk.
#include "../../shared/FeaturePacket.h"
#include "../../shared/WeaponTierProtocol.h"
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace TierPanel {

// "PvP Atk : 2%" (combat stats), "All Status: +10", "Weapon Attack: +10%" (item options).
inline std::string StatText(int stat, int value) {
    const char* combat = stat == 181 ? "PvP Atk" : stat == 182 ? "PvE Atk" : stat == 183 ? "Skill Dmg" : stat == 204 ? "PvP Def" :
                         stat == 203 ? "PvE Def" : stat == 179 ? "Skill Def" : nullptr;
    if (combat) return std::string(combat) + " : " + std::to_string(value) + "%";
    static constexpr struct { int stat; const char* name; bool percent; } options[] = {
        {1, "Strength", false}, {2, "Dexterity", false}, {3, "Intelligence", false},
        {4, "Psyche", false}, {5, "Vitality", false}, {6, "Agility", false},
        {7, "Weapon Attack", true}, {8, "Armor Defense", false}, {9, "HP Recovery", false},
        {10, "MP Recovery", false}, {11, "Mobility", false}, {12, "Attack Speed", false},
        {13, "Critical", true}, {14, "HP Absorb", true}, {15, "MP Absorb", true},
        {16, "Fire Resist", false}, {17, "Water Resist", false}, {18, "Dark Resist", false},
        {19, "Holy Resist", false}, {20, "Accuracy", false}, {21, "Evasion", false},
        {22, "P. Defense", false}, {23, "Health", true}, {24, "Mana", true},
        {25, "Magic Attack", true}, {26, "Melee Attack", true}, {27, "Ranged Attack", true},
        {28, "Physical Defense", false}, {29, "Magic Defense", false}, {30, "Weight", false},
        {31, "Potion Recovery", true}, {32, "Mana Efficiency", true}, {33, "Futile Attack", true},
        {34, "Damage Drop", true}, {35, "Saved Arrow", true}, {36, "Heal Recovery", true},
        {37, "Element Attack", false}, {38, "Cool Off Time", true}, {39, "Block", true},
        {40, "Damage Reflect", true}, {48, "Max HP", false}, {49, "Max MP", false},
        {50, "Damage Reflect", false}, {51, "Min Damage Drop", false}, {52, "Stun Resist", true},
        {53, "Poison Resist", true}, {54, "20% HP Recovery", false}, {55, "20% MP Recovery", false},
        {59, "Crit Damage Drop", true}, {70, "All Status", false}, {71, "All Attack", true},
        {72, "All Defense", false}, {89, "Phys. Penetration", false}, {90, "Magic Penetration", false},
        {91, "Skill Defense", false}, {92, "Indomitable Metal", false}, {93, "All Attack", false},
        {94, "Penetrate Drop", false}, {95, "Critical Damage", false}, {96, "Penetrate Defense", false}};
    for (const auto& o : options)
        if (o.stat == stat) return std::string(o.name) + ": +" + std::to_string(value) + (o.percent ? "%" : "");
    return "Option " + std::to_string(stat) + ": +" + std::to_string(value);
}

// " (now +4)" after a per level line: what it gives at the weapon's level.
inline std::string NowText(int stat, int total) {
    const std::string line = StatText(stat, total);
    return " (now " + line.substr(line.rfind(' ') + 1) + ")";
}

class Store {
public:
    // The bonuses of one tier of one weapon: (refine level, per level) -> (stat, value). Level 0 is the tier itself.
    using Levels = std::map<std::pair<int, bool>, std::vector<std::pair<int, int>>>;
    static constexpr unsigned long long RetryMs = 5000;
    static constexpr unsigned MaxRequests = 5;
    // True when the table should be asked for now.
    bool Wanted(unsigned long long now) {
        std::lock_guard<std::mutex> guard(lock_);
        if (complete_ || requests_ >= MaxRequests || (requests_ && now - asked_ < RetryMs)) return false;
        asked_ = now;
        ++requests_;
        return true;
    }
    // One Table payload. The table is used only once its last part arrived.
    void Accept(const std::vector<std::uint8_t>& payload) {
        std::uint8_t flags = 0;
        std::vector<TierWire::Entry> part;
        int top = 0;
        if (!TierWire::Parse(payload, flags, top, part)) return;
        std::lock_guard<std::mutex> guard(lock_);
        if (flags & TierWire::First) { pending_.clear(); rows_ = 0; receiving_ = true; }
        if (!receiving_) return;
        maxEnhance_ = top;
        for (const auto& e : part)
            if (rows_ < TierWire::MaxEntries) { pending_[{e.item, e.tier}][{e.refine & ~TierWire::EachBit, (e.refine & TierWire::EachBit) != 0}].push_back({e.stat, e.value}); ++rows_; }
        if (flags & TierWire::Last) {
            table_.swap(pending_);
            pending_.clear();
            receiving_ = false;
            complete_ = true;
        }
    }
    // The connection changed or the server has no table.
    void Reset() {
        std::lock_guard<std::mutex> guard(lock_);
        table_.clear();
        pending_.clear();
        receiving_ = complete_ = false;
        requests_ = 0;
    }
    // Empty: no bonus.
    Levels Find(unsigned item, int tier) {
        std::lock_guard<std::mutex> guard(lock_);
        const auto found = table_.find({item, tier});
        return found == table_.end() ? Levels{} : found->second;
    }
    int MaxEnhance() {
        std::lock_guard<std::mutex> guard(lock_);
        return maxEnhance_;
    }
    bool Listed(unsigned item) {
        std::lock_guard<std::mutex> guard(lock_);
        const auto found = table_.lower_bound({item, 0});
        return found != table_.end() && found->first.first == item;
    }

private:
    std::mutex lock_;
    std::map<std::pair<unsigned, int>, Levels> table_, pending_;
    std::size_t rows_ = 0;
    int maxEnhance_ = TierWire::DefaultMaxEnhance;
    bool receiving_ = false, complete_ = false;
    unsigned requests_ = 0;
    unsigned long long asked_ = 0;
};

inline Store& Table() {
    static Store store;
    return store;
}

}  // namespace TierPanel
