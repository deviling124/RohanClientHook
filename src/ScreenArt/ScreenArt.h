#pragma once
#include <Windows.h>
#include <d3d9.h>

// Drawing shared by our full-screen pictures (LoadingScreen, LoginScreens).
namespace ScreenArt {

struct Box { float x, y, width, height; };

// <game exe folder>\bitmaps\interface4\<name>\, whatever the current directory is.
bool Folder(const wchar_t* name, wchar_t (&out)[MAX_PATH]);

// Loads PNG files to textures with premultiplied alpha (managed: they survive a device reset). All or nothing.
bool LoadTextures(IDirect3DDevice9* device, const wchar_t* folder, const wchar_t* const* files, IDirect3DTexture9** out, int count);

void SetStates(IDirect3DDevice9* device, UINT width, UINT height);  // the caller keeps a state block

struct Colors { D3DCOLOR topLeft, topRight, bottomLeft, bottomRight; };  // premultiplied; used without a texture
struct Part { float u0, v0, u1, v1; };
void Quad(IDirect3DDevice9* device, IDirect3DTexture9* texture, const Box& box, const Part& part, const Colors& colors);
}
