#pragma once
// Login over TCP: turns one of the client's auth web requests into the packets of
// shared/LoginTcpProtocol.h. No client addresses here, so tests drive it directly.
#include <cstdint>
#include <string>
#include <vector>

#include "../../shared/LoginTcpProtocol.h"
#include "../../shared/NovaChannel.h"

namespace TcpLogin {

// The login server: address and port from clientinfo.xml, key from LoginServerKey.h.
struct Server {
    std::string address; // IPv4 address or host name
    std::uint16_t port = 0;
    NovaChannel::PublicKey key{};
};

// The first <connection> of a clientinfo.xml, laid out as in Ragnarok Online:
//   <clientinfo><connection><address/><port/></connection></clientinfo>
// False unless both are present and valid. The file cannot set the key.
bool ParseClientInfo(const std::string& xml, Server& out);

// True for any RohanAuth page. None of them may go over HTTP or HTTPS.
bool IsAuthUrl(const char* url);

struct Query {
    const LoginTcp::Page* page = nullptr;
    std::vector<std::string> values; // in the page's field order
    // The Unique ID frame body (shared/DeviceIdProtocol.h, DeviceIdWire::Build). Sent sealed as 0x3F05
    // before a login request only; empty = none. The caller fills it, so this file reads no hardware.
    std::vector<std::uint8_t> device;
};

// False if the URL is not a page the TCP server serves. The host in the URL is not used.
bool ParseRequest(const char* url, const char* body, Query& out);

// Sends the query and reads the answer. False with a reason in `error` if anything fails, including
// a server that does not hold the pinned key. `offline` is set if the server could not be reached or
// did not answer (a port forward accepts the connection even when the server behind it is down).
bool Exchange(const Query& query, const Server& server, std::string& reply, const char*& error, bool& offline);

// 128 hex digits.
bool ParseKey(const char* hex, NovaChannel::PublicKey& out);

} // namespace TcpLogin
