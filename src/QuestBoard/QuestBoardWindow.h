#pragma once

// The Quest Board window: a native client window (stock popup class, layout Bitmaps\Interface4\UI\quest_board.ui made by
// tools/make_questboard_layout.py in the server repo) listing today's daily quests and this week's quest with progress and reward.
// Opened by typing `.quests` in Say chat. Frame() runs once per rendered frame on the render thread; it does nothing unless the layout
// is installed in the client folder.
namespace QuestBoardWindow {
void Frame();
}
