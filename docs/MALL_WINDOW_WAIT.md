# Merged Inventory: shorter wait when the Mall is empty

Status: built 2026-12-25, unit test passes, in-game check pending. Always on, no ini setting
(user decision).

## What the stock client does
Read in `rohanclient_unpacked.exe`; `rohanclient_new.exe` has the same bytes at both patched places.

- Windows: `0xF6` = Event tab, `0xF7` = Mall tab. Opening the Mall window (`0x68FF00`) requests the page (`0x1447`),
  stores the time at `+0x11C` and sets the busy flag `+0xE9`.
- Every frame `0x68FEE0` -> `0x68FDA0` disables the X and the four page buttons of **both** tabs (`0x68FB30`, `0x68E5E0`)
  and button 5 of window `0x15`, until more than `+0x120` whole seconds have passed. A reply does not end it early.
- `+0x120` is 1 with items and 10 when empty (client switch `0xE8`, on for `RH_4.1.0.0` and `RH_9.9.9.9`). Set by:
  - `0x68FD10` (page total of a good reply)
  - `0x68F9A0` (error reply; an empty Mall is error `0x6E`, from MapTH and from projectAlphaROHAN)

## The patch (`src/MallWindow/MallWait.*`)
| Address | Stock | Patched |
|---|---|---|
| `0x68F9AA` | `09` | `00` |
| `0x68FD70` | `F7` | `00` |
| `0x68FD73` | `0A` | `01` |

Both places now always store 1, so the X works after 1 to 2 seconds. All three bytes are written or none; another client
build is left alone. The "Please wait." text (`0x690340`) only shows while the value is 10, so it no longer appears.

## Tests
`tests\test-mall-wait.cmd [client exe]` runs the client's own instructions before and after the patch, and checks the
bytes of the given exe.

In game: with an empty Mall inventory, open the window and click the X on each tab after 2 seconds.
