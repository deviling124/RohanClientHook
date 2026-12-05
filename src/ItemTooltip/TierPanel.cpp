#include "TierPanel.h"
#include "TierName.h"
#include "WeaponTier.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <string>
#include "detours.h"

namespace TierPanel {
namespace {
static_assert(WeaponTier::kTierOption == TierName::kTierOption, "tier option numbers differ");

WeaponTier::Table table;   // read once at start

// What the last drawn detail window showed. The draw functions and Present run on the render thread.
struct Shown { unsigned item; int tier; int x, y, width, height; void* source; ULONGLONG at; } shown{};

// Offsets of an item detail window: the item comes either from a pointer or from a bag and slot.
struct Layout { std::size_t flag, pointer; };
constexpr Layout kPlain{0x100, 0x104};    // CItemExplain
constexpr Layout kSocket{0x10C, 0x110};   // CItemSocketExplain
constexpr std::size_t kBag = 0xF4, kSlot = 0xF8, kX = 0x3C, kY = 0x40, kWidth = 0x44, kHeight = 0x48, kShown = 0x38, kItemType = 0x08;

template<class T> T Read(const void* object, std::size_t offset) {
    T value{};
    std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof value);
    return value;
}

// The window's visible byte: 0 once it was closed.
bool OnScreen(const void* window) noexcept {
    __try { return window && Read<unsigned char>(window, kShown) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// No objects with destructors (SEH).
bool ReadWindow(void* window, const Layout& layout, Shown& out) noexcept {
    __try {
        void* item = nullptr;
        if (Read<unsigned char>(window, layout.flag)) {
            item = Read<void*>(window, layout.pointer);
        } else {
            void* bags = Read<void*>(*reinterpret_cast<void**>(0x00D3FFC0), 0x5B4);
            // 0xAD05D0: __thiscall(bags, bag, slot), the item of that place or null.
            item = reinterpret_cast<void*(__thiscall*)(void*, int, int)>(0x00AD05D0)(bags, Read<int>(window, kBag), Read<int>(window, kSlot));
        }
        if (!item) return false;
        out.item = Read<unsigned>(item, kItemType);
        out.tier = reinterpret_cast<int(__thiscall*)(void*, int)>(0x00ACCDB0)(item, WeaponTier::kTierOption);
        out.x = Read<int>(window, kX);
        out.y = Read<int>(window, kY);
        out.width = Read<int>(window, kWidth);
        out.height = Read<int>(window, kHeight);
        out.source = window;
        // The box the player sees is the frame object at +0xE8 (x +4, y +8, width +0xC, height +0x10); the window's own rectangle
        // keeps the layout's size. Used when it looks sane.
        if (const void* box = Read<void*>(window, 0xE8)) {
            const int bx = Read<int>(box, 0x04), by = Read<int>(box, 0x08), bw = Read<int>(box, 0x0C), bh = Read<int>(box, 0x10);
            if (bw >= 100 && bw <= 800 && bh >= 60 && bh <= 1600 && bx > -800 && bx < 8000 && by > -800 && by < 8000) {
                out.x = bx;
                out.y = by;
                out.width = bw;
                out.height = bh;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool Listed(unsigned item) {
    for (int tier = 1; tier <= WeaponTier::kMaxTier; ++tier) {
        const auto b = table.Find(item, tier);
        if (b.pvpAttack || b.pveAttack || b.skillDamage || b.pvpDefense || b.pveDefense || b.skillDefense) return true;
    }
    return false;
}

void Note(void* window, const Layout& layout) {
    Shown now{};
    if (!OnScreen(window)) return;
    if (!ReadWindow(window, layout, now) || !Listed(now.item)) return;
    now.at = GetTickCount64();
    shown = now;
}

using DrawFn = void(__thiscall*)(void*);
DrawFn originalPlain = reinterpret_cast<DrawFn>(0x006A2B20);
DrawFn originalSocket = reinterpret_cast<DrawFn>(0x006A8A80);
void __fastcall DrawPlain(void* self, void*) { originalPlain(self); Note(self, kPlain); }
void __fastcall DrawSocket(void* self, void*) { originalSocket(self); Note(self, kSocket); }

bool Matches() noexcept {
    __try {
        static const unsigned char plain[12] = {0x53, 0x56, 0x8B, 0xF1, 0x8A, 0x86, 0x00, 0x01, 0x00, 0x00, 0x84, 0xC0};
        static const unsigned char socket[12] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x28, 0x53, 0x55, 0x56};
        return std::memcmp(reinterpret_cast<const void*>(0x006A2B20), plain, sizeof plain) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(0x006A8A80), socket, sizeof socket) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}

namespace {
// ---- The native window ------------------------------------------------------------------------------------------------------
// Same window system and calls as the Costume Effect window; window ids 0x300..0x307 are taken.
constexpr UINT_PTR ManagerGlobal = 0x00D4C5E0;
constexpr unsigned WindowId = 0x308;
constexpr UINT_PTR TextVtable = 0x00C2EB54;
constexpr const char* LayoutPath = "\\Bitmaps\\Interface4\\UI\\weapon_tier.ui";
// All of these mirror tools/make_weapontier_layout.py.
constexpr int Rows = 24, GreyId = 1100, LitId = 1200, FrameId = 1300, LineId = 1310;
constexpr int Width = 180, MinHeight = 120, Corner = 32, RowTop = 24, RowPitch = 14;
constexpr UINT_PTR ImageVtable = 0x00C2E5D4;
using SetRectFn = void(__thiscall*)(void*, int, int, int, int);   // 0x4ED440: image control (x, y, width, height)
using GameNewFn = void*(__cdecl*)(std::size_t);
using PopupCtorFn = void*(__thiscall*)(void*, int, const char*);
using PushBackFn = void(__thiscall*)(void*, void**);
using ShowWindowFn = void(__thiscall*)(void*, int, int);
using CloseWindowFn = void(__thiscall*)(void*, int);
using LookupWindowFn = void*(__thiscall*)(void*, int);
using SetTextFn = void(__thiscall*)(void*, const char*);
using RelayoutFn = void(__thiscall*)(void*);   // 0x56B240: places the controls after +0x3C/+0x40 changed

void* window = nullptr;
void* grey[Rows]{};
void* lit[Rows]{};
void* frame[9]{};
void* separators[WeaponTier::kMaxTier]{};
int lineRow[WeaponTier::kMaxTier]{};
int usedRows = 0;
struct Placed { int x, y, height, rows[WeaponTier::kMaxTier]; } placed{};
std::string written[2][Rows];
bool open = false;

// Controls sit in std::vector-like triples among the window's first members; the text ones are found by their vtable.
int CollectTextControls(void* object) noexcept {
    int found = 0;
    __try {
        const auto base = reinterpret_cast<UINT_PTR>(object);
        for (UINT_PTR off = 0x30; off < 0x1C0; off += 4) {
            const UINT_PTR first = *reinterpret_cast<const UINT_PTR*>(base + off);
            const UINT_PTR last = *reinterpret_cast<const UINT_PTR*>(base + off + 4);
            if (first < 0x10000 || last < first || ((last - first) & 3) || last - first > 4 * 512) continue;
            for (UINT_PTR e = first; e < last; e += 4) {
                const UINT_PTR p = *reinterpret_cast<const UINT_PTR*>(e);
                if (p <= 0x10000) continue;
                const UINT_PTR type = *reinterpret_cast<const UINT_PTR*>(p);
                if (type != TextVtable && type != ImageVtable) continue;
                const int id = *reinterpret_cast<const int*>(p + 8);
                void** slot = nullptr;
                if (type == TextVtable) {
                    if (id >= GreyId && id < GreyId + Rows) slot = &grey[id - GreyId];
                    else if (id >= LitId && id < LitId + Rows) slot = &lit[id - LitId];
                } else {
                    if (id >= FrameId && id < FrameId + 9) slot = &frame[id - FrameId];
                    else if (id >= LineId && id < LineId + WeaponTier::kMaxTier) slot = &separators[id - LineId];
                }
                if (slot && !*slot) { *slot = reinterpret_cast<void*>(p); ++found; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return found;
}

void SetControlText(void* control, const char* value) noexcept {
    __try { reinterpret_cast<SetTextFn>(0x004F9610)(control, value); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void SetRow(int colour, int row, const std::string& value) {
    void* control = colour ? lit[row] : grey[row];
    if (!control || written[colour][row] == value) return;
    written[colour][row] = value;
    SetControlText(control, value.c_str());
}

// Styled like the stock "Set Effect" box, centred: "Awakened:" (the tier's name) and below it one line per bonus. The item's tier lights up,
// the others stay grey.
void Fill() {
    int row = 0;
    const auto add = [&row](const std::string& text, bool current) {
        if (row >= Rows) return;
        SetRow(0, row, current ? std::string(" ") : text);
        SetRow(1, row, current ? text : std::string(" "));
        ++row;
    };
    for (int tier = 1; tier <= WeaponTier::kMaxTier; ++tier) {
        const auto b = table.Find(shown.item, tier);
        const struct { const char* label; int value; } stats[] = {
            {"PvP Atk", b.pvpAttack},  {"PvE Atk", b.pveAttack},  {"Skill Dmg", b.skillDamage},
            {"PvP Def", b.pvpDefense}, {"PvE Def", b.pveDefense}, {"Skill Def", b.skillDefense}};
        const bool current = shown.tier == tier;
        lineRow[tier - 1] = row;
        add(" ", false);   // the separator's row
        add(std::string(TierName::Name(tier)) + ":", current);
        for (const auto& stat : stats) {
            if (!stat.value) continue;
            char line[48];
            std::snprintf(line, sizeof line, "%s : %d%%", stat.label, stat.value);
            add(line, current);
        }
    }
    usedRows = row;
    while (row < Rows) add(" ", false);
}

bool Alive() noexcept {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        return manager && window && reinterpret_cast<LookupWindowFn>(0x00585580)(manager, static_cast<int>(WindowId)) == window;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void* Create() noexcept {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager) return nullptr;
        void* memory = reinterpret_cast<GameNewFn>(0x00B8BACF)(0x1BC);
        if (!memory) return nullptr;
        void* created = reinterpret_cast<PopupCtorFn>(0x00806790)(memory, static_cast<int>(WindowId), LayoutPath);
        if (!created) return nullptr;
        reinterpret_cast<PushBackFn>(0x00526B30)(manager, &created);
        return created;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

// The stock manager drops every window when the player returns to the character list, so a stale pointer is rebuilt.
bool Ensure() {
    if (window && Alive()) return true;
    window = nullptr;
    open = false;
    for (int i = 0; i < Rows; ++i) { grey[i] = lit[i] = nullptr; written[0][i].clear(); written[1][i].clear(); }
    for (auto& piece : frame) piece = nullptr;
    for (auto& line : separators) line = nullptr;
    placed = {};
    void* created = Create();
    if (!created) return false;
    window = created;
    CollectTextControls(created);   // a missing control only leaves its line empty (never create a second window)
    return true;
}

// 0x58C600 only opens a window (for an open one it moves it to the front, whatever the last argument is); 0x585AD0 is the
// stock close, which takes it out of the open list. The window itself stays and can be opened again.
void Open() noexcept {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (manager) reinterpret_cast<ShowWindowFn>(0x0058C600)(manager, static_cast<int>(WindowId), 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// An image control keeps its place inside the window (+0x20, +0x24) beside its screen rectangle.
void SetPiece(void* piece, int winX, int winY, int x, int y, int width, int height) noexcept {
    if (!piece) return;
    __try {
        auto* bytes = static_cast<unsigned char*>(piece);
        *reinterpret_cast<int*>(bytes + 0x20) = x;
        *reinterpret_cast<int*>(bytes + 0x24) = y;
        reinterpret_cast<SetRectFn>(0x004ED440)(piece, winX + x, winY + y, width, height);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// Right of the item window (left of it when the screen has no room), as high as it, taller only when the lines need it.
void Place() noexcept {
    RECT screen{};
    const HWND game = GetActiveWindow();
    int x = shown.x + shown.width;
    if (game && GetClientRect(game, &screen) && x + Width > screen.right) x = shown.x - Width;
    const int needed = RowTop + usedRows * RowPitch + 10;
    int height = shown.height > needed ? shown.height : needed;
    if (height < MinHeight) height = MinHeight;
    Placed now{x, shown.y, height, {}};
    std::memcpy(now.rows, lineRow, sizeof now.rows);
    __try {
        auto* bytes = static_cast<unsigned char*>(window);
        if (std::memcmp(&now, &placed, sizeof now) == 0 && *reinterpret_cast<int*>(bytes + kX) == x &&
            *reinterpret_cast<int*>(bytes + kY) == shown.y) return;
        *reinterpret_cast<int*>(bytes + kX) = x;
        *reinterpret_cast<int*>(bytes + kY) = shown.y;
        *reinterpret_cast<int*>(bytes + kWidth) = Width;
        *reinterpret_cast<int*>(bytes + kHeight) = height;
        reinterpret_cast<RelayoutFn>(0x0056B240)(window);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const int left[3] = {0, Corner, Width - Corner}, widths[3] = {Corner, Width - 2 * Corner, Corner};
    const int top[3] = {0, Corner, height - Corner}, heights[3] = {Corner, height - 2 * Corner, Corner};
    for (int i = 0; i < 9; ++i) SetPiece(frame[i], x, shown.y, left[i % 3], top[i / 3], widths[i % 3], heights[i / 3]);
    for (int i = 0; i < WeaponTier::kMaxTier; ++i)
        SetPiece(separators[i], x, shown.y, 10, RowTop + lineRow[i] * RowPitch + RowPitch / 2, Width - 20, 1);
    placed = now;
}

void Log(const char* text) noexcept {
    HANDLE file = CreateFileW(L"novaclient_tooltip.log", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written_ = 0;
    WriteFile(file, text, static_cast<DWORD>(lstrlenA(text)), &written_, nullptr);
    CloseHandle(file);
}

void Hide() noexcept {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (manager) reinterpret_cast<CloseWindowFn>(0x00585AD0)(manager, static_cast<int>(WindowId));
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
}

LONG Attach() {
    std::ifstream in("./weapontier.ini");
    if (!in) return NO_ERROR;   // no file: no window
    if (GetFileAttributesW(L"Bitmaps\\Interface4\\UI\\weapon_tier.ui") == INVALID_FILE_ATTRIBUTES) return NO_ERROR;
    table.Load(in);
    if (table.Empty() || !Matches()) return NO_ERROR;
    LONG error = DetourAttach(&reinterpret_cast<PVOID&>(originalPlain), reinterpret_cast<PVOID>(DrawPlain));
    if (error == NO_ERROR) error = DetourAttach(&reinterpret_cast<PVOID&>(originalSocket), reinterpret_cast<PVOID>(DrawSocket));
    return error;
}

void Frame() {
    // Follows the item window: gone as soon as it was closed (its visible byte) or is not drawn any more.
    if (!shown.at || GetTickCount64() - shown.at >= 150 || !OnScreen(shown.source)) {
        shown.at = 0;
        if (open && Alive()) { Hide(); Log("tier window: closed with the item window\r\n"); }
        open = false;
        return;
    }
    if (!Ensure()) return;
    Fill();
    Place();
    if (!open) {
        Open();
        open = true;
        char line[160];
        wsprintfA(line, "tier window: shown beside item box x=%d y=%d w=%d h=%d\r\n", shown.x, shown.y, shown.width, shown.height);
        Log(line);
    }
}
}
