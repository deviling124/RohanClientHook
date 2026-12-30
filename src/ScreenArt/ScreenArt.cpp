#include "ScreenArt.h"

#include <objbase.h>
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <gdiplus.h>

namespace ScreenArt {
namespace {

struct Vertex { float x, y, z, rhw; D3DCOLOR color; float u, v; };
constexpr DWORD kFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

// Decodes one PNG file to a texture with premultiplied alpha. Managed, so it survives a device reset.
IDirect3DTexture9* LoadTexture(IDirect3DDevice9* target, const wchar_t* path) {
    IDirect3DTexture9* texture = nullptr;
    {
        Gdiplus::Bitmap image(path);
        const UINT width = image.GetWidth(), height = image.GetHeight();
        Gdiplus::Rect all(0, 0, static_cast<int>(width), static_cast<int>(height));
        Gdiplus::BitmapData pixels{};
        if (image.GetLastStatus() == Gdiplus::Ok && width && height &&
            image.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &pixels) == Gdiplus::Ok) {
            D3DLOCKED_RECT locked{};
            if (SUCCEEDED(target->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr)) &&
                SUCCEEDED(texture->LockRect(0, &locked, nullptr, 0))) {
                for (UINT row = 0; row < height; ++row)
                    std::memcpy(static_cast<char*>(locked.pBits) + static_cast<ptrdiff_t>(row) * locked.Pitch,
                                static_cast<char*>(pixels.Scan0) + static_cast<ptrdiff_t>(row) * pixels.Stride, width * 4u);
                texture->UnlockRect(0);
            } else if (texture) {
                texture->Release();
                texture = nullptr;
            }
            image.UnlockBits(&pixels);
        }
    }
    return texture;
}

}  // namespace

bool Folder(const wchar_t* name, wchar_t (&out)[MAX_PATH]) {
    const DWORD length = GetModuleFileNameW(nullptr, out, MAX_PATH);
    wchar_t* const slash = length && length < MAX_PATH ? wcsrchr(out, L'\\') : nullptr;
    if (slash) {
        slash[1] = 0;
        if (!wcsncat_s(out, L"bitmaps\\interface4\\", _TRUNCATE) && !wcsncat_s(out, name, _TRUNCATE) &&
            !wcsncat_s(out, L"\\", _TRUNCATE)) return true;
    }
    out[0] = 0;
    return false;
}

bool LoadTextures(IDirect3DDevice9* device, const wchar_t* folder, const wchar_t* const* files, IDirect3DTexture9** out, int count) {
    Gdiplus::GdiplusStartupInput input{};
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) return false;
    bool all = true;
    for (int i = 0; i < count && all; ++i) {
        wchar_t path[MAX_PATH]{};
        if (!wcsncpy_s(path, folder, _TRUNCATE) && !wcsncat_s(path, files[i], _TRUNCATE)) out[i] = LoadTexture(device, path);
        all = out[i] != nullptr;
    }
    Gdiplus::GdiplusShutdown(token);
    if (!all) for (int i = 0; i < count; ++i) { if (out[i]) out[i]->Release(); out[i] = nullptr; }
    return all;
}

void Quad(IDirect3DDevice9* target, IDirect3DTexture9* texture, const Box& box, const Part& part, const Colors& colors) {
    const float left = box.x - 0.5f, upper = box.y - 0.5f, right = left + box.width, lower = upper + box.height;
    const Vertex corners[4] = {{left, upper, 0, 1, colors.topLeft, part.u0, part.v0},
                               {right, upper, 0, 1, colors.topRight, part.u1, part.v0},
                               {left, lower, 0, 1, colors.bottomLeft, part.u0, part.v1},
                               {right, lower, 0, 1, colors.bottomRight, part.u1, part.v1}};
    target->SetTexture(0, texture);
    target->SetTextureStageState(0, D3DTSS_COLOROP, texture ? D3DTOP_SELECTARG1 : D3DTOP_SELECTARG2);
    target->SetTextureStageState(0, D3DTSS_ALPHAOP, texture ? D3DTOP_SELECTARG1 : D3DTOP_SELECTARG2);
    target->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Vertex));
}

void SetStates(IDirect3DDevice9* target, UINT width, UINT height) {
    const D3DVIEWPORT9 view{0, 0, width, height, 0, 1};
    target->SetViewport(&view);
    target->SetVertexShader(nullptr);
    target->SetPixelShader(nullptr);
    target->SetFVF(kFormat);
    constexpr struct { D3DRENDERSTATETYPE state; DWORD value; } render[] = {
        {D3DRS_ZENABLE, FALSE}, {D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_STENCILENABLE, FALSE},
        {D3DRS_ALPHATESTENABLE, FALSE}, {D3DRS_FOGENABLE, FALSE}, {D3DRS_SCISSORTESTENABLE, FALSE},
        {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_SHADEMODE, D3DSHADE_GOURAUD},
        {D3DRS_SPECULARENABLE, FALSE}, {D3DRS_SRGBWRITEENABLE, FALSE}, {D3DRS_COLORWRITEENABLE, 0xF},
        {D3DRS_WRAP0, 0}, {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
        {D3DRS_ALPHABLENDENABLE, TRUE}, {D3DRS_BLENDOP, D3DBLENDOP_ADD},
        {D3DRS_SRCBLEND, D3DBLEND_ONE}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA}};
    for (const auto& item : render) target->SetRenderState(item.state, item.value);
    constexpr struct { D3DTEXTURESTAGESTATETYPE state; DWORD value; } stage[] = {
        {D3DTSS_COLORARG1, D3DTA_TEXTURE}, {D3DTSS_COLORARG2, D3DTA_DIFFUSE}, {D3DTSS_ALPHAARG1, D3DTA_TEXTURE},
        {D3DTSS_ALPHAARG2, D3DTA_DIFFUSE}, {D3DTSS_TEXCOORDINDEX, 0}, {D3DTSS_RESULTARG, D3DTA_CURRENT},
        {D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE}};
    for (const auto& item : stage) target->SetTextureStageState(0, item.state, item.value);
    target->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    target->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    constexpr struct { D3DSAMPLERSTATETYPE state; DWORD value; } sampler[] = {
        {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP}, {D3DSAMP_MINFILTER, D3DTEXF_LINEAR},
        {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR}, {D3DSAMP_MIPFILTER, D3DTEXF_NONE}, {D3DSAMP_SRGBTEXTURE, FALSE}};
    for (const auto& item : sampler) target->SetSamplerState(0, item.state, item.value);
}

}  // namespace ScreenArt
