// Client side of 36 to 60 slot bags (static trace of rohanclient_unpacked.exe).
//  - 0x4153D0 receives a bag's contents (0xD102) into a 30-record stack buffer: the read and the item loop
//    (0x4154F1..0x4155E4) are replaced with a bigger buffer.
//  - 0x8A4160 (first empty slot) and 0x8A41A0 (find an item) stop at slot 29.
//  - The bag window manager owns one window per size 6..30 and picks one at 0x68AF40. One more window of the 30 slot
//    class per bigger size (36..60) loads our layout, whose extra slot controls are added to the window's slot list.
//  - The default bag (inventory 1) is not an item: its size is fixed where the player storage is built and reset.
// Server side: RohanMapServ_Hook src/BigBag.
#include "BigBag.h"
#include "Policy.h"
#include "detours.h"
#include <cstring>

namespace BigBag {
namespace {
unsigned char* Pointer(unsigned address) { return reinterpret_cast<unsigned char*>(static_cast<UINT_PTR>(address)); }
template<class T> T& At(void* base, unsigned offset) { return *reinterpret_cast<T*>(static_cast<unsigned char*>(base) + offset); }
void* Global(unsigned address) { return *reinterpret_cast<void**>(Pointer(address)); }

// ---- item storage ----
using ItemFn = void*(__thiscall*)(void*, int, int);        // 0xAD05D0 item at (bag, slot)
using SlotsFn = int(__thiscall*)(void*, int);              // 0xACFF10 slot count of a bag
using HasBagFn = int(__thiscall*)(void*, int);             // 0xACFD60
const ItemFn ItemAt = reinterpret_cast<ItemFn>(0x00AD05D0);
const SlotsFn SlotCount = reinterpret_cast<SlotsFn>(0x00ACFF10);

using FirstEmptyFn = int(__thiscall*)(void*, int);
using FindFn = void*(__thiscall*)(void*, int, int*, int*);
FirstEmptyFn originalFirstEmpty = reinterpret_cast<FirstEmptyFn>(0x008A4160);
FindFn originalFind = reinterpret_cast<FindFn>(0x008A41A0);

int __fastcall FirstEmpty(void* storage, void*, int bag) {
    return BigBagPolicy::FirstEmpty(SlotCount(storage, bag), [&](int slot) { return ItemAt(storage, bag, slot); });
}

void* __fastcall Find(void* storage, void*, int id, int* bag, int* slot) {
    return BigBagPolicy::Find([&](int b) { return SlotCount(storage, b); },
        [&](int b, int s) { return ItemAt(storage, b, s); },
        [&](void* item) { return At<int>(item, 0x0C) == id; }, bag, slot);
}

// ---- bag contents reply ----
constexpr unsigned ReceiveAt = 0x004154F1;                 // lea ecx, [esp+0xA4]
unsigned receiveDone = 0x004155E4;                         // after the item loop, ebp pushed
unsigned receiveRefused = 0x00415548;                      // the handler's return after a refusal
constexpr unsigned char receiveBytes[7] = {0x8D, 0x8C, 0x24, 0xA4, 0x00, 0x00, 0x00};
constexpr unsigned MaxRecords = 255, RecordSize = 61, HeaderSize = 6;   // the count is one byte

bool Flag(int id) {
    return reinterpret_cast<bool(__thiscall*)(void*, int)>(0x00B85340)(Global(0x00D83918), id);
}

// Returns 0 when the server refused the request.
int __cdecl Receive(void* reader, void* connection, unsigned char* header) {
    unsigned char packet[HeaderSize + MaxRecords * RecordSize];
    std::memset(packet, 0, sizeof packet);
    // The reader takes the length first, then the destination.
    reinterpret_cast<int(__thiscall*)(void*, int, void*)>(0x00AA56C0)(reader, static_cast<int>(sizeof packet), packet);
    std::memcpy(header, packet, HeaderSize);               // the rest of the handler reads the bag number
    if (packet[0]) {
        if (!Flag(0xA2)) reinterpret_cast<void(__thiscall*)(void*, int, int)>(0x0086FEF0)(connection, 0xD102, packet[0]);
        return 0;
    }
    for (unsigned i = 0; i < packet[5]; ++i) {
        void* item = reinterpret_cast<void*(__thiscall*)(void*, void*, void*, int)>(0x008A6C30)(
            Global(0x00D3B07C), packet + HeaderSize + i * RecordSize, Global(0x00D3FFC0), 1);
        if (!Flag(0x98) || !item) continue;
        if (reinterpret_cast<int(__thiscall*)(void*, int)>(0x00ACCE90)(item, 0) != 0x82) continue;
        if (void* player = Global(0x00D3FFC0))
            reinterpret_cast<void(__thiscall*)(void*, void*, int)>(0x008C09A0)(At<void*>(player, 0x5B4), item, 1);
    }
    return 1;
}

__declspec(naked) void ReceiveStub() {
    __asm {
        lea ecx, [esp + 0xA4]
        mov eax, dword ptr [esp + 0x7E0]
        push ecx
        push esi
        push eax
        call Receive
        add esp, 12
        test eax, eax
        jz refused
        push ebp
        jmp dword ptr [receiveDone]
    refused:
        jmp dword ptr [receiveRefused]
    }
}

// ---- the default bag ----
// "push 30; push 1" in the player storage constructor and reset.
constexpr unsigned DefaultBagSites[] = {0x00B0CD74, 0x00B0D4AC};
constexpr unsigned char defaultBagBytes[] = {0x6A, 0x1E, 0x6A, 0x01};

// ---- the bigger bag windows ----
constexpr unsigned WindowSize = 0x11C, StockControls = 0x39;
constexpr unsigned PathImmediate = 0x00688287, CountImmediate = 0x006882C7, StockPath = 0x00C48E10;
// One layout per size; the name has the stock file's length because the constructor passes it as a constant.
char path[] = "\\bitmaps\\interface4\\UI\\ItemInventory_Bag00.ui";
static_assert(sizeof path - 1 == 0x2D, "layout path length");
constexpr unsigned SizeDigits = sizeof path - 1 - 5;        // the "00" before ".ui"

using CreateFn = void(__thiscall*)(void*);
using DestroyFn = void(__thiscall*)(void*);
using ResizeFn = void(__thiscall*)(void*, int, int, int, int);
using SelectFn = void(__thiscall*)(void*, int);
CreateFn originalCreate = reinterpret_cast<CreateFn>(0x00689CE0);
DestroyFn originalDestroy = reinterpret_cast<DestroyFn>(0x00689C50);
ResizeFn originalResize = reinterpret_cast<ResizeFn>(0x00689E70);
SelectFn originalSelect = reinterpret_cast<SelectFn>(0x0068AF40);
using HitFn = bool(__thiscall*)(void*);
HitFn originalHit = reinterpret_cast<HitFn>(0x00689FA0);      // is the mouse over the bag window
struct BigWindow {
    void* window;
    int height;                                             // from our layout
};
BigWindow windows[BigBagPolicy::BigSizes]{};

BigWindow* ForSlots(int slots) {
    const int index = BigBagPolicy::SizeIndex(slots);
    return index < 0 || !windows[index].window ? nullptr : &windows[index];
}

// The manager gives every window its own, 30 slot sized, rectangle. Clicks outside a window's rectangle reach the
// world, so an item dropped on the lower rows would fall to the ground.
void KeepHeight() {
    for (const BigWindow& big : windows)
        if (big.window) At<int>(big.window, 0x48) = big.height;
}

// The bag tabs. Every bag window class has its own pictures for 6..30 slot bags and draws nothing for other sizes, so
// after the manager has drawn its window, a bigger bag's own item icon is drawn on its tab.
using DrawFn = void(__thiscall*)(void*);
DrawFn originalDraw = reinterpret_cast<DrawFn>(0x0068B160);   // bag window manager draw

// The gold frame of the selected tab, as the stock window draws it: the tab control's state image 2.
void DrawSelected(void* window, void* control) {
    void* button = reinterpret_cast<void*(__cdecl*)(void*, int, unsigned, unsigned, int)>(0x00B8E66E)(
        control, 0, 0x00D165FC, 0x00D169F4, 0);               // dynamic_cast
    if (!button) return;
    void* image = reinterpret_cast<void*(__thiscall*)(void*, int)>(0x004ED460)(button, 2);
    if (image)
        reinterpret_cast<void(__thiscall*)(void*, void*, int, int, int)>(0x0056AD30)(
            window, image, At<int>(control, 0x10), At<int>(control, 0x14), 2);
}

// The manager starts on the 30 slot window and only changes it when a tab is selected, so a bigger bag that is
// already current (the default bag after login) needs its window picked here.
void PickWindow(void* manager) {
    void* player = Global(0x00D3FFC0);
    if (!player) return;
    void* storage = At<void*>(player, 0x5B4);
    const int bag = At<int>(storage, 0x148);
    if (reinterpret_cast<HasBagFn>(0x00ACFD60)(storage, bag))
        if (BigWindow* big = ForSlots(SlotCount(storage, bag))) At<void*>(manager, 0xFC) = big->window;
}

void __fastcall Draw(void* manager, void*) {
    PickWindow(manager);
    KeepHeight();
    originalDraw(manager);
    void* window = At<void*>(manager, 0xFC);
    void* player = Global(0x00D3FFC0);
    if (!window || !player) return;
    void* storage = At<void*>(player, 0x5B4);
    // Bags 2..4 are the items in slots 15..17 of bag 0; their tabs are these controls.
    const struct { int control, bag, slot; } tabs[] = {{4, 2, 15}, {5, 3, 16}, {0x32, 4, 17}};
    for (const auto& tab : tabs) {
        void* item = ItemAt(storage, 0, tab.slot);
        if (!item || BigBagPolicy::SizeIndex(SlotCount(storage, tab.bag)) < 0) continue;
        void* control = reinterpret_cast<void*(__thiscall*)(void*, int)>(0x0056AE30)(window, tab.control);
        if (!control) continue;
        reinterpret_cast<void(__thiscall*)(void*, void*, int, int)>(0x0068B9A0)(
            manager, item, At<int>(control, 0x10), At<int>(control, 0x14));
        if (At<int>(storage, 0x148) == tab.bag) DrawSelected(window, control);   // the icon covered it
    }
}

bool Write(unsigned address, const void* bytes, unsigned size) {
    DWORD protection = 0;
    if (!VirtualProtect(Pointer(address), size, PAGE_EXECUTE_READWRITE, &protection)) return false;
    std::memcpy(Pointer(address), bytes, size);
    VirtualProtect(Pointer(address), size, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), Pointer(address), size);
    return true;
}

void DeleteWindow(void* window) {
    (*reinterpret_cast<void(__thiscall***)(void*, int)>(window))[1](window, 1);
}

// The 30 slot constructor with our layout path and control count, then the slots past 30.
void* MakeWindow(void* manager, int size) {
    path[SizeDigits] = static_cast<char>('0' + size / 10);
    path[SizeDigits + 1] = static_cast<char>('0' + size % 10);
    // A missing layout would leave a window without controls, so do not build one.
    if (GetFileAttributesA(path + 1) == INVALID_FILE_ATTRIBUTES) return nullptr;
    void* memory = reinterpret_cast<void*(__cdecl*)(unsigned)>(0x00B8BACF)(WindowSize);
    if (!memory) return nullptr;
    const unsigned total = StockControls + size - BigBagPolicy::StockSlots;
    const char* ours = path;
    const unsigned char count = static_cast<unsigned char>(total), stockCount = StockControls;
    const unsigned stock = StockPath;
    if (!Write(PathImmediate, &ours, 4) || !Write(CountImmediate, &count, 1)) return nullptr;
    void* window = reinterpret_cast<void*(__thiscall*)(void*, void*, int, int, int, int)>(0x006881D0)(
        memory, manager, At<int>(manager, 0x3C), At<int>(manager, 0x40), At<int>(manager, 0x44), At<int>(manager, 0x48));
    Write(PathImmediate, &stock, 4);
    Write(CountImmediate, &stockCount, 1);

    void** controls = At<void**>(window, 0xD4);
    void** end = At<void**>(window, 0xD8);
    void* slots = static_cast<unsigned char*>(window) + 0x100;    // vector: begin +4, end +8
    if (!controls || end - controls != static_cast<int>(total) ||
        At<void**>(slots, 8) - At<void**>(slots, 4) != BigBagPolicy::StockSlots) {
        DeleteWindow(window);
        return nullptr;
    }
    for (unsigned i = StockControls; i < total; ++i) {
        void* control = controls[i];
        reinterpret_cast<void(__thiscall*)(void*, void*, unsigned, void**)>(0x004F08A0)(
            slots, At<void*>(slots, 8), 1, &control);
    }
    return window;
}

void __fastcall Create(void* manager, void*) {
    originalCreate(manager);
    for (int i = 0; i < BigBagPolicy::BigSizes; ++i) {
        void* window = MakeWindow(manager, BigBagPolicy::SizeAt(i));
        windows[i] = {window, window ? At<int>(window, 0x48) : 0};    // the layout loader set the height
    }
}

void __fastcall Destroy(void* manager, void*) {
    for (BigWindow& big : windows) {
        if (big.window) DeleteWindow(big.window);
        big = {};
    }
    originalDestroy(manager);
}

void __fastcall Resize(void* manager, void*, int a, int b, int c, int d) {
    originalResize(manager, a, b, c, d);
    for (const BigWindow& big : windows)
        if (big.window)
            (*reinterpret_cast<void(__thiscall***)(void*, int, int, int, int)>(big.window))[0x58 / 4](
                big.window, At<int>(manager, 0x3C), At<int>(manager, 0x40), At<int>(manager, 0x44), big.height);
}

bool __fastcall Hit(void* manager, void*) {
    KeepHeight();
    return originalHit(manager);
}

void __fastcall Select(void* manager, void*, int bag) {
    originalSelect(manager, bag);                       // leaves the current window unchanged for over 30
    void* player = Global(0x00D3FFC0);
    if (!player) return;
    void* storage = At<void*>(player, 0x5B4);
    if (reinterpret_cast<HasBagFn>(0x00ACFD60)(storage, bag))
        if (BigWindow* big = ForSlots(SlotCount(storage, bag))) At<void*>(manager, 0xFC) = big->window;
    KeepHeight();
}

bool Same(unsigned address, const unsigned char* bytes, unsigned size) {
    return std::memcmp(Pointer(address), bytes, size) == 0;
}

bool Matches() noexcept {
    __try {
        const unsigned char firstEmpty[] = {0x53,0x8B,0x5C,0x24,0x08,0x56,0x57,0x8B,0xF9,0x33,0xF6};
        const unsigned char find[] = {0x53,0x55,0x8B,0x6C,0x24,0x0C,0x56,0x57,0x8B,0xD9,0x33,0xFF};
        const unsigned char create[] = {0x6A,0xFF,0x68,0xB7,0x2B,0xBF,0x00};
        const unsigned char destroy[] = {0x56,0x8B,0xF1,0x8B,0x8E,0xE8,0x00,0x00,0x00};
        const unsigned char resize[] = {0x8B,0x54,0x24,0x0C,0x8B,0x44,0x24,0x04,0x56,0x57};
        const unsigned char draw[] = {0x83,0xEC,0x08,0x56,0x8B,0xF1,0x8B,0x8E,0xFC,0x00,0x00,0x00};
        const unsigned char drawItem[] = {0x83,0xEC,0x10,0x53,0x56,0x8B,0x74,0x24,0x1C};
        const unsigned char hit[] = {0x56,0x8B,0xF1,0x8B,0x8E,0x58,0x01,0x00,0x00};
        const unsigned char select[] = {0xA1,0xC0,0xFF,0xD3,0x00,0x56,0x57};
        const unsigned char pathPush[] = {0x6A,0x2D,0x68,0x10,0x8E,0xC4,0x00};
        const unsigned char countCheck[] = {0x83,0xF8,0x39};
        return Same(ReceiveAt, receiveBytes, sizeof receiveBytes) && Same(0x008A4160, firstEmpty, sizeof firstEmpty) &&
            Same(0x008A41A0, find, sizeof find) && Same(0x00689CE0, create, sizeof create) &&
            Same(0x00689C50, destroy, sizeof destroy) && Same(0x00689E70, resize, sizeof resize) &&
            Same(0x0068AF40, select, sizeof select) &&
            Same(0x00689FA0, hit, sizeof hit) &&
            Same(0x0068B160, draw, sizeof draw) &&
            Same(0x0068B9A0, drawItem, sizeof drawItem) && Same(0x00688284, pathPush, sizeof pathPush) &&
            Same(0x006882C5, countCheck, sizeof countCheck) &&
            Same(DefaultBagSites[0], defaultBagBytes, sizeof defaultBagBytes) &&
            Same(DefaultBagSites[1], defaultBagBytes, sizeof defaultBagBytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

template<class Fn> LONG Detour(Fn& original, void* replacement) {
    return DetourAttach(reinterpret_cast<PVOID*>(&original), replacement);
}
}  // namespace

LONG Attach() {
    if (!Matches()) return NO_ERROR;
    LONG result = Detour(originalFirstEmpty, reinterpret_cast<void*>(FirstEmpty));
    if (result == NO_ERROR) result = Detour(originalFind, reinterpret_cast<void*>(Find));
    if (result == NO_ERROR) result = Detour(originalCreate, reinterpret_cast<void*>(Create));
    if (result == NO_ERROR) result = Detour(originalDestroy, reinterpret_cast<void*>(Destroy));
    if (result == NO_ERROR) result = Detour(originalResize, reinterpret_cast<void*>(Resize));
    if (result == NO_ERROR) result = Detour(originalSelect, reinterpret_cast<void*>(Select));
    if (result == NO_ERROR) result = Detour(originalHit, reinterpret_cast<void*>(Hit));
    if (result == NO_ERROR) result = Detour(originalDraw, reinterpret_cast<void*>(Draw));
    if (result != NO_ERROR) return result;
    unsigned char jump[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const unsigned relative = reinterpret_cast<unsigned>(&ReceiveStub) - (ReceiveAt + 5);
    std::memcpy(jump + 1, &relative, 4);
    if (!Write(ReceiveAt, jump, sizeof jump)) return ERROR_ACCESS_DENIED;
    const unsigned char size = BigBagPolicy::BigSlots;
    for (unsigned site : DefaultBagSites)
        if (!Write(site + 1, &size, 1)) return ERROR_ACCESS_DENIED;
    return NO_ERROR;
}
}  // namespace BigBag
