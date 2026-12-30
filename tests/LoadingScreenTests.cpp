// Draws the loading screen on a real Direct3D 9 device at many resolutions, checks the layout, the drawn pixels, the
// restored device state and a device reset, and saves each picture to bin\Tests\loading for a look.
#include "../src/LoadingScreen/LoadingScreen.h"
#include <gdiplus.h>
#include <cmath>
#include <cstdio>
#include <string>
using namespace LoadingScreen;
static int failures = 0;
static void Check(bool ok, const char* what, int w, int h) {
    if (!ok) { ++failures; std::printf("FAIL %dx%d: %s\n", w, h, what); }
}
static bool Near(DWORD a, DWORD b, int by) {
    for (int s = 0; s < 24; s += 8) if (std::abs(int(a >> s & 255) - int(b >> s & 255)) > by) return false;
    return true;
}
int main() {
    const int sizes[][2] = {{800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 1024}, {1366, 768}, {1440, 900},
                            {1600, 900}, {1680, 1050}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440},
                            {3440, 1440}, {3840, 2160}};
    CreateDirectoryW(L"bin\\Tests\\loading", nullptr);
    Gdiplus::GdiplusStartupInput input; ULONG_PTR token = 0; Gdiplus::GdiplusStartup(&token, &input, nullptr);
    CLSID png; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS p{}; p.Windowed = TRUE; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = window;
    p.BackBufferFormat = D3DFMT_X8R8G8B8; p.BackBufferWidth = 64; p.BackBufferHeight = 64;
    IDirect3DDevice9* device = nullptr;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED,
                                         &p, &device))) { std::puts("FAIL: no Direct3D device"); return 1; }
    SetFolder(L"bin\\Tests\\no such folder\\");
    device->BeginScene(); Check(!Draw(device, 50), "missing pictures leave the client's own screen", 0, 0); device->EndScene();
    Release();
    SetFolder(L"src\\LoadingScreen\\art\\");
    for (const auto& size : sizes) {
        const int w = size[0], h = size[1];
        const Layout a = Arrange(float(w), float(h));
        const float left = a.figure.x + 285 * a.unit, right = a.figure.x + 1640 * a.unit;
        Check(left >= 0 && right <= w, "slogan and character inside the screen", w, h);
        Check(std::fabs(a.figure.width / a.figure.height - 16.f / 9) < .001f, "figure not distorted", w, h);
        Check(a.backdrop[1].width > 0 && a.backdrop[0].width == a.backdrop[2].width &&
              std::fabs(a.backdrop[0].width - 520 * h / 1080.f) <= .5f, "banners not distorted", w, h);
        Check(a.obsidian.x >= 0 && a.obsidian.x + a.obsidian.width <= w && a.obsidian.y + a.obsidian.height < a.bar.y,
              "Obsidian logo above the bar", w, h);
        p.BackBufferWidth = w; p.BackBufferHeight = h;               // reset, as the client's resolution change does
        Check(SUCCEEDED(device->Reset(&p)), "device reset with our textures loaded", w, h);
        IDirect3DSurface9 *back = nullptr, *copy = nullptr;
        device->GetRenderTarget(0, &back);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR); device->SetRenderState(D3DRS_ZENABLE, TRUE);
        device->SetFVF(D3DFVF_XYZ);
        device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF00FF00, 1, 0);  // green: anything not covered shows
        device->BeginScene(); const bool drawn = Draw(device, 64); device->EndScene();
        Check(drawn, "drawn", w, h);
        DWORD blend = 0, z = 0, fvf = 0; device->GetRenderState(D3DRS_SRCBLEND, &blend); device->GetRenderState(D3DRS_ZENABLE, &z);
        device->GetFVF(&fvf);
        Check(blend == D3DBLEND_DESTCOLOR && z == TRUE && fvf == D3DFVF_XYZ, "device state restored", w, h);
        device->CreateOffscreenPlainSurface(w, h, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
        Check(SUCCEEDED(device->GetRenderTargetData(back, copy)), "read back", w, h);
        D3DLOCKED_RECT bits{}; copy->LockRect(&bits, nullptr, D3DLOCK_READONLY);
        const auto at = [&](int x, int y) { return reinterpret_cast<DWORD*>(static_cast<char*>(bits.pBits) + y * bits.Pitch)[x]; };
        int bare = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const DWORD c = at(x, y); if ((c >> 8 & 255) > 200 && (c & 255) < 60 && (c >> 16 & 255) < 60) ++bare; }
        Check(!bare, "no uncovered pixel", w, h);
        const int y = int(a.bar.y + a.bar.height / 2), x64 = int(a.bar.x + a.bar.width * .64f);
        Check(Near(at(x64 - 8, y), 0xD0142F, 24), "bar is red before 64%", w, h);
        Check(Near(at(x64 + 8, y), 0x1C181D, 6), "bar is empty after 64%", w, h);
        { Gdiplus::Bitmap image(w, h, bits.Pitch, PixelFormat32bppRGB, static_cast<BYTE*>(bits.pBits));
          image.Save((L"bin\\Tests\\loading\\" + std::to_wstring(w) + L"x" + std::to_wstring(h) + L".png").c_str(), &png); }
        copy->UnlockRect(); copy->Release(); back->Release();
    }
    for (int percent : {-5, 0, 100, 250}) { device->BeginScene(); Check(Draw(device, percent), "odd percent", percent, 0); device->EndScene(); }
    Release();
    Check(device->Release() == 0, "no leaked device reference", 0, 0);
    d3d->Release(); Gdiplus::GdiplusShutdown(token);
    std::printf(failures ? "%d checks failed\n" : "Loading screen tests passed\n", failures);
    return failures ? 1 : 0;
}
