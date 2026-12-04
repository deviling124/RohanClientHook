#pragma once
#include "../../shared/QuestBoardProtocol.h"
#include <algorithm>
#include <string>
#include <vector>

// Client side of the Quest Pass part of the Quest Board protocol: the season with its rewards, claim / claim all / buy premium
// and the texts of the window. No game or Windows dependencies (tests/QuestBoardClientTests.cpp). The server decides everything;
// this only shows what it said and asks.
namespace QuestPassClient {

constexpr int Columns = 9;
constexpr unsigned long long TimeoutMs = 8000, StateGapMs = 2100, ActionGapMs = 1100, ConfirmMs = 5000;
constexpr std::uint32_t FirstNonce = 0x40000000u;   // apart from the quest list nonces, so an error line reaches its owner

class Client {
public:
    // Asks for the season now, or as soon as the server's two second limit allows (Tick sends it).
    void Refresh(unsigned long long now) { wanted_ = true; Tick(now); }

    void Tick(unsigned long long now) {
        if (waiting_ && now - sentAt_ > TimeoutMs) {
            waiting_ = false;
            message_ = "The server did not answer.";
            update_ = true;
        }
        if (armed_ && now - armedAt_ > ConfirmMs) { armed_ = false; update_ = true; }
        if (wanted_ && !waiting_ && (!stateSentAt_ || now - stateSentAt_ >= StateGapMs)) {
            wanted_ = false;
            Begin(now, false);
            stateSentAt_ = now;
            pending_.clear();
            pendingSeason_ = {};
            haveSeason_ = false;
            commands_.push_back(".qst1 pass " + std::to_string(nonce_));
        }
    }

    bool Claim(int level, int track, unsigned long long now) {
        const auto* reward = Find(level, track);
        if (!reward || !Claimable(*reward) || !CanAct(now)) return false;
        Act(now, "claim", std::to_string(season_.id) + " " + std::to_string(level) + " " + std::to_string(track));
        return true;
    }
    bool ClaimAll(unsigned long long now) {
        if (!loaded_ || !CanAct(now)) return false;
        bool any = false;
        for (const auto& reward : rewards_) any = any || Claimable(reward);
        if (!any) { message_ = "Nothing to claim."; update_ = true; return false; }
        Act(now, "all", std::to_string(season_.id));
        return true;
    }
    // The first click only asks for confirmation; a second one within five seconds buys at the price shown.
    bool Buy(unsigned long long now) {
        if (!loaded_ || season_.premium || !CanAct(now)) return false;
        if (!armed_ || now - armedAt_ > ConfirmMs) {
            armed_ = true;
            armedAt_ = now;
            message_ = "Click again to buy premium for " + std::to_string(season_.cost) + " Event Points.";
            update_ = true;
            return false;
        }
        Act(now, "buy", std::to_string(season_.id) + " " + std::to_string(season_.cost));
        return true;
    }

    // Takes the pass lines of the current request; everything else is ignored.
    void Receive(std::string_view text) {
        if (!waiting_) return;
        const auto w = QuestWire::Words(text);
        std::uint32_t nonce = 0;
        if (w.size() < 3 || w[0] != "QST1" || !QuestWire::Number(w[2], nonce) || nonce != nonce_) return;
        int v[7]{};
        const auto numbers = [&](std::size_t count) {
            for (std::size_t i = 0; i < count; ++i)
                if (!QuestWire::Number(w[3 + i], v[i]) || v[i] < 0) return false;
            return true;
        };
        if (!acting_ && w[1] == "pass" && w.size() == 11 && numbers(7)) {
            QuestWire::Season s;
            s.id = v[0]; s.secondsLeft = v[1]; s.maxLevel = v[2]; s.expPerLevel = v[3]; s.exp = v[4]; s.premium = v[5]; s.cost = v[6];
            if (s.id < 1 || s.maxLevel < 1 || s.maxLevel > 100 || s.expPerLevel < 1 || !QuestWire::Unhex(w[10], s.name)) return;
            pendingSeason_ = std::move(s);
            haveSeason_ = true;
        } else if (!acting_ && w[1] == "rw" && w.size() == 10 && numbers(6)) {
            QuestWire::Reward r;
            r.level = v[0]; r.track = v[1]; r.itemType = v[2]; r.quantity = v[3]; r.points = v[4]; r.claimed = v[5];
            if (r.level < 1 || r.level > 100 || r.track > 1 || !QuestWire::Unhex(w[9], r.name) ||
                pending_.size() >= QuestWire::MaxRewards) return;
            pending_.push_back(std::move(r));
        } else if (!acting_ && w[1] == "pend" && w.size() == 4 && numbers(1)) {
            Finish();
            if (!haveSeason_ || static_cast<int>(pending_.size()) != v[0]) { message_ = "The pass list arrived incomplete."; return; }
            const bool first = !loaded_ || season_.id != pendingSeason_.id;
            season_ = pendingSeason_;
            rewards_ = std::move(pending_);
            loaded_ = true;
            noSeason_ = false;
            if (first) page_ = (std::min)(Level() / Columns, Pages() - 1);
        } else if (acting_ && w[1] == "act" && w.size() == 6 && numbers(3)) {
            Finish();
            message_ = ActionText(v[0], v[1], v[2]);
            wanted_ = true;   // show what the server has now
        } else if (w[1] == "err" && w.size() == 4 && numbers(1)) {
            Finish();
            if (v[0] == QuestWire::ErrNoSeason) { loaded_ = false; noSeason_ = true; rewards_.clear(); message_.clear(); }
            else message_ = v[0] == QuestWire::ErrBusy ? "Please wait a moment." : "The pass is not available right now.";
        }
    }

