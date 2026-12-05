// Slot searches and window rules for bags over 30 slots. No game code, so tests can run them.
#pragma once

namespace BigBagPolicy {
constexpr int StockSlots = 30;
constexpr int BigSlots = 60;             // the biggest bag
constexpr int BigSizes = 5;              // 36, 42, 48, 54, 60: each has its own window
constexpr int Bags = 12;                 // 0x8A41A0 searches bags 0..11
constexpr int NoSlot = 0xFF;

// The stock searches look at slots 0..29 whatever the bag size; a bigger bag extends that.
constexpr int SizeAt(int index) { return StockSlots + 6 * (index + 1); }
// Which of those windows a bag of this size opens, or -1.
inline int SizeIndex(int slots) {
    return slots > StockSlots && slots <= BigSlots && slots % 6 == 0 ? (slots - StockSlots) / 6 - 1 : -1;
}

inline int SearchLimit(int slotCount) { return slotCount > StockSlots ? slotCount : StockSlots; }

template<class Item> int FirstEmpty(int slotCount, Item item) {
    for (int slot = 0; slot < SearchLimit(slotCount); ++slot)
        if (!item(slot)) return slot;
    return NoSlot;
}

// count(bag), item(bag, slot), match(item). Leaves bag and slot untouched when nothing matches.
template<class Count, class Item, class Match>
auto Find(Count count, Item item, Match match, int* bag, int* slot) -> decltype(item(0, 0)) {
    for (int b = 0; b < Bags; ++b) {
        const int limit = SearchLimit(count(b));
        for (int s = 0; s < limit; ++s) {
            auto found = item(b, s);
            if (found && match(found)) { *bag = b; *slot = s; return found; }
        }
    }
    return nullptr;
}
}
