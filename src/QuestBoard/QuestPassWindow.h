#pragma once

// The Quest Pass window: a native client window (layout Bitmaps\Interface4\UI\quest_pass.ui made by tools/make_questpass_layout.py in the
// server repo) with the quest list, the season EXP and the free and premium level rewards. When it is installed, `.quests` opens it instead
// of the Quest Board window. Render thread only.
namespace QuestPassWindow {
bool Installed();
// `open`: the player asked for the window. `questsChanged`: a new quest list arrived.
void Frame(bool open, bool questsChanged);
}
