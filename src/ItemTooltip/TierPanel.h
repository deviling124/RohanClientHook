#pragma once
#include <windows.h>

// Panel beside the item detail window (right click on an item): every tier bonus of a weapon in the server's table
// (TierStore.h), as a native window
// (Bitmaps\Interface4\UI\weapon_tier.ui, tools/make_weapontier_layout.py in the server repo). Display only; the numbers come from the server. See docs/WEAPON_TIER.md (server repo).
namespace TierPanel {
// Detours the draw of the two item detail windows. Runs inside the startup Detours transaction.
LONG Attach();
// Once per rendered frame: shows, fills and places the native window, or hides it.
void Frame();
}
