#pragma once
#include <windows.h>

namespace BigBag {
// 36 to 60 slot bags: receive buffer, item searches and their bag windows. Call inside the startup Detours transaction.
// Does nothing on a client build it does not recognise.
LONG Attach();
}
