// Runs the real naked stub against a fake stock frame: ESI = character, guild id pushed,
// color read back from [ESP+0x1C] at the resume point.
#include "../src/GuildColor/GuildColorPolicy.h"
#include <windows.h>
#include <cstdio>

namespace GuildColor {
void TestBind(void* alliance, void* enemy, void** manager, unsigned char** local, void* resumeAt);
void* TestHook();
}

namespace {
unsigned allyId = 20, enemyId = 30;
bool __fastcall IsAlliance(void*, void*, unsigned id) { return id == allyId; }
bool __fastcall IsEnemy(void*, void*, unsigned id) { return id == enemyId; }
unsigned char character[0x600], local[0x600];
unsigned color, espBefore, espAfter;
void* hook;

__declspec(naked) void Resume() {
    __asm {
        mov eax, [esp + 0x1C]
        mov color, eax
        mov espAfter, esp
        add esp, 0x40
        pop esi
        ret
    }
}
__declspec(naked) void Run() {
    __asm {
        push esi
        sub esp, 0x40
        mov espBefore, esp
        mov esi, offset character
        push dword ptr [esi + 0x510]
        jmp dword ptr [hook]
    }
}
}

int main() {
    void* manager = &manager;
    unsigned char* localPointer = local;
    GuildColor::TestBind(IsAlliance, IsEnemy, &manager, &localPointer, Resume);
    hook = GuildColor::TestHook();
    *reinterpret_cast<unsigned*>(local + 0x510) = 10;

    struct Case { unsigned guild; std::uint32_t expected; const char* name; };
    const Case cases[] = {{10, GuildColor::Own, "own"}, {40, GuildColor::Other, "other"},
                          {20, GuildColor::Alliance, "alliance"}, {30, GuildColor::Enemy, "enemy"}};
    int failures = 0;
    for (const auto& c : cases) {
        *reinterpret_cast<unsigned*>(character + 0x510) = c.guild;
        color = 0;
        Run();
        const bool ok = color == c.expected && espAfter == espBefore;
        failures += !ok;
        std::printf("%s %s color=%08X\n", ok ? "PASS" : "FAIL", c.name, color);
    }
    // Pick order, independent of the configured colors.
    failures += GuildColor::Pick(true, true, true) != GuildColor::Alliance;
    failures += GuildColor::Pick(false, true, true) != GuildColor::Enemy;
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
