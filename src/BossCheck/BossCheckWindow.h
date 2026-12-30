#pragma once

// The Boss Check window: a native client window (stock popup class, layout Bitmaps\Interface4\UI\boss_check.ui made by
// tools/make_bosscheck_layout.py in the server repo) listing the server's bosses with a green or red dot and, for a dead boss,
// the estimated time until it is back.
// Opened by the skull button next to the minimap (MinimapButton.cpp). Frame() runs once per rendered frame on the render thread; it does nothing unless the layout is installed.
namespace BossCheckWindow {
void Frame();
}
