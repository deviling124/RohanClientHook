# Guild name colors (normal maps)

Client only. Colors the `<Guild name>` line over a character on normal maps.

- Edit the four constants in `src/GuildColor/GuildColorPolicy.h` (Own, Other, Alliance, Enemy), then run `tools/build.cmd`.
- Defaults are the stock colors, so nothing changes until a constant is edited. No ini setting.
- Siege/war maps and character names (white, orange, red) are not touched.
- Hook: detour at `0x0053E0A9`, rejoins at `0x0053E0DA`. Skipped if the bytes do not match.
- Test: `tests/test-guild-color.cmd` runs the stub against a fake stock frame.

Status: built and tested outside the game. In-game check pending; "Enemy = war/hostile guild" comes from a static trace.
