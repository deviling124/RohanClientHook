// Interop test: the REAL client engine (RohanClient_Hook/src/ClientGuard/Engine) talking to the REAL
// server engine (RohanMapServ_Hook/src/ServerGuard/Engine) through in-memory "sockets". This is what
// proves the two codebases agree on the offer format, the handshake order and the sealing rules.
// It does not touch the game, the detours or the network.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "../src/ClientGuard/Engine.cpp"
#include "../src/ClientGuard/DeviceId.cpp"
#include "../../RohanMapServ_Hook/src/ServerGuard/Engine.cpp"
#include "../shared/NovaChannel.cpp"
#include "../shared/NovaChannelCng.cpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>

using namespace NovaChannel;

namespace {
int checks = 0;
void Check(bool ok, const char* what) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}
Bytes Text(const std::string& s) { return Bytes(s.begin(), s.end()); }

struct Frame { std::uint16_t opcode; Bytes body; };
void* const Conn = reinterpret_cast<void*>(0x77);

// One end-to-end link with both engines and two queues.
struct Link {
    Bytes priv;
    PublicKey pub{};
    std::deque<Frame> toClient, toServer;
    std::vector<Frame> clientGame, serverGame; // what each game would see
    std::unique_ptr<ClientGuard::Engine> client;
    std::unique_ptr<ServerGuard::Engine> server;
    ClientGuard::Mode clientMode;
    int deviceAsked = 0;

    explicit Link(ClientGuard::Mode cm, ServerGuard::Mode sm, bool requestDevice = false, Bytes deviceBody = {}) : clientMode(cm) {
        Check(Crypto::EcdsaGenerate(priv, pub), "identity");
        ClientGuard::Config cc;
        cc.mode = cm;
        cc.pinned = {pub};
        cc.attestation = [] { return Text("client-attestation"); };
        cc.deviceId = [this, deviceBody] { ++deviceAsked; return deviceBody; };
        client = std::make_unique<ClientGuard::Engine>(cc,
            [this](void* conn, std::uint16_t op, const std::uint8_t* b, std::size_t n) { ClientPush(conn, op, Bytes(b, b + n)); return true; },
            [](const char* t) { std::printf("  client: %s\n", t); });
        ServerGuard::Config sc;
        sc.mode = sm;
        sc.identityPrivateBlob = priv;
        sc.requestDevice = requestDevice;
        server = std::make_unique<ServerGuard::Engine>(sc, [](const char* t) { std::printf("  server: %s\n", t); });
    }
    // The client's send path (PushSend hook): outbound transform, then onto the wire.
    void ClientPush(void* conn, std::uint16_t op, const Bytes& body) {
        Bytes replacement;
        switch (client->OnOutbound(conn, op, body.data(), body.size(), replacement)) {
        case ClientGuard::Engine::Outbound::Pass: toServer.push_back({op, body}); break;
        case ClientGuard::Engine::Outbound::Replace: toServer.push_back({op, replacement}); break;
        case ClientGuard::Engine::Outbound::Refuse: break;
        }
    }
    // The server's send path (SendPacketEx hook).
    bool ServerPush(std::uint16_t op, const Bytes& body) {
        return server->Send(Conn, op, body.data(), body.size(),
            [this](std::uint16_t o, const std::uint8_t* b, std::size_t n) { toClient.push_back({o, Bytes(b, b + n)}); });
    }
    // The client's receive loop (ReadFrame hook). Returns false when a frame failed the connection.
    bool ClientReceiveAll() {
        while (!toClient.empty()) {
            Frame f = std::move(toClient.front());
            toClient.pop_front();
            for (;;) {
                Bytes replacement;
                using In = ClientGuard::Engine::Inbound;
                const In r = client->OnInbound(Conn, f.opcode, f.body.data(), f.body.size(), replacement);
                if (r == In::Pass) { clientGame.push_back(f); break; }
                if (r == In::Consume) break;
                if (r == In::Replace) { clientGame.push_back({f.opcode, replacement}); break; }
                return false;
            }
        }
        return true;
    }
    // The server's receive entry (0x418CE0 hook).
    bool ServerReceiveAll() {
        while (!toServer.empty()) {
            Frame f = std::move(toServer.front());
            toServer.pop_front();
            Bytes plain;
            const auto raw = [this](std::uint16_t o, const std::uint8_t* b, std::size_t n) { toClient.push_back({o, Bytes(b, b + n)}); };
            using Rx = ServerGuard::Engine::Receive;
            const Rx r = server->OnReceive(Conn, f.opcode, f.body.data(), f.body.size(), plain, raw);
            if (r == Rx::Pass) serverGame.push_back(f);
            else if (r == Rx::Replace) serverGame.push_back({f.opcode, plain});
            else if (r == Rx::Fail) return false;
        }
        return true;
    }
    void Pump() { for (int i = 0; i < 4; ++i) { ClientReceiveAll(); ServerReceiveAll(); } }
    // The stock server's first frame.
    void Connect() {
        Bytes key(StockKeyFrameBytes, 0xEE);
        std::memset(key.data(), 0, 40);
        std::memcpy(key.data(), "0106F079-AE41-4AB9-870D-31183E7528F6", 36);
        ServerPush(OpcodeStockKey, key);
    }
};

