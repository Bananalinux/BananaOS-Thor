# Thor: BananaOS's own ScreenScraper screen, on top of ROCKNIX's scraper

Status: APPROVED by the owner 2026-11-30 (through the coordinator): approach B with A as the fallback.

Owner's answers: (1) B, A as fallback. (2) Live tests with the account already in es_settings.cfg, 1-3 homebrew games
only, credentials never printed or logged. (3) Import the 472 stranded DS entries into the DS gamelist.xml, old file
backed up first. (4) Defaults: 2D box, videos on. (5) Upstream scrape endpoint (C): not now.
Added by the owner: (b) an About block with the description on the game's page (mockup 6-about-*.png, approved).

## Intent

Owner: "get ROCKNIX ScreenScraper to work inside BananaOS with its own interface running on top of the ROCKNIX
screenscraper implementation."

So BananaOS gets its own scraping screen on the AYN Thor: pick systems or games, start, see progress, see results and
errors, and type in the ScreenScraper account. The scraping itself stays ROCKNIX's (EmulationStation's ScreenScraper
scraper). BananaOS does not write its own scraper. What gets fetched then shows up in the BananaOS library (covers on
the tabs home, videos, descriptions).

## What exists today (checked on the Thor, read-only, and in ROCKNIX's sources)

**ROCKNIX's scraping pieces**
- **EmulationStation** (`/usr/bin/emulationstation`, "Version 42, built Nov 13 2026", ROCKNIX/emulationstation-next
  1e0e5367, a batocera-ES fork). Its scraper (`GuiScraperStart` + `ThreadedScraper`) supports ScreenScraper, TheGamesDB,
  IGDB and ArcadeDB. It is only reachable through ES's own GUI: START > SCRAPER > SCRAPE NOW.
- **ScreenScraper needs a registered developer id** on every API call. ROCKNIX's build has one compiled in: the
  package.mk takes `SCREENSCRAPER_DEV_LOGIN` from ROCKNIX's build secrets. A build of ES that we compile ourselves
  would NOT have it. So "ROCKNIX's implementation" has to mean **ROCKNIX's own, unmodified ES binary**. We must never
  copy that developer id into BananaOS code, because it belongs to ROCKNIX/JELOS.
