# Engine changes for the Banana UX System

For the local agent that owns `ui/src`. The design is `docs/design/BANANA-UX-SYSTEM.md`, its tokens are
`docs/design/tokens.json`, and the reference theme is `system/rootfs/usr/share/banana/themes/peel.json` (+ `peel/`,
`peel-light.json`). Peel already implements everything a theme can express today. The tasks below cover what it can't.

The tasks are ranked by value: the worst UX problems first (UX-MAP §6 numbers in brackets), then the system-wide
grammar, then polish. Each is sized to one commit and must leave `make -C ui host` and `ui/tests/run.sh` green (run it
with `OUT=` in a scratch directory, docs/review/12-tests.md). New on-screen strings go through `lang.cpp` (English in
code, a new line in each `ui/assets/lang/*.tsv`). A string that has no translation yet must render as a whole English
string, never as English with words swapped in (P-4).

The design agent was not allowed to edit `ui/src`. E1 has a tested patch in `docs/design/patches/`. The other tasks
are specs.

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

## E7. Choice lists instead of A-cycles (P-12 #7)

A on a choice row opens a **choice list** sheet on the bottom screen (radio rows, the current one marked, its help on
the top screen). Left/right keep cycling in place, so the pad is no slower. **Acceptance:** A on "Screensaver" opens
the list, A on "After 5 minutes" sets it and closes the list, and B closes without change.

## E8. Grid-aware input and the schema (P-20 follow-ups, constraint 7.1)

1. `input.<view>.<button>` gains `row-` / `row+`, which step by the focused list's `columns`. Peel's 3-column grid
   then needs no hard-coded `prev:3`, and the grid could be 4 or 5 columns at 4:3.
2. **docs/theme.schema.json is behind the engine.** It lacks the `video` element, `screens.saver`, `"home": "tabs"`,
   the `tabs` list source and hooks (`tabs`, `videoShowing`, `saverTime`, `game.shot/video/artAspect/ra*`). **23 of
   the shipped themes fail `tools/theme-studio/tests/schema.test.py` today**, thor-oled included. Peel avoids `video`
   only to stay valid. Add them, then restore Peel's video snap (one element, see the comment in
   `peel.json` `screens.library.top`).

**Acceptance.** `python3 -I tools/theme-studio/tests/schema.test.py` passes for every shipped theme.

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

## E11. System-wide reduced motion and text size (A-4)

1. Settings > Display & sound > **Motion: Full / Reduced** (replaces Menu look > Motion). Reduced sets the hook
   `motion` = 0 (themes already read it) **and** turns every engine fade, the quick menu's bounce, the iris, the
   arrival and the saver's movement into cuts or 0 ms.
2. **Text size: Standard / Large** (Large = x1.15 on every engine text and a hook `textScale` for themes. Peel
   multiplies its type by it).

**Acceptance.** With Reduced, a frame-diff of two shots 16 ms apart after any transition is identical. With Large,
`helpcheck` still passes at 1920x1080 and 640x480.

## E12. Pages still on the 4:3 canvas on the Thor (P-8, P-9)

Speaker EQ and Screen colours go to `layout: "screen"` (the EQ chart under the status line, not over it). Dark and
Light get `stage: "screen"` variants for 16:9 (or the Thor defaults stay Peel / Thor OLED and the gallery marks 4:3
themes "Made for 4:3 screens").

## E13. Palette keys the engine lacks

Add `colors.warn`, `colors.info` and `colors.focus` (ring; today `ring`), plus `settings.ringWidth` / `ringGap` (dp)
so the material look draws the token focus ring: 6 dp, 8 dp clear, radius + 14. The material `pick: "outline"` ring is
4 dp today. **Acceptance:** Peel sets them, and Settings rows show the 6 dp ring in a shot.

## E14. Make Peel the Thor's default theme

`ui/src/settings_defaults.cpp:260`: `"user:thor-oled"` becomes `"user:peel"`. Update `ui/tests/run.sh`'s "Thor OLED
theme, the AYN Thor's default" block (its black-corner and plate-pixel checks) to Peel's equivalents: the top's
corner `#000000`, the accent ring's pixel at the selected tile, and Settings black. Keep Thor OLED and its variants
in the gallery. **Do this after E1-E3**, so the default never shows a hint whose button does something else.

---

### Known limits Peel works around today (no engine change needed to ship it)

| Limit | Peel's workaround |
|---|---|
| Input steps are static | The grid is fixed at 3 columns on every screen (`up: prev:3`) |
| No idle hook | Dims at the first minute tick after 20 s via `moved`/`entered` |
| No video in the schema | Screenshot only |
| No progress hook in the library | Progress is shown only in the engine's PC sheet (as a % today) |
| Settings top is engine-drawn | Peel supplies colours, glyphs and the status line only |
