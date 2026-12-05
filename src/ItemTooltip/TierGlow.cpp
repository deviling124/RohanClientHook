// Client code (static trace of rohanclient_unpacked.exe; tests/tier_glow_emulation.py runs it with these patches):
// 0x843290(char, item, hand) returns the glow effect subtype or 0. It took the refine level (item option 0x55, else 0x4F),
// turned it into a step 1..9 through ReservedDef thresholds (0x8432b8..0x84331b) and picked the subtype by weapon type and step.
// That stretch is replaced by the step of the weapon's tier. Three callers skipped it for a weapon without refine; those
// jumps are removed.
#include "TierGlow.h"
#include "TierName.h"
#include <cstring>

namespace TierGlow {
namespace {
constexpr unsigned Select = 0x008432B8;     // push 0x55; mov ecx, ebp; mov [esp+0x10], eax (the weapon type)
unsigned resume = 0x0084331C;               // esi = step, esi pushed
unsigned noGlow = 0x00843304;               // returns 0, esi not pushed
struct Skip { unsigned site; unsigned char bytes[2]; };
constexpr Skip skips[] = {
    {0x00843602, {0x74, 0x58}},   // equip effect of one item: no refine
    {0x00845000, {0x74, 0x11}},   // the same, second path
    {0x00844E8F, {0x74, 0x0E}},   // equip refresh: off hand without refine
};
constexpr unsigned char selectBytes[8] = {0x6A, 0x55, 0x8B, 0xCD, 0x89, 0x44, 0x24, 0x10};

// One line per weapon copy seen (character, item, tier), so a test shows whether other players' weapons carry the tier.
__declspec(noinline) void __cdecl Report(const void* character, const void* item, int tier) noexcept {
    __try {
        struct Seen { const void* character; unsigned item; int tier; };
        static Seen seen[128];
        static unsigned count = 0;
        const unsigned type = *reinterpret_cast<const unsigned*>(static_cast<const unsigned char*>(item) + 8);
        for (const auto& s : seen)
            if (s.character == character && s.item == type && s.tier == tier) return;
        seen[count++ % 128] = {character, type, tier};
        const void* self = *reinterpret_cast<void**>(0x00D3FFC0);
        const auto option = reinterpret_cast<int(__thiscall*)(const void*, int)>(0x00ACCDB0);
        char line[160];
        const int length = wsprintfA(line, "glow: %s character=%p item=%u tier=%d refine=%d/%d\r\n", character == self ? "own" : "other",
                                     character, type, tier, option(item, 0x4F), option(item, 0x55));
        HANDLE file = CreateFileW(L"novaclient_glow.log", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written = 0;
        WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
        CloseHandle(file);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

int __cdecl Step(const void* character, const void* item) noexcept {
    int tier = 0;
    __try { tier = reinterpret_cast<int(__thiscall*)(const void*, int)>(0x00ACCDB0)(item, TierName::kTierOption); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    Report(character, item, tier);
    return Level(tier);
}

// Entered in the middle of 0x843290: eax = weapon type, ebp = item, [esp+0x18] = character, edi = 0.
__declspec(naked) void SelectStub() {
    __asm {
        mov dword ptr [esp + 0x0C], eax
        mov eax, dword ptr [esp + 0x18]
        push ebp
        push eax
        call Step
        add esp, 8
        test eax, eax
        jz none
        push esi
        mov esi, eax
        jmp dword ptr [resume]
    none:
        jmp dword ptr [noGlow]
    }
}

bool Matches() noexcept {
    __try {
        if (std::memcmp(reinterpret_cast<const void*>(Select), selectBytes, sizeof selectBytes) != 0) return false;
        for (const auto& skip : skips)
            if (std::memcmp(reinterpret_cast<const void*>(skip.site), skip.bytes, 2) != 0) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool Write(unsigned site, const unsigned char* bytes, unsigned size) noexcept {
    void* at = reinterpret_cast<void*>(static_cast<UINT_PTR>(site));
    DWORD protection = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &protection)) return false;
    for (unsigned i = 0; i < size; ++i) static_cast<unsigned char*>(at)[i] = bytes[i];
    VirtualProtect(at, size, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return true;
}
}  // namespace

LONG Attach() {
    if (!Matches()) return NO_ERROR;
    unsigned char jump[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const unsigned relative = reinterpret_cast<unsigned>(&SelectStub) - (Select + 5);
    std::memcpy(jump + 1, &relative, 4);
    // The selection first: if a later write failed, an unrefined weapon would only miss its glow.
    if (!Write(Select, jump, sizeof jump)) return NO_ERROR;
    const unsigned char nop[2] = {0x90, 0x90};
    for (const auto& skip : skips) Write(skip.site, nop, 2);
    return NO_ERROR;
}
}  // namespace TierGlow
