#pragma once
#include <Windows.h>
#include <d3d9.h>
#include <detours.h>

// The character creation screen's popups ("Name already exists.", "Your name cannot consist of only numbers.") were not
// seen at resolutions above 1024x768. 0x8757F0 centres them with the saved resolution ([0xD4B820]+0x28/+0x2C, Option.cfg),
// but that screen is drawn at 1024x768 (tested in game 2026-12-27: at 1600x900 nothing shows, at 1024x768 they do).
// This centres that one popup on the size actually drawn. Nothing else is moved.
namespace PopupPlacement {
LONG Attach();                                // inside the caller's Detour transaction
void SetDevice(IDirect3DDevice9* device);     // from the Present hook
}
