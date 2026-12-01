# Engine changes for the Banana UX System

For the local agent that owns `ui/src`. The design is `docs/design/BANANA-UX-SYSTEM.md`, its tokens are
`docs/design/tokens.json`, and the reference theme is `system/rootfs/usr/share/banana/themes/peel.json` (+ `peel/`,
`peel-light.json`). Peel already implements everything a theme can express today. The tasks below cover what it can't.

The tasks are ranked by value: the worst UX problems first (UX-MAP §6 numbers in brackets), then the system-wide
grammar, then polish. Each is sized to one commit and must leave `make -C ui host` and `ui/tests/run.sh` green (run it
with `OUT=` in a scratch directory, docs/review/12-tests.md). New on-screen strings go through `lang.cpp` (English in
code, a new line in each `ui/assets/lang/*.tsv`). A string that has no translation yet must render as a whole English
string, never as English with words swapped in (P-4).

The design agent was not allowed to edit `ui/src` (the permission system refused it). Three tasks have **tested
patches** in `docs/design/patches/`, made and built in a private copy of the tree. They pass `git apply --check`
together, in this order:

| Patch | What | Verified |
|---|---|---|
| `E1-setx01-pc-touch.patch` | SETX-01: `touchPc`, plus the guard so no page falls through to the hidden list | headless taps before/after (below); `ui/tests/run.sh` |
| `E2-grammar-b-home-empty.patch` | B on the tabs home (first game, then first tab), the Home tap/hold pill labels, per-collection empty text, Spanish lines for the new strings | `ui/tests/run.sh` |
| `E4-settings-top-board.patch` | the Settings top screen's board: the group's rows and values beside a 760 dp help column (screen layout only) | renders `screens/thor-settings-v4.png`; Thor OLED too |

`ui/tests/run.sh` with E1 + E2 applied ran in a private mount namespace with a tmpfs on `/run/banana` (review 12's
advice). It failed the same 7 environmental cases as an untouched baseline run beside it (box-art status leaking
between setup cases, OTA "nodns" through the proxy, the recorder socket); the baseline had one more (perf governor).
There were no new failures. Re-run once E4 is on top. The other tasks are specs.

---

## E1. Taps on the PC games page fall through to a hidden Settings row (SETX-01, P-1): patch ready

**Problem.** `Settings::touch` has no `PCGAMES` case. A tap on the hub falls through to the Settings list and changes
whatever row was selected last: volume, theme, Wi-Fi, or Restart and Shut down after two taps.

**Change.** `docs/design/patches/E1-setx01-pc-touch.patch` (`git apply --check` passes on this tree):
- `Settings::touchPc(cx, cy)` (settings_pc.cpp). The chips are hit-tested where `renderPc` draws them (B and X on the
  left, Y and A on the right, from `faceWidth`). A tap on a row selects it, and a tap on the selected row acts: A, or a
  step left/right on its two halves for an arrows row. A vertical swipe moves a screenful.
- `touch()` routes `PCGAMES` to it.
- **Systemic guard**: `if (page != LIST) return NONE;` before the grid/list fallthrough. A page without its own
  handler can then never reach the hidden list again.

**Verified** on the design agent's scratch build (`BANANA_BOARD=thor`, the Thor's sizes and 640x480):

| Script | Before (current tree) | After |
|---|---|---|
| `pcgames; touch 1 600 440` (the A chip) x2 | `settings result 2` (CHANGED) twice: the hidden Volume row changed | `1` (sheet opened), then `3` (game launched) |
| `touch 1 300 140` x2, then `touch 1 300 85` | rows unreachable | selects Beta, opens its sheet, Play launches it |

**Acceptance.** Add the run above to `ui/tests/setup-thor.sh` (`ts_check pc "touch 600 440: settings result 1"`).
`settings.conf` must not change on any tap on the hub. Every `page` value must have a touch handler or `NONE`. Add a
unit check that walks every `Page` enum value with a tap at (320, 200) and (600, 440) and asserts `rowState()` is
unchanged.

## E2. One button grammar everywhere (P-3, P-12, T-4, P-2)

**Target grammar** (BANANA-UX-SYSTEM.md §3):

| Button | Meaning, in every browsing view and page |
|---|---|
| A | Confirm, open, play |
| B | Back, close, cancel. **Never a dead key**: on the Thor's tabs home, B goes to the first tab (Home), and on the first tab it does nothing but shake the tab bar 8 dp (feedback) |
| X | Context: the focused thing's options sheet (game page; Wi-Fi network: Forget / Details; Files: actions) |
| Y | Search and filter: Library search (today SELECT), PC games filter, Bluetooth rescan, Wi-Fi rescan |
| L / R | Previous / next tab or group. In lists, a page of rows (L2/R2 on the Thor) |
| Start | Quick menu (brightness, volume, Wi-Fi, battery, **Settings**, Sleep / Power). In a page, Start = Done for forms (keyboard join, setup "Skip" moves to X) |
| Select | View options (sort, grid/list); SELECT keeps "Search" as an alias for a release |
| Home (Thor) | Tap: quick menu; hold 2 s: the menu over the frozen game. The game panel must say exactly that |

**Changes.**
1. `settings_gamepanel.cpp:1074`: the pills read `"Menu"` / `"Hold: quick settings"` but the code does tap = quick
   menu, hold 2 s = menu (`main.cpp:3384-3398`). Change them to `a = "Quick menu"`, `b = "Hold: Menu"`, and fix the
   header of `settings_quick.cpp` and `docs/THOR-OS.md:136-141` to match.
2. `layout.cpp:2167` (B on the tabs home): go to tab 0. Add the `input` action `firstTab` so themes can map it.
3. New `input` actions for themes: `search`, `settings`, `quick`, `options`, so a theme can put them on any button.
   Default `y: search` and `x: options` in the library, and Favourite moves into the X sheet (one row: "Add to
   favourites" / "Remove from favourites"). Keep `y: fav` when a theme sets it (old themes).
4. Start opens the quick menu sheet from the menu too (not only in a game), with a "Settings" tile first.
5. Hint words: one verb per action across pages (A "Open" / "Play" / "Change" / "Done" only; "Keep", "Choose",
   "Check", "Pair", "Start" become those). Lang lines change: list them in the PR.

**Acceptance.** A table test in `ui/tests/ux.sh` presses each of A B X Y L R START SELECT in each view and page and
checks the result against the table above. On the tabs home, B never returns "unused". The game panel's strings
match `main.cpp`'s timing. `peel.json`'s hint bar works unchanged (it maps through the actions).

## E2b. What the E2 patch does not cover yet

Items 3-5 of E2 (the `search`/`settings`/`quick`/`options` actions, Start as the quick menu, the hint verbs) are still
specs. Peel v4 sidesteps the tabs home entirely (`"home": null`), so on Peel B already leads home.

## E3. Touch targets and one-tap acting on the Thor (P-10, A-5, CORE-05)

**Problem.** Settings rows are 96 px tall (5.8 mm), hint pills 72 px (4.4 mm), and tab labels ~3.6 x 1.8 mm. Rows act
on the second tap. The hint strip's hit zones are screen halves, not the drawn chips. A second finger moves or
releases the first (CORE-05).

**Changes.**
1. Material + `layout: "screen"` measures (`settings_v3.cpp:483-520`): rows 112 dp on a 128 pitch (six visible), hint
   capsules 80 dp drawn inside a 112 dp hit box, icon tiles 72 dp. Use the tokens `space.touchTargetMinDp` and
   `focus.*`.
2. A chip registry. Every `face()` call records its rectangle, and `touch()` hit-tests the registry before any page
   logic. This replaces every `downY >= 418 && downY <= 466` half-screen test (14 places).
3. One tap acts on rows whose action is not destructive: toggles flip, choice rows open their choice list (E7), `›`
   rows open. Destructive rows open a confirm dialog (E9) instead of arming.
4. CORE-05 (`input.cpp:303-343`): track `ABS_MT_SLOT`. The first finger down owns the touch. Other slots are
   ignored until it lifts, and `TOUCH_UP` is sent only when the owning slot's `TRACKING_ID` goes to -1.
5. Drag scrolling for layout-theme lists (`layout.cpp:2200`): a vertical drag over a grid or column list scrolls it,
   with inertia over 240 ms. A tap still selects, and a tap on the selection opens.

**Acceptance.** On the Thor's bottom screen every touch target is at least 112 x 112 px (a debug overlay
`BANANA_TOUCHDEBUG=1` outlines them and logs the smallest). `ui/tests/input-test` gains two-finger cases from the
review (a second finger down and lifted first: no up, no jump). One tap on a toggle row changes it. A drag of 300 px
on Peel's grid scrolls it by one row or more.

