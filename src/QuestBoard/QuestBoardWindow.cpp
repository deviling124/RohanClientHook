#include "QuestBoardWindow.h"
#include "QuestBoardClient.h"
#include "QuestPassWindow.h"
#include "../Bridge.h"
#include "../CustomEvents/EventNotice.h"
#include "../UiTrace.h"
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace QuestBoardWindow {
namespace {
// Native window system, the same calls as the Boss Check window (BossCheckWindow.cpp); window id 0x306 is ours
// (0x300..0x305 are taken by the Collection Book, inspect, Boss Check, its minimap button, Costume Effect and the event popup).
constexpr UINT_PTR ManagerGlobal = 0x00D4C5E0;
constexpr unsigned WindowId = 0x306;
constexpr UINT_PTR TextVtable = 0x00C2EB54;
constexpr const char* LayoutPath = "\\Bitmaps\\Interface4\\UI\\quest_board.ui";
using GameNewFn = void*(__cdecl*)(std::size_t);
using PopupCtorFn = void*(__thiscall*)(void*, int, const char*);
using PushBackFn = void(__thiscall*)(void*, void**);
using ShowWindowFn = void(__thiscall*)(void*, int, int);
using LookupWindowFn = void*(__thiscall*)(void*, int);
using SetTextFn = void(__thiscall*)(void*, const char*);
using DispatchFn = unsigned char(__thiscall*)(void*, int, int, int);

// Dynamic text ids (DYN in tools/make_questboard_layout.py) and button keys (KEYS there).
constexpr int PageText = 1001, SummaryText = 1002, NameBase = 1010, ProgressBase = 1020, TagBase = 1030;
constexpr int KeyFirst = 2, KeyPrev = 3, KeyNext = 4, KeyLast = 5;

struct TextRef { int id; void* control; };
TextRef texts[64];
int textCount = 0;
void* window = nullptr;
DispatchFn originalDispatch = nullptr;
int layoutState = -1;   // -1 not checked, 0 missing, 1 installed

bool LayoutInstalled() {
    if (layoutState < 0) layoutState = GetFileAttributesW(L"Bitmaps\\Interface4\\UI\\quest_board.ui") != INVALID_FILE_ATTRIBUTES ? 1 : 0;
    return layoutState == 1;
}

bool IsTextControl(UINT_PTR p) {
    __try { return p > 0x10000 && *reinterpret_cast<const UINT_PTR*>(p) == TextVtable; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Controls sit in std::vector-like triples among the window's first members; the text ones are found by their vtable.
void CollectTextControls(void* object) {
    textCount = 0;
    __try {
        const auto base = reinterpret_cast<UINT_PTR>(object);
        for (UINT_PTR off = 0x30; off < 0x1C0 && textCount < 64; off += 4) {
            const UINT_PTR first = *reinterpret_cast<const UINT_PTR*>(base + off);
            const UINT_PTR last = *reinterpret_cast<const UINT_PTR*>(base + off + 4);
            if (first < 0x10000 || last < first || ((last - first) & 3) || last - first > 4 * 512) continue;
            for (UINT_PTR e = first; e < last && textCount < 64; e += 4) {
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

// Writes the summary line and the current page into the six rows.
void Fill() {
    auto& client = QuestBoardClient::Shared();
    SetText(SummaryText, QuestBoardClient::SummaryText(client.list(), client.waiting(), client.error()));
    for (int slot = 0; slot < QuestBoardClient::RowsPerPage; ++slot) {
        const auto* row = client.RowAt(slot);
        SetText(NameBase + slot, row ? QuestBoardClient::NameText(*row) : std::string());
        SetText(ProgressBase + slot, row ? QuestBoardClient::ProgressText(*row) : std::string());
        SetText(TagBase + slot, row ? QuestBoardClient::TagText(*row) : std::string());
        UiTrace::SetQuestDot(slot, !row ? 0 : row->done ? 1 : 2);
    }
    SetText(PageText, QuestBoardClient::PageText(client.page(), client.Pages()));
}

// The window's own button dispatcher: the pager; everything else (drag, close) stays with the stock handler.
unsigned char __fastcall DetourDispatch(void* self, void*, int key, int kind, int arg) {
    if (self == window && kind == 0 && key >= KeyFirst && key <= KeyLast) {
        auto& client = QuestBoardClient::Shared();
        if (key == KeyFirst) client.First();
        else if (key == KeyPrev) client.Prev();
        else if (key == KeyNext) client.Next();
        else client.Last();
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

// True when the window exists (built now or earlier). The stock manager drops every window when the player returns to the character
// list, so a stale pointer is detected and the window is rebuilt.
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
        // Own copy of the popup class's vtable with the button dispatcher (slot +0xB4, index 45) replaced, as the Boss Check window does.
        static unsigned vtableStorage[49];
        const unsigned* stock = *static_cast<unsigned**>(created);
        vtableStorage[0] = stock[-1];   // the RTTI locator sits just before the vtable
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

// The native quest kill line (the on-screen "5 Wolf killed." message, 4 seconds). The kill packet handler 0x00892B20 shows it with
// manager = [0x00D3B090], message = [manager + 0x98], 0x0055FF20(message, text); the setter copies the text.
using KillLineFn = void(__thiscall*)(void*, const char*);
bool ShowKillLine(const std::string& text) {
    __try {
        const auto manager = *reinterpret_cast<const UINT_PTR*>(0x00D3B090);
        if (manager < 0x10000) return false;
        void* message = *reinterpret_cast<void* const*>(manager + 0x98);
        if (!message) return false;
        reinterpret_cast<KillLineFn>(0x0055FF20)(message, text.c_str());
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void Notice(const char* text) { EventNotice::ShowLocal((std::string("[Quests] ") + text).c_str()); }
}  // namespace

void Frame() {
    auto& client = QuestBoardClient::Shared();
    // Kill progress: the newest line wins, as with several native kills in one frame.
    const auto steps = client.TakeProgress();
    if (!steps.empty()) ShowKillLine(QuestBoardClient::ProgressLine(steps.back()));
    if (QuestPassWindow::Installed()) {   // the pass window replaces this one
        const bool open = Bridge::TakeQuestRequest();
        QuestPassWindow::Frame(open, client.TakeUpdate());
        return;
    }
    if (Bridge::TakeQuestRequest()) {
        if (!LayoutInstalled()) {
            Notice("The Quest Board window is not installed in this client.");
            return;
        }
        if (!Ensure() || !textCount) {
            Notice("The Quest Board window could not be opened.");
            return;
        }
        // A refresh sent less than two seconds ago is still the current one; the window just opens with what it has.
        client.Refresh(GetTickCount64());
        Fill();
        Show();
    }
    if (client.TakeUpdate() && window && Alive()) Fill();
}
}  // namespace QuestBoardWindow
