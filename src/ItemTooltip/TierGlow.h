#pragma once
#include <windows.h>

// Weapon glow follows the weapon's tier (item option 69) instead of its refine level, which no longer glows at all:
// Tier 0 none, Tier 1 yellow (C05), Tier 2 blue (A05), Tier 3 red (B05). Own character and other players alike; what another
// player's weapon shows depends on the option reaching this client (logged to novaclient_glow.log).
namespace TierGlow {
// The stock glow step 1..9 (1-3 C, 4-6 B, 7-9 A) of a tier; 0 is no glow.
inline int Level(int tier) { return tier == 1 ? 3 : tier == 2 ? 9 : tier == 3 ? 6 : 0; }
// Patches the client's glow code. Does nothing when the code is not the reference client's.
LONG Attach();
}