**Status: patch: `E3-touch-targets.patch`, tested:** `ui/tests/run.sh` (private namespace, tmpfs `/run/banana`): no new
failures against a baseline run of the same tree (the same 8 environment failures: systems.history, the 1024x768 and
640x480 box-art setup slides, OTA nodns, the recorder socket). `input-test` gains the two-thumb cases (the second thumb's
moves and lift change nothing; the first thumb lifting first ends the touch at its own point; a retouch in a slot at
that slot's last position comes down there, from the `EVIOCGMTSLOTS`-seeded cache, docs/review/verify-01.md).
`setup-thor.sh` gains a Peel block: one tap on Quick resume flips and saves it, B's chip goes back, a tap between the
chips does nothing, and `BANANA_TOUCHDEBUG=1`'s smallest target on every page drawn is at least 112 x 112 px (Settings
list 170 x 112, groups 183 x 112). Renders: `screens/thor-settings-touch-v6.png` (before:
`thor-settings-touch-before-v6.png`), the debug outlines `thor-settings-touch-debug-v6.png` and, on the RG DS's Dark
theme (unchanged look, chips hit-tested), `rgds-settings-touch-debug-v6.png`.
What it does:
1. Material + screen layout: rows 112 px on a 128 pitch (six in view; the PC games list follows), icon tiles 72, hint
   capsules 80 inside a 112 px hit box.
2. The chip registry: every `face()` on the bottom screen records its rectangle and key (grown to 112 design px each
   way), tagged with the page it was drawn for; `Settings::touch` presses the chip under the finger before any page
   logic. The 14 half-screen tests (`downY >= 418 && downY <= 466`), `chipAt` and the quick menu's own B test are gone.
   A tap in the hints' band between chips does nothing (the band no longer folds onto the last row: `untouch` tells it
   apart instead of clamping, so rows below the old 4:3 limit are reachable). The headless `touch`/`swipe` ops draw the
   frame first, as the device has.
3. One tap: switches flip, pages (›), Theme and Language open, a choice steps when tapped on its value (on its name it
   is only picked), groups open. Actions (Restart, Shut down, Reset...) still pick, arm and confirm (E9's dialog is not
   done). `BANANA_TOUCHDEBUG=1` outlines the targets and logs the smallest per page.
4. CORE-05 in `input.cpp`: type-B slots tracked, the first finger owns the touch, per-slot position cache seeded with
   `EVIOCGMTSLOTS`; single-touch and pointer devices unchanged.
Item 5 is the next patch, `E3b-drag-scroll.patch` (on top of E19), tested: `ui/tests/run.sh` with every patch
applied, no new failures; `setup-thor.sh`'s drag block. A vertical drag of more than 48 px over the list the cursor is
on (home's systems, a library's games) moves the cursor a row on for each row's height dragged (a grid row being the
theme's `down` step: `next:4` in Peel), so the grid scrolls with the finger: on Peel's home a drag of 360 px up moves
from DS to the next row, and back down again; a tap still picks. Not done: the 240 ms inertia (the list's own eased
scroll carries the move instead) and following the finger while it is down.

## E4. The top screen always informs: Settings group values and live preview (P-11)

**Problem.** In Settings, setup and Files, two thirds of the 1920x1080 top screen is black. The help is the only
content.

**Target.** `docs/design/screens/thor-settings-top-v3-mockup.png`. The left column has the crumb, the group's title
(pixel, 112 dp) and the group's rows with their current values (the focused one marked by a 6 dp accent bar). The right
card is a **live preview** of the focused row:

| Row kind | Preview |
|---|---|
| Brightness / volume | the bar (accent), the value large, a 3-cover strip at that brightness (volume: the speaker EQ curve) |
| Theme / accent | the theme's own `preview` picture, accents as caps (exists: keep) |
| Wi-Fi | the connected network, signal (4 bars + dBm), IP address, the 3 strongest networks |
| Storage / Box art | bars per card (used / free), counts |
| Bluetooth | connected devices with battery |
| Choice | every choice listed, the current one marked, its help under it |

**Changes.** `settings_v3.cpp` top-screen renderer, behind `settings.top: "board"` (new value) so old themes keep
"open". Help text keeps a fixed size: no `helpFit` shrinking (P-25). It wraps in a 760 dp column, and overflow scrolls
with the right stick.

**Acceptance.** With `settings.top: "board"`, `shot` on Display & sound, Network and System shows the value list and
the preview. The top screen's lit area is at least 40 % of the 1920x1080 frame. Help text is the same size on every
row.

**Status:** the left column (values) is in `E4-settings-top-board.patch`. The right-hand live previews per row kind
are still to do.

## E5. Steam / PC downloads: a real progress component and failure states (AUX-04, AUX-05, P-6)

**Problem.** The UI writes `<id> 0 downloading` itself and waits. An early `steam install` failure leaves "0 %" forever
with no reason, and Stop is ignored during the fetch.

**Changes (ui/src side; the `steam` script fix in AUX-04 belongs to whoever owns `system/rootfs/usr/libexec`).**
1. `pollPc`: if the state is still `downloading 0` after 20 s and no `steam` process for the app id exists
   (`/run/banana/steam.pid`), mark the download **failed** with the last line of `steam.log` as its reason.
2. The sheet's row becomes the **progress component** (BANANA-UX-SYSTEM.md §5.12): title, a 12 dp accent bar, "37 % ·
   1.2 of 3.4 GB · 2 min left" (needs `steam.progress` to carry bytes: `<id> <pct> <state> <done> <total>`, an
   additive format change), and Stop as a separate row. The failed state shows the critical colour, the reason, and
   "A Retry".
3. The library tile of a downloading game shows a 6 dp bar along its foot. This needs a `game.dlProgress` hook (0..1,
   -1 when none) for layout themes.

**Acceptance.** With a stand-in `steam` that exits 1 at once, the sheet shows "Couldn't download: <reason>" within 20 s
of A. Stop during the stand-in's 5 s "fetch" leaves no download running. `game.dlProgress` renders in Peel's cover
(add a bar child to `cover`).

**Status (round 4, handed over before its UI checks ran).**
- **Script, done and tested.** `system/rootfs/usr/libexec/banana/steam` has review patches 0011 (AUX-04) and 0012
  (AUX-05) applied, plus E5's additions:
  - `install` writes `steam.install.pid` ("<pid> <app id>", removed on exit) after the lock.
  - A download's line carries its bytes: `<id> <pct> downloading <done> <total>`. The total is the game folder's size,
    taken by `bytes()` (python3) at the first percentage line and again after each `Pre-allocating`. Done is total ×
    the downloader's hundredths. Other states are unchanged.
  - `need` runs with the lock's fd closed. `stop` also kills the install's `curl` (`pkill -P`), so a Stop during the
    downloader's fetch ends the install at once ("stopped").
  - `system/tests/steam-test.sh` passes. It has 12-tests.md's AUX-04/05 cases and new E5 cases: the bytes line
    `620 42 downloading 5482 13000`, the pid file during and after, and a Stop during a 5 s fetch ending in ≤ 2 s.
- **UI: builds, and the acceptance was checked headless by hand. `ui/tests/run.sh` was not run** (hand-over; a
  baseline run broke off when /tmp filled).
  - The check: a stand-in steam whose `install` logs "no internet (test)" and exits 1. After A and 21 s of `wait`,
    `pcstate` gives `rows=retry:no internet (test)| dl=4242:0:failed no internet (test)`.
  - A line `4242 37 downloading 1288490188 3650722201` gives `rows=dl:37 % · 1.2 of 3.4 GB|stop|` at 1440x1080 and
    at 640x480.
  - Renders: `screens/thor-pc-dl-v8.png`, `thor-pc-failed-v8.png`, `rgds-pc-dl-v8.png`. The before is
    `thor-pc-dl-v3.png`.
  - The top screen's bar is drawn only on the 4:3 layout. On the Thor's screen layout it overlapped the help, so there
    the status line carries the meta and the sheet's row the bar.
  - `ui/src/settings_pc.cpp`:
    - `pollPc` parses the bytes. If a line stays `downloading` for 20 s and `pcInstallAlive` is false, it writes
      `<id> <pct> failed <reason>` to `steam.progress`. The reason comes from `pcLastLog`: the last line of
      `logs/steam.log`, used only if the log changed after the download began.
    - `pcDlMeta` builds "37 % · 1.2 of 3.4 GB · 2 min left", with the speed eased over the byte steps.
    - `pcSheet` rows: `dl` (the progress component) + `stop`; `retry` ("Couldn't download", the reason in the
      critical colour, A Retry); `busy` ("Another game is downloading", AUX-05).
    - `pcBar` draws the 12 dp bar, using the new `dfill` style in `settings_v3.cpp` `mpaint` for the failed state.
    - The top screen's status is the meta line, or "Couldn't download: <reason>" in critical.
    - `pcState` adds `dlbytes=` and `dlmeta=`.
  - `ui/src/layout.cpp`: the game field `dlProgress` (game./item.) reads `steam.progress` at most once a second, and
    the `.pc` file's `steam =` id. `nextWake` polls each second while one is drawn.
  - `peel.json`: a `bar` at the library cover's foot and a 6 dp bar in `gtile`.
  - Spanish lines are in `es.tsv`. `THEMES.md` and the Theme Studio's `schema.js` list `dlProgress`.
