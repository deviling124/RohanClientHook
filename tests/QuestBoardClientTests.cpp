#include "../src/QuestBoard/QuestBoardClient.h"
#include "../src/QuestBoard/QuestPassClient.h"
#include <cstdio>
#include <cstdlib>

using namespace QuestBoardClient;
namespace {
int checks = 0;
void Check(bool ok, const char* label) {
    ++checks;
    if (!ok) { std::printf("FAIL: %s\n", label); std::exit(1); }
}
// What the server sends for `rows` quests.
std::vector<std::string> Answer(std::uint32_t nonce, int rows, int streak = 3, int today = 10, int cap = 30) {
    std::vector<std::string> lines{QuestWire::BuildHead(nonce, streak, today, cap)};
    for (int i = 0; i < rows; ++i)
        lines.push_back(QuestWire::BuildRow(nonce, i, i == rows - 1 ? 2 : 1, i * 10, 100, 3 + i, i == 1, "Quest number " + std::to_string(i)));
    lines.push_back(QuestWire::BuildDone(nonce, rows));
    return lines;
}
std::uint32_t NonceOf(const std::string& command) { std::uint32_t n = 0; QuestWire::ParseRequest(command, n); return n; }

void PassChecks() {
    QuestPassClient::Client pass;
    pass.Refresh(10000);
    auto commands = pass.TakeCommands();
    QuestWire::PassRequest request;
    Check(commands.size() == 1 && QuestWire::ParsePassRequest(commands[0], request) && request.nonce >= QuestPassClient::FirstNonce, "pass request");
    QuestWire::Season s;
    s.id = 2; s.secondsLeft = 86400 * 10; s.maxLevel = 30; s.expPerLevel = 100; s.exp = 250; s.cost = 40; s.name = "Season One";
    std::vector<QuestWire::Reward> rewards;
    for (int level = 1; level <= 3; ++level)
        for (int track = 0; track < 2; ++track) {
            QuestWire::Reward r;
            r.level = level; r.track = track; r.itemType = 5439703; r.quantity = 3; r.name = "Item";
            r.claimed = level == 1 && track == 0;
            rewards.push_back(r);
        }
    const auto answer = [&](std::uint32_t nonce) {
        pass.Receive(QuestWire::BuildPass(nonce, s));
        for (const auto& r : rewards) pass.Receive(QuestWire::BuildReward(nonce, r));
        pass.Receive(QuestWire::BuildPassEnd(nonce, static_cast<int>(rewards.size())));
    };
    answer(request.nonce + 1);
    Check(!pass.loaded(), "other nonce ignored");
    answer(request.nonce);
    Check(pass.loaded() && pass.Level() == 2 && pass.Pages() == 4 && pass.LevelAt(0) == 1 && pass.BarParts(30) == 15, "season shown");
    Check(!pass.Claimable(*pass.Find(1, 0)) && pass.Claimable(*pass.Find(2, 0)) && !pass.Claimable(*pass.Find(2, 1)) &&
          !pass.Claimable(*pass.Find(3, 0)), "claimable: reached, unclaimed, free without premium");
    Check(pass.TitleText() == "Season One  -  ends in 10 days" && pass.ExpText() == "EXP 50 / 100", "texts");
    pass.Page(99);
    Check(pass.page() == 3 && pass.LevelAt(2) == 30 && pass.LevelAt(3) == 0, "last page");
    Check(!pass.Claim(3, 0, 20000) && pass.Claim(2, 0, 20000), "claim");
    commands = pass.TakeCommands();
    Check(commands.size() == 1 && QuestWire::ParsePassRequest(commands[0], request) && request.kind == QuestWire::PassKind::Claim &&
          request.season == 2 && request.level == 2 && request.track == 0, "claim command");
    Check(!pass.ClaimAll(25000), "one action at a time");
    pass.Receive(QuestWire::BuildAction(request.nonce, QuestWire::PassKind::Claim, 0, 1));
    Check(pass.message() == "Reward claimed. Items are in Event Inventory.", "claim result");
    pass.Tick(20100);
    commands = pass.TakeCommands();
    Check(commands.size() == 1 && QuestWire::ParsePassRequest(commands[0], request) && request.kind == QuestWire::PassKind::State,
          "state is asked again after an action");
    answer(request.nonce);
    Check(!pass.Buy(30000) && pass.TakeCommands().empty() && pass.Buy(31000), "premium needs a second click");
    commands = pass.TakeCommands();
    Check(commands.size() == 1 && QuestWire::ParsePassRequest(commands[0], request) && request.price == 40, "buy command carries the price");
    pass.Tick(40000);
    Check(pass.message() == "The server did not answer.", "timeout");
    pass.Refresh(50000);
    commands = pass.TakeCommands();
    Check(commands.size() == 1 && QuestWire::ParsePassRequest(commands[0], request), "refresh");
    pass.Receive(QuestWire::BuildError(request.nonce, QuestWire::ErrNoSeason));
    Check(!pass.loaded() && pass.noSeason() && pass.LevelAt(0) == 0, "no season");
}
}

