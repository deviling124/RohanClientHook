#pragma once
#include <windows.h>

namespace GuildColor {
// Call inside the startup Detours transaction. Does nothing on a client that does not match.
LONG Attach();
}