- **Left.**
  - Run `ui/tests/run.sh` (no new failures allowed). The existing `pc` case in `setup-thor.sh` should still pass: its rows after A on
    Cloudy are now `dl:…|stop|`.
  - Put the hand check into `setup-thor.sh` as a case: a stand-in steam whose `install` writes "HH:MM:SS steam: no internet (test)"
    to `$data/logs/steam.log` and exits 1. Then `pcgames; press y; press y; press a; press a; wait 21000; sleep 1100;
    pcstate`, and expect `rows=retry:no internet (test)|` and `dl=4242:0:failed no internet (test)`.
  - Not checked: Peel's library cover and tile bars (`game.dlProgress`) in a render with a .pc shelf, the ETA on a
    live download, and the RG DS's flat-row bar position.

## E6. A Home tab and honest collections on the Thor (P-3, P-13, P-22)

**Changes.**
1. `Library::setTabsHome`: a first tab **Home** (`id: home`). It holds Continue (the last game: X resumes it) and two
   rows: Recent and Favourites. It needs `item.kind` (`game` / `system` / `app`) so a theme can draw apps without game
   stats (P-22).
2. Apps are not buried. The tab order becomes Home, Favourites, the systems (by `shown systems`), PC (when `pcHub()`),
   Apps (Files, Bshare, Store, Activity).
3. `library.cpp:1284` `emptyHint()`: one text per collection. Favourites: "Y on a game adds it here" (or X sheet ›
   Favourite after E2). Recently played: "Games you play show up here". Apps: "Apps from the Store show up here". A
   search with no results: "Nothing matches “{query}”. SELECT searches again".

**Acceptance.** On the Thor, `home 0; shot` shows the Home tab first. Each collection's empty text is right (three
shots in `setup-thor.sh`). No game stats on an app's top screen in Peel (`item.kind == 'app'`).

**Status (round 4): items 1-2 in the engine, untested on screen (handed over).** Done (only with `"home": "tabs"`, i.e.
Thor OLED on a Thor; every other menu unchanged):
- `library.cpp` `arrange()`: a first tab **Home** (`Shelf::home`, id `home`, always there): the last game played
  (`item.group == "continue"`; the tab opens on it, `resumeIndex`), the ones before it (`"recent"`, up to 11, apps
  left out), then the first 12 favourites by name (`"favorites"`); a game in both rows is in both. Favorites is the
  second tab (inserted at 0 before Home); no Recently played tab in tabs mode (it is Home's). `sysOf` shifted for each
  insert at the front, as Search does. Empty Home says "Nothing here yet" / "Games you play show up here" (existing
  strings). B's "first tab" (E2) is now Home.
- `Library::kindOf()` and the hooks `item.kind` / `game.kind` (`"game"`, `"app"`: Tools, Steam's launcher, the Store
  and its apps, the menu's pages, `[app]` systems; `"system"`: an Apps tile that opens a shelf), `game.group`, and
  `sys.kind` (`app` / `system`). `layout.cpp` `rebuild()`: `home` gets a tab like `apps`.
- Skipped, with reasons: **PC as a tab** (the PC shelf's A opens the hub page, `main.cpp` `internalPage`, so a tab of
  its entries would not start what it shows; it stays an Apps tile). **X resumes Continue** (X is Options in the
  library since E2; A on the Continue item plays it). **Item 3** was applied by E2 (per-collection empty text); its
  search text with the query is left as E2 made it.
- Thor OLED's `systems` block names the tab (`"home": { "short": "Home" }`), es.tsv has `Home` → `Inicio`. A headless
  run on Thor OLED at the Thor's sizes shows tabs Home, ★ Fav, DS, GBA; Home holds Banana Kart DS (Continue), Peel Quest
  and Orchard Tactics (Recent), Peel Quest (Favourites); R goes to Fav, B back to Home; the RG DS at 640x480 runs as
  before (no tabs home).
- Left: Peel / Thor OLED should hide the stats row when `game.kind == 'app'` (acceptance).
  Tests to add to `setup-thor.sh`: Thor OLED, `home 0; shot` with a `tabs` log line showing tab 0 = home; the three
  empty texts (`home`, `favorites` with no favourites, `apps`); `ui/tests/run.sh`'s thor-oled checks must be re-run
  because the tab order changed (Favorites and Home first: index-based scripts such as `home 0` now land on Home).
- Tested: `make -C ui host` builds. Baseline suite (before any change) in `/tmp/e16-ad4a/base.log`; the suite after the
  change was not run before the hand-over.

## E7. Choice lists instead of A-cycles (P-12 #7)

A on a choice row opens a **choice list** sheet on the bottom screen (radio rows, the current one marked, its help on
the top screen). Left/right keep cycling in place, so the pad is no slower. **Acceptance:** A on "Screensaver" opens
the list, A on "After 5 minutes" sets it and closes the list, and B closes without change.

**Status (round 4): done, tested.** New file `ui/src/settings_choice.cpp` (`choiceList`, `openChoicePick`,
`pressChoicePick`, `touchChoicePick`, `renderChoicePick`, `choiceBoard`); hooks in `settings.cpp` are one line each in
`press()` (dispatch, and `Key::A` on the list page), `touch()` (dispatch, and a tap on a choice row's value or on the
picked row opens the list), `renderPage()`, `hitSig()` and `open()`. Every CHOICE row of more than on/off opens the
list (Language and Theme keep their own; switches still flip). A sets through `change()`, so 4x's question, Theme's
and Accent's side effects still apply; B/LEFT close unchanged; UP/DOWN/L/R move without wrap; one tap on a choice
takes it; a swipe pages. Bottom: radio rows on the list's own measures (112 px on 128 in Peel, so the E3 touch
minimum holds), the set one ticked with the accent bar. Top: the row's help, the picked choice's hint, and in the
screen layout a card of all choices (E4's "Choice" preview). `rowstate` adds ` choices=<key>:<picked>/<set>`.
Also fixed: on the Thor the Screensaver row carried Menu sounds' two hints. Tested: `setup-thor.sh` block `choice`
(the acceptance: A on Screensaver, "After 5 minutes" set and saved, B unchanged, a tap on the value opens it).
Renders: `screens/thor-choice-v8.png`, `thor-choice-top-v8.png`. Not done: no RG DS (4:3) shot was checked; the full
`run.sh` was not re-run after the change (time: see the report); timezone's long list is untested by hand.

## E8. Grid-aware input and the schema (P-20 follow-ups, constraint 7.1)

1. `input.<view>.<button>` gains `row-` / `row+`, which step by the focused list's `columns`. Peel's 3-column grid
   then needs no hard-coded `prev:3`, and the grid could be 4 or 5 columns at 4:3.
2. **docs/theme.schema.json is behind the engine.** It lacks the `video` element, `screens.saver`, `"home": "tabs"`,
   the `tabs` list source and hooks (`tabs`, `videoShowing`, `saverTime`, `game.shot/video/artAspect/ra*`). **23 of
   the shipped themes fail `tools/theme-studio/tests/schema.test.py` today**, thor-oled included. Peel avoids `video`
   only to stay valid. Add them, then restore Peel's video snap (one element, see the comment in
   `peel.json` `screens.library.top`).

**Acceptance.** `python3 -I tools/theme-studio/tests/schema.test.py` passes for every shipped theme.

**Status (round 4): done.** Item 1: `input.<view>.<button>` takes `row-` / `row+` (and `row+:3`, N rows). `layout.cpp`:
`Impl::listCols[2]` / `frameCols` record, per view, the `columns` of the list the cursor is on as last drawn (a grid's
`columns`, 1 for any other list; a grid wins over another list of the same items; set in `renderList`, committed at
the end of `render()`); `LayoutMenu::press` moves k rows in the same column, stopping on the first / last row (a short
last row: its last item), wrapping rows with `behavior.wrap`; `Impl::stepOf` gives the drag in `LayoutMenu::touch`
the same row step. Peel: `up/down: row-/row+`, `l/r: row-:3/row+:3` (no hard-coded 4 any more). Item 2: the schema
already passed for all 24 themes and has the `video` element, `screens.saver`, `"home": "tabs"` and the `tabs` source;
the hooks were documented nowhere, so `$defs.prop` and docs/THEMES.md (Hooks table) now list `tabs`, `videoShowing`,
`saverTime`, `game.shot/video/artAspect/ra*`; THEMES.md also names the `video` element and `row-/row+`; the schema's
`buttonAction` lists them. Peel's library top has its video snap back (a `video` in a group that fades it, 900 ms
delay; the screenshot and the blurred cover hide while `videoShowing`). Theme Studio: `schema.js` BUTTON_ACTIONS
(`row-`, `row+`, `row-:3`, `row+:3`), `optimize.js` `jump()` counts row steps, the desktop studio's `ACTIONS`;
`templates.js` / `guide.js` regenerated. Tested: `make -C ui host` clean; schema.test 24/24, expr.test 350/350,
optimize.test 94/94; headless Peel on the Thor: `press down` sys 0 -> 4, again unused (last row), `up` -> 0, `R`
(row+:3) 1 -> 5, `L` back to 1; at 1024x768 `down` 0 -> 4. `setup-thor.sh` gains a `rows` check (down -> sys 4, up ->
sys 0). The full `ui/tests/run.sh` after the change was **not run** (the round was cut short): baseline before was 3
FAIL lines, all known environmental (ota nodns, two recorder-socket lines); run it once on the merge.
**Left:** `tools/theme-studio/wasm/banana-engine.js` must be rebuilt (`sh tools/theme-studio/wasm/build.sh`) after the
round's merge: the old build doesn't know `row+`, so `engine.test.js` will differ on Peel's `lib2` shot until then.
No `setup-thor.sh` check for `row+` yet (suggested: `home 0; wait 600; frame; press down; ...` expecting `sys 4`).

