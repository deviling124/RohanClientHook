#pragma once
#include <windows.h>

namespace AutotradeLogin {
constexpr int Result = -23023;
// Ours: the login server could not be reached. TcpLogin answers it in the server's place.
constexpr int Offline = -24000;
// The client's own number for a maintenance, also what RohanAuth and rohan-login answer.
constexpr int Maintenance = -1000;
bool MatchesReference(const unsigned char* base) noexcept;
LONG Attach();
}
