#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "TcpLoginClient.h"
#include "../../shared/DeviceIdProtocol.h"

#include <cstring>
#include <map>

#pragma comment(lib, "ws2_32.lib")

namespace TcpLogin {
namespace {
constexpr int TimeoutSeconds = 10; // for the connect and for each send or receive

using Fields = std::map<std::string, std::string>;
using NovaChannel::Bytes;

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The client still builds a web form; this undoes its encoding, as RohanAuth did, so existing
// passwords keep working.
std::string Decode(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            result += ' ';
        } else if (text[i] == '%' && i + 2 < text.size() && HexDigit(text[i + 1]) >= 0 &&
                   HexDigit(text[i + 2]) >= 0) {
            result += static_cast<char>(HexDigit(text[i + 1]) * 16 + HexDigit(text[i + 2]));
            i += 2;
        } else {
            result += text[i];
        }
    }
    return result;
}

void AddFields(const std::string& text, Fields& fields) {
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('&', start);
        if (end == std::string::npos) end = text.size();
        const std::string pair = text.substr(start, end - start);
        const std::size_t equals = pair.find('=');
        std::string name = Decode(pair.substr(0, equals));
        for (char& c : name) c = Lower(c);
        if (!name.empty()) fields[name] = equals == std::string::npos ? "" : Decode(pair.substr(equals + 1));
        start = end + 1;
    }
}

// The text between <tag> and </tag>, without the spaces around it.
bool Element(const std::string& xml, const char* tag, std::string& out) {
    const std::string open = std::string("<") + tag + ">", close = std::string("</") + tag + ">";
    const std::size_t start = xml.find(open);
    if (start == std::string::npos) return false;
    const std::size_t from = start + open.size(), to = xml.find(close, from);
    if (to == std::string::npos) return false;
    out = xml.substr(from, to - from);
    const std::size_t first = out.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return false;
    out = out.substr(first, out.find_last_not_of(" \t\r\n") - first + 1);
    return true;
}

// The path of a URL, lower case with repeated slashes joined, and where its query starts.
std::string PathOf(const std::string& url, std::size_t& question) {
    question = std::string::npos;
    const std::size_t scheme = url.find("://");
    const std::size_t slash = scheme == std::string::npos ? std::string::npos : url.find('/', scheme + 3);
    if (slash == std::string::npos) return "";
    question = url.find('?', slash);
    std::string path;
    for (const char c : Decode(url.substr(slash, question == std::string::npos ? std::string::npos
                                                                               : question - slash))) {
        if (c != '/' || path.empty() || path.back() != '/') path += Lower(c);
    }
    return path;
}

struct Winsock {
    bool ok = false;
    Winsock() { WSADATA data{}; ok = WSAStartup(MAKEWORD(2, 2), &data) == 0; }
    ~Winsock() { if (ok) WSACleanup(); }
};

struct Socket {
    SOCKET s = INVALID_SOCKET;
    ~Socket() { if (s != INVALID_SOCKET) closesocket(s); }
};

bool Connect(const std::string& host, std::uint16_t port, Socket& socket_) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) return false;
    socket_.s = ::socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    bool ok = socket_.s != INVALID_SOCKET;
    u_long nonblocking = 1;
    ok = ok && ioctlsocket(socket_.s, FIONBIO, &nonblocking) == 0;
    if (ok && connect(socket_.s, found->ai_addr, static_cast<int>(found->ai_addrlen)) != 0) {
        ok = WSAGetLastError() == WSAEWOULDBLOCK;
        if (ok) {
            fd_set writable, failed;
            FD_ZERO(&writable);
            FD_ZERO(&failed);
            FD_SET(socket_.s, &writable);
            FD_SET(socket_.s, &failed);
            timeval wait{TimeoutSeconds, 0};
            ok = select(0, nullptr, &writable, &failed, &wait) > 0 && FD_ISSET(socket_.s, &writable);
        }
    }
    freeaddrinfo(found);
    u_long blocking = 0;
    const DWORD timeout = TimeoutSeconds * 1000;
    return ok && ioctlsocket(socket_.s, FIONBIO, &blocking) == 0 &&
           setsockopt(socket_.s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout) == 0 &&
           setsockopt(socket_.s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout) == 0;
}

bool SendFrame(SOCKET s, std::uint16_t opcode, const Bytes& body) {
    Bytes frame(LoginTcp::HeaderBytes);
    LoginTcp::PutHeader(frame.data(), opcode, body.size());
    frame.insert(frame.end(), body.begin(), body.end());
    bool ok = true;
    for (std::size_t sent = 0; ok && sent < frame.size();) {
        const int written = send(s, reinterpret_cast<const char*>(frame.data()) + sent,
                                 static_cast<int>(frame.size() - sent), 0);
        ok = written > 0;
        if (ok) sent += static_cast<std::size_t>(written);
    }
    NovaChannel::Crypto::Wipe(frame.data(), frame.size());
    return ok;
}

