#include "LoadingScreen.h"

#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace LoadingScreen {
namespace {

// CUILoading's draw virtual (vtable 0xC6A5FC + 0x48; thiscall, no arguments, plain ret).
using DrawFn = void(__fastcall*)(void*, void*);
DrawFn originalDraw = reinterpret_cast<DrawFn>(0x880FB0);

IDirect3DDevice9* device = nullptr;
void (*log)(const char*) = nullptr;

constexpr int kBackdrop = 0, kFigure = 1, kObsidian = 2, kCount = 3;
constexpr const wchar_t* kFiles[kCount] = {L"backdrop.png", L"figure.png", L"obsidian.png"};
wchar_t folder[MAX_PATH]{};
IDirect3DDevice9* owner = nullptr;  // the device the textures belong to
IDirect3DTexture9* textures[kCount]{};
bool failed = false;
UINT loggedWidth = 0, loggedHeight = 0;

bool Prepare(IDirect3DDevice9* target) {
    if (owner == target) return !failed;
    Release();
    owner = target;
    failed = (!folder[0] && !ScreenArt::Folder(L"loadingscreen", folder)) ||
             !ScreenArt::LoadTextures(target, folder, kFiles, textures, kCount);
    if (failed && log) log("Loading screen: the pictures in bitmaps\\interface4\\loadingscreen could not be loaded; the client's own one is used.");
    return !failed;
}

void Quad(IDirect3DDevice9* target, IDirect3DTexture9* texture, const Box& box, D3DCOLOR top, D3DCOLOR bottom,
          float u0 = 0, float u1 = 1) {
    ScreenArt::Quad(target, texture, box, {u0, 0, u1, 1}, {top, top, bottom, bottom});
}

Box Whole(const Box& box) {  // whole pixels, so the bar's edges stay sharp
    const float left = std::round(box.x), top = std::round(box.y);
    return {left, top, std::round(box.x + box.width) - left, (std::max)(3.0f, std::round(box.height))};
}

void __fastcall DrawLoading(void* window, void* edx) {
    originalDraw(window, edx);
    std::fenv_t floats{};
    const bool saved = std::fegetenv(&floats) == 0;
    // 0xD62298: the progress in percent, as 0x8810D4 uses it for the length of the bar.
    if (device) Draw(device, *reinterpret_cast<const int*>(0xD62298));
    if (saved) std::fesetenv(&floats);
}

bool Matches() noexcept {
    constexpr unsigned char draw[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x38, 0x53, 0x55, 0x56, 0x57,
                                      0x8B, 0xF9, 0x8B, 0x47, 0x5C};
    __try {
        return !std::memcmp(reinterpret_cast<void*>(0x880FB0), draw, sizeof draw) &&
               *reinterpret_cast<const DWORD*>(0xC6A5FC + 0x48) == 0x880FB0;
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

bool Draw(IDirect3DDevice9* target, int percent) {
    if (!target || !Prepare(target)) return false;
    IDirect3DSurface9* surface = nullptr;
    if (FAILED(target->GetRenderTarget(0, &surface)) || !surface) return false;
    D3DSURFACE_DESC size{};
    const bool read = SUCCEEDED(surface->GetDesc(&size));
    surface->Release();
    if (!read || !size.Width || !size.Height) return false;

    IDirect3DStateBlock9* state = nullptr;
    if (FAILED(target->CreateStateBlock(D3DSBT_ALL, &state)) || !state) return false;
    ScreenArt::SetStates(target, size.Width, size.Height);
    const Layout layout = Arrange(static_cast<float>(size.Width), static_cast<float>(size.Height));
    constexpr D3DCOLOR white = 0xFFFFFFFF;
    constexpr float edge = kSide / 1920;
    Quad(target, textures[kBackdrop], layout.backdrop[0], white, white, 0, edge);
    Quad(target, textures[kBackdrop], layout.backdrop[1], white, white, edge, 1 - edge);
    Quad(target, textures[kBackdrop], layout.backdrop[2], white, white, 1 - edge, 1);
    Quad(target, textures[kFigure], layout.figure, white, white);
    Quad(target, textures[kObsidian], layout.obsidian, white, white);

    // The website's colours: --line-2 border, --panel-2 track, --accent to --red to --red-dark fill.
    const Box bar = Whole(layout.bar);
    const Box inside{bar.x + 1, bar.y + 1, bar.width - 2, bar.height - 2};
    const float length = std::round(inside.width * static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f);
    const float upper = std::ceil(inside.height * 0.45f);
    Quad(target, nullptr, bar, 0xFF4A3D45, 0xFF4A3D45);
    Quad(target, nullptr, inside, 0xFF1C181D, 0xFF1C181D);
    if (length > 0) {
        Quad(target, nullptr, {inside.x, inside.y, length, upper}, 0xFFFF4D60, 0xFFD0142F);
        if (inside.height > upper)
            Quad(target, nullptr, {inside.x, inside.y + upper, length, inside.height - upper}, 0xFFD0142F, 0xFFA80D24);
    }
    state->Apply();
    state->Release();

    if (log && (loggedWidth != size.Width || loggedHeight != size.Height)) {
        loggedWidth = size.Width;
        loggedHeight = size.Height;
        char line[96];
        sprintf_s(line, "Loading screen: drawn at %ux%u.", size.Width, size.Height);
        log(line);
    }
    return true;
}

LONG Attach() {
    if (!Matches()) return NO_ERROR;  // another client build: left alone
    return DetourAttach(reinterpret_cast<PVOID*>(&originalDraw), reinterpret_cast<PVOID>(DrawLoading));
}

void SetFolder(const wchar_t* path) { wcscpy_s(folder, path); }
void SetDevice(IDirect3DDevice9* current) { device = current; }
void SetLogger(void (*logger)(const char*)) { log = logger; }

}  // namespace LoadingScreen
