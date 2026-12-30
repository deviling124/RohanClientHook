// Draws both screens on a real Direct3D 9 device over the window objects the client's own constructors built from our
// layouts (tests\data\loginscreens, made by tools\emulate_login_layouts.py), then runs the detours against stand-ins at
// the client's addresses: our layout used, and the client's own screen kept when a file is missing or does not load.
// Pictures go to bin\Tests\login.
#include "../src/LoginScreens/LoginScreens.h"
#include <objbase.h>
#include <algorithm>
#include <gdiplus.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } }
template <class T> static T& At(void* p, size_t o) { return *reinterpret_cast<T*>(static_cast<char*>(p) + o); }
static char clientSpace[0xA00000];  // this program is linked at the client's base, so its addresses fall in here
static char* arena;
static void* Load(const char* path) {
    FILE* f = nullptr; if (fopen_s(&f, path, "rb") || !f) return nullptr;
    DWORD head[2]{}; fread(head, 4, 2, f); std::memset(arena, 0, 0x100000);
    const size_t n = fread(arena, 1, 0x100000, f); fclose(f);
    return n == head[1] - 0x20000000 ? reinterpret_cast<void*>(head[0]) : nullptr;
}
static void* Control(void* window, int i) { return At<void**>(window, 0xD4)[i]; }
static IDirect3DDevice9* device; static CLSID png;
using Pixels = std::vector<DWORD>;
template <class F> static Pixels Shot(F draw, const wchar_t* name) {
    IDirect3DSurface9 *back = nullptr, *copy = nullptr; device->GetRenderTarget(0, &back);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR); device->SetRenderState(D3DRS_ZENABLE, TRUE); device->SetFVF(D3DFVF_XYZ);
    device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF00FF00, 1, 0);
    device->BeginScene(); Check(draw(), "drawn"); device->EndScene();
    DWORD a = 0, b = 0, c = 0; device->GetRenderState(D3DRS_SRCBLEND, &a); device->GetRenderState(D3DRS_ZENABLE, &b); device->GetFVF(&c);
    Check(a == D3DBLEND_DESTCOLOR && b == TRUE && c == D3DFVF_XYZ, "device state restored");
    device->CreateOffscreenPlainSurface(1024, 768, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    Check(SUCCEEDED(device->GetRenderTargetData(back, copy)), "read back");
    D3DLOCKED_RECT r{}; copy->LockRect(&r, nullptr, D3DLOCK_READONLY); Pixels p(1024 * 768);
    for (int y = 0; y < 768; ++y) std::memcpy(&p[y * 1024], static_cast<char*>(r.pBits) + y * r.Pitch, 4096);
    if (name) { Gdiplus::Bitmap image(1024, 768, r.Pitch, PixelFormat32bppRGB, static_cast<BYTE*>(r.pBits));
                image.Save((std::wstring(L"bin\\Tests\\login\\") + name).c_str(), &png); }
    copy->UnlockRect(); copy->Release(); back->Release(); return p;
}
// Largest colour difference between the drawing and a picture file inside a rectangle.
static int Differs(const Pixels& p, const wchar_t* file, int x0, int y0, int w, int h, int fromX, int fromY) {
    Gdiplus::Bitmap image(file); int worst = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        Gdiplus::Color c; image.GetPixel(fromX + x, fromY + y, &c); if (c.GetA() != 255) continue;
        const DWORD d = p[(y0 + y) * 1024 + x0 + x];
        for (int s = 0; s < 24; s += 8) worst = (std::max)(worst, std::abs(int(d >> s & 255) - int(c.GetValue() >> s & 255)));
    }
    return worst;
}
static bool Same(const Pixels& a, const Pixels& b, int x0, int y0, int w, int h) {
    for (int y = y0; y < y0 + h; ++y) if (std::memcmp(&a[y * 1024 + x0], &b[y * 1024 + x0], w * 4)) return false;
    return true;
}
// Stand-ins behind the client's own first bytes.
static std::string asked; static int loads; static bool refuse; static bool stockDrawn; static const char* stock = "stock.ui";
static int __fastcall FakeLoad(void*, void*, const char* path) { ++loads; asked += path; asked += '|'; return !(refuse && path != stock); }
static void* __fastcall FakeCreate(void* self, void*, void*, int, int, int, int) {
    reinterpret_cast<int(__fastcall*)(void*, void*, const char*)>(0x56CB80)(self, nullptr, stock); return self; }
