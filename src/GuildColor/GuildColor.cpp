#include "GuildColor.h"
#include "GuildColorPolicy.h"
#include "detours.h"
#include <cstring>

namespace GuildColor {
namespace {
// Reference client, name drawing: the normal-map branch starts at 0x0053E0A9 (guild id already
// pushed, ECX = guild manager, ESI = character) and rejoins at 0x0053E0DA with the color of the
// <Guild name> line in [ESP+0x1C]. Static trace only.
constexpr unsigned BranchAddress = 0x0053E0A9;
using RelationFn = bool(__thiscall*)(void*, unsigned);
RelationFn isAlliance = reinterpret_cast<RelationFn>(0x006661D0);
RelationFn isEnemy = reinterpret_cast<RelationFn>(0x00666D20);
void** guildManager = reinterpret_cast<void**>(0x00D51E30);
unsigned char** localPlayer = reinterpret_cast<unsigned char**>(0x00D3FFC0);
constexpr unsigned GuildIdOffset = 0x510;

void* branch = reinterpret_cast<void*>(BranchAddress);
void* resume = reinterpret_cast<void*>(0x0053E0DA);

std::uint32_t __cdecl ColorFor(const unsigned char* character) {
    const unsigned guild = *reinterpret_cast<const unsigned*>(character + GuildIdOffset);
    void* manager = *guildManager;
    const unsigned char* local = *localPlayer;
    const bool alliance = isAlliance(manager, guild);
    const bool enemy = !alliance && isEnemy(manager, guild);
    const bool own = local && *reinterpret_cast<const unsigned*>(local + GuildIdOffset) == guild;
    return Pick(alliance, enemy, own);
}

__declspec(naked) void Hook() {
    __asm {
        add esp, 4              // Drop the guild id the skipped call would have popped.
        pushad
        push esi
        call ColorFor
        add esp, 4
        mov [esp + 0x3C], eax   // 0x20 saved registers + the stock slot at 0x1C.
        popad
        jmp dword ptr [resume]
    }
}

bool MatchesReference() {
    __try {
        // CALL 0x6661D0 / TEST AL,AL / JE +0x0A / MOV [ESP+0x1C],imm
        constexpr unsigned char stock[] = {0xE8,0x22,0x81,0x12,0x00,0x84,0xC0,0x74,0x0A,0xC7,0x44,0x24,0x1C};
        return !std::memcmp(reinterpret_cast<const void*>(BranchAddress), stock, sizeof stock);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}

LONG Attach() {
    if (!MatchesReference()) return NO_ERROR; // Stock colors stay; nothing else affected.
    return DetourAttach(&branch, reinterpret_cast<PVOID>(Hook));
}

#ifdef GUILD_COLOR_TESTING
void TestBind(void* alliance, void* enemy, void** manager, unsigned char** local, void* resumeAt) {
    isAlliance = reinterpret_cast<RelationFn>(alliance);
    isEnemy = reinterpret_cast<RelationFn>(enemy);
    guildManager = manager;
    localPlayer = local;
    resume = resumeAt;
}
void* TestHook() { return reinterpret_cast<void*>(Hook); }
#endif
}