void FullSessionBetweenTheRealEngines() {
    Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit);
    link.Connect();
    link.Pump();
    Check(link.server->Active(Conn) && link.client->Active(Conn), "both engines reach the active state through the real wire formats");
    Check(link.clientGame.size() == 1 && link.clientGame[0].opcode == OpcodeStockKey, "the client's game saw only the stock key frame");
    Check(link.serverGame.empty(), "the server's game saw no handshake frames");

    for (int i = 0; i < 100; ++i) {
        const Bytes down = Text("server says " + std::to_string(i)), up = Text("client says " + std::to_string(i));
        Check(link.ServerPush(0x1A44, down), "server sends");
        link.ClientPush(Conn, 0x3001, up);
        Check(link.ClientReceiveAll() && link.ServerReceiveAll(), "both directions accepted");
        Check(link.clientGame.back().body == down && link.serverGame.back().body == up, "plaintext arrives intact both ways");
    }
    // What is on the wire is not the plaintext.
    link.ServerPush(0x1A44, Text("secret-secret-secret"));
    Check(std::string(link.toClient.back().body.begin(), link.toClient.back().body.end()).find("secret") == std::string::npos,
          "the wire carries ciphertext, not the message");
}

void ClientAndServerModeMatrix() {
    {   // channel-capable server, client off: both sides keep playing plaintext
        Link link(ClientGuard::Mode::Disabled, ServerGuard::Mode::Audit);
        link.Connect();
        link.Pump();
        Check(!link.server->Active(Conn) && !link.client->Active(Conn), "a disabled client never starts the handshake");
        link.ServerPush(0x1A44, Text("plain"));
        link.ClientPush(Conn, 0x3001, Text("plain up"));
        Check(link.ClientReceiveAll() && link.ServerReceiveAll(), "plaintext keeps working");
        Check(link.clientGame.back().body == Text("plain") && link.serverGame.back().body == Text("plain up"), "and arrives unchanged");
    }
    {   // stock server (no offer), client in audit: nothing happens
        Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Disabled);
        link.Connect();
        link.Pump();
        Check(link.toServer.empty() && !link.client->Active(Conn), "a stock server is never sent a hello");
        link.ServerPush(0x1A44, Text("stock"));
        Check(link.ClientReceiveAll() && link.clientGame.back().body == Text("stock"), "and its traffic is left alone");
    }
    {   // stock server, client in enforce: the client refuses
        Link link(ClientGuard::Mode::Enforce, ServerGuard::Mode::Disabled);
        link.Connect();
        Check(!link.ClientReceiveAll(), "an enforcing client rejects a server that does not offer the channel");
    }
    {   // wrong pinned key on the client
        Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit);
        Bytes otherPriv;
        PublicKey otherPub{};
        Check(Crypto::EcdsaGenerate(otherPriv, otherPub), "second identity");
        ClientGuard::Config cc;
        cc.mode = ClientGuard::Mode::Audit;
        cc.pinned = {otherPub};
        link.client = std::make_unique<ClientGuard::Engine>(cc,
            [&link](void* conn, std::uint16_t op, const std::uint8_t* b, std::size_t n) { link.ClientPush(conn, op, Bytes(b, b + n)); return true; },
            [](const char*) {});
        link.Connect();
        link.ClientReceiveAll();
        link.ServerReceiveAll();
        Check(!link.ClientReceiveAll(), "a client that pins a different key fails the connection at the server hello");
    }
}

void TrafficBeforeReady() {
    // The client's game sends a frame after the hello but before the server hello arrives. It is
    // plaintext, the server accepts it while waiting for the ready frame, and ordering holds.
    Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit);
    link.Connect();
    link.ClientReceiveAll();                      // client sees the offer and sends the hello
    link.ClientPush(Conn, 0x4001, Text("early")); // game frame in the window before the server hello
    Check(link.ServerReceiveAll(), "server handles the hello and the early frame");
    Check(link.serverGame.size() == 1 && link.serverGame[0].body == Text("early"), "the early plaintext frame reached the server's game");
    Check(link.ClientReceiveAll() && link.ServerReceiveAll(), "handshake completes");
    Check(link.server->Active(Conn) && link.client->Active(Conn), "and both are active afterwards");
    link.ClientPush(Conn, 0x4002, Text("late"));
    Check(link.ServerReceiveAll() && link.serverGame.back().body == Text("late"), "later frames are sealed and still arrive");
}

