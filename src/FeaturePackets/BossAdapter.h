#pragma once
// Translates between the Boss Check client (which speaks the `.bos1` / `BOS1` lines) and the feature packets, so
// the window and its state machine are the same on both routes.
#include "Link.h"
#include "../../shared/BossCheckProtocol.h"
#include <string>
#include <vector>

namespace FeaturePackets {

// True when the command went out as a packet; false means: send it as chat, as before.
inline bool SendBoss(Link& link, const std::string& command) {
    using namespace FeatureWire;
    BossWire::Request request;
    if (!BossWire::ParseRequest(command, request)) return false;
    link.NoteRoute(BossCheck, link.Supports(BossCheck));
    if (!link.Supports(BossCheck)) return false;
    Bytes payload;
    if (request.move) payload.push_back(static_cast<std::uint8_t>(request.index));
    return link.Send({BossCheck, BossVersion, request.move ? BossMove : BossList, request.nonce}, payload);
}
// The `BOS1` lines one reply stands for; empty for anything malformed.
inline std::vector<std::string> BossLines(const FeatureWire::Message& m) {
    using namespace FeatureWire;
    std::vector<std::string> lines;
    if (m.header.feature != BossCheck || m.header.version != BossVersion) return lines;
    const std::uint32_t nonce = m.header.request;
    if (m.header.message == BossRows) {
        std::vector<BossRow> rows;
        if (!ParseBossRows(m.payload, rows)) return lines;
        for (const BossRow& row : rows) lines.push_back(BossWire::BuildRow(nonce, row.index, row.alive, row.name));
        lines.push_back(BossWire::BuildDone(nonce, static_cast<int>(rows.size())));
    } else if (m.header.message == BossMoved && m.payload.size() == 2) {
        lines.push_back(BossWire::BuildMoved(nonce, m.payload[0], m.payload[1]));
    } else if (m.header.message == BossError && m.payload.size() == 1) {
        lines.push_back(BossWire::BuildError(nonce, m.payload[0]));
    }
    return lines;
}

} // namespace FeaturePackets