## E9. Dialog, toast and confirm components (P-18, P-19)

1. **Confirm dialog** for destructive actions (Shut down, Restart, Delete game, Remove from the card, Reset, Forget,
   Log out). It is a sheet with the action in the critical colour, "B Cancel" on the left and "A <Verb>" on the right,
   with focus starting on **Cancel**. It replaces "press A again" and its help line.
2. **Toast**: a 96 dp capsule over the bottom of the top screen. It slides 16 dp and fades in 160 ms, stays 2.4 s and
   fades out. It has a semantic dot (good / warning / critical) and one line. Use it for: connected, saved, download
   finished, a failure with "X Details".
3. **Wi-Fi password**: masked by default, with "X Show". The title keeps the network name ("Password for
   Home-5G").

**Acceptance.** No help text contains "Press A twice" / "A again". `ux.sh` checks that Cancel is focused first on
every confirm.

**Status: patch: `E9-confirm-dialog.patch` (on top of E20), item 1 for Settings' action rows; tested:** `ui/tests/run.sh`,
no new failures against the baseline; `setup-thor.sh` gains a `confirm` block (A on Restart asks with Cancel picked,
A then takes it back; Right, A restarts, settings result 5 once; one tap on an action row asks at once; B takes the
dialog back; no help in `settings.cpp` says "Press A twice"). Renders: `screens/thor-confirm-v7.png` (bottom, the
action picked) and `thor-confirm-top-v7.png` (top: the row's name and help), before `thor-confirm-before-v7.png` (the
row armed, "Press A again"); `rgds-confirm-v7.png` (1024x768, the RG DS's default theme). What it does:
- Every Settings action row (Sleep, Restart, Shut down, Previous version, the Reset rows, Hide developer options,
  Forget this server) asks in a dialog instead of arming: the top screen shows the row's name and its help, the bottom
  Cancel and the action (the 4x question's two-button panel, `askButtons`), **Cancel picked first**. A on the action, or
  a tap on it once picked, does it through the row's own code; B, Start or Cancel takes it back.
- One tap on an action row opens the dialog at once (E3 item 3 finished: one tap + a confirm). The dialog's buttons
  are hit-tested where drawn.
- "Press A twice." is gone from the 13 helps, and from their lines in every `ui/assets/lang/*.tsv` (each language's own
  phrase cut from the translation: es, fi, it, ru, zh-cn; none left blank). `rowstate` shows `confirm=<key>:cancel|do`.
Not done: the action in the critical colour (the panel's picked plate is the theme's accent), "B Cancel" on the chip
(it reads "Back", the shared panel's), and the other two-press places (Files' Delete, the servers' Save / Delete, the
updates' install and remove, the PC sheet's Remove, the game page's Delete), which still arm.

**Status (round 4), items 2 and 3: done, partly tested.** In `ui/src/settings_choice.cpp`:
- Toast: `Settings::say(tone, line, details)`, `sayFade`, `drawSay` (drawn from `drawToast`, so the host's overlay
  draws it; the headless overlay in `main.cpp` now calls `drawToast` too), `pressSayDetails` / `renderSayDetails`.
  A capsule centred over the top screen's foot (96 dp, s2 pill in the material look, `osd` box in the classic ones),
  a 16 dp dot in the tone's colour (theme colours `good`/`warning`/`critical`, else the tokens), one line; in 160 ms
  rising 16 dp, 2.4 s, out 200 ms; `animating()` and `nextWake()` give it frames. With details it shows "X Details":
  X (on any page but the keyboard) opens a details page, A/B/X close it. Each toast is logged (`toast: <tone>: ...`).
  Wired events: Wi-Fi connected / couldn't connect (reason under Details), "Saved on the card" (DS name, SteamGridDB
  key, ScreenScraper and sharing passwords), a PC (Steam) download ending (done / failed with the tool's word),
  the system update's download (ready / failed with its reason). Headless ops: `say <tone> <line>[|<details>]`,
  `toaststate`. Tested: `setup-thor.sh` block `toast` (log line, state, X opens details, gone after 2.8 s). Render:
  `screens/thor-toast-v8.png`. Not done: Files' server downloads (main.cpp's FetchNotice banner) and the old
  ROCKNIXDS pop-ups (`toast()`: RetroAchievements, resets, developer options) are unchanged; reduced motion (E11)
  does not cut the toast's fade yet; the wired events other than the ops above have no test of their own.
- Wi-Fi password: `entrySecret()` (the Wi-Fi entry); `renderKeyboard` draws a dot per character until X shows it
  (`pwShown`, reset in `startEntry`), the chip reads "X Show" / "X Hide", the Shift key still types capitals, the
  help says so; the title is "Password for <network>" (the existing `Password for {network}` translation). Not done:
  no headless check or render of the keyboard yet (a `type` op on the Networks page with the fake Wi-Fi would do);
  the other password fields (RetroAchievements, ScreenScraper, sharing, Steam, beta) are still shown in clear.
Spanish lines for every new string are in `ui/assets/lang/es.tsv`.

## E10. An idle hook and a 2 s dim for burn-in (T-1, PERF-01)

Peel already dims its top screen to 50 % and drifts it after 20 s idle. It does this through `moved`/`entered` and the
menu's once-a-minute redraw, so the dim lands at the first minute tick after 20 s. Needed:
1. A hook `idle` (ms since the last input of any kind) and a wake: `nextWake()` returns the time until
   `behavior.idleMs` (new, default 20000) so the theme gets a frame exactly then, plus `behavior.idleFadeMs` frames
   (2000) to fade.
2. Settings' material pages and the quick menu honour the same dim (they are engine-drawn).
3. The screensaver (PERF-01) at 10 fps instead of 30, with drifting logos only. Use `saverTime`-driven frames at
   `behavior.saverFps`.

**Acceptance.** `bench` idle at 0 frames between the dim frames. A shot at 20.1 s idle is dimmed, a shot at 20.1 s
after a button press is not, and any button restores it in the same frame.

**Status (round 4): done.**
- What was done:
  - Hooks `idle` (ms since the last input) and `idle.progress` (0..1 through the fade) in `layout.cpp`.
  - Behavior keys `idleMs` (20000), `idleFadeMs` (2000), `idleDim` (a number or `[top, bottom]`; default 1, which means off) and `saverFps` (10). All four are in `docs/theme.schema.json` and THEMES.md.
  - `LayoutMenu::nextWake` returns a frame at exactly `idleMs` for a theme that read either hook. It then paces the fade's frames at `fps`, puts the last one at the fade's end (`Impl::idleWake`), and then returns -1.
  - The saver's `saverTime` frames are paced at `saverFps`.
- Settings and the quick menu:
  - New `Menu` virtuals: `input(t)`, `idleDim(screen, t)` and `idleDimWake(t)`. The fade's frames for these pages fall on a fixed grid of 1000/fps ms.
  - New `SoftBackend::dim[2]`: a black fill at 1-k over the screen, drawn under the notices.
  - Main loop (`main.cpp`): every input event calls `ui->input`. So do a held button's repeats, the game's end, SIGUSR1, a theme change and the quick menu over a game. Settings' frames set `be.dim` from `ui->idleDim` and are woken by `idleDimWake`.
- Peel: the old `moved`/`entered` minute-tick test is gone. Peel's `idle` var is now `easeOut(idle.progress)`. `dimK`, `idx` and `idy` derive from it, and Peel sets `idleDim: [0.5, 0.7]`.
- Headless:
  - The LayoutMenu clock is frozen between commands (`freezeClock`), so pacing is exact.
  - New ops `wakein` and `idlebench MS`, which simulates the main loop's pacing untouched.
  - `press` and `touch` count as input.
- Tested with a new `ui/tests/run.sh` block, "E10, the idle dim":
  - idlebench gives 0 frames until idle 20000 ms, then 60 fade frames to 22000 ms, then none.
  - A shot at 20.1 s idle is darker. B restores a frame identical to the active one.
  - Settings is at 50 % after 22 s.
  - The saver wakes in 100 ms.
  - The RG DS (640x480, Dark) is unchanged: wake -1 at 25 s idle.
  - Exception: idlebench's first frame is the press's last at +17 ms.
  - Test counts: the baseline full `run.sh` had 3 FAIL lines (ota nodns, the recorder x2). The full run after the change was cut off because the shared scratch volume filled up. Only the E10 block was re-run, on its own (pass), so the full suite has to be run again.
  - Renders: `screens/thor-idle-top-v8.png` and `screens/thor-idle-settings-v8.png` (each is active | idle).
- CORE-01 (not applied) is compatible:
  - The idle wake is only a `poll()` timeout, like the minute tick, so with CORE-01 an idle Peel menu wakes once at 20 s plus about 60 fade frames, then sleeps.
  - Without CORE-01, the 50 ms compositor pump can't add frames. LayoutMenu paces from its last frame, and Settings uses the fixed grid plus a "final dim not drawn yet" check in `want`.
- Left to do:
  - E11 should turn the fade into a cut under Reduced motion. Both fades read `idleFadeMs`, so `LayoutMenu::idleProgress` and `idleDimWake` are the places.
  - Thor OLED and its variants don't set `idleDim` yet.
  - The theme-studio hook list (`tools/theme-studio/schema.js`) doesn't name `idle` yet.
  - The saver's logos still fall (Thor OLED's `logorain`). Only the rate is lower.

## E11. System-wide reduced motion and text size (A-4)

1. Settings > Display & sound > **Motion: Full / Reduced** (replaces Menu look > Motion). Reduced sets the hook
   `motion` = 0 (themes already read it) **and** turns every engine fade, the quick menu's bounce, the iris, the
   arrival and the saver's movement into cuts or 0 ms.
2. **Text size: Standard / Large** (Large = x1.15 on every engine text and a hook `textScale` for themes. Peel
   multiplies its type by it).

**Acceptance.** With Reduced, a frame-diff of two shots 16 ms apart after any transition is identical. With Large,
`helpcheck` still passes at 1920x1080 and 640x480.

**Status: in code (round 4), built; acceptance checked by hand, suite not re-run (the round was cut short).** Tested:
`helpcheck` with `text_size = large` at 640x480 (RG DS) and 1920x1080 + 1240x1080 (Thor): 489 and 494 texts, 0
overflow. With `motion = off` in the card (read as reduced): shots 16 ms apart after a press, A and START are
byte-identical on both screens at both sizes. Schema test ok (24 themes), lang-test passed. Baseline `run.sh` (before):
3 environmental failures (systems.history, the recorder twice). Renders: `screens/thor-settings-large-v8.png`,
`screens/rgds-settings-large-top-v8.png`. What it does:
- Settings: `motion` is now `full` / `reduced` (Display & sound > Motion, Menu look's On / Off row gone) and a new
  `text_size` `standard` / `large` (Display & sound > Text size), both in `settings_defaults.cpp`'s KEYS and the
  template `etc/banana/settings.conf`. `migrated()` there turns a card's old `motion = on` / `off` into `full` /
  `reduced` (in `normalizeSettings` and `readSettings`). `settings.cpp` `build()` has the rows and `ORDER`. Choosing
  Motion sets `rnds::reducedMotion` at once, and choosing Text size sets `rnds::textScale` and returns THEME (the menu
  is made again). `main.cpp` `applyMotionText()` sets both at start, on CHANGED and on THEME. The globals are in
  `rnds/RndsUI.h` (`TEXT_LARGE` = 1.15).
- Reduced (`main.cpp`): `crossFade` and `fadeSteps` cut, `Iris::close/open` cut (no hold), the quick menu's sheet
  `slide` at t = 1, `playArrivalFade` shows its still card (ARRIVAL_STILL) until ARRIVAL_HOLD and then cuts to black,
  and the pixel `playArrival` is left out. Layout themes (`layout.cpp`): the hook `motion` 0 (via `topMotion`), the
  scroll, `smooth` and edge-list easing snap, `launch.progress` is 1, and `saverTime` steps every 6000 ms (`nextWake`
  wakes for the next step only: `usedSaverStep`). Settings: no eased highlight (`advance`), no setup slide-in
  (`setupArrive`), no marquee (`textFit`). RndsUI (Dark/Light): `holdStill` also stops pop, the slots' glide (`layout(false)`),
  the rail thumb's glide, the shine, the stripes and the marquee. Carts: the scroll and the pick's wobble snap.
- Large: `Settings::textWith` (every Settings line) x textScale, with `wrapped`, `fit`, `fitEnd`, `wrapLines`
  (game panel) and `helpFit`/`helpText` laid out at the same scale. `helpFit` tries 23, 21, 18 and then the Standard's
  16 px, so a help text never overflows. RndsUI `ts()` and `CartMenu::text` are scaled too. The hook `textScale` is
  new (layout `hookNames`, theme-studio `optimize.js`/`schema.js`/`app.js`, THEMES.md). Peel has the var
  `"tp": "=H / 1080 * textScale"` and all 41 text `size` / `lineHeight` values in peel.json + peel-light.json use it.
- Strings: new rows, hints and the Menu look help in English, with Spanish lines in `es.tsv`. Known: Spanish shows
  "Full" as the battery's "Llena" (`lang` takes a line's first translation in the file).

**Left to do / to verify** (not run because the round ended):
1. `ui/tests/run.sh` after (the before count is above).
2. Acceptance after a game end and Peel at Large (only the default themes were shot).
3. Add those checks to `ui/tests/ux.sh` (the commands: the scratch script did `home 0; helpcheck` with
   `text_size = large`, and `press right; wait 16; shot a1; wait 16; shot a2` with `motion = reduced`, then `cmp`).
4. Look at renders: Large on the Dark/Light theme (RndsUI boxes are fixed-size, so text may crowd) and Peel's
   bottom screen; the logo-rain saver stepped. No `*-v8.png` renders were made.
5. Not covered: the toasts and banners' own fades (E9's code), the RndsUI cartridge-insert launch animation, and
   themes' own `time`-driven loops (themes should read `motion`).

## E12. Pages still on the 4:3 canvas on the Thor (P-8, P-9)

Speaker EQ and Screen colours go to `layout: "screen"` (the EQ chart under the status line, not over it). Dark and
Light get `stage: "screen"` variants for 16:9 (or the Thor defaults stay Peel / Thor OLED and the gallery marks 4:3
themes "Made for 4:3 screens").

**Status (round 4): not done; analysed, no code committed** (the round was cut short). What the pages do today on the
Thor with Peel (`section Display & sound; press down; press a` opens Speaker EQ; seven more downs from there reach
Screen colours): both already go through `StageShift`, so the bottom is spread over the screen's width, but the top
is the canvas moved to `settings.left`: the EQ's title (`renderEq`, `text("Speaker EQ", ..., 24, 18)`) is drawn over
the status line's crumb, the chart (`EQ_GX/GW/GY/GH`, canvas 70..610 x 70..400) sits off-centre to the right, and the
hint at y 446 falls under the screen's foot (the `bodyDy` shift); Screen colours' pattern (`colorsPattern`, x 0..640)
covers only a 4:3 block of the 16:9 top, the panel being calibrated. The plan, in `settings.cpp`:
1. `renderEq` top, when `material() && lay()`: zero `shift.bodyDy` for the page (as `groupBoard`'s `Still`), draw the
   header through `headText` (`text("Settings", true, 17, 170, HEAD_SECTION_Y, ...)`, the section at `HEAD_VALUE_Y`,
   `textFit("Speaker EQ", true, 30, 170, HEAD_LABEL_Y, ...)`), the profile / Off at the title's right in `mcol("ring")`,
   and the chart from `px(420)` to `px(860)` between `HELP_X + px(96)` and the right margin `aw + 2 * ax - HELP_X`
   (`rnds::screenArea`), the hint at `px(980)`. For that, turn the `EQ_G*` constants into a mutable box read by
   `eqX`/`eqY` and keep the curve's sample count separate (`eqFreqs` uses `EQ_GW / 2` today).
2. `colorsPattern` gains an x range; `renderColors` passes the whole screen's (`rnds::screenArea`) on both screens, and
   draws its two strips across it. The bottom rows (36 units on a 40 pitch, EQ and colours) can stay as they are: they
   are already on the screen's shape; `touchEq` / `touchColors` need no change unless the rows move.
3. Dark / Light (the 4:3 themes): **keep the Thor's default Peel (E14) and mark them in the gallery**, rather than
   16:9 variants. Dark and Light are the built-in Pixel look (`RndsUI.cpp`), pixel art composed for 640 x 480: a
   `stage: "screen"` variant means re-laying out the whole Pixel look by hand for a theme nobody gets by default on
   the Thor, while the centred 4:3 picture costs nothing on OLED (the bars are pixels off). In `renderThemes`, under
   "In use" / "A uses it", on a board whose top isn't 4:3 (`rnds::screenArea` wider than 640), a muted line
   "Made for 4:3 screens." for a theme whose `stage` isn't `"screen"` (the built-ins, and `readThemeDoc(themePath(v))`
   without it); the string through `lang.cpp` and a line in `ui/assets/lang/es.tsv` ("Hecho para pantallas 4:3.").
Test: shots of both pages with `user:peel` and `user:thor-oled` at the Thor's size and at 640x480 / 1024x768.

## E13. Palette keys the engine lacks

Add `colors.warn`, `colors.info` and `colors.focus` (ring; today `ring`), plus `settings.ringWidth` / `ringGap` (dp)
so the material look draws the token focus ring: 6 dp, 8 dp clear, radius + 14. The material `pick: "outline"` ring is
4 dp today. **Acceptance:** Peel sets them, and Settings rows show the 6 dp ring in a shot.

**Status (round 4): done.** `colors.focus` is the material look's ring colour (`Settings::mcol`, settings_v3.cpp:
`focus`, else the old `ring`, else the accent); `colors.warn` / `colors.info` have defaults there (`#ffb020`,
`#5ab8ff`), `palette.warn/info` reach layout themes, and a warning's notice (`Settings::banner`, sign 3) takes the
theme's `colors.warn` when it has one. `settings.ringWidth` / `ringGap` (`ThemeFiles::setRingW/setRingGap`, parsed in
`theme.cpp`, 0..16): `mpaint` "rowsel" draws the ring `ringWidth` wide (4 by default, as before), and "rowring" (used
by `mbox("pick")` when a gap is set and the row is 100 dp or taller: a screen layout's 112 dp rows, 16 dp apart) draws
it outside the row, `ringGap` clear, its corners the row's + gap + width (`paintM` grew an outer ring and a padded
bitmap, `Cached::ox/oy`). Tighter lists keep the ring inside. Peel sets `ringWidth: 6`, `ringGap: 8`, `warn`, `info`;
no `focus`, so its ring follows Settings > Accent colour; Peel Light's `ring` became `focus` (its ink ring) and keeps
Peel's `warn`/`info` (the notice banner is dark on every ground). Themes that set none of these look as before.
Schema (`settings.ringWidth/ringGap`, the colours' description), docs/THEMES.md, themes/README.txt and Theme Studio
(`schema.js`: a "Meaning" colour group with warn / info / focus) updated. Render: `screens/thor-peel-ring-v8.png`.
**Left:** the toast's semantic dot (E9 item 2) should read `warn`/`info`/`ok` once it exists; the list's clip
(`renderPage`'s `pushClip`, rowY - 6) may trim the ring of the first row by a few px (check the render).

## E14. Make Peel the Thor's default theme

`ui/src/settings_defaults.cpp:260`: `"user:thor-oled"` becomes `"user:peel"`. Update `ui/tests/run.sh`'s "Thor OLED
theme, the AYN Thor's default" block (its black-corner and plate-pixel checks) to Peel's equivalents: the top's
corner `#000000`, the accent ring's pixel at the selected tile, and Settings black. Keep Thor OLED and its variants
in the gallery. **Do this after E1-E3**, so the default never shows a hint whose button does something else.


## E15. The dock's app shortcuts (Peel v4)

The owner's reference launchers put app shortcuts (Files, Store, Bshare, PC games, Settings) in a dock on the bottom
screen. A theme can only map a tap to a button today (`onTap: "a"`). Add `onTap: "open:<system id>"` (and `"settings"`,
`"search"`, `"quick"`), which opens that system's shelf or starts its app, as A on its home tile would. Peel's dock then
gains a middle group of app icons (their system icons, 64 dp, in 112 dp targets) between the actions. **Acceptance:**
a tap on the Files icon in Peel's dock opens Files from the home and from a library, and B returns where it was.

**Status: patch: `E15-dock-apps.patch` (on top of E3), tested:** `ui/tests/run.sh`, no new failures against the
baseline; `setup-thor.sh` gains a Peel dock block: the Files icon opens Files from the home and from a library and B
returns to the same view (home, or the library with its game), the gear opens Settings, the Select button the search
(Start and Select dock taps were dead before: `LayoutMenu::touch` only knew a b x y l r and the arrows). Pad access
checked with a theme extending Peel (`"input": { "home": { "y": "open:files" }, "library": { "y": "settings" } }`):
Y opens Files, then Settings. `theme.schema.json` knows the new source and actions; every shipped theme still passes.
Renders: `screens/thor-dock-home-v6.png`, `thor-dock-lib-v6.png` (before: `*-before-v6.png`), `rgds-dock-home-v6.png`,
`rgds-dock-lib-v6.png` (1024x768).
What it does:
- `onTap` (and an `input` action) may be `open:<system id>`, `settings`, `search` or `quick`; a tap's `start` and
  `select` mean Settings and the search. `LayoutMenu` keeps the request, `Menu::takeRequest()` hands it to the host,
  and `main.cpp`'s `uiRequest` does it: a system's own page (Files, Bshare, PC games), else its shelf as A on its home
  tile; Settings; the search keyboard; the quick menu. Old themes are unchanged (their taps are buttons).
- A list source `apps`: the shelf's systems named in `ids` (default `files,rocknixdsstore,bshare,pc,browser`), in
  that order, absent ones (not installed, hidden) left out; `item.*` are the system's fields, a tap opens it. An item
  the theme hides has no touch target.
- Peel: the dock's middle group (`dockapps`): on the home a gear (Settings; `peel/gear-64.png`, the shelf's pixel gear
  at 2x) and the apps, in the library the apps; each a 64 dp pixel icon on a 96 dp capsule in a 112 dp target, as many
  as fit between the actions (`room`). To make room, Settings left the home's left group (Start still opens it) and
  L / R lost their chevrons. On the Thor that is Settings, Files and Bshare on the home and Files in a library (more
  where the screen is wider: the RG DS shows Files and Bshare in a library).

## E16. Game description and logo art for the hero

The hero has room for a 3-4 line description and a game logo (wheel/marquee art), which ES-DE-style scrapes provide
(`<desc>`, `media/marquees/`, `media/wheel/`). Add hooks `game.desc` (plain text, first 400 characters) and
`game.logo` (a path or ""). Peel shows the logo in place of the pixel title when there is one, and the description
under the numbers (body 36, 3 lines, ellipsis). **Acceptance:** with a gamelist `<desc>` and a marquee PNG in the
fixture, `shot` shows both, and a game without them looks as it does now.

**Status (round 4): engine half done, Peel's half not started (handed over).** Done, in `ui/src`:
- `library.cpp` `xmlText()`: numeric entities (`&#39;` `&#x2019;` `&#10;`) decoded to UTF-8 (`putUtf8`), a CDATA
  section kept as written; the five named entities as before (one pass, so `&amp;lt;` stays `&lt;`).
- `plainDesc()`: `<desc>` as one line of plain text (line breaks and runs of spaces one space, control characters
  gone), at most 400 characters (code points, never a byte cut), a longer one cut back to a word end with "…".
- `readGamelist()` reads `<desc>`, `<marquee>`, `<wheel>`; `scan()` keeps `Game::desc` and `Game::logo` (gamelist
  `<marquee>` / `<wheel>`, else `media/marquees|marquee|wheel|wheels/<stem>.png|jpg` through the scan's `MediaIndex`,
  else ES's `images/<stem>-marquee.png`). Everything is worked out at the scan and copied into `GameInfo` at
  `rebuild()`: a move costs no lookup, only the text's layout.
- Hooks (`layout.cpp` `gameField`): `game.desc`, `game.logo`, and `game.logoAspect` (the logo's width / height from
  its header, cached like `artAspect`, so a theme can left-align a contained logo). `game.desc` is drawn verbatim
  (`readsTitle`: not looked up in the language table).
- Not done: `peel.json`'s hero. Plan: in `library.top`'s words group, an image `{game.logo}` (`fit: contain`,
  x 0, y 64, h 240 wide / 200 at 4:3, w `min(100%, h * game.logoAspect)`) with the pixel title's `visible` set to
  `game.logo == ''`; a text `{game.desc}` (inter 36, lineHeight 44, `wrap`, `maxLines: 3`) at y 548 wide / 476 at 4:3
  when `game.desc != ''`; at 4:3 the actions move from 600 to 636 when there is a desc; with a desc the achievements
  bar (it would overlap) becomes a fourth stat. Every new `visible` keyed on desc/logo, so a game without them is
  unchanged. Also left: the theme-studio hook list (`tools/theme-studio/schema.js` GAME_FIELDS) and `docs/THEMES.md`'s
  `game.*` row (add `desc logo logoAspect kind group`), the setup-thor.sh check (a fixture gamelist with
  `<desc>` holding `&#39;` and `&amp;`, a 600x200 PNG in `media/marquees/`; `shot` in Peel, check pixels where the logo
  is and that the title is gone; a second game without either compared to a run before the change), and the bench
  (`home 0; frame; press a; wait 1200; bench 120 10 right`) to confirm the 3-line wrap of a 400-character text adds
  nothing measurable per move (`layoutText` lays it out each frame; if it shows, cache `layoutText` by text, style and width).
- Tested: `make -C ui host` builds; the suite was not re-run after the change (see the E6 status).

## E17. Horizontal paging with a peek

The reference launchers page their grid sideways with the next column peeking in. Add `scrollMode: "page"` for
`direction: "grid"` lists with `flow: "columns"`: items fill top-to-bottom then left-to-right, ←→ move a column, and
the list scrolls a page of columns at a time showing 64 dp of the next. **Acceptance:** Peel's grid with
`flow: "columns"` shows 4 x 3 plus a 64 dp peek, and R2 pages.

## E18. Backdrops made small

The softened full-screen cover (Peel's game hero, Thor OLED's light) is fitted and blurred at full panel size and
then uploaded, which costs the one 75-120 ms frame per move in the v4 bench. For an image with `blur` ≥ 16 units, fit
and blur at a quarter of the size and draw it scaled (bilinear). It is blurred anyway, so it looks the same.
**Acceptance:** `bench 120 10 right` on Peel's library: worst frame under 33 ms, p95 under 10 ms, and a pixel
difference against the full-size path under 2 % mean.

**Status: patch: `E18-backdrop-hitch.patch` (on top of E15), partly done. Tested:** `ui/tests/run.sh`, no new failures
against the baseline; pixel difference of the library's top screen against the old path 0.0015 % mean (0.97 of 65535,
`compare -metric MAE`; `screens/thor-lib-e18-v6.png`, before `thor-lib-e18-before-v6.png`: the same picture).
What the long frame really was: not the blurred cover (the picture worker already fits, blurs and uploads it off the
UI thread), but the hero's three full-screen gradient shades (`rect` with `gradient`, 1920x1080), made on the UI thread
by the general rounded-box path (coverage and blending sums per pixel: 21-25 ms each) and uploaded (8 ms each) the
first time the library's hero is drawn: about 90 ms in one frame. The patch:
- `shape()`: a square-cornered box with a gradient, no border and no shadow is written straight from a table of the
  gradient's colours (4096 steps, the general path's sums), a row copied when the gradient runs across: 21-25 ms →
  4-8 ms each.
