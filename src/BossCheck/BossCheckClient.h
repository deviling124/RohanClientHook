#pragma once
#include "../../shared/BossCheckProtocol.h"
#include <deque>
#include <string>
#include <vector>

// Client side of the Boss Check protocol (shared/BossCheckProtocol.h): one list request at a time, paging, the
// timeout and the text of a row (alive, or the estimated time until the boss is back). No game or Windows dependencies, so it is unit tested on its own (tests/BossCheckClientTests.cpp). The window reads it.
namespace BossCheckClient {

constexpr int RowsPerPage = 6;
constexpr unsigned long long TimeoutMs = 6000, MinGapMs = 1000;
// Reasons that never come from the server: 100 = no answer in time, 101 = asked again too soon.
constexpr int ErrorTimeout = 100, ErrorTooSoon = 101;

// "Alive"; "Dead" when the server does not know when it is back; else the estimate in whole minutes, rounded up, short enough for
// the 99 pixels of the column: "in ~12m", "in ~1h 23m", "in ~2d 5h". "Soon" once the time is over: the list is not read again by itself.
inline std::string StatusText(bool alive, std::uint32_t seconds, unsigned long long passed) {
    if (alive) return "Alive";
    if (!seconds) return "Dead";
    if (passed >= seconds) return "Soon";
    const unsigned long long minutes = (seconds - passed + 59) / 60;
    if (minutes < 60) return "in ~" + std::to_string(minutes) + "m";
    if (minutes < 24 * 60) return "in ~" + std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
    return "in ~" + std::to_string(minutes / 1440) + "d " + std::to_string(minutes % 1440 / 60) + "h";
}

class Client {
public:
    // Asks the server for the list. False (see rejected()) when the last request was less than a second ago.
    bool Refresh(unsigned long long nowMs) {
        if (Busy(nowMs)) { rejected_ = ErrorTooSoon; return false; }
        rejected_ = 0;
        Begin(nowMs);
        list_ = BossWire::List{};
        list_.nonce = nonce_;
        waitingList_ = true;
        commands_.push_back(BossWire::BuildList(nonce_));
        return true;
    }
    void Receive(std::string_view line) {
        if (!waitingList_) return;
        if (!BossWire::Apply(list_, line)) return;
        if (list_.done || list_.error) { waitingList_ = false; update_ = true; if (page_ >= Pages()) page_ = Pages() - 1; }
    }
    void Tick(unsigned long long nowMs) {
        if (waitingList_ && nowMs >= startedAt_ && nowMs - startedAt_ > TimeoutMs) {
            list_.error = ErrorTimeout;
            update_ = true;
            waitingList_ = false;
        }
    }
    std::vector<std::string> TakeCommands() {
        std::vector<std::string> out(commands_.begin(), commands_.end());
        commands_.clear();
        return out;
    }
    // True once after a list answer (or a failure) arrived.
    bool TakeUpdate() { const bool v = update_; update_ = false; return v; }
    void Reset() { commands_.clear(); waitingList_ = update_ = started_ = false; list_ = BossWire::List{}; page_ = 0; }

    // Paging: 6 rows per page. Pages() is at least 1.
    int Pages() const { const int n = static_cast<int>(list_.rows.size()); return n <= 0 ? 1 : (n + RowsPerPage - 1) / RowsPerPage; }
    int page() const { return page_; }
    void First() { page_ = 0; }
    void Last() { page_ = Pages() - 1; }
    void Prev() { if (page_ > 0) --page_; }
    void Next() { if (page_ + 1 < Pages()) ++page_; }
    // The list row shown in screen row `slot` (0..5) of the current page, or null.
    const BossWire::Row* RowAt(int slot) const {
        const int i = page_ * RowsPerPage + slot;
        return slot >= 0 && slot < RowsPerPage && i < static_cast<int>(list_.rows.size()) ? &list_.rows[static_cast<std::size_t>(i)] : nullptr;
    }
    // The text beside the name. The seconds count from the request, so "Soon" comes early by at most the answer's way.
    std::string StatusAt(int slot, unsigned long long nowMs) const {
        const auto* row = RowAt(slot);
        if (!row) return {};
        return StatusText(row->alive, row->respawnSeconds, nowMs > startedAt_ ? (nowMs - startedAt_) / 1000 : 0);
    }
    bool waiting() const { return waitingList_; }
    int error() const { return list_.error; }
    int rejected() const { return rejected_; }
    const BossWire::List& list() const { return list_; }

private:
    bool Busy(unsigned long long nowMs) const {
        return waiting() || (started_ && nowMs >= startedAt_ && nowMs - startedAt_ < MinGapMs);
    }
    void Begin(unsigned long long nowMs) {
        nonce_ = nonce_ >= 0x7fffffffu ? 1u : nonce_ + 1;
        started_ = true;
        startedAt_ = nowMs;
        list_.error = 0;
    }
    BossWire::List list_;
    std::deque<std::string> commands_;
    std::uint32_t nonce_ = 0;
    unsigned long long startedAt_ = 0;
    bool started_ = false, waitingList_ = false, update_ = false;
    int rejected_ = 0, page_ = 0;
};

inline Client& Shared() {
    static Client client;
    return client;
}

inline const char* ListErrorText(int code) {
    switch (code) {
    case 1: return "Boss Check is turned off on this server.";
    case 3: case ErrorTooSoon: return "Please wait a moment before refreshing.";
    case ErrorTimeout: return "The server did not answer. Is the server updated?";
    default: return "Boss Check failed.";
    }
}
}  // namespace BossCheckClient
