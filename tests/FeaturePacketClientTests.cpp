// Offline tests for the client side of the feature packets, end to end against the server router.
#include "../src/FeaturePackets/BossAdapter.h"
#include "../../RohanMapServ_Hook/src/FeaturePackets/Lines.h"
#include <cstdio>
#include <cstdlib>

using namespace FeatureWire;

namespace {
int checks = 0;
void Check(bool ok, const char* what) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}
bool Boss(void*, const Message& m, const FeaturePackets::Reply& reply) {
    if (m.header.message != BossList) return false;
    reply(Build({BossCheck, BossVersion, BossRows, m.header.request}, BuildBossRows({{0, true, "Bel zac"}, {1, false, "Silva", 0x01020304}})));
    return true;
}
std::string handled;
bool Echo(void*, const unsigned char* chat, std::size_t bytes) {
    handled.assign(reinterpret_cast<const char*>(chat) + 15, bytes - 15);
    return true;
}
}

int main() {
    FeaturePackets::Register(BossCheck, BossVersion, Boss);
    FeaturePackets::RegisterLine(Inspect, Echo);
    FeaturePackets::CharacterOf() = [](void*) { return 7; };
    std::vector<std::string> logs;
    FeaturePackets::Router router(nullptr);
    FeaturePackets::Link link;
    link.SetLogger([&](const char* text) { logs.emplace_back(text); });
    void* const conn = reinterpret_cast<void*>(0x10);
    void* const other = reinterpret_cast<void*>(0x20);
    std::vector<Bytes> sent;
    link.SetSender([&](void*, std::uint16_t opcode, const std::uint8_t* body, std::size_t n) {
        Check(opcode == RequestOpcode, "request opcode");
        sent.emplace_back(body, body + n);
        return true;
    });
    const auto serve = [&] {
        for (const Bytes& b : sent)
            router.Receive(conn, b.data(), b.size(), true, 1000, [&](const Bytes& r) { link.Receive(conn, r.data(), r.size()); });
        sent.clear();
    };
    Bytes key(KeyFrameBytes, 0);
    link.KeyFrame(conn, key.data(), key.size(), false);
    link.Tick(true, nullptr);
    Check(sent.empty() && !FeaturePackets::SendBoss(link, BossWire::BuildList(1)), "a stock server gets nothing; chat is used");
    for (std::size_t i = 0; i < MarkerBytes; ++i) key[MarkerOffset + i] = Marker[i];
    link.KeyFrame(conn, key.data(), key.size(), true);
    link.Tick(true, [](void*) { return false; });
    link.Tick(false, [](void*) { return true; });
    Check(sent.empty(), "waits for the channel and the world");
    link.Tick(true, [](void*) { return true; });
    link.Tick(true, [](void*) { return true; });
    Check(sent.size() == 1, "one Hello");
    serve();
    Check(link.Supports(BossCheck), "agreed");
    Check(FeaturePackets::SendBoss(link, BossWire::BuildList(5)), "list goes as a packet");
    serve();
    auto messages = link.Take();
    Check(messages.size() == 1, "one reply");
    BossWire::List list; list.nonce = 5;
    for (const auto& line : FeaturePackets::BossLines(messages[0])) Check(BossWire::Apply(list, line), "line applies");
    Check(list.done && list.rows.size() == 2 && list.rows[0].name == "Bel zac" && list.rows[0].respawnSeconds == 0, "list shown");
    Check(!list.rows[1].alive && list.rows[1].name == "Silva" && list.rows[1].respawnSeconds == 0x01020304, "respawn time shown");
    Check(!FeaturePackets::SendBoss(link, BossWire::BuildMove(6, 0)) && sent.empty(), "the move is never sent");

    // Line features: the same command and reply text, as packets.
    Check(link.SendLine(".ins1 view 1 Bob"), "a command goes as a packet");
    serve();
    Check(handled == ".ins1 view 1 Bob", "the server handler gets the command");
    Check(!link.SendLine(".cbk1 mine 1"), "a feature the server does not have stays on chat");
    Check(!link.SendLine(".dropbuff give 1 1") && !link.SendLine("hello"), "ordinary chat is never taken");
    const std::string reply = "INS1 error 1 2";
    Bytes fields;
    Check(EncodeReply(*FindLineFeature(Inspect), reply, fields), "reply encodes");
    const Bytes line = Build({Inspect, LineVersion, LineReply, 0}, fields);
    link.Receive(conn, line.data(), line.size());
    Check(FeaturePackets::Link::ReplyLine(link.Take().at(0)) == reply, "reply line");
    Message wrong{{Inspect, LineVersion, LineReply, 0}, Bytes{'C', 'B', 'K', '1', ' '}};
    Check(FeaturePackets::Link::ReplyLine(wrong).empty(), "text is not a binary payload");
    link.SendLine(".ins1 view 2 Bob");
    unsigned packetLogs = 0, chatLogs = 0, agreedLogs = 0;
    for (const auto& text : logs) {
        packetLogs += text == "feature packets: inspect is sent as packets";
        chatLogs += text == "feature packets: collection_book was not sent: the server has not agreed packets for it";
        agreedLogs += text.find("agreed with the server") != std::string::npos;
    }
    Check(packetLogs == 1 && chatLogs == 1 && agreedLogs == 1, "each route is logged once");
    sent.clear();

    const Bytes row = Build({BossCheck, BossVersion, BossMoved, 1}, Bytes{0, 0});
    link.Receive(other, row.data(), row.size());
    link.Receive(conn, row.data(), 3);
    Check(link.Take().empty(), "another connection and short frames are ignored");
    for (std::size_t i = 0; i < FeaturePackets::Link::MaxQueued + 100; ++i) link.Receive(conn, row.data(), row.size());
    Check(link.Take().size() == FeaturePackets::Link::MaxQueued, "queue is bounded");
    link.KeyFrame(conn, key.data(), key.size(), false);
    Check(!link.Supports(BossCheck), "a new connection starts over");
    std::printf("Feature packet client tests passed (%d checks).\n", checks);
    return 0;
}
