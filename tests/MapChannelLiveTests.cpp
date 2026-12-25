// The real client guard, detour layer included, against a running projectAlphaROHAN rohan-map with "channel: offer" or
// "require", and with the keys that are built into the DLL. The game is played by a few lines that do what the client
// does: an empty 0x2001 after the connect, and the gate login 0xE001 as soon as the key frame arrives (0x408565).
// Usage: test-map-channel-live.cmd [host] [port]
#define CLIENT_GUARD_TESTING
#include <winsock2.h>
#include <ws2tcpip.h>
#include "../src/ClientGuard/ClientGuard.cpp"
#include "../src/ClientGuard/Engine.cpp"
#include "../shared/NovaChannel.cpp"
#include "../shared/NovaChannelCng.cpp"
#include <cstdlib>
#pragma comment(lib, "ws2_32.lib")

using namespace NovaChannel;
namespace {
void Check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) std::exit(1);
}
SOCKET sock = INVALID_SOCKET;
Bytes received;
std::vector<std::pair<std::uint16_t, Bytes>> wire; // what left the client
void* const Conn = reinterpret_cast<void*>(0x1000);
constexpr std::uint16_t GateLogin = 0xE001;
constexpr std::size_t GateLoginSize = 71;
Bytes answer;
bool keySeen = false;

int __fastcall ReadRing(void*, void*, ClientGuard::Frame* out) {
    if (received.size() < 4) return -1;
    const std::size_t n = received[2] | received[3] << 8;
    if (n > out->length) return -3;
    if (received.size() < 4 + n) return -2;
    out->opcode = static_cast<std::uint16_t>(received[0] | received[1] << 8);
    out->length = static_cast<std::uint16_t>(n);
    if (n) std::memcpy(out->body, received.data() + 4, n);
    received.erase(received.begin(), received.begin() + static_cast<std::ptrdiff_t>(4 + n));
    return 0;
}
int __fastcall PushWire(void*, void*, ClientGuard::Frame* in) {
    Bytes frame{static_cast<std::uint8_t>(in->opcode), static_cast<std::uint8_t>(in->opcode >> 8),
                static_cast<std::uint8_t>(in->length), static_cast<std::uint8_t>(in->length >> 8)};
    if (in->length) frame.insert(frame.end(), in->body, in->body + in->length);
    wire.push_back({in->opcode, Bytes(frame.begin() + 4, frame.end())});
    return send(sock, reinterpret_cast<const char*>(frame.data()), static_cast<int>(frame.size()), 0) == static_cast<int>(frame.size()) ? 3 : 0;
}
int __fastcall SendLocked(void* conn, void*, ClientGuard::Frame* in) { return ClientGuard::Test::Push(conn, in); }
int GameSends(std::uint16_t opcode, std::size_t n) {
    static std::uint8_t zeros[4096];
    ClientGuard::Frame in{opcode, static_cast<std::uint16_t>(n), zeros};
    return ClientGuard::Test::Push(Conn, &in);
}
int __fastcall ReceiveLoop(void*, void*, void* ring, int) {
    static std::uint8_t buffer[8192];
    for (;;) {
        ClientGuard::Frame out{0, 8192, buffer};
        const int r = ClientGuard::Test::Read(ring, &out);
        if (r != 0) return r;
        if (out.opcode == OpcodeStockKey) {
            keySeen = true;
            Check(GameSends(GateLogin, GateLoginSize) == 3, "the game sends its gate login at once");
        } else if (out.opcode == GateLogin) {
            answer.assign(buffer, buffer + out.length);
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    WSADATA data;
    Check(WSAStartup(MAKEWORD(2, 2), &data) == 0, "winsock");
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    Check(getaddrinfo(argc > 1 ? argv[1] : "127.0.0.1", argc > 2 ? argv[2] : "29871", &hints, &found) == 0, "address");
    std::vector<PublicKey> pinned(ClientGuard::PinnedKeys, ClientGuard::PinnedKeys + ClientGuard::PinnedKeyCount);
    ClientGuard::SetLogger([](const char* text) { std::printf("  %s\n", text); });
    ClientGuard::Test::Install(ClientGuard::Mode::Enforce, pinned, reinterpret_cast<ClientGuard::ReadFrameFn>(ReadRing),
        reinterpret_cast<ClientGuard::PushSendFn>(PushWire), reinterpret_cast<ClientGuard::SendLockedFn>(SendLocked),
        reinterpret_cast<ClientGuard::OnRecvBytesFn>(ReceiveLoop));
    for (int round = 0; round < 2; ++round) { // the second connection sits at the same address as the first
        wire.clear(); received.clear(); answer.clear(); keySeen = false;
        sock = socket(AF_INET, SOCK_STREAM, 0);
        const DWORD wait = 5000;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
        Check(connect(sock, found->ai_addr, static_cast<int>(found->ai_addrlen)) == 0, "connected");
        Check(GameSends(OpcodeStockKey, 0) == 3, "the game asks for the key");
        while (answer.empty()) {
            char chunk[4096];
            const int n = recv(sock, chunk, sizeof chunk, 0);
            Check(n > 0, "the server keeps answering");
            received.insert(received.end(), chunk, chunk + n);
            Check(ClientGuard::Test::Recv(Conn, reinterpret_cast<void*>(0x5000), n) == -1, "the receive loop accepts what came");
        }
        Check(keySeen && answer.size() == 5, "the gate login is answered, and the answer decrypts");
        Check(wire.size() == 4 && wire[0].first == OpcodeStockKey && wire[1].first == OpcodeClientHello &&
              wire[2].first == OpcodeChannelReady && wire[3].first == GateLogin, "order on the wire: key request, hello, ready, gate login");
        Check(wire[3].second.size() == GateLoginSize + TagBytes, "the gate login left the client sealed");
        closesocket(sock);
    }
    freeaddrinfo(found);
    std::printf("map channel live test passed\n");
    return 0;
}
