#pragma once
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Quest Board private Say transport (version 1), the same style as BossWire: bounded lines, decimal numbers, quest names as hex so
// whitespace cannot change framing. Mirrored byte for byte in RohanClient_Hook/shared/QuestBoardProtocol.h.
//
// Client -> server (normal Say, consumed by the hook):
//   .qst1 list <nonce>
// Server -> client (0x1F04 with sender "[QuestBoard]"):
//   QST1 head <nonce> <streak days> <points today> <daily point cap>   cap 0 = no limit
//   QST1 row <nonce> <index> <period 1|2> <progress> <count> <reward> <done 0|1> <hex name>   daily = 1, weekly = 2
//   QST1 done <nonce> <rows>                                           ends an answer
//   QST1 err <nonce> <code>                                            1 off, 3 too many requests, 4 bad request, 5 unavailable
//   QST1 prog <period 1|2> <progress> <count> <hex name>               unasked: a kill quest moved; shown in the native kill line
//
// Quest Pass. A client that never sends these gets none of the answers.
//   .qst1 pass <nonce>                                                  season, progress and rewards
//   .qst1 claim <nonce> <season> <level> <track 0|1>                    one reward
//   .qst1 all <nonce> <season>                                          every reward that can be claimed
//   .qst1 buy <nonce> <season> <price shown>                            premium track, paid in event points
//   QST1 pass <nonce> <season> <seconds left> <max level> <exp per level> <exp> <premium 0|1> <premium cost> <hex name>
//   QST1 rw <nonce> <level> <track> <item type> <quantity> <points> <claimed 0|1> <hex name>
//   QST1 pend <nonce> <rewards>                                         ends a pass answer
//   QST1 act <nonce> <kind 1 claim|2 all|3 buy> <result> <delivered>    result = the SQL procedure's code
//   QST1 err <nonce> 6                                                  no season is running
namespace QuestWire {
inline constexpr std::size_t MaxReply = 160, MaxName = 48, MaxRows = 20;
inline constexpr unsigned long long MinListGapMs = 2000;
inline constexpr int ErrOff = 1, ErrBusy = 3, ErrBad = 4, ErrUnavailable = 5, ErrNoSeason = 6;
inline constexpr std::size_t MaxRewards = 200;
inline constexpr int MaxNumber = 9999999;

inline std::vector<std::string_view> Words(std::string_view text) {
    std::vector<std::string_view> out;
    if (text.size() > 200) return out;
    while (!text.empty()) {
        const auto end = text.find(' ');
        const auto word = text.substr(0, end);
        if (word.empty() || out.size() >= 20) return {};
        out.push_back(word);
        if (end == text.npos) break;
        text.remove_prefix(end + 1);
        if (text.empty()) return {};
    }
    return out;
}
template<class T> inline bool Number(std::string_view text, T& number) {
    if (text.empty() || text.front() == '+') return false;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), number);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size();
}
inline std::string Hex(std::string_view text) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (unsigned char c : text) { out += digits[c >> 4]; out += digits[c & 15]; }
    return out;
}
inline bool Unhex(std::string_view text, std::string& output) {
    if (text.empty() || text.size() > MaxName * 2 || text.size() % 2) return false;
    std::string out;
    for (std::size_t i = 0; i < text.size(); i += 2) {
        unsigned c = 0;
        const auto r = std::from_chars(text.data() + i, text.data() + i + 2, c, 16);
        if (r.ec != std::errc{} || r.ptr != text.data() + i + 2 || c < 32 || c > 126) return false;
        out += static_cast<char>(c);
    }
    output = std::move(out);
    return true;
}
// Printable ASCII only, at most MaxName characters: what the server sends for a quest name.
inline std::string CleanName(std::string_view name) {
    std::string out;
    for (unsigned char c : name) {
        if (out.size() >= MaxName) break;
        out += (c >= 32 && c <= 126) ? static_cast<char>(c) : '?';
    }
    return out.empty() ? std::string("Quest") : out;
}
inline int Clamp(long long value) { return static_cast<int>(std::clamp<long long>(value, 0, MaxNumber)); }

