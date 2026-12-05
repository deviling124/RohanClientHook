#pragma once
#include <cstdio>
#include <cstring>

// Weapon tier prefix of the item tooltip title. The tier is an option of the single item copy (TItem.attr), so the item ID
// and the shared item data stay untouched.
namespace TierName {
// Option number holding the tier. It prints no tooltip line of its own and no fixed use of it was seen in the client or
// server executables; it is not proven free.
inline constexpr int kTierOption = 69;
inline constexpr int kMaxTier = 99;

// The shown name of a tier; null for a tier without one (shown as "TierN").
inline const char* Name(int tier) {
    return tier == 1 ? "Awakened" : tier == 2 ? "Empowered" : tier == 3 ? "Exalted" : nullptr;
}

// The client's std::string (VS2008 layout, 0x1C bytes). The tooltip's add line function only reads and copies it.
struct NativeString {
    void* proxy;
    union { char buffer[16]; const char* pointer; };
    unsigned length;
    unsigned capacity;
};

inline const char* Data(const NativeString& text) { return text.capacity < 16 ? text.buffer : text.pointer; }

// Writes "[Awakened] <name>" (or the other tier names) to `storage` and points `out` at it. False (nothing to change) for tier 0, a bad tier,
// an empty name or a name that does not fit.
template <unsigned Size>
bool Prefix(int tier, const NativeString& name, char (&storage)[Size], NativeString& out) {
    static_assert(Size >= 32, "storage too small");
    if (tier <= 0 || tier > kMaxTier || name.length == 0 || name.length >= Size - 16) return false;
    const int head = Name(tier) ? std::snprintf(storage, Size, "[%s] ", Name(tier)) : std::snprintf(storage, Size, "[Tier%d] ", tier);
    std::memcpy(storage + head, Data(name), name.length);
    const unsigned total = static_cast<unsigned>(head) + name.length;
    storage[total] = '\0';
    out = NativeString{};
    out.length = total;
    if (total < 16) {
        std::memcpy(out.buffer, storage, total + 1);
        out.capacity = 15;
    } else {
        out.pointer = storage;
        out.capacity = total;
    }
    return true;
}
}