- **No headless or CLI scrape.** ES has no `--scrape` argument (checked with `--help` and the binary's strings). Its
  built-in HTTP API (127.0.0.1:1234 while ES runs) has `/systems`, `/systems/<s>/games`, `/reloadgames`, `/notify`,
  `/messagebox`, `/launch`, `/emukill`, `/isIdle` and `/quit`, but **no scrape endpoint** (HttpServerThread.cpp).
- **`/usr/bin/rocknix-scraper`**: a leftover batocera script that calls `sselph-scraper`, which isn't installed. It
  can't be used.
- **Where the settings live:** `/storage/.config/emulationstation/es_settings.cfg`: `Scraper` (ScreenScraper),
  `ScreenScraperUser` / `ScreenScraperPass` (the owner's account is already in there), `ScrapeVideos`,
  `ScrapeOverWrite`, `ScrapperImageSrc` / `ScrapperThumbSrc` / `ScrapperLogoSrc`, `ScraperRegion`, `Scrape*` media
  switches. On ROCKNIX the config path is hard-coded (Paths.cpp `#if ROCKNIX`), so ES's `--home` doesn't move it.
- **Where the results go:** `<rom folder>/images/<rom>-image.png` (screenshot), `-thumb.png` (box), `-marquee.png`
  (logo), `<rom folder>/videos/<rom>-video.mp4`, plus entries in `<rom folder>/gamelist.xml`. During a scrape each
  game is first written to `/storage/.config/emulationstation/recovery/<system>/<rom>.xml`. ES only merges these into
  gamelist.xml when it saves its gamelists, on a clean quit ("UPDATE GAMELISTS TO APPLY CHANGES").
- **The scraper's own limits and errors:** the thread count comes from the account. Bad login (403), daily quota
  (430), blacklisted or maintenance (426) and 401 stop the run with a message box "SCRAPE FAILED : ...". Every game is
  logged at Info level: `ProcessNextGame : <name>`, `SearchResponse : <http code> <status>`.

**BananaOS today** (thor/azahar-settings 49aa0eb2)
- Settings > System > Box art has BananaOS's own libretro/Twilight scraper (`banana-scrape`, no account). Next to it
  is a **ScreenScraper** row (`usr/libexec/banana/rocknix-scrape start`), a plain hand-over: a systemd unit stops the
  menu and runs ROCKNIX's ES full screen, and the owner drives ES themselves. When ES quits, ExecStopPost brings the
  menu back. Screenshot: `2026-11-30-scraper-mockups/0-today-bot.png`.
- **The library already reads ES's output** (ui/src/library.cpp): gamelist.xml `<image>`/`<thumbnail>`/`<video>` (the
  box is picked by folder and name, `-thumb` = box, never `-marquee`), and as a fallback `images/<rom>-thumb|image.png`
  by file name. So covers fetched by ES show even without a gamelist entry.

**Finding: the owner's 2026-11-14 scrape partly never landed.** `/storage/roms/nds` has 1415 ES images and 472
videos, but gamelist.xml has 43 entries and none of them is from ScreenScraper. The 472 scraped entries (descriptions,
video paths, developer, players) sit in `recovery/bananads/*.xml`. They were written under a custom system called
"bananads" that was later removed, so ES will never merge them. The covers show (by file name) but the descriptions and
videos don't. Any design has to make sure the gamelist gets merged, and can offer to rescue these 472.

## Approaches

### A. Better hand-over (BananaOS front page + ES's own screen)
BananaOS's page holds the account, the systems and what to fetch, and writes them to es_settings.cfg. Then the
hand-over happens as today: the menu stops, ES opens, the owner presses START > Scraper > Scrape now and quits ES.
Afterwards BananaOS merges what ES left in `recovery/` into gamelist.xml and shows a result summary.
- Plus: least code, no automation, uses ES exactly as ROCKNIX ships it. Not affected by ROCKNIX updates.
- Minus: it isn't really "our own interface". The owner still drives ES's menus, the menu is gone while it runs, and
  stopping and starting the menu each time is a top-panel risk (the 11-14/15 wedges came with menu restarts). Picking
  single games isn't possible.

### B. ES as an invisible engine, BananaOS drives it (recommended)
The menu stays up the whole time. `rocknix-scrape` (the existing tool, extended) runs ROCKNIX's unmodified ES out of
sight:
1. **Private config, real ROM folders.** The tool runs ES in its own mount namespace (`unshare -m`, which ROCKNIX has),
   with a tmpfs copy of `/storage/.config/emulationstation` bind-mounted over the real one. In that copy:
   es_settings.cfg has the owner's account and the page's choices, es_systems.cfg lists only the chosen systems, and
   es_input.cfg has one virtual pad. The ROM folders are the real ones, so images, videos and gamelist.xml land where
   the library reads them. The owner's real ES config is never touched.
2. **No picture on the panels.** ES runs with `SDL_VIDEODRIVER=offscreen`; ROCKNIX's SDL2 has that driver (checked).
   Fallback if it can't make a GLES context on Turnip: a sway headless output (`create_output`) inside the menu's
   sway. Neither one touches DSI-1 or DSI-2.
3. **Pressing "Scrape now" for the owner.** A virtual uinput pad that only ES listens to
   (`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=<its id>` + `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1`, both in ROCKNIX's
   SDL; banana-ui skips the device by name) sends START, the moves to SCRAPER, A, the moves to SCRAPE NOW, A. Because
   only the chosen systems are loaded, ES's default "Systems included" (all) is exactly the selection. The filter rows
   (missing media / all, ignore recently scraped) are set with LEFT/RIGHT on known rows.
4. **Safety for the blind presses.** The tool only runs against an ES build it knows (version string + md5 in a
   table). Within 15 s of the last press, the start has to show up in ES's log (`ProcessNextGame`). If it doesn't, the
   tool stops ES and the page says "ROCKNIX's scraper didn't start", offering approach A. Because the config is
   private, a wrong press can't change the owner's ES settings. (With the sway headless fallback, every step can also
   be checked against a picture of the headless output.)
5. **Progress and errors.** Read from ES's log (`--log-path` in /run): the current game, found / not found per game,
   and HTTP 403/430/426 turned into plain words. The total is counted by the tool in advance with the same filter.
   Written to `/run/banana/es-scrape.status` in the same line format banana-scrape uses (`running <done> <total>
   <system>|<game>` / `done ...` / `error <why>`), so the page reuses the libretro scraper's progress drawing.
6. **Finish.** `GET /quit` on ES's HTTP API: ES saves the gamelists itself. If ES died, the tool merges the private
   `recovery/` into gamelist.xml. Then the menu rescans (the same path as after banana-scrape).
7. **Single games** (later step): a staging system folder with links to the chosen ROMs. Afterwards the tool moves their
   images/videos and gamelist entries into the real folder.
- Plus: it is our own interface from start to finish, the menu never leaves, it uses ROCKNIX's ScreenScraper code and
  developer id as shipped, and the owner's ES setup is untouched.
- Minus: the blind key presses depend on ES's menu order. A ROCKNIX update (planned, Phase 4) can change it, and the
  build table then sends the owner to approach A until the sequence is checked again. More work: a spike first (below).

### C. A scrape endpoint in ROCKNIX's ES (upstream)
Add `POST /scrape` (systems, filter, media) and `GET /scrape/status` to ES's HTTP API, offered upstream to
ROCKNIX/emulationstation-next. Once ROCKNIX ships it, BananaOS calls it and approach B loses its key presses.
- Plus: the clean, stable end state, and it helps ROCKNIX too.
- Minus: it depends on ROCKNIX accepting the change and on a nightly carrying it. It's publishing (the owner decides).
  Until then a self-built ES has no ScreenScraper developer id. The only way around that is BananaOS registering its
  own developer account with ScreenScraper (the owner's decision), and at that point it's no longer ROCKNIX's scraper.

**Recommendation: B, with A built in as its fallback, and C offered upstream later if the owner wants.** Approach A is
also step 2 of B's plan, so if the spike fails, A is still delivered.

## The screen (mockups: `2026-11-30-scraper-mockups/`)

It replaces the hand-over row: Settings > System > Box art > **ScreenScraper** becomes a page. The text follows the
menu's style, and every string goes through `lang::tr`.
- **1-page.png**: Account (user name, ✓ once ScreenScraper accepted it), Systems (n of m), Games (Missing art / All /
  Picked), Fetch (cover, screenshot, video; a sub-page with the box type 2D/3D/mix), Replace what's there (Off), Scrape
  now.
- **2-systems.png**: only systems with games, with counts from the menu's library ("483 games · 11 no art"). A ticks a
  system.
- **3-progress.png**: a bar + "12 of 22 · system · game" on the top panel, and the recent games with what was found
  on the bottom. B leaves the page while the scrape keeps running, like the libretro scrape does today (the Box art
  row shows the progress). A stops it.
- **4-done.png**: found / not found / new covers / videos / descriptions. "Not found" opens the list. Picking a game
  there leads to its game page's existing "search by another name" (banana-scrape --match, libretro).
- **5-error.png**: errors in plain words on the page (wrong login, daily limit reached, ScreenScraper down for
  maintenance, no Wi-Fi). Nothing is changed.
- **Account entry**: the menu's existing on-screen keyboard. The account is stored where ROCKNIX keeps it
  (es_settings.cfg), so ES's own scraper and ours share it. It is never logged, never shown in full, and never
  committed. The private copy in /run is 0600 and is deleted when the run ends.

## As built (differences from the mockups)

- The games to fetch are chosen by the pilot itself (missing art = no cover the library would find, or no video when
  videos are on), staged as links in /storage/.banana/es-scrape/<system>/ (the card is exFAT: no links there), and
  EmulationStation's own filters are set to All / no date filter. So the total is exact and single games can be picked
  (`--games list:<file>`; the page doesn't offer picking yet).
- The page's rows: Account, Systems, Games, Cover, Videos, Replace what's there, Scrape now, Not found, and
  EmulationStation's own screen (the hand-over, approach A). The Fetch sub-page of mockup 1 became the two rows Cover and
  Videos. The progress (mockup 3) is the top panel's bar, count and current game on the Scrape now row (no per-game list
  on the bottom panel); the result (mockup 4) is the top panel's summary on that row and the Not found page.
- Not offscreen: EmulationStation runs on a sway of the pilot's own with a headless output (never the panels), so the
  pilot can see it. Device spike 2 showed blind counting is not safe (the pad made before EmulationStation was opened
  twice, every press counted twice). Now the pad is made once EmulationStation's web API answers, and each A is pressed
  only when grim's picture of its menu box matches the screen recorded for that build (es-scrape-refs/<md5>-menu.pgm:
  SCRAPER picked; -page.pgm: SCRAPE NOW picked). Same screen: difference 0.0, another row: 7.8 or more; threshold 3.0.
  Never matched: B out, no A, "didn't start", the hand-over offered.
- `rocknix-scrape-pilot probe` (with `grab <name>`) and `sig` record those screens for a new EmulationStation build.
- EmulationStation runs without --debug: its debug lines carry the media URLs, with the account's login in them. The end
  of a scrape is "every queued game answered, then a quiet log".
- The pilot's pad is ignored by banana-ui by name (input.cpp inputSkipped); the pilot never runs while a game runs.

## Acceptance criteria (for the build, after approval)

1. With the owner's account, scraping 1-3 test games (homebrew or synthetic ROMs, per the brief) from the page
   fetches a cover into `<rom folder>/images` and an entry into gamelist.xml. The library shows the cover with no menu
   restart, and the owner's real `/storage/.config/emulationstation` is byte-identical before and after.
2. The panels never change during a run: DSI error count 0 before and after, no sway output change on DSI-1/DSI-2,
   and screenshots of both panels show the BananaOS page throughout.
3. A wrong password produces the "wrong user name or password" state within 20 s, and no files change.
4. When ES doesn't start the scrape, it is stopped within 20 s and the page offers the hand-over (tested by pointing
   the tool at an "unknown build").
