#include "LoginScreens.h"

#include <cfenv>
#include <cstring>
#include "../ScreenArt/ScreenArt.h"

namespace LoginScreens {
namespace {

using ScreenArt::Box;

// Constructors (thiscall, five arguments), which load the layout and place the text boxes from it.
using CreateFn = void*(__fastcall*)(void*, void*, void*, int, int, int, int);
CreateFn originalLogin = reinterpret_cast<CreateFn>(0x882970);   // CUILogin, vtable 0xC6A8DC
CreateFn originalServer = reinterpret_cast<CreateFn>(0x88C5A0);  // CUISelectServer2, vtable 0xC6B144 (client switch 0x5E)
// Loads a layout file into a window (thiscall, ret 4), false when it cannot be read.
using LoadFn = int(__fastcall*)(void*, void*, const char*);
LoadFn originalLoad = reinterpret_cast<LoadFn>(0x56CB80);
// Draws (vtable + 0x48; thiscall, no arguments). 0x5C7E00 is shared by many windows.
using DrawFn = void(__fastcall*)(void*, void*);
DrawFn originalLoginDraw = reinterpret_cast<DrawFn>(0x883010);
DrawFn originalPlainDraw = reinterpret_cast<DrawFn>(0x5C7E00);

IDirect3DDevice9* device = nullptr;
void (*log)(const char*) = nullptr;

constexpr int kLogin = 0, kServer = 1, kButtons = 2, kCount = 3;
constexpr const wchar_t* kFiles[kCount] = {L"login.png", L"server.png", L"buttons.png"};
wchar_t folder[MAX_PATH]{};
IDirect3DDevice9* owner = nullptr;
IDirect3DTexture9* textures[kCount]{};
bool failed = false;

const void* loginWindow = nullptr;   // the windows that were given our layout
const void* serverWindow = nullptr;
const wchar_t* wanted = nullptr;     // the layout for the window under construction
bool given = false;

template <class T> T At(const void* object, size_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(object) + offset);
}

// Controls of the window's second group in file order: vector at +0xD4.
const void* Control(const void* window, int index) {
    const auto* const first = At<void* const*>(window, 0xD4);
    const auto* const last = At<void* const*>(window, 0xD8);
    return first && index < last - first ? first[index] : nullptr;
}

constexpr float kSheetWidth = 540, kSheetHeight = 220;  // buttons.png: normal, under the mouse, pressed; 180 x 50 each

void Sprite(IDirect3DDevice9* target, float x, float y, float width, float height, float left, float top) {
    ScreenArt::Quad(target, textures[kButtons], {x, y, width, height},
                    {left / kSheetWidth, top / kSheetHeight, (left + width) / kSheetWidth, (top + height) / kSheetHeight}, {});
}

void Button(IDirect3DDevice9* target, const void* control, int row) {
    if (!control || !At<bool>(control, 0x30)) return;
    // As the client's own button draw does (0x4ED550): +0x50 pressed, +0x52 under the mouse, +0x53 kept lit.
    const int state = At<bool>(control, 0x53) && !At<bool>(control, 0x52) ? 1
                      : At<bool>(control, 0x50) ? 2 : At<bool>(control, 0x52) ? 1 : 0;
    Sprite(target, static_cast<float>(At<int>(control, 0x10)), static_cast<float>(At<int>(control, 0x14)),
           static_cast<float>(At<int>(control, 0x18)), static_cast<float>(At<int>(control, 0x1C)), state * 180.0f, row * 50.0f);
}

void Fill(IDirect3DDevice9* target, float x, float y, float width, float height, D3DCOLOR left, D3DCOLOR right) {
    ScreenArt::Quad(target, nullptr, {x, y, width, height}, {}, {left, right, left, right});
}

void Frame(IDirect3DDevice9* target, float x, float y, float width, float height, D3DCOLOR left, D3DCOLOR right) {
    Fill(target, x, y, width, 1, left, right);
    Fill(target, x, y + height - 1, width, 1, left, right);
    Fill(target, x, y, 1, height, left, left);
    Fill(target, x + width - 1, y, 1, height, right, right);
}

class Scene {  // our states while it lives, the client's again afterwards
public:
    explicit Scene(IDirect3DDevice9* target) {
        IDirect3DSurface9* surface = nullptr;
        if (FAILED(target->GetRenderTarget(0, &surface)) || !surface) return;
        D3DSURFACE_DESC size{};
        const bool read = SUCCEEDED(surface->GetDesc(&size));
        surface->Release();
        if (!read || !size.Width || !size.Height || FAILED(target->CreateStateBlock(D3DSBT_ALL, &state_))) { state_ = nullptr; return; }
        ScreenArt::SetStates(target, size.Width, size.Height);
    }
    ~Scene() { if (state_) { state_->Apply(); state_->Release(); } }
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    explicit operator bool() const { return state_ != nullptr; }
private:
    IDirect3DStateBlock9* state_ = nullptr;
};

void Picture(IDirect3DDevice9* target, const void* window, int texture) {
    ScreenArt::Quad(target, textures[texture], {static_cast<float>(At<int>(window, 0x3C)), static_cast<float>(At<int>(window, 0x40)),
                                                1024, 768}, {0, 0, 1, 1}, {});
}

bool Exists(const wchar_t* name) {
    wchar_t path[MAX_PATH]{};
    return !wcsncpy_s(path, folder, _TRUNCATE) && !wcsncat_s(path, name, _TRUNCATE) &&
           GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// Runs a constructor with our layout, but only when every picture is loaded: otherwise the client's own screen stays whole.
void* Create(CreateFn original, const wchar_t* layout, const void*& ours, void* self, void* a, int b, int c, int d, int e) {
    ours = nullptr;
    given = false;
    wanted = device && Prepare(device) && Exists(layout) ? layout : nullptr;
    void* const window = original(self, nullptr, a, b, c, d, e);
    wanted = nullptr;
    if (given) ours = window;
    if (log) log(given ? "Login screens: our picture is used." : "Login screens: files missing or not ready; the client's own screen is used.");
    return window;
}

void* __fastcall CreateLogin(void* self, void*, void* a, int b, int c, int d, int e) {
    return Create(originalLogin, L"login.ui", loginWindow, self, a, b, c, d, e);
}

void* __fastcall CreateServer(void* self, void*, void* a, int b, int c, int d, int e) {
    return Create(originalServer, L"server.ui", serverWindow, self, a, b, c, d, e);
}

int __fastcall Load(void* window, void* edx, const char* path) {
    if (wanted) {
        const wchar_t* const layout = wanted;
        wanted = nullptr;
        wchar_t wide[MAX_PATH]{};
        char ours[MAX_PATH]{};
        BOOL lossy = FALSE;
        if (!wcsncpy_s(wide, folder, _TRUNCATE) && !wcsncat_s(wide, layout, _TRUNCATE) &&
            WideCharToMultiByte(CP_ACP, 0, wide, -1, ours, MAX_PATH, nullptr, &lossy) && !lossy &&
            (originalLoad(window, edx, ours) & 0xFF)) {
            given = true;
            return 1;
        }
    }
    return originalLoad(window, edx, path);
}

template <class Draw> void Guarded(Draw draw) {
    std::fenv_t floats{};
    const bool saved = std::fegetenv(&floats) == 0;
    draw();
    if (saved) std::fesetenv(&floats);
}

void __fastcall LoginDraw(void* window, void* edx) {
    if (window == loginWindow && device) Guarded([&] { DrawLogin(device, window); });
    originalLoginDraw(window, edx);
}

void __fastcall PlainDraw(void* window, void* edx) {
    if (window && window == serverWindow && device && At<DWORD>(window, 0) == 0xC6B144) Guarded([&] { DrawServer(device, window); });
    originalPlainDraw(window, edx);
}

bool Matches() noexcept {
    constexpr unsigned char login[] = {0x6A, 0xFF, 0x68, 0xCB, 0x91, 0xC0, 0x00};
    constexpr unsigned char server[] = {0x6A, 0xFF, 0x68, 0xDE, 0x98, 0xC0, 0x00};
    constexpr unsigned char load[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF, 0x68, 0x83, 0x71, 0xBE, 0x00};
    constexpr unsigned char loginDraw[] = {0x6A, 0xFF, 0x68, 0x58, 0x92, 0xC0, 0x00};
    constexpr unsigned char plainDraw[] = {0x56, 0x8B, 0xF1, 0x8B, 0x86, 0xC8, 0x00, 0x00, 0x00, 0x57, 0x8B, 0xBE, 0xC4, 0x00, 0x00, 0x00};
    __try {
        return !std::memcmp(reinterpret_cast<void*>(0x882970), login, sizeof login) &&
               !std::memcmp(reinterpret_cast<void*>(0x88C5A0), server, sizeof server) &&
               !std::memcmp(reinterpret_cast<void*>(0x56CB80), load, sizeof load) &&
               !std::memcmp(reinterpret_cast<void*>(0x883010), loginDraw, sizeof loginDraw) &&
               !std::memcmp(reinterpret_cast<void*>(0x5C7E00), plainDraw, sizeof plainDraw) &&
               *reinterpret_cast<const DWORD*>(0xC6A8DC + 0x48) == 0x883010 &&
               *reinterpret_cast<const DWORD*>(0xC6B144 + 0x48) == 0x5C7E00;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

}  // namespace

void Release() {
    for (auto& texture : textures) {
        if (texture) texture->Release();
        texture = nullptr;
    }
    owner = nullptr;
    failed = false;
}

bool Prepare(IDirect3DDevice9* target) {
    if (owner == target) return !failed;
    Release();
    owner = target;
    failed = (!folder[0] && !ScreenArt::Folder(L"loginscreen", folder)) ||
             !ScreenArt::LoadTextures(target, folder, kFiles, textures, kCount);
    return !failed;
}

bool DrawLogin(IDirect3DDevice9* target, const void* window) {
    if (!target || !Prepare(target)) return false;
    const Scene scene(target);
    if (!scene) return false;
    Picture(target, window, kLogin);
    // In file order: save ID, login, quit, ID, password.
    if (const void* const check = Control(window, 0); check && At<bool>(check, 0x52))  // ticked, as 0x4EDD30 reads it
        Sprite(target, At<int>(check, 0x10) + 1.0f, At<int>(check, 0x14) + 1.0f, 16, 16, 0, 200);
    Button(target, Control(window, 1), 0);
    Button(target, Control(window, 2), 1);
    for (int i = 3; i <= 4; ++i) {
        const void* const box = Control(window, i);
        const void* const edit = box ? At<const void*>(box, 0x50) : nullptr;
        if (edit && GetFocus() == At<HWND>(edit, 0xC24) && GetFocus())  // the box being typed in (0x4EADB0)
            Frame(target, i == 3 ? At<int>(window, 0x3C) + 149.0f : At<int>(window, 0x3C) + 425.0f, At<int>(window, 0x40) + 620.0f,
                  264, 44, 0xFFFF4D60, 0xFFFF4D60);
    }
    return true;
}

bool DrawServer(IDirect3DDevice9* target, void* window) {
    if (!target || !Prepare(target)) return false;
    const Scene scene(target);
    if (!scene) return false;
    Picture(target, window, kServer);
    // In file order: start, back, server list.
    Button(target, Control(window, 0), 2);
    Button(target, Control(window, 1), 3);
    const void* const list = Control(window, 2);
    if (!list) return true;
    // List (0x4F0C90): rows on screen at +0xF0, servers at +0xDC, first shown +0x60, chosen +0x64, scrollbar +0x8C.
    const auto* const rows = At<void* const*>(list, 0xF0);
    const int shown = rows ? static_cast<int>(At<void* const*>(list, 0xF4) - rows) : 0;
    const auto* const servers = At<void* const*>(list, 0xDC);
    const int count = servers ? static_cast<int>(At<void* const*>(list, 0xE0) - servers) : 0;
    const int chosen = At<int>(list, 0x64), line = chosen - At<int>(list, 0x60);
    if (chosen >= 0 && chosen < count && line >= 0 && line < shown && rows[line]) {
        const float x = At<int>(rows[line], 0x10) + 7.0f, y = static_cast<float>(At<int>(rows[line], 0x14));
        const float width = At<int>(rows[line], 0x18) - 7.0f, height = static_cast<float>(At<int>(rows[line], 0x1C));
        Fill(target, x, y, width, height, 0x80680A18, 0x241D0307);  // red #d0142f at 50% to 14%, premultiplied
        Frame(target, x, y, width, height, 0xFFD0142F, 0xFFD0142F);
    }
    if (void* const scroll = const_cast<void*>(At<const void*>(list, 0x8C)))  // only when there is something to scroll
        static_cast<bool*>(scroll)[0x30] = count > shown;
    return true;
}

LONG Attach() {
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    LONG result = DetourAttach(reinterpret_cast<PVOID*>(&originalLogin), reinterpret_cast<PVOID>(CreateLogin));
    if (result == NO_ERROR) result = DetourAttach(reinterpret_cast<PVOID*>(&originalServer), reinterpret_cast<PVOID>(CreateServer));
    if (result == NO_ERROR) result = DetourAttach(reinterpret_cast<PVOID*>(&originalLoad), reinterpret_cast<PVOID>(Load));
    if (result == NO_ERROR) result = DetourAttach(reinterpret_cast<PVOID*>(&originalLoginDraw), reinterpret_cast<PVOID>(LoginDraw));
    if (result == NO_ERROR) result = DetourAttach(reinterpret_cast<PVOID*>(&originalPlainDraw), reinterpret_cast<PVOID>(PlainDraw));
    return result;
}

void SetFolder(const wchar_t* path) { wcscpy_s(folder, path); }
void SetDevice(IDirect3DDevice9* current) { device = current; }
void SetLogger(void (*logger)(const char*)) { log = logger; }

}  // namespace LoginScreens
