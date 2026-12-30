#pragma once
#include <Windows.h>
#include <d3d9.h>
#include <detours.h>
#include <algorithm>
#include "../ScreenArt/ScreenArt.h"

// Our own loading picture. The client's loading window (CUILoading, constructor 0x881350, draw 0x880FB0) draws a fixed
// 1024x768 sheet in the middle of the screen, so larger resolutions get black borders. The client's draw still runs (it
// also moves the progress on); this then covers the whole screen, sized from the real render target on every draw.
namespace LoadingScreen {

using ScreenArt::Box;

struct Layout {
    float unit;      // pixels per design unit; the design is 1080 units high
    Box backdrop[3]; // left, middle, right: the banners keep their shape at the edges, the smoke between them stretches
    Box figure;      // 1920x1080 units: character, slogan, ROHAN logo; everything lies in the middle 1440
    Box obsidian;    // above the right end of the bar
    Box bar;
};

constexpr float kSide = 520;  // design units of each backdrop edge; the picture is 1920 wide

// Never distorts the figure: height decides the size, and screens narrower than 4:3 use the width instead.
inline Layout Arrange(float width, float height) {
    const float unit = (std::min)(height / 1080.0f, width / 1440.0f);
    Layout out{};
    out.unit = unit;
    const float side = static_cast<float>(static_cast<int>(kSide * height / 1080 + 0.5f));
    out.backdrop[0] = {0, 0, side, height};
    out.backdrop[1] = {side, 0, width - 2 * side, height};
    out.backdrop[2] = {width - side, 0, side, height};
    out.figure = {(width - 1920 * unit) / 2, height - 1080 * unit, 1920 * unit, 1080 * unit};
    out.obsidian = {width - 240 * unit, height - 158 * unit, 200 * unit, 80 * unit};
    out.bar = {40 * unit, height - 52 * unit, width - 80 * unit, 14 * unit};
    return out;
}

LONG Attach();                              // inside the caller's Detour transaction
void SetDevice(IDirect3DDevice9* device);   // from the Present hook
void SetLogger(void (*logger)(const char*));
bool Draw(IDirect3DDevice9* device, int percent);  // inside a scene; false when nothing was drawn
void Release();
void SetFolder(const wchar_t* path);  // tests only: where the pictures are, ending in a backslash
}