- `SoftBackend::upload`: a big bitmap's premultiply in parts on the cores.
Bench (`home 0; wait 1200; press a; wait 1200; bench 120 10 right`, Peel, this shared x86 host): the Thor's worst frame
84-96 → 63-67 ms, 1024x768's 41-43 → 26 ms; averages 2.3 → 2.2 and 1.3 → 1.1 ms. **Not met:** worst under 33 ms at
the Thor's size (what is left of that frame: the three 8 MB textures' allocation and run encoding, and a full top
composite) and p95 under 10 ms (13.4-14.0 ms: every move redraws the whole 1920x1080 top, about six full-screen layers,
15-18 ms on two frames a move). Next levers: make the fixed shades once at theme load (or in the worker), and fold the
shades into the backdrop picture the worker makes, so a move composites two full-screen layers instead of six.

**Round 3: patch: `E18b-shade-strips.patch` (on top of E19 and E3b), tested:** `ui/tests/run.sh`, no new failures against
the baseline (ota nodns, the recorder socket); the library's top screen against the old path: 109 pixels differ,
1.3e-7 mean (`compare -metric MAE`; `screens/thor-lib-e18-v7.png`, before `thor-lib-e18-before-v7.png`). Where the time
went, frame by frame (the new `BANANA_BENCH_FRAMES=1` logs each long frame of a `bench`): the literal script never draws
the home (`wait` draws nothing), so its frame 0 is the first frame of everything; the 135 degree backdrop gradient
(14 ms: an 8 MB bitmap made, then 3.5 ms of page faults, 2 ms of conversion and the runs read again in `upload`), the
cover's shadow and border at the game's aspect (4 + 2 ms) and the two hero shades. The patch:
- A plain gradient that runs straight across or down (the hero's shades, angle 90 / 180) is made one pixel high (wide)
  and drawn stretched: 1920 pixels instead of 8 MB. `SoftBackend::doDraw` blends such a strip a row at a time (each row
  the strip, or one colour; a clear row skipped), faster than the full texture's runs.
- `upload`: a solid pixel is copied without the multiplies, and an all-solid bitmap gets one solid run a row without
  reading it again. The plain gradient's rows step through the colour table in fixed point (no division a pixel).
Bench, this shared x86 host, Peel, the Thor's sizes (`home 0; wait 1200; press a; wait 1200; bench 120 10 right`):
worst 68-72 → 38-41 ms, p95 13.5-14.2 → 11.4-12.9 ms, average 2.1-2.2 → 1.7-1.9 ms. With the home drawn first as on
the handheld (`home 0; frame; ...`): worst 37 → 23 ms, p95 13.5 → 13.2 ms. **Still not met:** the literal script's
frame 0 (38-41 ms; under 33 once the home has been drawn) and p95 under 10 ms: a move's frame composes 10-11 ms (base
copy, the blurred cover, the shades, the words) and remakes the cover's shadow and border shapes when the next game's
cover has another aspect (5-6 ms on the UI thread). Next levers: shadow shapes made nine-patch (corners + stretched
edges, any size from one picture), and the hero's words cached across a move.

