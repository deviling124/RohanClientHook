#include "../src/BossCheck/BossCheckClient.h"
#include <cstdio>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static std::uint32_t NonceOf(const std::string& command) {
    BossWire::Request r;
    return BossWire::ParseRequest(command, r) ? r.nonce : 0;
}

int main() {
    using namespace BossCheckClient;
    Client c;
    CHECK(c.Refresh(1000));
    auto commands = c.TakeCommands();
    CHECK(commands.size() == 1);
    const auto nonce = NonceOf(commands[0]);
    CHECK(nonce != 0 && c.waiting());
    CHECK(!c.Refresh(1500) && c.rejected() == ErrorTooSoon);       // one request at a time

    for (int i = 0; i < 8; ++i) c.Receive(BossWire::BuildRow(nonce, i, i % 2 == 0, "Boss " + std::to_string(i)));
    c.Receive(BossWire::BuildRow(nonce + 1, 9, true, "Wrong nonce"));
    CHECK(!c.TakeUpdate());
    c.Receive(BossWire::BuildDone(nonce, 8));
    CHECK(c.TakeUpdate() && !c.waiting());
    CHECK(c.Pages() == 2 && c.page() == 0);
    CHECK(c.RowAt(0) && c.RowAt(0)->name == "Boss 0" && c.RowAt(0)->alive);
    CHECK(c.RowAt(5) && c.RowAt(5)->name == "Boss 5");
    c.Next();
    CHECK(c.page() == 1 && c.RowAt(0)->name == "Boss 6" && c.RowAt(1)->name == "Boss 7" && !c.RowAt(2));
    c.Next();
    CHECK(c.page() == 1);
    c.First();
    CHECK(c.page() == 0);
    c.Prev();
    CHECK(c.page() == 0);
    c.Last();
    CHECK(c.page() == 1 && c.RowAt(1)->index == 7);

    // the respawn texts: the page's rows are bosses 6 (alive) and 7 (dead, no time known)
    CHECK(c.StatusAt(0, 9000) == "Alive" && c.StatusAt(1, 9000) == "Dead" && c.StatusAt(2, 9000).empty());
    CHECK(StatusText(true, 500, 0) == "Alive");
    CHECK(StatusText(false, 1, 0) == "in ~1m" && StatusText(false, 60, 0) == "in ~1m" && StatusText(false, 61, 0) == "in ~2m");
    CHECK(StatusText(false, 59 * 60, 0) == "in ~59m" && StatusText(false, 59 * 60 + 1, 0) == "in ~1h 0m");
    CHECK(StatusText(false, 83 * 60, 0) == "in ~1h 23m" && StatusText(false, 1440 * 60, 0) == "in ~1d 0h");
    CHECK(StatusText(false, 156 * 3600 + 7, 0) == "in ~6d 12h" && StatusText(false, 0xFFFFFFFFu, 0) == "in ~49710d 6h");
    CHECK(StatusText(false, 120, 59) == "in ~2m" && StatusText(false, 120, 60) == "in ~1m");
    CHECK(StatusText(false, 120, 119) == "in ~1m" && StatusText(false, 120, 120) == "Soon" && StatusText(false, 120, 9999) == "Soon");
    // a time from the server counts down from the request
    CHECK(c.Refresh(10000));
    commands = c.TakeCommands();
    c.Receive(BossWire::BuildRow(NonceOf(commands[0]), 0, false, "Boss 0", 180));
    c.Receive(BossWire::BuildDone(NonceOf(commands[0]), 1));
    CHECK(c.TakeUpdate() && c.page() == 0 && c.RowAt(0)->respawnSeconds == 180);
    CHECK(c.StatusAt(0, 10000) == "in ~3m" && c.StatusAt(0, 70000) == "in ~2m" && c.StatusAt(0, 190000) == "Soon");
    BossWire::List lines;
    lines.nonce = 5;
    CHECK(!BossWire::Apply(lines, "BOS1 row 5 0 1 41") && !BossWire::Apply(lines, "BOS1 row 5 0 0 41 -1"));
    CHECK(!BossWire::Apply(lines, "BOS1 row 5 0 0 41 4294967296") && BossWire::Apply(lines, "BOS1 row 5 0 0 41 4294967295"));

    // timeout
    CHECK(c.Refresh(220000));
    c.TakeCommands();
    c.Tick(220000 + TimeoutMs - 1);
    CHECK(c.waiting());
    c.Tick(220000 + TimeoutMs + 1);
    CHECK(!c.waiting() && c.error() == ErrorTimeout && c.TakeUpdate());

    // server error
    CHECK(c.Refresh(240000));
    commands = c.TakeCommands();
    c.Receive(BossWire::BuildError(NonceOf(commands[0]), 1));
    CHECK(c.TakeUpdate() && c.error() == 1);
    c.Reset();
    CHECK(c.list().rows.empty() && !c.waiting());

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("BossCheckClientTests passed\n");
    return 0;
}