// The real engines over a session long enough to cross the automatic re-key boundary (65536 frames per
// direction), with traffic interleaved in both directions. Before re-keying existed this was a gap.
void LongSessionCrossesRekeyBoundary() {
    Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit);
    link.Connect();
    link.Pump();
    Check(link.server->Active(Conn) && link.client->Active(Conn), "active before the long run");
    const std::uint64_t frames = RatchetEveryMessages + 100;
    std::uint64_t upOk = 0, downOk = 0;
    for (std::uint64_t i = 0; i < frames; ++i) {
        const Bytes msg = Text("frame " + std::to_string(i));
        link.ClientPush(Conn, 0x3001, msg);
        link.ServerPush(0x1A44, msg);
        if (!link.ClientReceiveAll() || !link.ServerReceiveAll()) break;
        upOk += link.serverGame.back().body == msg;
        downOk += link.clientGame.back().body == msg;
        // The games' own logs are not needed here; keep memory flat.
        if (link.serverGame.size() > 1000) link.serverGame.clear();
        if (link.clientGame.size() > 1000) link.clientGame.clear();
    }
    Check(upOk == frames && downOk == frames, "every frame in both directions arrives intact across the re-key boundary");
    Check(link.server->Active(Conn) && link.client->Active(Conn), "and the connection is still active afterwards");
}

void ReconnectOnTheSameSlot() {
    Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit);
    link.Connect();
    link.Pump();
    Check(link.server->Active(Conn), "first connection active");
    link.Connect();   // the same slot is reused for a new connection: new stock key frame
    link.Pump();
    Check(link.server->Active(Conn) && link.client->Active(Conn), "a second connection on the same slot negotiates afresh");
    link.ServerPush(0x1A44, Text("after reconnect"));
    Check(link.ClientReceiveAll() && link.clientGame.back().body == Text("after reconnect"), "and traffic flows");
}

DeviceIdWire::Device SampleDevice() {
    DeviceIdWire::Device d;
    d.hash[0].fill(0x11);
    d.hash[1].fill(0x22);
    d.hash[3].fill(0x44);
    return d;
}

void UniqueIdTravelsSealed() {
    const Bytes body = DeviceIdWire::Build(SampleDevice());
    Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit, true, body);
    link.Connect();
    link.ClientReceiveAll();   // offer -> hello
    link.ServerReceiveAll();   // hello -> server hello
    link.ClientReceiveAll();   // server hello -> ready, then the unique id
    Check(link.toServer.size() == 2 && link.toServer[0].opcode == OpcodeChannelReady &&
          link.toServer[1].opcode == DeviceIdWire::Opcode, "the id frame follows the ready frame");
    Check(link.toServer[1].body.size() == body.size() + TagBytes &&
          !std::equal(body.begin(), body.end(), link.toServer[1].body.begin()), "and is sealed on the wire");
    DeviceIdWire::Device got;
    Check(!link.server->PendingDevice(Conn, got), "nothing pending before the server opens it");
    Check(link.ServerReceiveAll() && link.serverGame.empty(), "the server's game never sees it");
    Check(link.server->PendingDevice(Conn, got) && got.hash == SampleDevice().hash, "the server reads the same values");
    link.server->DeviceTaken(Conn);
    Check(!link.server->PendingDevice(Conn, got), "taken once");
    link.ClientPush(Conn, DeviceIdWire::Opcode, body);
    Check(link.ServerReceiveAll() && link.serverGame.empty() && !link.server->PendingDevice(Conn, got),
          "a second id on the same connection is ignored");
    link.ClientPush(Conn, 0x3001, Text("still fine"));
    Check(link.ServerReceiveAll() && link.serverGame.back().body == Text("still fine"), "and traffic continues");
    link.Connect();
    link.Pump();
    Check(link.server->PendingDevice(Conn, got), "a new connection reports again");
}

void UniqueIdOnlyWhenAsked() {
    {   // a server that does not ask (also every older server): the client sends nothing
        Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit, false, DeviceIdWire::Build(SampleDevice()));
        link.Connect();
        link.Pump();
        Check(link.server->Active(Conn) && link.deviceAsked == 0 && link.serverGame.empty(), "no request, no id frame");
    }
    {   // the client could read nothing
        Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit, true, {});
        link.Connect();
        link.Pump();
        DeviceIdWire::Device got;
        Check(link.server->Active(Conn) && !link.server->PendingDevice(Conn, got) && link.serverGame.empty(), "an empty id sends no frame");
    }
    {   // a malformed id is dropped and the connection lives
        Link link(ClientGuard::Mode::Audit, ServerGuard::Mode::Audit, true, Text("junk"));
        link.Connect();
        link.Pump();
        DeviceIdWire::Device got;
        link.ClientPush(Conn, 0x3001, Text("after junk"));
        Check(link.ServerReceiveAll() && link.serverGame.size() == 1 && !link.server->PendingDevice(Conn, got), "junk is ignored");
    }
    {   // an unsealed id frame never reaches the server's game and is not believed
        Link link(ClientGuard::Mode::Disabled, ServerGuard::Mode::Audit, true, {});
        link.Connect();
        link.toServer.push_back({DeviceIdWire::Opcode, DeviceIdWire::Build(SampleDevice())});
        DeviceIdWire::Device got;
        Check(link.ServerReceiveAll() && link.serverGame.empty() && !link.server->PendingDevice(Conn, got), "unsealed id dropped");
    }
}

