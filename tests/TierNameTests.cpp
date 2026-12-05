#include "../src/ItemTooltip/TierName.h"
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
    std::printf(failures ? "%d failures\n" : "tier name tests passed\n", failures);
    return failures ? 1 : 0;
}