int main() {
    PassChecks();
    Client client;
    Check(client.Pages() == 1 && !client.RowAt(0) && !client.waiting(), "starts empty");
    Check(client.Refresh(1000) && client.waiting(), "refresh starts a request");
    auto commands = client.TakeCommands();
    Check(commands.size() == 1 && NonceOf(commands[0]) != 0, "one list command with a nonce");
    const auto nonce = NonceOf(commands[0]);
    Check(!client.Refresh(1500) && client.rejected() == ErrorTooSoon, "no second request while waiting");

    // An answer for another request is ignored.
    for (const auto& line : Answer(nonce + 5, 2)) client.Receive(line);
    Check(client.waiting() && !client.TakeUpdate(), "stale answer ignored");
    for (const auto& line : Answer(nonce, 8)) client.Receive(line);
    Check(!client.waiting() && client.TakeUpdate() && !client.TakeUpdate(), "answer completes once");
    Check(client.Pages() == 2 && client.RowAt(5) && !client.RowAt(6) && client.RowAt(0)->name == "Quest number 0", "eight quests make two pages");
    Check(client.list().streak == 3 && client.list().pointsToday == 10 && client.list().cap == 30, "head is kept");
    client.Next();
    Check(client.page() == 1 && client.RowAt(0)->name == "Quest number 6" && client.RowAt(1)->period == 2 && !client.RowAt(2), "second page");
    client.Next();
    Check(client.page() == 1, "cannot go past the last page");
    client.First(); client.Prev();
    Check(client.page() == 0, "cannot go before the first page");
    client.Last();
    Check(client.page() == 1, "last page");

    // Texts.
    client.First();
    Check(NameText(*client.RowAt(0)) == "Quest number 0" && ProgressText(*client.RowAt(0)) == "0 / 100", "row texts");
    Check(ProgressText(*client.RowAt(1)) == "Completed" && TagText(*client.RowAt(1)) == "Daily +4 EP", "done row text");
    Check(SummaryText(client.list(), false, 0) == "Streak 3 days   Today 10 / 30 EP", "summary");
    QuestWire::List unlimited; unlimited.haveHead = true; unlimited.streak = 1; unlimited.pointsToday = 4; unlimited.cap = 0;
    Check(SummaryText(unlimited, false, 0) == "Streak 1 day   Today 4 EP", "summary without a cap");
    Check(SummaryText({}, true, 0) == "Loading quests...", "loading text");
    Check(Clip(std::string(60, 'x'), 40).size() == 40, "long names are clipped");

    // A refresh keeps the old rows until the new answer is complete.
    Check(client.Refresh(5000), "refresh after the gap");
    Check(client.RowAt(0) != nullptr, "old rows stay while loading");
    commands = client.TakeCommands();
    const auto second = NonceOf(commands[0]);
    Check(second != nonce, "new nonce");
    client.Receive(QuestWire::BuildHead(second, 0, 0, 30));
    Check(client.list().streak == 3, "partial answer does not replace the list");
    client.Receive(QuestWire::BuildDone(second, 0));
    Check(client.TakeUpdate() && client.list().rows.empty() && client.Pages() == 1 && client.page() == 0, "empty answer clears the list");

    // Errors and the timeout.
    Check(client.Refresh(10000), "refresh for error");
    commands = client.TakeCommands();
    client.Receive(QuestWire::BuildError(NonceOf(commands[0]), QuestWire::ErrOff));
    Check(client.TakeUpdate() && client.error() == QuestWire::ErrOff && !client.waiting(), "server error ends the request");
    Check(SummaryText(client.list(), false, client.error()) == ShortError(QuestWire::ErrOff), "error shown in the summary");
    Check(client.Refresh(20000), "refresh for timeout");
    client.Tick(25000);
    Check(client.waiting(), "still waiting before the timeout");
    client.Tick(20000 + TimeoutMs + 1);
    Check(!client.waiting() && client.TakeUpdate() && client.error() == ErrorTimeout, "timeout ends the request");
    Check(client.Refresh(30000) && !client.Refresh(30500), "request spacing");

    // Kill progress lines arrive unasked, also while no list request is open.
    client.Receive(QuestWire::BuildProgress(1, 3, 200, "Defeat 200 monsters"));
    client.Receive(QuestWire::BuildProgress(2, 4, 200, "Weekly hunt"));
    client.Receive("QST1 prog 3 1 2 41");
    auto steps = client.TakeProgress();
    Check(steps.size() == 2 && steps[0].progress == 3 && steps[1].period == 2 && client.TakeProgress().empty(), "progress lines are kept once");
    Check(ProgressLine(steps[0]) == "Defeat 200 monsters 3 / 200", "native kill line text");
    for (int i = 0; i < 20; ++i) client.Receive(QuestWire::BuildProgress(1, i + 1, 200, "Q"));
    steps = client.TakeProgress();
    Check(steps.size() == MaxProgress && steps.back().progress == 20, "only the newest progress lines are kept");
    client.Receive(QuestWire::BuildProgress(1, 1, 2, "Q"));
    client.Reset();
    Check(!client.waiting() && client.Pages() == 1 && client.TakeCommands().empty() && client.TakeProgress().empty() && client.error() == 0, "reset forgets everything");
    std::printf("QuestBoardClientTests: %d checks passed.\n", checks);
    return 0;
}