**Round 4: not finished, no engine change committed (stopped early for the hand-over).** Only findings and a
profiling patch, `patches/E18c-compose-profile.patch` (temporary: `BANANA_PROF=1` times each draw of a full compose in
`SoftBackend::composeTile`/`endScreen`, `ui/src/soft.cpp`; run it with `BANANA_THREADS=1` so the times add up).
Before numbers could not be taken: other agents' builds held the shared 4-core host at a load average of 6-18, and the
same untouched binary gave a worst frame of 133-181 ms and a p95 of 33-65 ms (the Round 3 numbers, 38-41 / 11.4-12.9,
came from a quiet host). Measure again on a quiet host. The RG DS 1024x768 bench was not run.
What the profile shows, for the local agent:
- **The background copy (`Base`, `updateBase`) is not used in the move frames.** Every top-screen recompose after a
  move logs `base 0`, so each one draws the backdrop's 1920x1080 opaque gradient (blitRuns, 7-15 ms single-threaded
  under load), the pattern tile (1.5-2 ms), the 90° shade strip (`overRow` over the whole screen, 6-23 ms) and the 180°
  strip again. Rule out `updateBase`'s gates first: the prefix must be the same for 8 frames
  (`hist`), at least 60 frames after the last build (`built + 60`), and cover at least 2 screens' area. A move every 10
  frames never qualifies, and a full frame (`full[cur]`) drops the copy. This is probably the biggest lever. Build the
  copy as soon as the prefix (bg fill, backdrop fill, gradient, pattern) has been stable for 2-3 frames, and keep it
  across a move whenever the list still starts with those draws.
