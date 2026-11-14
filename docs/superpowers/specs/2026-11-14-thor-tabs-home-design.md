# Thor home: system tabs over the games (design)

2026-11-14. For the AYN Thor running BananaOS's menu on ROCKNIX (the sideload, `thor/rocknix-sideload`).
Owner's request; this document is for approval before anything is built.

## Intent

Today the Thor's home shows the same console three times at once: in the tab row (L/R), in the bubble, and as a tile
in the console carousel, and the games are one level further in. The owner wants the tab row to be the main
navigation, the way the Socket launcher works: **L/R picks the system, and the carousel under the tabs shows that
system's games directly.** No row of console icons.

Custom apps get a "console" of their own, **Apps**: PokeDaisy, Artemis, Steam (ROCKNIX's Steam app), and ROCKNIX's
Tools and Ports. **BananaDS becomes the default DS emulator** of the normal DS tab, changeable in ROCKNIX's standard
emulator options; no separate BananaDS shelf. PokeDaisy is one app tile (it opens its own game list); its
PD GBA / PD GB / PD GBC / PD DS shelves go away.

## Goals

- One main screen: system tabs (L/R) + that system's games (left/right, A starts), the top screen showing the
  selected game (cover, title, year, play time, last played), as the game list's top screen does today.
- The menu opens on the last system used, its game list; there is no console row to go back to.
- An **Apps** tab of app tiles: PokeDaisy, Artemis, Steam (ROCKNIX's Steam app, `start_steam.sh`), every script of
  ROCKNIX's Tools and Ports as its own tile (no second list), and the menu's own pages and app shelves as tiles: PC
  games, Store, Döda Kvarter, Activity, Bshare, Files, and ROCKNIX's Windows, Heroic and Media Player. PokeDaisy and
  Artemis appear once (their Ports scripts are not listed again).
- The top screen's background while a game is selected: its **scraped video, silent, dimmed, behind everything,
  filling the whole top screen** (scaled to cover it, edges cropped, never letterboxed). A game without a video gets
  its in-game screenshot there, else its box art, the same way (dimmed, full screen, behind).
- Empty systems get no tab.
- BananaDS listed as a DS emulator in ROCKNIX's emulator choices and set as the DS default.
- Everything else of the menu keeps working: Settings (START), Search (SELECT), favourites, game options (X), the
  Thor button over a game, the game panel, touch.

## Non-goals

- No change to the RG DS / RG DS Plus home, their themes, or BananaOS's own images.
- No new emulator work; BananaDS itself is another session's.
- No change to the game list's own features beyond what the tab row needs.

## Anti-goals (a failure even if it works)

- **The RG DS or RG DS Plus looks or behaves any differently.** Hard rule from the owner.
- The same console drawn in several places at once on the Thor's home.
- A button that leads to an empty console row.

## Constraints

- banana-ui is shared by every BananaOS device; the Thor build is the same source (`ui/`).
- The new screen is a separate `Menu` implementation (like `CartMenu`, `LayoutMenu`, `RndsMenu`), chosen only when
  **both** the board is `thor` (`/etc/banana/board`, written by `rocknix-device`) **and** the active theme asks for it
  (`"home": "tabs"` in the Thor themes). Anywhere else `makeMenu` picks exactly what it picks today.
- Systems, games, art, favourites, play stats, search and launching come from the existing `rnds::Source`
  (`Library`), unchanged in behaviour; new `Source` calls only if a test shows they're needed.
- ROCKNIX's root is read-only: Apps' tiles and BananaDS's emulator entry live in `/storage` (the sideload's overlay
  and `/storage/.config/emulationstation/`).
- Owner rules for BananaOS work: reliable-coding + systematic-bugtesting, the quality gate, screenshots of both
  panels before claiming how it looks, commit identity JorreFog, nothing pushed without asking.

## Approaches considered

- **A. Rework the existing layout menu + Thor theme**: open straight into the library view, bind L/R to the existing
  `prevSystem` / `nextSystem` actions, draw the tabs in the library view. Least code, but the console row still exists
  in the code and the theme engine can't fully remove it.
- **B. A new main screen in the menu's code (chosen by the owner)**: a `TabsMenu` written for "tabs + games",
  Thor-only. Clean result; more code; isolation from the RG DS is by construction (only `makeMenu` changes, gated).
- **C. Theme only**: can't skip the console row at start or change B. Dropped.

The owner chose **B**, with the condition that it must not affect the RG DS.

## Decided parts of the how

- `TabsMenu` (new `ui/src/tabs.cpp` / `tabs.h`), a `Menu` subclass. Its views: the games of the current system
  (`View::LIBRARY`), and `LAUNCH` while a game starts; never `HOME`.
- Input: L/R = previous/next system with games (wraps); left/right = previous/next game (stops at the ends, as the
  shelf now does); A = start (an app tile: run it); B = nothing on the main screen; X / Y / START / SELECT as in the
  game list today.
- Drawing: the Thor OLED theme's look (black, its fonts, accent, the plate for the selection) on both screens: tabs
  across the bottom screen's top, the games carousel under them, the hints row at the foot; top screen = the selected
  game's details. Tile and tab sizes from the Thor's 1240x1080 bottom / 1920x1080 top.
- Apps: a system `apps` produced by `es-systems-to-banana.py` (Thor only), its entries launcher scripts in
  `/storage/.config/banana-data/apps/` (one per app, an icon beside each): PokeDaisy (`/storage/roms/ports/PokeDaisy.sh`
  with no ROM: its own list), Artemis (its Ports launcher), Steam (ROCKNIX's `start_steam.sh`), Tools, Ports.
  The `pokedaisy-*` systems leave `es_systems_custom.cfg`; so does `bananads` once it is a DS emulator.
- BananaDS as the DS default: ROCKNIX's emulator list for `nds` (`es_systems.cfg`'s `<emulators>`, the user's copy in
  `/storage/.config/emulationstation/`) gains `bananads`, marked default; `runemu.sh` must be able to start it
  (coordinated with the session that owns BananaDS's launcher).

## Media for the backgrounds

- Videos and in-game screenshots come from ScreenScraper with the owner's account (stored on the Thor only, in
  ROCKNIX's EmulationStation settings and the menu's accounts.conf; never in the repo or notes). ScreenScraper's API
  needs an application's developer ID, which only EmulationStation's scraper carries: the videos are scraped through
  ROCKNIX's EmulationStation (its own scraper, video and screenshot media on), which writes them under each system's
  folder and names them in its gamelist.xml; the menu reads them from there. Running that scrape is a step the owner
  starts once in EmulationStation (or, if its build allows it, from the command line).
- Box art stays libretro-thumbnails' (banana-scrape). banana-scrape can add libretro's free in-game screenshots
  (Named_Snaps) as the first fallback for a game ScreenScraper gave no video.
- Video decoding: through the image's FFmpeg libraries (libavcodec / libavformat on ROCKNIX), decoded on a worker,
  scaled to the top screen and dimmed there; one video at a time, started a moment after the selection settles, and
  stopped when a game starts.

## Left to the builder

- Animation details (tab slide, carousel ease), matched to the current Thor theme's timings.
- Exact spacing, sizes and colours within the Thor OLED look, checked on the panels by screenshot.
- How the top screen fills the extra width (1920 vs the 1440 canvas).

## Answers and calls

The owner (2026-11-14): other pages and shelves are tiles in Apps; Tools' and Ports' scripts are tiles directly in
Apps; videos from ScreenScraper; a game with no video shows its in-game screenshot, else its box art.

My calls (for the owner to check):
- The tab home follows the active Thor theme (OLED, White, Purple, Rainbow): it is drawn through the layout theme
  engine (the theme gains a "tabs" home screen), so the settings' chrome and the colours stay the theme's.
- Everything lands through the repo: the sideload installer, `start_banana.sh`, `es-systems-to-banana.py`, with tests
  in `rocknix/tests`; the full-image route gets the same result.
- BananaDS as the DS default through ROCKNIX's per-system setting (`nds.emulator` / `nds.core` in system.cfg, what
  `rocknix-options` writes), not a user copy of es_systems.cfg; the BDS shelf goes once BananaDS starts from the DS
  tab through runemu.sh (the BananaDS session's part).
- Favorites and Recently played are tabs when they hold games; a search shows its results as a tab of its own until
  left; a card with no games shows the Apps tab alone.
