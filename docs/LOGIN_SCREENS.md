# Login and server selection screens

Our own pictures for both screens: the assassin on the battlefield (login) and the "Coming Soon" artwork (server selection).
Built 2026-12-30, tests pass; confirmed in the real client by the user the same day. Both stay 1024x768 like the client's; the saved resolution only applies
later (options, entering the world).

## What the client does (static trace; the same bytes in rohanclient_unpacked.exe and the played rohanclient_new.exe)
- Login: CUILogin, constructor 0x882970, vtable 0xC6A8DC, draw 0x883010. Loads `Login_safe.ui`. Controls by position: save ID,
  login, quit, ID, password. The text boxes get their place from the layout.
- Server selection: CUISelectServer2, constructor 0x88C5A0, vtable 0xC6B144, draw 0x5C7E00 (shared with other windows). Loads
  `SeverSelect_new.ui`. Controls: start (id 1), back (id 2), list. The older CUISelectServer (0x88B100) is used only when the
  server's run version turns client switch 0x5E off; it stays stock.
- Layout loader: 0x56CB80, returns 0 when the file cannot be opened.
- The verification code screen (CUILoginSafe, `Login_2.ui`) is separate and keeps the client's look.

## What the hook does (`src/LoginScreens`, drawing shared with the loading screen in `src/ScreenArt`)
- While one of the two constructors runs, the loader is given our layout. The client's files are not changed.
- Before the window's own draw we draw the picture, buttons (normal, under the mouse, pressed), tick, the box being typed in and the
  chosen server. The client then draws its text, caret and server rows on top.
- Three servers fit; with more, the client's scrollbar appears.
- Files: `bitmaps\interface4\loginscreen` (login.png, server.png, buttons.png, login.ui, server.ui), masters in
  `src/LoginScreens/art`. Players need the files and the DLL. Any file missing: the client's own screen, and the log says so.
- `tools/make_login_screens_layout.py <client root>` makes the two layouts from the client's own.

## Test
- `tests\test-login-screens.cmd`: draws both on a real device and runs the detours with their fallbacks; pictures in `bin\Tests\login`.
- `tools/emulate_login_layouts.py login|server <layout.ui> [out.mem]` runs the client's own constructor on a layout and prints
  where every control lands. `tests/data/loginscreens` holds its output for the test: remake it when a layout changes.
- In game: type, Tab, save ID, Enter, login, wrong password popup, quit; choose a server, double click, Start, Back; log out to login.

## Install
`tools/Install-LoginScreens.ps1` (game closed; makes a dated backup first).