inline std::string BuildList(std::uint32_t nonce) { return ".qst1 list " + std::to_string(nonce); }
inline bool ParseRequest(std::string_view text, std::uint32_t& nonce) {
    if (text.size() > 40) return false;
    const auto w = Words(text);
    return w.size() == 3 && w[0] == ".qst1" && w[1] == "list" && Number(w[2], nonce) && nonce != 0;
}

inline std::string BuildHead(std::uint32_t nonce, int streak, int pointsToday, int cap) {
    return "QST1 head " + std::to_string(nonce) + " " + std::to_string(Clamp(streak)) + " " +
           std::to_string(Clamp(pointsToday)) + " " + std::to_string(Clamp(cap));
}
inline std::string BuildRow(std::uint32_t nonce, int index, int period, int progress, int count, int reward, bool done,
                            std::string_view name) {
    return "QST1 row " + std::to_string(nonce) + " " + std::to_string(index) + " " + std::to_string(period) + " " +
           std::to_string(Clamp(progress)) + " " + std::to_string(Clamp(count)) + " " + std::to_string(Clamp(reward)) +
           (done ? " 1 " : " 0 ") + Hex(CleanName(name));
}
inline std::string BuildDone(std::uint32_t nonce, int rows) { return "QST1 done " + std::to_string(nonce) + " " + std::to_string(rows); }
inline std::string BuildError(std::uint32_t nonce, int code) { return "QST1 err " + std::to_string(nonce) + " " + std::to_string(code); }

inline std::string BuildProgress(int period, int progress, int count, std::string_view name) {
    return "QST1 prog " + std::to_string(period == 2 ? 2 : 1) + " " + std::to_string(Clamp(progress)) + " " +
           std::to_string(Clamp(count)) + " " + Hex(CleanName(name));
}
struct Progress {
    int period = 1, progress = 0, count = 1;
    std::string name;
};
inline bool ParseProgress(std::string_view text, Progress& out) {
    const auto w = Words(text);
    Progress p;
    if (w.size() != 6 || w[0] != "QST1" || w[1] != "prog" || !Number(w[2], p.period) || (p.period != 1 && p.period != 2) ||
        !Number(w[3], p.progress) || !Number(w[4], p.count) || p.progress < 0 || p.count < 1 || p.progress > MaxNumber ||
        p.count > MaxNumber || !Unhex(w[5], p.name)) return false;
    out = std::move(p);
    return true;
}

enum class PassKind : int { State = 0, Claim = 1, ClaimAll = 2, Buy = 3 };
struct PassRequest {
    PassKind kind = PassKind::State;
    std::uint32_t nonce = 0;
    int season = 0, level = 0, track = 0, price = 0;
};
inline bool ParsePassRequest(std::string_view text, PassRequest& out) {
    if (text.size() > 80) return false;
    const auto w = Words(text);
    PassRequest r;
    if (w.size() < 3 || w[0] != ".qst1" || !Number(w[2], r.nonce) || r.nonce == 0) return false;
    const auto positive = [&](std::size_t i, int& value) { return Number(w[i], value) && value > 0; };
    if (w[1] == "pass" && w.size() == 3) r.kind = PassKind::State;
    else if (w[1] == "claim" && w.size() == 6 && positive(3, r.season) && positive(4, r.level) && r.level <= 100 &&
             Number(w[5], r.track) && (r.track == 0 || r.track == 1)) r.kind = PassKind::Claim;
    else if (w[1] == "all" && w.size() == 4 && positive(3, r.season)) r.kind = PassKind::ClaimAll;
    else if (w[1] == "buy" && w.size() == 5 && positive(3, r.season) && positive(4, r.price)) r.kind = PassKind::Buy;
    else return false;
    out = r;
    return true;
}
struct Season {
    int id = 0, secondsLeft = 0, maxLevel = 0, expPerLevel = 1, exp = 0, premium = 0, cost = 0;
    std::string name;
};
struct Reward {
    int level = 0, track = 0, itemType = 0, quantity = 0, points = 0, claimed = 0;
    std::string name;
};
inline std::string BuildPass(std::uint32_t nonce, const Season& s) {
    std::string line = "QST1 pass " + std::to_string(nonce);
    for (int v : {s.id, s.secondsLeft, s.maxLevel, s.expPerLevel, s.exp, s.premium, s.cost})
        line += " " + std::to_string(v < 0 ? 0 : v);
    return line + " " + Hex(CleanName(s.name));
}
inline std::string BuildReward(std::uint32_t nonce, const Reward& r) {
    std::string line = "QST1 rw " + std::to_string(nonce);
    for (int v : {r.level, r.track, r.itemType, r.quantity, r.points, r.claimed}) line += " " + std::to_string(v < 0 ? 0 : v);
    return line + " " + Hex(CleanName(r.name));
}
inline std::string BuildPassEnd(std::uint32_t nonce, int rewards) { return "QST1 pend " + std::to_string(nonce) + " " + std::to_string(rewards); }
inline std::string BuildAction(std::uint32_t nonce, PassKind kind, int result, int delivered) {
    return "QST1 act " + std::to_string(nonce) + " " + std::to_string(static_cast<int>(kind)) + " " +
           std::to_string(Clamp(result)) + " " + std::to_string(Clamp(delivered));
}

