# Buff icon that stands still (Lucky Drop Scroll in a safe zone)

For projectAlphaROHAN with `drop_scroll_pause_in_safe_zone: yes`. The server stops the scroll's time in town; this holds the
icon at the time left. Nothing to set in the client: without the server's message nothing changes.

- Message: `0x1F0A`, event envelope, marker kind 5 (`shared/BuffPauseProtocol.h`), every 2 s while stopped, then `off`. After
  7 s of silence the icon counts on.
- Client `0x8F4800` (effect manager's turn) takes out an effect once `timeGetTime() - start > whole time`; the icon `0x5C6BF0`
  and the tooltip `0x8F68C0` use the same record (+3 start, +0xC whole time), found by `0xADA2E0`. The hook on `0x8F4800`
  moves the start before the stock code runs, for the player's own manager (`[0xD3FFC0] + 0x1B4`) only.

Test: `tests\test-buff-pause.cmd`. Seen in game 2026-12-26 (Montt): the time stops inside the safe zone.
The zone is the map's own (`.atr` bit 1), smaller than the town.
