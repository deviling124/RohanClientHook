#pragma once
#include "../../shared/QuestBoardProtocol.h"
#include <deque>
#include <string>
#include <vector>

// Client side of the Quest Board protocol (shared/QuestBoardProtocol.h): one list request at a time, paging, the timeout and the text the
// window shows. No game or Windows dependencies, so it is unit tested on its own (tests/QuestBoardClientTests.cpp). The window reads it.
namespace QuestBoardClient {

constexpr int RowsPerPage = 6;
constexpr std::size_t MaxProgress = 8;
constexpr unsigned long long TimeoutMs = 8000, MinGapMs = 2000;
// Reasons that never come from the server: 100 = no answer in time, 101 = asked again too soon.
constexpr int ErrorTimeout = 100, ErrorTooSoon = 101;

class Client {
public:
    // Asks the server for the list. False (see rejected()) when the last request was less than two seconds ago.
    bool Refresh(unsigned long long nowMs) {
        if (Busy(nowMs)) { rejected_ = ErrorTooSoon; return false; }
        rejected_ = 0;
        nonce_ = nonce_ >= 0x7fffffffu ? 1u : nonce_ + 1;
        started_ = true;
        startedAt_ = nowMs;
        QuestWire::List fresh;
        fresh.nonce = nonce_;
        // The old rows stay visible until the new answer completes, so a refresh does not blank the window.
        pending_ = std::move(fresh);
        waiting_ = true;
        commands_.push_back(QuestWire::BuildList(nonce_));
        return true;
    }
    void Receive(std::string_view line) {
        // Unasked kill progress: kept for the native kill line, the newest few only.
        QuestWire::Progress step;
        if (QuestWire::ParseProgress(line, step)) {
            if (progress_.size() >= MaxProgress) progress_.pop_front();
            progress_.push_back(std::move(step));
            return;
        }
        if (!waiting_) return;
        if (!QuestWire::Apply(pending_, line)) return;
        if (pending_.done || pending_.error) {
            waiting_ = false;
            update_ = true;
            if (pending_.error) { error_ = pending_.error; }
            else { error_ = 0; list_ = std::move(pending_); }
            if (page_ >= Pages()) page_ = Pages() - 1;
        }
    }
    void Tick(unsigned long long nowMs) {
        if (waiting_ && nowMs >= startedAt_ && nowMs - startedAt_ > TimeoutMs) {
            waiting_ = false;
            error_ = ErrorTimeout;
            update_ = true;
        }
    }
    std::vector<std::string> TakeCommands() {
        std::vector<std::string> out(commands_.begin(), commands_.end());
        commands_.clear();
        return out;
    }
    // Kill progress lines that arrived since the last call, oldest first.
    std::vector<QuestWire::Progress> TakeProgress() {
        std::vector<QuestWire::Progress> out(progress_.begin(), progress_.end());
        progress_.clear();
        return out;
    }
    // True once after an answer (or a failure) arrived.
    bool TakeUpdate() { const bool v = update_; update_ = false; return v; }
    void Reset() { commands_.clear(); progress_.clear(); waiting_ = update_ = started_ = false; list_ = {}; pending_ = {}; page_ = 0; error_ = 0; rejected_ = 0; }

    // Paging: 6 rows per page. Pages() is at least 1.
    int Pages() const { const int n = static_cast<int>(list_.rows.size()); return n <= 0 ? 1 : (n + RowsPerPage - 1) / RowsPerPage; }
    int page() const { return page_; }
    void First() { page_ = 0; }
    void Last() { page_ = Pages() - 1; }
    void Prev() { if (page_ > 0) --page_; }
    void Next() { if (page_ + 1 < Pages()) ++page_; }
    // The row shown in screen row `slot` (0..5) of the current page, or null.
    const QuestWire::Row* RowAt(int slot) const {
        const int i = page_ * RowsPerPage + slot;
        return slot >= 0 && slot < RowsPerPage && i < static_cast<int>(list_.rows.size()) ? &list_.rows[static_cast<std::size_t>(i)] : nullptr;
    }
    bool waiting() const { return waiting_; }
    int error() const { return error_; }
    int rejected() const { return rejected_; }
    const QuestWire::List& list() const { return list_; }

private:
    bool Busy(unsigned long long nowMs) const {
        return waiting_ || (started_ && nowMs >= startedAt_ && nowMs - startedAt_ < MinGapMs);
    }
    QuestWire::List list_, pending_;
    std::deque<std::string> commands_;
    std::deque<QuestWire::Progress> progress_;
    std::uint32_t nonce_ = 0;
    unsigned long long startedAt_ = 0;
    bool started_ = false, waiting_ = false, update_ = false;
    int rejected_ = 0, page_ = 0, error_ = 0;
};

inline Client& Shared() {
    static Client client;
    return client;
}

inline const char* ErrorText(int code) {
    switch (code) {
    case QuestWire::ErrOff: return "The Quest Board is turned off on this server.";
    case QuestWire::ErrBusy: case ErrorTooSoon: return "Please wait a moment before refreshing.";
    case QuestWire::ErrUnavailable: return "Quests are not available right now. Try again later.";
    case ErrorTimeout: return "The server did not answer. Is the server updated?";
    default: return "The Quest Board failed.";
    }
}

// The window's texts. Names are clipped to what the row can show.
inline std::string Clip(const std::string& text, std::size_t limit) {
    return text.size() <= limit ? text : text.substr(0, limit - 3) + "...";
}
inline std::string NameText(const QuestWire::Row& row) { return Clip(row.name, 40); }
inline std::string ProgressText(const QuestWire::Row& row) {
    if (row.done) return "Completed";
    return std::to_string(row.progress) + " / " + std::to_string(row.count);
}
inline std::string TagText(const QuestWire::Row& row) {
    return std::string(row.period == 2 ? "Weekly" : "Daily") + " +" + std::to_string(row.reward) + " EP";
}
// One short line for the summary row (the full sentences above are too long for it).
inline const char* ShortError(int code) {
    switch (code) {
    case QuestWire::ErrOff: return "Quests are off on this server.";
    case QuestWire::ErrBusy: case ErrorTooSoon: return "Please wait a moment.";
    case QuestWire::ErrUnavailable: return "Quests are unavailable right now.";
    case ErrorTimeout: return "No answer. Is the server updated?";
    default: return "The Quest Board failed.";
    }
}
inline std::string SummaryText(const QuestWire::List& list, bool waiting, int error) {
    if (error) return ShortError(error);
    if (!list.haveHead) return waiting ? "Loading quests..." : "No quests yet.";
    std::string text = "Streak " + std::to_string(list.streak) + (list.streak == 1 ? " day" : " days");
    text += "   Today " + std::to_string(list.pointsToday) + (list.cap > 0 ? " / " + std::to_string(list.cap) : std::string()) + " EP";
    return text;
}
// The native kill line for a kill quest step, e.g. "Defeat 200 monsters 3 / 200".
inline std::string ProgressLine(const QuestWire::Progress& step) {
    return Clip(step.name, 40) + " " + std::to_string(step.progress) + " / " + std::to_string(step.count);
}
inline std::string PageText(int page, int pages) { return "Page " + std::to_string(page + 1) + " / " + std::to_string(pages); }
}  // namespace QuestBoardClient
