#pragma once
// Client side of the feature packets (RohanMapServ_Hook/docs/FEATURE_PACKETS_DESIGN.md). Header only, no game
// addresses. The network worker thread feeds frames in; the game thread sends and takes messages. Nothing the
// server (or something posing as it) sends is trusted: sizes, header and source connection are checked and the
// queue is bounded.
#include "../../shared/FeaturePacket.h"
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <utility>

namespace FeaturePackets {

class Link {
public:
    // A Quest Pass answer is one line per reward (up to 200), all in one server tick.
    static constexpr std::size_t MaxQueued = 512;
    // One line per event, no payloads. May be called from either thread, never with the lock held.
    using LogFn = std::function<void(const char*)>;
    void SetLogger(LogFn log) {
        std::lock_guard<std::mutex> guard(lock_);
        log_ = std::move(log);
    }
    // Pushes one frame through the game's own send path. Never called with the lock held.
    using SendFn = std::function<bool(void* connection, std::uint16_t opcode, const std::uint8_t* body, std::size_t n)>;

    void SetSender(SendFn send) {
        std::lock_guard<std::mutex> guard(lock_);
        send_ = std::move(send);
    }
    // A stock key frame arrived. `channelExpected`: the encrypted channel will be used, so wait for it.
    void KeyFrame(void* connection, const std::uint8_t* body, std::size_t n, bool channelExpected) {
        const bool marked = FeatureWire::HasMarker(body, n);
        std::lock_guard<std::mutex> guard(lock_);
        if (!marked && connection != connection_) return;
        ResetLocked();
        if (marked) { connection_ = connection; channelExpected_ = channelExpected; }
    }
    // A 0x3F11 body (already opened by the channel). The caller always consumes the frame.
    void Receive(void* connection, const std::uint8_t* body, std::size_t n) {
        using namespace FeatureWire;
        Message message;
        if (!Parse(body, n, MaxReplyBytes, message)) return;
        std::unique_lock<std::mutex> guard(lock_);
        if (!connection_ || connection != connection_ || !greeted_) return;
        if (message.header.feature == Control) {
            std::vector<Supported> list;
            if (welcomed_ || message.header.version != 1 || message.header.message != Welcome ||
                !ParseFeatures(message.payload, list)) return;
            welcomed_ = true;
            std::string names;
            for (const Supported& s : list)
                for (const Supported& ours : Ours())
                    if (s.feature == ours.feature && s.version == ours.version && agreed_.insert(s.feature).second)
                        names += std::string(" ") + Name(s.feature);
            const LogFn log = log_;
            guard.unlock();
            if (log) log(("feature packets: agreed with the server, using packets for:" + (names.empty() ? std::string(" nothing") : names)).c_str());
        } else if (agreed_.count(message.header.feature) && inbound_.size() < MaxQueued) {
            inbound_.push_back(std::move(message));
        }
    }
    // Game thread: says Hello once per connection, when a player is in the world and the channel (if used) is up.
    void Tick(bool inWorld, const std::function<bool(void*)>& channelActive) {
        using namespace FeatureWire;
        void* connection = nullptr;
        bool wait = false;
        {
            std::lock_guard<std::mutex> guard(lock_);
            if (!inWorld || !connection_ || greeted_) return;
            connection = connection_;
            wait = channelExpected_;
        }
        if (wait && !(channelActive && channelActive(connection))) return;
        {
            std::lock_guard<std::mutex> guard(lock_);
            if (connection != connection_ || greeted_) return;
            greeted_ = true; // before sending: the answer can arrive on the worker thread at once
        }
        Push(connection, Build({Control, 1, Hello, 1}, BuildFeatures(Ours())));
    }
    bool Supports(std::uint8_t feature) {
        std::lock_guard<std::mutex> guard(lock_);
        return agreed_.count(feature) != 0;
    }
    bool Send(const FeatureWire::Header& header, const FeatureWire::Bytes& payload) {
        void* connection = nullptr;
        {
            std::lock_guard<std::mutex> guard(lock_);
            if (!agreed_.count(header.feature)) return false;
            connection = connection_;
        }
        return Push(connection, FeatureWire::Build(header, payload));
    }
    // True when the hidden Say command went out as a packet; false: send it as chat, as before.
    bool SendLine(const std::string& command) {
        using namespace FeatureWire;
        const LineFeature* f = FeatureOfCommand(command);
        if (!f || !PlainText(reinterpret_cast<const std::uint8_t*>(command.data()), command.size(), MaxCommandBytes)) return false;
        const bool sent = Send({f->feature, LineVersion, LineCommand, 0}, Bytes(command.begin(), command.end()));
        NoteRoute(f->feature, sent);
        return sent;
    }
    // Logs the route a feature takes, when it first takes it on this connection.
    void NoteRoute(std::uint8_t feature, bool packet) {
        LogFn log;
        {
            std::lock_guard<std::mutex> guard(lock_);
            // Only a server with feature packets: otherwise everything is chat and there is nothing to tell.
            if (!connection_ || !routes_.insert({feature, packet}).second) return;
            log = log_;
        }
        if (log) log((std::string("feature packets: ") + Name(feature) + (packet ? " is sent as packets" : " is sent over chat")).c_str());
    }
    // The reply line of a line feature, or empty for anything else or anything malformed.
    static std::string ReplyLine(const FeatureWire::Message& m) {
        using namespace FeatureWire;
        const LineFeature* f = FindLineFeature(m.header.feature);
        if (!f || m.header.version != LineVersion || m.header.message != LineReply || m.payload.size() > MaxLineBytes) return {};
        for (const std::uint8_t c : m.payload)
            if (c < 0x20) return {};
        const std::string line(m.payload.begin(), m.payload.end()), prefix = f->reply;
        return !prefix.empty() && line.compare(0, prefix.size(), prefix) == 0 ? line : std::string();
    }
    std::deque<FeatureWire::Message> Take() {
        std::lock_guard<std::mutex> guard(lock_);
        std::deque<FeatureWire::Message> out;
        out.swap(inbound_);
        return out;
    }
    void Reset() {
        std::lock_guard<std::mutex> guard(lock_);
        ResetLocked();
    }

private:
    static std::vector<FeatureWire::Supported> Ours() {
        std::vector<FeatureWire::Supported> list{{FeatureWire::BossCheck, FeatureWire::BossVersion}};
        for (const auto& f : FeatureWire::LineFeatures) list.push_back({f.feature, FeatureWire::LineVersion});
        return list;
    }
    static const char* Name(std::uint8_t feature) {
        const FeatureWire::LineFeature* f = FeatureWire::FindLineFeature(feature);
        return f ? f->name : "boss_check";
    }
    void ResetLocked() {
        routes_.clear();
        connection_ = nullptr;
        channelExpected_ = greeted_ = welcomed_ = false;
        agreed_.clear();
        inbound_.clear();
    }
    bool Push(void* connection, const FeatureWire::Bytes& body) {
        SendFn send;
        {
            std::lock_guard<std::mutex> guard(lock_);
            send = send_;
        }
        return send && body.size() <= FeatureWire::MaxRequestBytes &&
               send(connection, FeatureWire::RequestOpcode, body.data(), body.size());
    }
    std::mutex lock_;
    SendFn send_;
    void* connection_ = nullptr;
    bool channelExpected_ = false, greeted_ = false, welcomed_ = false;
    std::set<std::uint8_t> agreed_;
    std::set<std::pair<std::uint8_t, bool>> routes_;
    LogFn log_;
    std::deque<FeatureWire::Message> inbound_;
};

inline Link& Shared() {
    static Link link;
    return link;
}
// Set by ClientGuard: true once the encrypted channel on that connection seals both directions.
inline std::function<bool(void*)>& ChannelActive() {
    static std::function<bool(void*)> active;
    return active;
}

} // namespace FeaturePackets
