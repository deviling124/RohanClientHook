#pragma once
#include <Windows.h>
#include <d3d9.h>
#include <detours.h>

// Our own login and server selection pictures, both a fixed 1024x768 like the client's (CUILogin, CUISelectServer2).
// The client keeps its text boxes, buttons and server list; it is given our layout (login.ui, server.ui) and we draw the
// picture and the buttons under them. See docs/LOGIN_SCREENS.md.
namespace LoginScreens {
LONG Attach();                              // inside the caller's Detour transaction
void SetDevice(IDirect3DDevice9* device);   // from the Present hook
void SetLogger(void (*logger)(const char*));
void Release();

// For the tests: a window laid out as the client's, and where the files are (ending in a backslash).
bool Prepare(IDirect3DDevice9* device);
bool DrawLogin(IDirect3DDevice9* device, const void* window);
bool DrawServer(IDirect3DDevice9* device, void* window);
void SetFolder(const wchar_t* path);
}
