#pragma once
#include <windows.h>

// Holds the icon of the effect whose time the server has stopped (the Lucky Drop Scroll in a safe zone).
// docs/BUFF_PAUSE.md
namespace BuffPause {
bool MatchesReference(const unsigned char* base);
// Joins the startup Detours transaction. Another client build is left alone.
LONG Attach();
}
