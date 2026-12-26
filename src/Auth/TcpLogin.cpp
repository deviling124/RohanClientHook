#include <winsock2.h>
#include <windows.h>

#include "TcpLogin.h"
#include "AutotradeLogin.h"
#include "LoginServerKey.h"
#include "TcpLoginClient.h"
#include "../ClientGuard/DeviceId.h"
#include "detours.h"

#include <cstdio>
#include <cstring>

namespace TcpLogin {
namespace {
// The client's one web request function: always POSTs `body` to `url` and reads the reply as text
// into `reply`. Returns 0, or a negative number. The crash reporter uses it too.
using RequestFn = int(__cdecl*)(const char* url, char* reply, int replySize, const char* body);
constexpr unsigned RequestAddress = 0x00b8b490;
constexpr int Failed = -2;
auto originalRequest = reinterpret_cast<RequestFn>(RequestAddress);

void (*logger)(const char*) = nullptr;
Server server;
bool configured = false;
const char* problem = "there is no clientinfo.xml next to novaclient.dll";  // why it is not

void Log(const char* text) {
    if (logger) logger(text);
}

int __cdecl Request(const char* url, char* reply, int replySize, const char* body) {
    try {
        if (!IsAuthUrl(url)) return originalRequest(url, reply, replySize, body);
        if (!reply || replySize <= 0) return Failed;
        reply[0] = '\0';
        // No auth page ever goes over HTTP or HTTPS from here, whatever the URL says.
        Query query;
        std::string answer;
        const char* error = problem;
        bool offline = false;
        const bool parsed = ParseRequest(url, body, query);
        // The Unique ID goes with a login only (projectAlphaROHAN docs/UNIQUE_ID_PLAN.md).
        if (parsed && query.page->opcode == LoginTcp::OpcodeLogin)
            query.device = DeviceIdWire::Build(ClientGuard::LocalDevice());
        if (!parsed) {
            error = "the login server has no such page";
        } else if (configured && Exchange(query, server, answer, error, offline)) {
            if (answer.size() < static_cast<std::size_t>(replySize)) {
                std::memcpy(reply, answer.c_str(), answer.size() + 1);
                return 0;
            }
            error = "the answer is too long";
        }
        char line[200];
        std::snprintf(line, sizeof line, "TCP login failed (%s): %s",
                      query.page ? query.page->path : "unsupported page", error);
        Log(line);
        // Answered like a refusal, so the client's own popup tells it (AutotradeLogin.cpp). Not for the server list,
        // which would read the number as a server's name.
        if (offline && query.page->opcode != LoginTcp::OpcodeServerList) {
            const int written = std::snprintf(reply, static_cast<std::size_t>(replySize), "%d", AutotradeLogin::Offline);
            if (written > 0 && written < replySize) return 0;
            reply[0] = '\0';
        }
        return Failed;
    } catch (...) {
        Log("TCP login failed: out of memory");
        return Failed;
    }
}

bool MatchesReference() noexcept {
    static constexpr unsigned char entry[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x10, 0x12,
                                              0xc2, 0x00, 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00};
    __try {
        return !std::memcmp(reinterpret_cast<const void*>(RequestAddress), entry, sizeof entry);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Reads clientinfo.xml next to this DLL. On failure `problem` says why, and logins fail.
void Configure() {
    HMODULE self = nullptr;
    wchar_t path[MAX_PATH]{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&Configure), &self) ||
        !GetModuleFileNameW(self, path, MAX_PATH)) return;
    wchar_t* separator = wcsrchr(path, L'\\');
    if (!separator || static_cast<std::size_t>(separator - path) + 16 >= MAX_PATH) return;
    wcscpy_s(separator + 1, MAX_PATH - (separator + 1 - path), L"clientinfo.xml");
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    char text[4096];
    DWORD got = 0;
    const bool read = ReadFile(file, text, sizeof text, &got, nullptr) != 0;
    CloseHandle(file);
    if (!read || got >= sizeof text || !ParseClientInfo(std::string(text, got), server))
        problem = "clientinfo.xml is not valid";
    else if (!ParseKey(LoginServerKey, server.key))
        problem = "no login server key is built into this DLL";
    else
        configured = true;
}
} // namespace

void SetLogger(void (*write)(const char*)) { logger = write; }

LONG Attach() {
    Configure();
    if (!MatchesReference()) {
        // The other features still work; the login server has nothing but TCP, so logins fail.
        Log("TCP login: unknown client build, not installed. Logins will fail.");
        return NO_ERROR;
    }
    char line[160];
    std::snprintf(line, sizeof line, configured ? "TCP login ready, server from clientinfo.xml." : "Logins will fail: %s.",
                  problem);
    Log(line);
    return DetourAttach(&reinterpret_cast<PVOID&>(originalRequest), reinterpret_cast<PVOID>(Request));
}

} // namespace TcpLogin