void UniqueIdFormatAndFilters() {
    using namespace DeviceIdWire;
    const Device sample = SampleDevice();
    const Bytes body = Build(sample);
    Device out;
    Check(body.size() == 2 + 3 * 17 && Parse(body.data(), body.size(), out) && out.hash == sample.hash, "round trip");
    Check(Build(Device{}).empty(), "nothing to send");
    for (std::size_t n = 0; n < body.size(); ++n) Check(!Parse(body.data(), n, out), "every truncation is refused");
    auto bad = [&](std::size_t at, std::uint8_t value) { Bytes b = body; b[at] = value; return Parse(b.data(), b.size(), out); };
    Check(!bad(0, 2) && !bad(1, 0) && !bad(1, 5) && !bad(2, 0) && !bad(2, 5) && !bad(19, 1), "bad version, count and kinds are refused");
    Bytes zero = body;
    std::memset(zero.data() + 3, 0, DeviceIdWire::HashBytes);
    Check(!Parse(zero.data(), zero.size(), out), "an all zero hash is refused");

    Check(Normalize("  wd-abc 123 \r\n") == "WD-ABC123", "trimmed and upper cased");
    for (const char* junk : {"", "abc", "00000000000000000000000000000000", "FFFFFFFF-FFFF-FFFF-FFFF-FFFFFFFFFFFF",
                             "To be filled by O.E.M.", "Default string", "None", "System Serial Number", "123456789",
                             "03000200-0400-0500-0006-000700080009"})
        Check(Normalize(junk).empty(), "placeholder values are dropped");
    Check(HashInput(MachineGuid, "abcd-1234") != HashInput(DriveSerial, "abcd-1234"), "the same text differs per kind");

    // SMBIOS: a type 1 structure with a UUID, then a type 2 whose serial is its second string.
    Bytes table = {1, 0x1B, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 16; ++i) table.push_back(static_cast<std::uint8_t>(0xA0 + i));
    table.resize(0x1B, 0);
    table.push_back(0); table.push_back(0);
    const Bytes board = {2, 8, 1, 0, 1, 0, 0, 2};
    table.insert(table.end(), board.begin(), board.end());
    for (const char c : std::string("Maker\0SER-9876\0\0", 16)) table.push_back(static_cast<std::uint8_t>(c));
    const SmbiosValues values = ReadSmbios(table.data(), table.size());
    Check(values.systemUuid == "A0A1A2A3A4A5A6A7A8A9AAABACADAEAF" && values.boardSerial == "SER-9876", "SMBIOS values are read");
    for (std::size_t n = 0; n <= table.size(); ++n) {
        const Bytes cut(table.begin(), table.begin() + n); // exact size, so a read past the end is out of the buffer
        ReadSmbios(cut.data(), cut.size());
    }
    Check(true, "every truncated table is handled");
}

// Reads this PC for real. Prints only which values were found, never the values or hashes.
void UniqueIdOnThisPc() {
    const DeviceIdWire::Device& device = ClientGuard::LocalDevice();
    std::printf("  this PC: machine_guid=%d system_uuid=%d board_serial=%d drive_serial=%d\n",
                device.Has(DeviceIdWire::MachineGuid), device.Has(DeviceIdWire::SystemUuid),
                device.Has(DeviceIdWire::BoardSerial), device.Has(DeviceIdWire::DriveSerial));
    Check(device.Has(DeviceIdWire::MachineGuid), "the Windows install id is readable");
    DeviceIdWire::Device out;
    const Bytes body = DeviceIdWire::Build(device);
    Check(DeviceIdWire::Parse(body.data(), body.size(), out) && out.hash == device.hash, "and the real frame parses");
}
} // namespace

int main() {
    FullSessionBetweenTheRealEngines();
    ClientAndServerModeMatrix();
    TrafficBeforeReady();
    LongSessionCrossesRekeyBoundary();
    ReconnectOnTheSameSlot();
    UniqueIdTravelsSealed();
    UniqueIdOnlyWhenAsked();
    UniqueIdFormatAndFilters();
    UniqueIdOnThisPc();
    std::printf("Channel interop tests passed (%d checks)\n", checks);
    return 0;
}