bool ReadAll(SOCKET s, std::uint8_t* out, std::size_t n) {
    while (n > 0) {
        const int got = recv(s, reinterpret_cast<char*>(out), static_cast<int>(n), 0);
        if (got <= 0) return false;
        out += got;
        n -= static_cast<std::size_t>(got);
    }
    return true;
}

bool ReadFrame(SOCKET s, std::uint16_t expected, Bytes& body) {
    std::uint8_t header[LoginTcp::HeaderBytes];
    if (!ReadAll(s, header, sizeof header) || LoginTcp::GetOpcode(header) != expected) return false;
    const std::size_t size = LoginTcp::GetBodyBytes(header);
    if (size > NovaChannel::MaxWireBodyServerToClient) return false;
    body.resize(size);
    return ReadAll(s, body.data(), size);
}
} // namespace

bool ParseClientInfo(const std::string& xml, Server& out) {
    std::string text = xml;
    for (std::size_t start; (start = text.find("<!--")) != std::string::npos;) {
        const std::size_t end = text.find("-->", start + 4);
        text.erase(start, end == std::string::npos ? std::string::npos : end + 3 - start);
    }
    std::string connection, address, port;
    if (!Element(text, "connection", connection) || !Element(connection, "address", address) ||
        !Element(connection, "port", port)) return false;
    unsigned value = 0;
    for (const char c : port) {
        if (c < '0' || c > '9' || (value = value * 10 + static_cast<unsigned>(c - '0')) > 65535) return false;
    }
    if (value == 0) return false;
    out.address = address;
    out.port = static_cast<std::uint16_t>(value);
    return true;
}

bool IsAuthUrl(const char* url) {
    std::size_t question = 0;
    return url && PathOf(url, question).find("/rohanauth/") != std::string::npos;
}

bool ParseRequest(const char* url, const char* body, Query& out) {
    if (!url) return false;
    const std::string text(url);
    std::size_t question = 0;
    const LoginTcp::Page* page = LoginTcp::FindByPath(PathOf(text, question));
    if (!page) return false;

    // The server reads the query first and the body second, so the query wins.
    Fields fields, query;
    if (body) AddFields(body, fields);
    if (question != std::string::npos) AddFields(text.substr(question + 1), query);
    for (auto& [name, value] : query) fields[name] = value;

    out.page = page;
    out.values.clear();
    for (std::size_t i = 0; i < page->count; ++i) out.values.push_back(fields[page->fields[i]]);
    return true;
}

bool Exchange(const Query& query, const Server& server, std::string& reply, const char*& error, bool& offline) {
    offline = false;
    Winsock winsock;
    Socket socket_;
    if (!winsock.ok || !query.page || !Connect(server.address, server.port, socket_)) {
        error = "cannot connect to the login server";
        offline = true;
        return false;
    }
    auto channel = NovaChannel::Session::MakeClient({server.key});
    Bytes hello, body, sealed, plain;
    if (channel.ClientBuildHello({}, hello) != NovaChannel::Status::Ok ||
        !SendFrame(socket_.s, NovaChannel::OpcodeClientHello, hello) ||
        !ReadFrame(socket_.s, NovaChannel::OpcodeServerHello, body)) {
        error = "no channel reply from the login server";
        offline = true;
        return false;
    }
    const auto accepted = channel.ClientAcceptServerHello(body.data(), body.size());
    if (accepted != NovaChannel::Status::Ok) {
        error = NovaChannel::StatusName(accepted);
        return false;
    }
    // Nothing secret has been sent before this point.
    // The Unique ID goes first, sealed, and only with a login (projectAlphaROHAN docs/UNIQUE_ID_PLAN.md).
    if (!query.device.empty() && query.page->opcode == LoginTcp::OpcodeLogin) {
        if (channel.Seal(DeviceIdWire::Opcode, query.device.data(), query.device.size(), sealed) !=
                NovaChannel::Status::Ok ||
            !SendFrame(socket_.s, DeviceIdWire::Opcode, sealed)) {
            error = "could not send the unique id";
            return false;
        }
    }
    const bool sealedOk = LoginTcp::Encode(query.values, plain) &&
        channel.Seal(query.page->opcode, plain.data(), plain.size(), sealed) == NovaChannel::Status::Ok;
    NovaChannel::Crypto::Wipe(plain.data(), plain.size()); // held the password
    if (!sealedOk || !SendFrame(socket_.s, query.page->opcode, sealed)) {
        error = "could not send the request";
        return false;
    }
    if (!ReadFrame(socket_.s, LoginTcp::OpcodeReply, body) ||
        channel.Open(LoginTcp::OpcodeReply, body.data(), body.size(), plain) != NovaChannel::Status::Ok) {
        error = "no answer from the login server";
        offline = true;
        return false;
    }
    reply.assign(plain.begin(), plain.end());
    return true;
}

bool ParseKey(const char* hex, NovaChannel::PublicKey& out) {
    if (!hex || std::strlen(hex) != out.size() * 2) return false;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int high = HexDigit(hex[2 * i]), low = HexDigit(hex[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        out[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    return true;
}

} // namespace TcpLogin
