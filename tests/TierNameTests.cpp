#include "../src/ItemTooltip/TierName.h"
#include "../src/ItemTooltip/TierStore.h"
#include <cstdio>
#include <string>

using TierName::NativeString;

static int failures = 0;
static void Check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}

static NativeString Make(const char* text) {
    NativeString s{};
    s.length = static_cast<unsigned>(std::strlen(text));
    if (s.length < 16) { std::memcpy(s.buffer, text, s.length + 1); s.capacity = 15; }
    else { s.pointer = text; s.capacity = s.length; }
    return s;
}

static std::string Text(const NativeString& s) { return std::string(TierName::Data(s), s.length); }

int main() {
    char storage[160];
    NativeString out{};
    Check(TierName::Prefix(1, Make("Glacial Split Sword"), storage, out) && Text(out) == "[Awakened] Glacial Split Sword", "long name");
    Check(TierName::Prefix(3, Make("Sword"), storage, out) && Text(out) == "[Exalted] Sword", "third tier name");
    Check(TierName::Prefix(2, Make("Bow + 9"), storage, out) && Text(out) == "[Empowered] Bow + 9", "short name keeps refine suffix");
    Check(TierName::Prefix(4, Make("Bow + 9"), storage, out) && Text(out) == "[Tier4] Bow + 9", "tier without a name");
    Check(out.capacity == 15, "15 characters stay in the small buffer");
    Check(!TierName::Prefix(0, Make("Sword"), storage, out), "tier 0 unchanged");
    Check(!TierName::Prefix(-1, Make("Sword"), storage, out), "negative tier unchanged");
    Check(!TierName::Prefix(100, Make("Sword"), storage, out), "tier above the maximum unchanged");
    Check(!TierName::Prefix(1, Make(""), storage, out), "empty name unchanged");
    const std::string huge(200, 'x');
    Check(!TierName::Prefix(1, Make(huge.c_str()), storage, out), "oversized name unchanged");
    TierPanel::Store store;
    std::vector<TierWire::Entry> table;
    for (unsigned i = 0; i < 900; ++i) table.push_back({100 + i, 2, 0, 181, 7});
    table.push_back({999, 1, 5, 70, 10});
    table.push_back({999, 1, 7, 7, 10});
    const auto parts = TierWire::Build(table);
    Check(store.Wanted(1000) && !store.Wanted(2000) && store.Wanted(7000), "asked again only after a pause");
    store.Accept(parts[1]);
    Check(!store.Listed(100), "a later part alone is ignored");
    store.Accept(parts[0]);
    Check(!store.Listed(100), "nothing is shown before the last part");
    store.Accept(parts[1]);
    Check(store.Listed(100) && store.Listed(999) && !store.Listed(5) && store.Find(100, 2)[{0, false}].at(0).second == 7 && store.Find(100, 1).empty(), "whole table");
    const auto levels = store.Find(999, 1);
    Check(levels.size() == 2 && levels.begin()->first.first == 5 && levels.rbegin()->second[0].first == 7, "refine levels in order");
    Check(TierPanel::StatText(70, 10) == "All Status: +10" && TierPanel::StatText(7, 10) == "Weapon Attack: +10%" &&
          TierPanel::StatText(181, 2) == "PvP Atk : 2%" && TierPanel::StatText(89, 3) == "Phys. Penetration: +3" && TierPanel::StatText(97, 3) == "Option 97: +3", "line texts");
    TierPanel::Store per;
    for (const auto& part : TierWire::Build({{5, 3, 7, 7, 10}, {5, 3, 7 | TierWire::EachBit, 70, 1}}, 12)) per.Accept(part);
    const auto both = per.Find(5, 3);
    Check(both.size() == 2 && !both.begin()->first.second && both.rbegin()->first.second && per.MaxEnhance() == 12, "per level block after the one-time block");
    Check(TierPanel::NowText(70, 4) == " (now +4)" && TierPanel::NowText(7, 9) == " (now +9%)" && TierPanel::NowText(181, 6) == " (now 6%)", "current totals");
    Check(!store.Wanted(100000), "not asked again once received");
    store.Accept({9, 9, 9});
    Check(store.Listed(100), "a malformed part changes nothing");
    store.Reset();
    Check(!store.Listed(100) && store.Wanted(100001), "forgotten with the connection");
    std::printf(failures ? "%d failures\n" : "tier name tests passed\n", failures);
    return failures ? 1 : 0;
}
