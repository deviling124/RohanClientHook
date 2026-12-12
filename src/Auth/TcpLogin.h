#pragma once
#include <windows.h>

// Sends the client's auth pages over TCP, to the server named by the clientinfo.xml next to the DLL.
// There is no web login: without that file, logins fail.
namespace TcpLogin {
void SetLogger(void (*write)(const char*));
LONG Attach();
}