static void __fastcall FakeDraw(void*, void*) { stockDrawn = true; }
static void Put(DWORD at, std::initializer_list<unsigned char> bytes, const void* to) {
    auto* p = reinterpret_cast<unsigned char*>(at); for (auto b : bytes) *p++ = b;
    *p++ = 0xE9; *reinterpret_cast<DWORD*>(p) = reinterpret_cast<DWORD>(to) - reinterpret_cast<DWORD>(p) - 4;
}
int main() {
    CreateDirectoryW(L"bin\\Tests\\login", nullptr);
    arena = static_cast<char*>(VirtualAlloc(reinterpret_cast<void*>(0x20000000), 0x100000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!arena) { std::puts("FAIL: address taken"); return 1; }
    Gdiplus::GdiplusStartupInput input; ULONG_PTR token = 0; Gdiplus::GdiplusStartup(&token, &input, nullptr);
    CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    HWND hwnd = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS p{}; p.Windowed = TRUE; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = hwnd;
    p.BackBufferFormat = D3DFMT_X8R8G8B8; p.BackBufferWidth = 1024; p.BackBufferHeight = 768;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, hwnd, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &p, &device))) {
        std::puts("FAIL: no Direct3D device"); return 1; }
    const wchar_t* const art = L"src\\LoginScreens\\art\\";
    LoginScreens::SetFolder(L"bin\\Tests\\none\\");
    void* window = Load("tests\\data\\loginscreens\\login.mem"); Check(window != nullptr, "login window data");
    device->BeginScene(); Check(!LoginScreens::DrawLogin(device, window), "missing pictures draw nothing"); device->EndScene();
    LoginScreens::Release(); LoginScreens::SetFolder(art);

    const auto login = [&] { return LoginScreens::DrawLogin(device, window); };
    const wchar_t *picture = L"src\\LoginScreens\\art\\login.png", *sprites = L"src\\LoginScreens\\art\\buttons.png";
    const Pixels plain = Shot(login, L"login.png");
    Check(Differs(plain, picture, 0, 0, 1024, 600, 0, 0) <= 1, "login picture is pixel for pixel");
    Check(Differs(plain, picture, 149, 676, 18, 20, 149, 676) <= 1, "box not ticked");
    Check(Differs(plain, sprites, 701, 620, 174, 44, 0, 0) <= 1, "login button, normal");
    Check(Differs(plain, sprites, 31, 704, 85, 33, 0, 50) <= 1, "quit button, normal");
    At<bool>(Control(window, 1), 0x52) = true; At<bool>(Control(window, 2), 0x50) = true; At<bool>(Control(window, 0), 0x52) = true;
    HWND field = CreateWindowW(L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    void* const edit = At<void*>(Control(window, 3), 0x50); At<HWND>(edit, 0xC24) = field;
    SetFocus(field); Check(GetFocus() == field, "focus set for the test");
    const Pixels lit = Shot(login, L"login-lit.png");
    Check(Differs(lit, sprites, 701, 620, 174, 44, 180, 0) <= 1, "login button, under the mouse");
    Check(Differs(lit, sprites, 31, 704, 85, 33, 360, 50) <= 1, "quit button, pressed");
    Check(Differs(lit, sprites, 151, 677, 16, 16, 0, 200) <= 1, "box ticked");
    Check(lit[640 * 1024 + 149] == 0xFFFF4D60 || (lit[640 * 1024 + 149] & 0xFFFFFF) == 0xFF4D60, "ID box marked while typing");
    Check(Same(plain, lit, 425, 620, 264, 44), "password box not marked");
    At<bool>(Control(window, 1), 0x30) = false;
    Check(Differs(Shot(login, nullptr), picture, 701, 620, 174, 44, 701, 620) <= 1, "hidden button not drawn");
    DestroyWindow(field);

    window = Load("tests\\data\\loginscreens\\server.mem"); Check(window != nullptr, "server window data");
    void* const list = Control(window, 2); void* fake[8]{};
    const auto server = [&] { return LoginScreens::DrawServer(device, window); };
    picture = L"src\\LoginScreens\\art\\server.png";
    const Pixels none = Shot(server, L"server-empty.png");
    Check(Differs(none, picture, 0, 0, 1024, 670, 0, 0) <= 1, "server picture is pixel for pixel");
    Check(Differs(none, sprites, 520, 681, 164, 43, 0, 100) <= 1 && Differs(none, sprites, 340, 681, 164, 43, 0, 150) <= 1, "start and back");
    Check(!At<bool>(At<void*>(list, 0x8C), 0x30), "no scrollbar without servers");
    At<void**>(list, 0xDC) = fake; At<void**>(list, 0xE0) = fake + 2; At<int>(list, 0x64) = 1;
    const Pixels two = Shot(server, L"server.png");
    Check((two[584 * 1024 + 300] & 0xFFFFFF) == 0xD0142F && (two[612 * 1024 + 300] & 0xFFFFFF) == 0xD0142F, "second row framed");
    Check(Same(none, two, 0, 0, 1024, 584) && Same(none, two, 0, 613, 1024, 155), "only the second row changes");
    At<void**>(list, 0xE0) = fake + 8; At<int>(list, 0x60) = 3;
    Check(Same(none, Shot(server, nullptr), 0, 0, 1024, 768), "chosen server scrolled out of sight is not marked");
    Check(At<bool>(At<void*>(list, 0x8C), 0x30), "scrollbar with more servers than rows");
    At<int>(list, 0x64) = -1; At<int>(list, 0x60) = 0; Check(Same(none, Shot(server, nullptr), 0, 0, 1024, 768), "nothing chosen");
    Check(SUCCEEDED(device->Reset(&p)) && Same(none, Shot(server, nullptr), 0, 0, 1024, 768), "same after a device reset");

    DWORD old = 0;
    const bool mapped = clientSpace <= reinterpret_cast<char*>(0x560000) && clientSpace + sizeof clientSpace >= reinterpret_cast<char*>(0xC70000) &&
                        VirtualProtect(reinterpret_cast<void*>(0x560000), 0x710000, PAGE_EXECUTE_READWRITE, &old);
    Check(mapped, "client addresses free for the stand-ins");
    if (mapped) {
        Check(LoginScreens::Attach() == NO_ERROR, "other client build: nothing attached");
        Put(0x882970, {0x6A, 0xFF, 0x68, 0xCB, 0x91, 0xC0, 0x00, 0x83, 0xC4, 0x08}, reinterpret_cast<void*>(&FakeCreate));
        Put(0x88C5A0, {0x6A, 0xFF, 0x68, 0xDE, 0x98, 0xC0, 0x00, 0x83, 0xC4, 0x08}, reinterpret_cast<void*>(&FakeCreate));
        Put(0x56CB80, {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF, 0x68, 0x83, 0x71, 0xBE, 0x00, 0x8B, 0xE5, 0x5D}, reinterpret_cast<void*>(&FakeLoad));
        Put(0x883010, {0x6A, 0xFF, 0x68, 0x58, 0x92, 0xC0, 0x00, 0x83, 0xC4, 0x08}, reinterpret_cast<void*>(&FakeDraw));
        Put(0x5C7E00, {0x56, 0x8B, 0xF1, 0x8B, 0x86, 0xC8, 0, 0, 0, 0x57, 0x8B, 0xBE, 0xC4, 0, 0, 0, 0x5F, 0x5E}, reinterpret_cast<void*>(&FakeDraw));
        *reinterpret_cast<DWORD*>(0xC6A8DC + 0x48) = 0x883010; *reinterpret_cast<DWORD*>(0xC6B144 + 0x48) = 0x5C7E00;
        DetourTransactionBegin(); DetourUpdateThread(GetCurrentThread());
        Check(LoginScreens::Attach() == NO_ERROR && DetourTransactionCommit() == NO_ERROR, "attached");
        using CreateFn = void*(__fastcall*)(void*, void*, void*, int, int, int, int); using DrawFn = void(__fastcall*)(void*, void*);
        const auto create = [&](DWORD at) { asked.clear(); loads = 0; reinterpret_cast<CreateFn>(at)(window, nullptr, nullptr, 0, 0, 0, 0); };
        const auto draw = [&](DWORD at) { return Shot([&] { stockDrawn = false; reinterpret_cast<DrawFn>(at)(window, nullptr); return stockDrawn; }, nullptr); };
        const auto bare = [](const Pixels& s) { return (s[1000] & 0xFFFFFF) == 0x00FF00; };
        LoginScreens::Release();
        create(0x88C5A0); Check(loads == 1 && asked == "stock.ui|", "no device yet: the client's own screen");
        LoginScreens::SetDevice(device);
        create(0x88C5A0); Check(loads == 1 && asked == "src\\LoginScreens\\art\\server.ui|", "server window gets our layout");
        At<DWORD>(window, 0) = 0xC6B144; Check(!bare(draw(0x5C7E00)), "server picture drawn under the client's");
        At<DWORD>(window, 0) = 0x1234; Check(bare(draw(0x5C7E00)), "other windows with the shared draw left alone");
        At<DWORD>(window, 0) = 0xC6B144; refuse = true; create(0x88C5A0); refuse = false;
        Check(loads == 2 && asked == "src\\LoginScreens\\art\\server.ui|stock.ui|" && bare(draw(0x5C7E00)), "our layout refused: the client's own screen");
        LoginScreens::Release(); LoginScreens::SetFolder(L"bin\\Tests\\none\\"); create(0x88C5A0);
        Check(loads == 1 && asked == "stock.ui|" && bare(draw(0x5C7E00)), "files missing: the client's own screen");
        LoginScreens::Release(); LoginScreens::SetFolder(art);
        window = Load("tests\\data\\loginscreens\\login.mem"); create(0x882970);
        Check(loads == 1 && asked == "src\\LoginScreens\\art\\login.ui|" && !bare(draw(0x883010)), "login window gets our layout and picture");
        reinterpret_cast<int(__fastcall*)(void*, void*, const char*)>(0x56CB80)(window, nullptr, stock);
        Check(asked == "src\\LoginScreens\\art\\login.ui|stock.ui|", "later layouts are left alone");
    }
    LoginScreens::Release(); Check(device->Release() == 0, "no leaked device reference");
    d3d->Release(); Gdiplus::GdiplusShutdown(token);
    std::printf(failures ? "%d checks failed\n" : "Login screens tests passed\n", failures);
    return failures ? 1 : 0;
}