5. The 472 stranded entries (if the owner wants them): a one-time import merges `recovery/bananads/*.xml` into
   `/storage/roms/nds/gamelist.xml`, keeping existing entries. The old file is backed up first.
6. PC tests: the tool's config staging, log parsing and recovery merge, with a fake ES (like
   `system/tests/rocknix-scrape-test.sh` today), and headless renders of the page states in `ui/tests`.

## Spike before building B (device, under /run/thor-panels.lock, no scraping)

- Does ES start with `SDL_VIDEODRIVER=offscreen` on the Thor inside the private namespace? Is its HTTP API up
  (`/systems` answers)? Does the menu stay untouched and DSI stay at 0?
- Does a virtual uinput pad reach ES with the ignore hint, without reaching banana-ui?
- Record the press sequence for this ES build and confirm it reaches GuiScraperStart. This is safe without an account
  call: on a system with no games, ES answers "NO GAMES FIT THAT CRITERIA" without making any request.

## Questions only the owner can answer

1. **B (invisible, recommended), A (better hand-over), or both with A as the fallback?**
2. **Test account:** live tests need a ScreenScraper login. Is it OK to use the account already in es_settings.cfg for
   1-3 homebrew games, or would you rather use another one?
3. **The 472 nds entries** stranded in ES's recovery folder from 11-14: import them into gamelist.xml (videos and
   descriptions would appear), or leave them?
4. **What to fetch by default:** box 2D or 3D for the cover? Videos on (472 videos already take up space)?
5. **Upstream (C):** later, offer ROCKNIX a scrape endpoint for ES (it would be published under JorreFog)? Yes / no /
   later.