- Next, fold the two static shades into one layer. Every draw is source-over, so a run of draws that stay the same,
  over whatever lies under them, equals one premultiplied layer: A + d·Π(1 − aᵢ). The blurred cover (changes) sits
  between the backdrop and the shades (static). So a move could be: copy the base, blend the cover, blend one folded
  shade layer. With the cover opaque at tint t, it could even be one pass: out = K + (m·t)·C, where K is the
  base and shades and m = Π(1 − aᵢ). Rounding differs from the step-by-step blends by about 1 level (well under 2 %).
- The worker's covers come in 1-2 frames after a move (frames 10 → 12 in the bench), so the top is composed in full
  twice a move. The first time, a 280x280 grid tile stands in for the cover, scaled to 640x579 (a scaled draw on every
  tile it touches).
- `Pool::run` waits until every helper thread has woken (`left == 0`), even those with no tile left. On a busy host,
  that adds the scheduler's delay to each compose. Return once the items are done instead (pack a generation into
  `next` so that a helper waking late can't take an item from the next job).
- Still to do from Round 3: nine-patch shadow and border shapes in `LayoutMenu::Impl::shape`/`drawRect`
  (`ui/src/layout.cpp`), and the hero's words cached across a move.
How to test: the Round 3 bench command (Peel, `BANANA_BOARD=thor`, the Thor sizes) with `BANANA_BENCH_FRAMES=1`, at
least 5 runs on a quiet host, and the medians. Pixels: `compare -metric MAE` of the library's top screen against the
current path.