struct Row {
    int index = 0, period = 1, progress = 0, count = 1, reward = 0;
    bool done = false;
    std::string name;
};
// What the window shows. `done` is set by the end line.
struct List {
    std::uint32_t nonce = 0;
    int streak = 0, pointsToday = 0, cap = 0;
    bool haveHead = false, done = false;
    int error = 0;
    std::vector<Row> rows;
};
// Applies one server line to `list`; false for anything that is not a well formed line of this request.
inline bool Apply(List& list, std::string_view text) {
    const auto w = Words(text);
    if (w.size() < 3 || w[0] != "QST1") return false;
    std::uint32_t nonce = 0;
    if (!Number(w[2], nonce) || nonce != list.nonce) return false;
    if (w[1] == "head" && w.size() == 6) {
        int streak = 0, today = 0, cap = 0;
        if (!Number(w[3], streak) || !Number(w[4], today) || !Number(w[5], cap) ||
            streak < 0 || today < 0 || cap < 0 || streak > MaxNumber || today > MaxNumber || cap > MaxNumber) return false;
        list.streak = streak; list.pointsToday = today; list.cap = cap; list.haveHead = true;
        return true;
    }
    if (w[1] == "row" && w.size() == 10) {
        Row row;
        int done = 0;
        if (!Number(w[3], row.index) || row.index < 0 || row.index >= static_cast<int>(MaxRows) ||
            !Number(w[4], row.period) || (row.period != 1 && row.period != 2) ||
            !Number(w[5], row.progress) || !Number(w[6], row.count) || !Number(w[7], row.reward) ||
            row.progress < 0 || row.count < 1 || row.reward < 0 || row.progress > MaxNumber || row.count > MaxNumber ||
            row.reward > MaxNumber || !Number(w[8], done) || (done != 0 && done != 1) || !Unhex(w[9], row.name)) return false;
        row.done = done == 1;
        for (auto& existing : list.rows) if (existing.index == row.index) { existing = row; return true; }
        if (list.rows.size() >= MaxRows) return false;
        list.rows.push_back(row);
        return true;
    }
    if (w[1] == "done" && w.size() == 4) {
        int rows = 0;
        if (!Number(w[3], rows) || rows < 0 || rows > static_cast<int>(MaxRows)) return false;
        list.done = true;
        return true;
    }
    if (w[1] == "err" && w.size() == 4) {
        int code = 0;
        if (!Number(w[3], code) || code < 1 || code > 99) return false;
        list.error = code;
        return true;
    }
    return false;
}
}  // namespace QuestWire
