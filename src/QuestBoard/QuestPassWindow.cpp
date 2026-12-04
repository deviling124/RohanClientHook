#include "QuestPassWindow.h"
#include "QuestBoardClient.h"
#include "QuestPassClient.h"
#include "../CustomEvents/EventNotice.h"
#include "../UiTrace.h"
#include <windows.h>
#include <cstddef>
#include <cstring>
#include <string>

namespace QuestPassWindow {
namespace {
// The same native window calls as the Quest Board window (QuestBoardWindow.cpp); window id 0x307 is ours.
constexpr UINT_PTR ManagerGlobal = 0x00D4C5E0;
constexpr unsigned WindowId = 0x307;
constexpr UINT_PTR TextVtable = 0x00C2EB54;
constexpr const char* LayoutPath = "\\Bitmaps\\Interface4\\UI\\quest_pass.ui";
using GameNewFn = void*(__cdecl*)(std::size_t);
using PopupCtorFn = void*(__thiscall*)(void*, int, const char*);
using PushBackFn = void(__thiscall*)(void*, void**);
using ShowWindowFn = void(__thiscall*)(void*, int, int);
using LookupWindowFn = void*(__thiscall*)(void*, int);
using SetTextFn = void(__thiscall*)(void*, const char*);
using DispatchFn = unsigned char(__thiscall*)(void*, int, int, int);

// Layout constants, mirrored in tools/make_questpass_layout.py (DYN, KEYS, COLUMNS, QUESTS, BAR_PARTS).
constexpr int Columns = QuestPassClient::Columns, QuestRows = 7, BarParts = 30;
constexpr int LevelText = 1001, TitleText = 1002, ExpText = 1003, InfoText = 1004, MoreText = 1005, PageText = 1006,
              PremiumText = 1007, QuestName = 1010, QuestProgress = 1020, ColumnText = 1030, SlotText = 1040;
constexpr int KeyFirst = 2, KeyPrev = 3, KeyNext = 4, KeyLast = 5, KeyClaimAll = 6, KeyPremium = 7, KeySlot = 8;
static_assert(Columns == 9, "the layout has nine level columns");

struct TextRef { int id; void* control; };
constexpr int MaxTexts = 96;
TextRef texts[MaxTexts];
int textCount = 0;
void* window = nullptr;
DispatchFn originalDispatch = nullptr;

bool IsTextControl(UINT_PTR p) {
    __try { return p > 0x10000 && *reinterpret_cast<const UINT_PTR*>(p) == TextVtable; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void CollectTextControls(void* object) {
    textCount = 0;
    __try {
        const auto base = reinterpret_cast<UINT_PTR>(object);
        for (UINT_PTR off = 0x30; off < 0x1C0 && textCount < MaxTexts; off += 4) {
            const UINT_PTR first = *reinterpret_cast<const UINT_PTR*>(base + off);
            const UINT_PTR last = *reinterpret_cast<const UINT_PTR*>(base + off + 4);
            if (first < 0x10000 || last < first || ((last - first) & 3) || last - first > 4 * 512) continue;
            for (UINT_PTR e = first; e < last && textCount < MaxTexts; e += 4) {
                const UINT_PTR p = *reinterpret_cast<const UINT_PTR*>(e);
                if (!IsTextControl(p)) continue;
                const int id = *reinterpret_cast<const int*>(p + 8);
                if (id < 1000) continue;
                bool known = false;
                for (int i = 0; i < textCount; ++i) known = known || texts[i].id == id;
                if (!known) texts[textCount++] = {id, reinterpret_cast<void*>(p)};
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void SetText(int id, const std::string& value) {
    for (int i = 0; i < textCount; ++i) {
        if (texts[i].id != id) continue;
        __try { reinterpret_cast<SetTextFn>(0x004F9610)(texts[i].control, value.c_str()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        return;
    }
}

void Fill() {
    auto& pass = QuestPassClient::Shared();
    const auto& quests = QuestBoardClient::Shared();
    const auto& rows = quests.list().rows;
    SetText(LevelText, std::to_string(pass.Level()));
    SetText(TitleText, pass.TitleText());
    SetText(ExpText, pass.ExpText());
    SetText(InfoText, pass.message());
    const int filled = pass.BarParts(BarParts);
    for (int i = 0; i < BarParts; ++i) UiTrace::SetPassBar(i, i < filled);
    for (int i = 0; i < QuestRows; ++i) {
        const auto* row = i < static_cast<int>(rows.size()) ? &rows[static_cast<std::size_t>(i)] : nullptr;
        SetText(QuestName + i, row ? QuestBoardClient::NameText(*row) : std::string());
        // While a season runs the server sends pass EXP in the reward column, otherwise event points.
        SetText(QuestProgress + i, row ? QuestBoardClient::ProgressText(*row) + "    " + (row->period == 2 ? "Weekly +" : "Daily +") +
                                             std::to_string(row->reward) + (pass.loaded() ? " EXP" : " EP")
                                       : std::string());
        UiTrace::SetPassRow(i, !row ? 0 : row->done ? 2 : 1);
    }
    std::string below;
    if (quests.error()) below = QuestBoardClient::ShortError(quests.error());
    else if (static_cast<int>(rows.size()) > QuestRows) below = "+" + std::to_string(rows.size() - QuestRows) + " more";
    SetText(MoreText, below);
    for (int c = 0; c < Columns; ++c) {
        const int level = pass.LevelAt(c);
        SetText(ColumnText + c, level ? "Lv " + std::to_string(level) : std::string());
        for (int track = 0; track < 2; ++track) {
            const int slot = track * Columns + c;
            const auto* reward = level ? pass.Find(level, track) : nullptr;
            SetText(SlotText + slot, reward ? pass.SlotText(*reward) : std::string());
            UiTrace::SetPassSlot(slot, reward ? static_cast<unsigned>(reward->itemType) : 0u, reward && pass.Claimable(*reward));
        }
    }
    SetText(PageText, "Page " + std::to_string(pass.page() + 1) + " / " + std::to_string(pass.Pages()));
    SetText(PremiumText, pass.loaded() && pass.season().premium ? "Premium active" : "Buy premium");
}

unsigned char __fastcall DetourDispatch(void* self, void*, int key, int kind, int arg) {
    if (self == window && kind == 0 && key >= KeyFirst && key < KeySlot + 2 * Columns) {
        auto& pass = QuestPassClient::Shared();
        const auto now = GetTickCount64();
        if (key == KeyFirst) pass.Page(0);
        else if (key == KeyPrev) pass.Page(pass.page() - 1);
        else if (key == KeyNext) pass.Page(pass.page() + 1);
        else if (key == KeyLast) pass.Page(pass.Pages() - 1);
        else if (key == KeyClaimAll) pass.ClaimAll(now);
        else if (key == KeyPremium) pass.Buy(now);
        else {
            const int column = (key - KeySlot) % Columns, track = (key - KeySlot) / Columns;
            const int level = pass.LevelAt(column);
            // A click claims what can be claimed, otherwise it says what the reward is.
            if (level && !pass.Claim(level, track, now)) pass.Describe(level, track);
        }
        Fill();
        return 1;
    }
    return originalDispatch(self, key, kind, arg);
}

bool Alive() {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        return manager && window && reinterpret_cast<LookupWindowFn>(0x00585580)(manager, static_cast<int>(WindowId)) == window;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Ensure() {
    if (window && !Alive()) { window = nullptr; textCount = 0; }
    if (window) return true;
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager) return false;
        void* memory = reinterpret_cast<GameNewFn>(0x00B8BACF)(0x1BC);
        if (!memory) return false;
        void* created = reinterpret_cast<PopupCtorFn>(0x00806790)(memory, static_cast<int>(WindowId), LayoutPath);
        if (!created) return false;
        static unsigned vtableStorage[49];
        const unsigned* stock = *static_cast<unsigned**>(created);
        vtableStorage[0] = stock[-1];
        std::memcpy(&vtableStorage[1], stock, 48 * sizeof(unsigned));
        originalDispatch = reinterpret_cast<DispatchFn>(stock[45]);
        vtableStorage[1 + 45] = reinterpret_cast<unsigned>(&DetourDispatch);
        *static_cast<unsigned**>(created) = &vtableStorage[1];
        CollectTextControls(created);
        reinterpret_cast<PushBackFn>(0x00526B30)(manager, &created);
        window = created;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Show() {
    __try {
        const auto manager = *reinterpret_cast<void**>(ManagerGlobal);
        if (!manager) return false;
        reinterpret_cast<ShowWindowFn>(0x0058C600)(manager, static_cast<int>(WindowId), 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}  // namespace

bool Installed() {
    static const bool installed = GetFileAttributesW(L"Bitmaps\\Interface4\\UI\\quest_pass.ui") != INVALID_FILE_ATTRIBUTES;
    return installed;
}

void Frame(bool open, bool questsChanged) {
    auto& pass = QuestPassClient::Shared();
    if (open) {
        if (!Ensure() || !textCount) {
            EventNotice::ShowLocal("[Quests] The Quest Pass window could not be opened.");
            return;
        }
        const auto now = GetTickCount64();
        QuestBoardClient::Shared().Refresh(now);
        pass.Refresh(now);
        Fill();
        Show();
    }
    const bool passChanged = pass.TakeUpdate();
    if ((passChanged || questsChanged) && window && Alive()) {
        // A claim or a finished quest can change both halves.
        Fill();
    }
}
}  // namespace QuestPassWindow