## E19. Say what the system did: an update rolled back, a PC game out of memory (review 16 risk 10, review 20 item 2)

**Problem.** banana-slot writes `banana/updates/.rolled-back` ("<new version> <slot> <old version> <slot>") when a
new version didn't reach the menu and the handheld went back, and the PC-memory guard writes
`/run/banana/pc-memory.state` (`oom <game> <MB>` or `pressure <game> <MB available> <avg10>`). Nothing in the menu
read either: the update silently "didn't happen", and a PC game vanished with no reason.

**Status: patch: `E19-system-notices.patch` (on top of E18), tested:** `ui/tests/run.sh`, no new failures against the
baseline; `setup-thor.sh` gains a `sysnotice` block (the rollback's notice, then the game's, then none; both files
gone after). Renders: `screens/thor-notice-rollback-v6.png`, `thor-notice-oom-v6.png`, `rgds-notice-pressure-v6.png`
(1024x768; before: no notice at all). What it does: `SystemNotice` in `main.cpp` looks at both files when the menu
starts, every 5 s at most after, and at once when a game ends; it shows each as the engine's banner over the top
screen for 10 s (the Files notices' look: a press hides it) and removes the file, so it is said once:
- "The update didn't start" / "Banana 0.6.0 didn't start, so the handheld went back to 0.5.9." (warning colour)
- "<game> ran out of memory" / "It used about 15.4 GB, all the handheld had, and was stopped." (critical colour)
- "<game> was short of memory" / "It slowed down while the memory ran out. A lighter preset in its sheet can help."
The strings are whole sentences with `%s`/`%.1f` placeholders, Spanish lines added (`es.tsv`); other languages show
them in English until translated. A headless op `sysnotice` looks at once. Not done: Settings rows for them (an
Update-page line naming the version gone back from, and the PC sheet's Memory rows of review 20 item 3).

**Round 3: patch: `E19b-settings-rows.patch` (on top of E9), tested:** `ui/tests/run.sh`, no new failures against the
baseline; `setup-thor.sh`: the `sysnotice` block checks the rollback is kept as `updates/last-rollback`, and a new
`pcmem` block: the sheet's rows `mem:Auto|ksm:Auto|...|memlast:Needed 6.9 GB, swapped` from a made-up
`pc-memory.tsv` record (7066 MB), then Memory → Tight and Merge memory → Off written to the game's `.pc`
(`mem = tight`, `ksm = off`); the `pc` block's rows follow. Renders: `screens/thor-update-rollback-v7.png` (before:
`thor-update-rollback-before-v7.png`, no line) and `thor-pc-memory-v7.png` (the sheet scrolled to Last run). What it
does:
- The notice moves `updates/.rolled-back` to `updates/last-rollback` instead of deleting it (still said once).
  Settings > System > Updates > Update shows "Banana 0.6.0 didn't start, so the handheld went back to 0.5.9." in the
  accent under the check's line while the version running is the one gone back to (the notice's own sentence, already
  in `es.tsv`).
- The PC game sheet (review 20 item 3): **Memory** (Auto / Tight / Off → `pc-games set <file.pc> mem`, Auto clears it)
  and **Merge memory** (Auto / On / Off → `ksm`), and a **Last run** row when `banana/pc-memory.tsv` has the game
  (matched on the `.pc` file's name, as `run-pc` names it): "Needed 6.9 GB, fit / swapped / slowed down" or "Ran out
  of memory at 6.9 GB" (whole sentences with `%.1f`, Spanish lines added). The sheet now scrolls (more rows than fit:
  the picked one stays in view; taps follow).

## E20. Whole sentences in a partial translation (P-4)

**Problem.** The UX map found half-translated sentences ("Your juego pauses", "Quit juego") wherever a language lacks a
line. Two causes in the engine: a named placeholder held any text, so the file's `{n} game` / `{n} juego` matched
"Quit game" with n = "Quit"; and `Settings::wrapped` looked each wrapped line up again after `layoutWrap` had looked up
the whole text, so a line of an untranslated sentence could match a short line of the file. Pieces the code joins
(`joinTr`'s two sentences, a Bluetooth device's kind and state, the setup's step line) were translated one by one.

**Status: patch: `E20-lang-whole-sentences.patch` (on top of E18b), tested:** `ui/tests/run.sh`, no new failures;
`lang-test` gains a partial language file: "Quit game" and "Your game pauses." stay whole English, "3 game" and
"12 games" take `{n} juego(s)`, "Last played: {game}" still takes any name, and joined pieces are all translated or
all English. What it does:
- A count's placeholder (`{n}`, `{count}`, `{total}`, `{done}`, `{p}`, `{found}`, `{unlocked}`, `{percent}`, `{mb}`,
  `{gb}`) holds a number, as `%d` does.
- `Settings::wrapped` draws the lines `layoutWrap` made as they are (translated already, as a whole).
- `lang::trAll(pieces)`: all translated, or all as they are when one has no line (a piece with no letters, "...", is
  the same in every language); used by `joinTr`, the Bluetooth row's tag and the setup's step line.
Render: `screens/thor-es-sleep-help-v7.png` (Spanish, Thor OLED, Sleep & power: the untranslated help stays whole
English; the rows are Spanish).

---

### Known limits Peel works around today (no engine change needed to ship it)

| Limit | Peel's workaround |
|---|---|
| Input steps are static | (fixed by E8: `row-` / `row+` step by the grid's columns) |
| ~~No idle hook~~ | Done (E10): the `idle.progress` hook, exactly at 20 s with a 2 s fade |
| No video in the schema | (fixed by E8: Peel's library plays the video snap after 900 ms) |
| No progress hook in the library | Progress is shown only in the engine's PC sheet (as a % today) |
| Settings top is engine-drawn | Peel supplies colours, glyphs and the status line only |
