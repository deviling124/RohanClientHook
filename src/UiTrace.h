#pragma once
#include <windows.h>

// Diagnostic for reverse engineering the native window system. Off unless a file named `uitrace.on` exists in the
// game folder (the client's working directory). When on, every CreateFile of a `.ui` layout is appended to
// `novaclient_uitrace.log` with the caller's stack, so the loader and the owning window class can be identified.
// Attach() must be called inside the caller's open Detours transaction, like the other modules.
namespace UiTrace {
LONG Attach();
// Called once per rendered frame on the render thread (only does anything when uitrace.on exists). F9 builds a
// prototype native window (id 0x300) from the stock generic popup class and shows it; see docs/COLLECTION_BOOK_RE.md.
void Frame();
// Sets the item type shown by icon slot 36..47 (inspect window). 0 clears the slot. Only works when the icon resolver is attached,
// which InspectLayoutInstalled() reports (the layout file inspect_character.ui exists in the client folder).
void SetIconItem(int slot, unsigned itemType);
bool InspectLayoutInstalled();
// The item picture of the Costume Effect window (0 clears it).
void SetCostumeIcon(unsigned itemType);
// The inspect window page whose images are drawn: 1 Battle, 2 Costume.
void SetInspectPage(int page);
void SetInspectHover(int box);   // item box of the inspect window under the cursor, -1 for none (glow)
// Status dot of Boss Check row 0..5: 0 none (empty row), 1 alive (green), 2 dead (red). Drawn only when the icon resolver is attached,
// which it is when the layout file boss_check.ui exists in the client folder.
void SetBossDot(int row, int state);
// The same for Quest Board row 0..5: 1 finished (green), 2 in progress (red), 0 none.
void SetQuestDot(int row, int state);
// Quest Pass window (layout quest_pass.ui). Slot 0..17: item icon (0 = none) and the "can be claimed" frame. Bar part 0..29: filled.
// Quest row 0..6: 0 empty, 1 in progress, 2 finished.
void SetPassSlot(int slot, unsigned itemType, bool claimable);
void SetPassBar(int part, bool filled);
void SetPassRow(int row, int state);
bool ShowTooltipFor(unsigned itemType);
bool ShowTooltipRecord(const unsigned char* record61);
// The tooltip of an item object the client already holds (a bag item), as the inventory shows it. The tooltip window keeps the
// pointer: call HideTooltip() before the item can go away.
bool ShowTooltipObject(void* itemObject);
void HideTooltip();
}