    std::vector<std::string> TakeCommands() { auto out = std::move(commands_); commands_.clear(); return out; }
    bool TakeUpdate() { const bool v = update_; update_ = false; return v; }
    void Reset() { *this = Client(); }

    bool loaded() const { return loaded_; }
    bool noSeason() const { return noSeason_; }
    const QuestWire::Season& season() const { return season_; }
    const std::string& message() const { return message_; }
    int Level() const { return loaded_ ? (std::min)(season_.exp / season_.expPerLevel, season_.maxLevel) : 0; }
    int Pages() const { return loaded_ ? (season_.maxLevel + Columns - 1) / Columns : 1; }
    int page() const { return page_; }
    void Page(int page) { page_ = (std::max)(0, (std::min)(page, Pages() - 1)); update_ = true; }
    // The level shown in screen column 0..8, or 0.
    int LevelAt(int column) const {
        const int level = page_ * Columns + column + 1;
        return loaded_ && column >= 0 && column < Columns && level <= season_.maxLevel ? level : 0;
    }
    const QuestWire::Reward* Find(int level, int track) const {
        for (const auto& r : rewards_) if (loaded_ && r.level == level && r.track == track) return &r;
        return nullptr;
    }
    bool Claimable(const QuestWire::Reward& r) const {
        return loaded_ && !r.claimed && r.level <= Level() && (r.track == 0 || season_.premium);
    }
    void Describe(int level, int track) {
        const auto* r = Find(level, track);
        if (!r) return;
        message_ = "Lv " + std::to_string(level) + (track ? " premium: " : " free: ") + r->name;
        if (r->quantity > 1) message_ += " x" + std::to_string(r->quantity);
        if (r->claimed) message_ += " (claimed)";
        else if (r->level > Level()) message_ += " (level not reached)";
        else if (r->track && !season_.premium) message_ += " (premium needed)";
        update_ = true;
    }

    std::string SlotText(const QuestWire::Reward& r) const {
        if (r.claimed) return "Claimed";
        if (r.points) return std::to_string(r.points) + " EP";
        return "x" + std::to_string(r.quantity);
    }
    std::string ExpText() const {
        if (!loaded_) return "";
        if (Level() >= season_.maxLevel) return "Max level";
        return "EXP " + std::to_string(season_.exp % season_.expPerLevel) + " / " + std::to_string(season_.expPerLevel);
    }
    // Filled part of the EXP bar, in `parts`.
    int BarParts(int parts) const {
        if (!loaded_) return 0;
        if (Level() >= season_.maxLevel) return parts;
        return static_cast<int>(static_cast<long long>(season_.exp % season_.expPerLevel) * parts / season_.expPerLevel);
    }
    std::string TitleText() const {
        if (!loaded_) return noSeason_ ? "No pass season is running" : "Loading...";
        const int hours = season_.secondsLeft / 3600;
        return season_.name + "  -  ends in " + (hours >= 48 ? std::to_string(hours / 24) + " days" : std::to_string(hours) + " hours");
    }

    static std::string ActionText(int kind, int result, int delivered) {
        if (kind == 3) {
            switch (result) {
            case 0: return "Premium unlocked.";
            case 3: return "The price changed. Please try again.";
            case 4: return "Not enough Event Points.";
            case 5: return "You already have premium.";
            default: return "Premium could not be bought.";
            }
        }
        if (result == 0 || result == 5) {
            if (kind == 2) return std::to_string(delivered) + " reward(s) claimed. Items are in Event Inventory.";
            return result == 5 ? "Already claimed." : "Reward claimed. Items are in Event Inventory.";
        }
        if (result == 6) return "Event Inventory is full (" + std::to_string(delivered) + " claimed).";
        if (result == 2) return "That season has ended.";
        if (result == 3) return "Level not reached.";
        if (result == 4) return "Premium is needed.";
        return "The reward could not be claimed.";
    }

private:
    bool CanAct(unsigned long long now) const { return loaded_ && !waiting_ && (!actionAt_ || now - actionAt_ >= ActionGapMs); }
    void Begin(unsigned long long now, bool acting) {
        nonce_ = nonce_ >= 0x7fffffffu || nonce_ < FirstNonce ? FirstNonce : nonce_ + 1;
        waiting_ = true;
        acting_ = acting;
        sentAt_ = now;
    }
    void Act(unsigned long long now, const char* verb, const std::string& arguments) {
        Begin(now, true);
        actionAt_ = now;
        armed_ = false;
        message_ = "Please wait...";
        update_ = true;
        commands_.push_back(std::string(".qst1 ") + verb + " " + std::to_string(nonce_) + " " + arguments);
    }
    void Finish() { waiting_ = false; update_ = true; }

    QuestWire::Season season_, pendingSeason_;
    std::vector<QuestWire::Reward> rewards_, pending_;
    std::vector<std::string> commands_;
    std::string message_;
    std::uint32_t nonce_ = 0;
    unsigned long long sentAt_ = 0, stateSentAt_ = 0, actionAt_ = 0, armedAt_ = 0;
    bool waiting_ = false, acting_ = false, wanted_ = false, loaded_ = false, noSeason_ = false, haveSeason_ = false,
         armed_ = false, update_ = false;
    int page_ = 0;
};

inline Client& Shared() {
    static Client client;
    return client;
}
}  // namespace QuestPassClient
