# Loading screen

Our own loading picture (the website's assassin design) in place of the client's 1024x768 sheet, which left black
borders on larger resolutions. Built 2026-12-30, tests pass; confirmed in the real client by the user the same day.

## What the client does (rohanclient_unpacked.exe, static trace)
- The loading window is CUILoading: constructor 0x881350, vtable 0xC6A5FC, draw 0x880FB0 (slot +0x48).
- It loads `bitmaps\interface4\UI\loadingsheet_20141224.ui`: 1024x768, anchor 4 (centred, 0x56A6C0), four picture tiles
  (ids 0xEB7-0xEBA) and the bar (0xD94). The tiles are drawn at their own size, never scaled (0xA3D080).
- The progress is 0xD62298 in percent, moved on inside the draw up to the limit in 0xD6229C.

## What the hook does (`src/LoadingScreen`)
- Detours the draw: the client's draw runs first (it moves the progress), then ours covers the whole screen.
- Sizes come from the current render target on every draw, so every resolution and a change while loading are followed.
- Four parts: backdrop (battlefield; the banners keep their shape at the edges, the smoke between them stretches), figure (never distorted; centred character, slogan and ROHAN
  logo, all in the middle 4:3 part), Obsidian logo (bottom right) and bar (screen width, drawn as plain colours).
- The pictures are plain PNG files in the client, `bitmaps\interface4\loadingscreen` (backdrop, figure, obsidian), so they
  can be changed without a new DLL. The masters are in `src/LoadingScreen/art`. Players need the files and the DLL.
- If the client differs or a picture cannot be loaded, the client's own loading screen is shown.
- The log says `Loading screen: drawn at WxH.`

## Test
`tests\test-loading-screen.cmd` draws 15 resolutions (800x600 to 3840x2160, 5:4 to 21:9) on a real device and saves them in
`bin\Tests\loading`.
