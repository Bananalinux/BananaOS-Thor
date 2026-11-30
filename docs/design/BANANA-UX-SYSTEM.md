# Banana UX System

The interface system for BananaOS's menu (banana-ui) on two-screen handhelds: the AYN Thor (1920x1080 OLED top,
1240x1080 OLED touch bottom) and the Anbernic RG DS family (2x 640x480, 2x 1024x768). It is written for the engineers
who build banana-ui and for theme authors.

| | |
|---|---|
| Reference theme | `system/rootfs/usr/share/banana/themes/peel.json` (+ `peel/`), light variant `peel-light.json` |
| Tokens | `docs/design/tokens.json` (machine-readable, mapped to theme keys) |
| Engine work | `docs/design/ENGINE-CHANGES.md` (ranked, with acceptance criteria; E1 has a tested patch) |
| Renders | `docs/design/screens/` (`INDEX.md` lists each), real banana-ui headless renders unless named `mockup` |
| Publishable summary | `docs/design/design-system.json` |
| Input | `docs/ux/UX-MAP.md` (problems P-n, A-n, T-n), `docs/review/*` (SETX-01, AUX-04, CORE-05, PERF-01) |

![Show and control](screens/thor-show-control-v3.png)

---

## 0. Current state (v4) at a glance

| | |
|---|---|
| Home (systems) | ![](screens/thor-home-v4.png) |
| A system's games, focused game with media | ![](screens/thor-lib-v4.png) |
| The same, a game with no media | ![](screens/thor-noart-v4.png) |
| Settings (with E4's board) | ![](screens/thor-settings-v4.png) |
| RG DS Plus home | ![](screens/rgds-home-v4.png) |

**v4 layout** (from the owner's reference photos of dual-screen launchers, in BananaOS's own style, nothing copied):
- **Top = hero.** The focused item's art fills the screen. For a game that is its screenshot, else its cover blown up
  and softened, else a generated backdrop: the system's colour under one fixed gradient and Banana's pixel pattern.
  A scrim from the left carries the words: system eyebrow, the name huge in the pixel face, a line of numbers, and the
  actions as capsules ("A Play" in the accent, "Y Favourite"). The cover stands on the right in its own shape. With no
  cover, a cartridge in the system's colour stands there, so the screen never has a dead black field. A slim nav at
  the top left (banana · Home › System), and a status pill at the top right (Wi-Fi, battery, clock) on a dark capsule.
- **Bottom = control.** An edge-to-edge grid of square tiles, 4 x 3 (280 dp on the Thor's 1240 dp, centred at 4:3).
  Game tiles: the art fills the square, a "NEW" chip on an unplayed game, the heart on a favourite, the system's chip
  in a collection. System tiles: neon-outlined in the system's own colour, its pixel icon, its short name in the pixel
  face. The focused tile has the banana-yellow ring **with a soft glow, the one glow in the system**. At the foot is
  the **dock**: a rail of touch targets in the same grammar (library: B Back, L ‹, R ›, Y ♥, X options, **A Play**;
  home: Start Settings, Select 🔍, X Resume, **A Open**).
- **IA change, no engine work needed.** Peel takes away Thor OLED's `"home": "tabs"` (`"home": null`). The Thor gets
  the systems home: Files, Bshare, Favourites, Recent (and the Store once installed) are tiles there, and B leads back
  to it from every library. That fixes UX-MAP P-3 (no exit, apps buried in an "Apps" tab) with the engine as it is.
  The tabs home stays available to Thor OLED.
- **Small and large libraries (v5).** With nine or more games the grid fills three rows and the next row peeks
  under the dock (`thor-lib-big-v5.png`). With one or two rows the focused game's card (name, play line, position,
  achievements) fills the rest (`thor-lib-small-v5.png`). The dock's **app shortcuts** (Files, Store, Bshare, PC,
  Settings) wait for E15, because a tap can only press a button today and a dead icon would break principle 2. Until
  then those apps are tiles on the systems home.
- **Balance** ("complete, not cluttered"): two type sizes per region (a pixel-face name, Inter 30-36 for the rest), a
  strict grid, no free-floating decoration. The only ornaments are the pixel pattern at 5 % and the ring's glow.

**Implementation status**

| Item | State |
|---|---|
| Peel v4 theme (`peel.json`, `peel/`), Peel Light | shipped in the theme folder, schema-valid, rendered |
| E1 SETX-01 touch fall-through | **tested patch** `patches/E1-setx01-pc-touch.patch` |
| E2 (part) B on the tabs home, Home tap/hold labels, per-collection empty text (+ es lines) | **tested patch** `patches/E2-grammar-b-home-empty.patch` |
| E4 Settings top board (the group's values beside the help) | **tested patch** `patches/E4-settings-top-board.patch` (renders above) |
| Applying them to `ui/src` | not done by the design agent: the permission system refused edits to ui/src (the brief forbade it, and a relayed message is not the user's consent). Apply in order E1, E2, E4 (`git apply`; all three pass `--check` together) |
| `ui/tests/run.sh` with E1 + E2 | run in a private mount namespace (tmpfs on /run/banana): the same 7 failures as the untouched baseline, all environmental (box-art status leak between cases, OTA through the proxy, the recorder socket); the baseline had one more (perf governor). No new failures |
| Peel as the Thor's default | E14 (one line in `settings_defaults.cpp` + the run.sh checks); not applied |


---

## 1. Principles

1. **The top screen shows, the bottom screen controls.** The top screen carries the thing you are deciding about:
   cover, media, name, numbers, the help for a setting. The bottom screen carries everything you act on: tabs, the
   grid, rows, and every hint as a touch target. Nothing on the top screen needs to be touched. Nothing on the bottom
   screen needs to be read twice.
2. **The pad is the primary input; touch is a shortcut.** Every action is reachable with the D-pad and face buttons
   (external controllers and the RG DS Plus's top screen have no touch). Every touch target is also a button with
   its glyph drawn on it. A screen that only works by touch is a bug (SETX-01 was the reverse failure: touch did
   something the pad never would).
3. **One button grammar.** A confirms, B goes back, X opens the focused thing's options, Y searches or filters, L/R
   change tab, Start is the quick menu, Home belongs to the system. The same button never means two different things
   in two views (UX-MAP §3.3 lists 7 meanings for X and Y today). B always leads out: there is no dead end.
4. **Cover art first, chrome last.** The game's own art and media carry the colour: full-bleed on the top screen,
   filling the tiles on the bottom. The UI is true black, graphite steps and one accent. No decorative gradients and
   no shadows on surfaces. The focus ring's soft glow is the one glow.
5. **Focus is the signature.** One focus ring in the accent (banana yellow by default) marks where you are on every
   screen. It is the brightest thing that moves, and it never pulses.
6. **OLED-honest.** Pixels that don't carry information are off (#000). Persistent chrome is dimmed and drifts. After
   20 s idle the top screen dims to 50 % and moves, and any input restores it instantly. Nothing animates while
   nothing changes: the menu draws no frames at rest.
7. **Legible at arm's length, on every panel.** Sizes are set in design px against the physical panels (§4.2):
   body text is at least 16 arcmin, and nothing falls under 12 arcmin.

### Names and numbers in the pixel face

BananaOS's voice is Pixelify Sans, used for **names and numbers**: systems, games, tabs, stats and page titles. Words
that instruct (labels, verbs, help) are in **Inter**. That keeps the cartridge-era identity where it is recognisable
and keeps small reading text in a face built for it (UX-MAP A-3: the pixel face at small sizes).

---

## 2. Information architecture

### 2.1 Problems this fixes

| UX-MAP | Problem | IA answer |
|---|---|---|
| P-3 | No way back and no visible Settings on the Thor's home; Files, Bshare, Store and PC games buried in "Apps" | A **Home** tab first, B always goes there, Start is hinted everywhere, Apps and PC are their own tabs |
| 4.2 | 4 levels below the Settings grid (Other systems > Buttons > GBA buttons > L2) | At most **Tab > Group > Page** (3), with per-system overrides as a sheet on the game or system |
| 4.3 | Network > Network, Box art > Box art > Box art, two RetroAchievements, two Hotkeys | A row never repeats its page's name. One name per thing (below) |
| 4.4 | Four idle timers in two groups; fan/lights in three places; Text on accent away from Accent | Settings grouped by what the user is thinking about, not by implementation |

### 2.2 The new tree

```mermaid
flowchart TB
  subgraph Browse["Browse (L / R tabs)"]
    H[Home: Continue, Recent, Favourites] --- Lib[System tabs: cover grid]
    Lib --- PC[PC & Steam]
    PC --- Apps[Apps: Files, Bshare, Store, Activity]
  end
  Lib -->|A| G[Game detail: top screen]
  G -->|A| Play((Play))
  G -->|X| GO[Options sheet: favourite, emulator, performance, shader, achievements, delete]
  Browse -->|Y| Search[Search and filter]
  Browse -->|Start| QM[Quick menu: brightness, volume, Wi-Fi, battery, Settings, Sleep / Power]
  QM --> S[Settings]
  Play -->|Home tap| QG[In-game quick menu: + Resume, Save / Load state, Quit]
  Play -->|Home hold 2 s| H
  S --> S1[Display and sound]
  S --> S2[Appearance]
  S --> S3[Controls]
  S --> S4[Games and emulators]
  S --> S5[Connections]
  S --> S6[Power]
  S --> S7[System]
```

**Settings groups** (each ≤ 12 rows, one level of pages under it):

| Group | Rows (from today's tree) | Moved from |
|---|---|---|
| Display and sound | Volume, Speaker EQ ›, Top brightness, Bottom brightness, Screen colours › | Display & sound |
| Appearance | Theme ›, Accent colour (+ Text on accent inside it), Clock, Battery, Motion, Text size (new), Boot animation, Shown systems ›, Menu sounds | Display & sound, Menu look › (flattened) |
| Controls | Buttons › (one page, per-system overrides inside), Hotkeys › (one page: the reference and the editable ones), Confirm button, Stick, Fan and lights | System > Hotkeys, BananaDS/SuperDrastic hotkeys, Sleep & power |
| Games and emulators | Nintendo DS › (Emulator, Widescreen, BananaDS ›), Other systems › (Emulators, Picture and sound, Second screen), Quick resume (one row, all systems), RetroAchievements mode, Box art › | Nintendo DS, Other systems |
| Connections | Wi-Fi ›, Bluetooth ›, File sharing ›, Home server › | Network (the "Network > Network" row becomes Wi-Fi ›) |
| Power | When idle › (Dim after, Sleep after, Screensaver, Game panel: **one page for the four timers**), Closing the lid, Power off after sleeping, LEDs | Sleep & power, Screensaver (Display & sound), Second screen's idle |
| System | Updates ›, Language, Time zone, Accounts ›, Storage ›, About, First-time setup, Reset › | System |

**One name per thing** (the lang lines change once): Favourite (not Favorite), Performance (not Game mode),
Shut down (not Power off / Turn off), Sign in (all accounts), Cover (box art in UI text), Quick menu (not quick
settings), Second screen (not game panel / bottom screen in settings text). Help text never names another device
(P-14): the board's name comes from `hw.conf` (`{device}`).

### 2.3 What is in the theme today and what needs the engine

| Change | Peel today | Engine (ENGINE-CHANGES) |
|---|---|---|
| Start hinted on the Thor's home | ✓ (Start capsule in the hint bar) | — |
| B never dead | — (tabs home ignores B) | E2 |
| Home tab first, Apps / PC as tabs | — | E6 |
| Y = search, X sheet holds Favourite | Hints follow today's buttons (Y ♥, Select search) | E2 |
| Settings regrouping | — | a follow-up to E2/E4 (rows move; keys in settings.conf unchanged) |

---

## 3. Button grammar

| Button | Browsing | Lists and pages | Sheets and dialogs | In a game (Thor) |
|---|---|---|---|---|
| **A** | Play / open | Change / open › | Confirm the focused button | game |
| **B** | Back; on the first tab: nothing, the tab bar nudges | Up one level | Cancel (always focused first on destructive dialogs) | game |
| **X** | Options sheet of the focused game or system | Context of the row (Wi-Fi network: details / forget) | — | game |
| **Y** | Search / filter | Filter or rescan (Wi-Fi, Bluetooth, PC games) | — | game |
| **L / R** | Previous / next tab | Previous / next group | — | game |
| **L2 / R2** | Jump a page or a letter | A page of rows | — | game |
| **Start** | Quick menu (Settings is its first tile) | Done (forms) | — | game |
| **Select** | View: sort, grid / list | — | — | game |
| **Home** | Back to Home | Back to Home | Close | Tap: quick menu; hold 2 s: the menu over the frozen game |

The hint bar shows **only buttons that do something here**, least important on the left and the primary action at
the right edge, where the right thumb rests. The primary action's glyph is the accent. Glyph-only capsules (an icon
for the verb) are allowed for toggles and well-known actions (♥, 🔍, ≡) so five actions fit 1240 px.

---

## 4. Tokens

All values are in `tokens.json`. The unit is **dp**: a design px on a 1080-line screen. A theme writes `"=N * p"` with
`vars.p = H / 1080` under `"stage": "screen"`. One number then works on all four screens:

| Screen | Panel px | Design size (dp) | px per dp | Engine units per dp |
|---|---|---|---|---|
| Thor top | 1920x1080 | 1920 x 1080 | 1.0 | 0.444 (853.3 x 480 units) |
| Thor bottom | 1240x1080 | 1240 x 1080 | 1.0 | 0.516 (640 x 557.4) |
| RG DS | 640x480 | 1440 x 1080 | 0.444 | 0.444 |
| RG DS Plus | 1024x768 | 1440 x 1080 | 0.711 | 0.444 (drawn x1.6) |

Layouts read `DW` (width in dp) and reflow at 1920 (16:9), 1440 (4:3) and 1240 (the Thor's bottom).

### 4.1 Colour

Dark (default, OLED). The contrast ratios are WCAG 2.x, computed by `tokens.json`'s generator:

| Token | Value | Role | On #000 | On s1 |
|---|---|---|---|---|
| bg | `#000000` | ground: pixels off | — | — |
| s1 / s2 / s3 / s4 | `#131315` `#1c1c20` `#26262b` `#323238` | surfaces: card, raised, track, focused row | | |
| hair / hair2 | white 8 % / 14 % | 2 dp edge of every surface | | |
| ink | `#ececE8` | text (never pure white: halation, wear) | 17.7 | 16.0 |
| ink2 | `#b3b3ae` | secondary | 10.0 | 9.0 |
| ink3 | `#8c8c87` | tertiary, inactive tabs | 6.2 | 5.5 |
| chrome | `#a3a39e` | persistent status line (dimmed) | 8.3 | |
| accent | `#ffc933` (Peel), or Settings' accent | focus ring, primary glyph, progress | 13.7 | |
| onAccent | `#16130a` | text on accent | 12.1 on accent | |
| good / warning / critical / info | `#3dd68c` `#ffb020` `#ff6b6b` `#5ab8ff` | states | 11.2 / 11.5 / 7.6 / 9.7 | |
| fav | `#ff7ab6` | favourite | 8.7 | |

Every text pair passes **AA at the smallest size it's used** (all ≥ 4.5:1; most ≥ 7:1, AAA). **ink3 never sits on s3
or s4** (the raised and focused fills): ink3 on s4 is 3.8:1 in Peel and 3.6:1 in Peel Light, ink3 on s3 4.5 and 4.1. On
s3/s4 use ink2 (6.0:1 and 5.6:1) or ink; ink3 is for the ground, s1 and s2 (5.1:1 or more). Peel's JSON and the engine's
material rows keep to this (an unfocused value is dim on its tile, a focused one ink). Fixes against UX-MAP A-1: no state is carried by colour alone. The selected tab is ink, a
heavier weight **and** a 6 dp accent bar, and the focused row has the ring **and** a lighter surface.

Accent options keep Settings' six slots with the design's names and inks: Peel `#ffc933`, Lime `#7ee08a`, Sky
`#5ab8ff`, Coral `#ff7a6b`, Iris `#a99bff`, Blossom `#ff8cc6`. All are ≥ 7:1 on black.

**Light variant** (`peel-light.json`, for the RG DS's IPS panels and bright rooms): ground `#f3f2ee`, surfaces white,
ink `#16161a` (16.1:1), ink2 `#4a4a50` (7.9:1), ink3 `#66666d` (5.1:1); semantic colours darkened to ≥ 5.2:1. Yellow
on paper is 1.4:1 (UX-MAP A-1 measured Light's yellow at 1.6:1), so on light **the ring is the accent plus a 2 dp ink
keyline** and accent text uses `accentText #7a5c00` (5.6:1).

Two Peel Light pairs failed the design-system review and are fixed (v6, `screens/rgds-home-light-v6.png`,
`rgds-favlib-light-v6.png`):
- the system chip on game tiles in a collection inherited `ink`, dark on the black chip (`#000000c0`): its text is now
  a fixed light `#f3f2ee` in both variants (≥ 9:1 over any cover).
- a system tile's short name was the system colour lightened by 0.45 on its own pale wash (1.2:1). Peel Light now
  darkens it by 0.55 instead (its own `stile`): every system colour in `rnds/systems.cfg` is then ≥ 6.2:1 on its wash.
  Peel (dark) keeps the lightened name (≥ 7.3:1 on its dark wash).

### 4.2 Type

**Legibility floor.** It is computed from the panels: the Thor's top is 6.0" 1920x1080 = 367 ppi and its bottom 3.92"
1240x1080 = 419 ppi, both viewed at 40 cm; the RG DS family is 4" at 35 cm. Inter's cap height is 0.728 em and
Pixelify's 0.643 em (measured from the TTFs).

| Minimum, in dp | Thor top | Thor bottom | RG DS / Plus |
|---|---|---|---|
| floor, 12 arcmin cap (Steam Deck-class small text) | 28 | **32** | 30 |
| body, 16 arcmin (ISO 9241-303 minimum) | 37 | 43 | 40 |
| comfortable, 20 arcmin | 47 | 53 | 50 |

So: **nothing on the bottom screen is under 32 dp, nothing anywhere under 30 dp**, and reading text (help, body) is
36-40 dp.

| Role | Face | dp | Thor top px / ′ | Thor bottom px / ′ | RG DS px | Plus px | Use |
|---|---|---|---|---|---|---|---|
| display | pixel-medium | 112 (92 at 4:3) | 112 / 42.8′ | — | 49.8 | 79.6 | a system's name |
| title | pixel-medium | 104 → 64 (84 at 4:3) | 104 / 39.8′ | — | 46.2 | 74 | a game's title, 2 lines, steps of 8 |
| stat | pixel-medium | 64 | 64 / 24.5′ | 64 / 21.4′ | 28.4 | 45.5 | numbers |
| name | pixel-medium | 44 (tabs 40, tiles 36, page titles 52) | 44 / 16.8′ | 44 / 14.7′ | 19.6 | 31.3 | focused name, tabs |
| emphasis | inter-semibold | 40 | 17.3′ | 15.2′ | 17.8 | 28.4 | the top screen's cue |
| body | inter | 36 | 15.6′ | 13.7′ | 16 | 25.6 | help, subtitle |
| control | inter-medium | 34 | 14.7′ | 12.9′ | 15.1 | 24.2 | rows, values, hint verbs |
| meta | inter | 32 | 13.9′ | 12.1′ | 14.2 | 22.8 | counters, status line, stat labels |
| caption | inter-semibold, +2 tracking, caps | 30 | 13.0′ | (not used: 11.4′) | 13.3 | 21.3 | eyebrows, top screen only |

Body (36) sits at 15.6′ on the top screen, just under the 16′ ideal. It is set there because help paragraphs must fit
760 dp columns in Finnish and Russian (UX-MAP 7.3). E11 adds **Text size: Large** (x1.15 → 41 dp = 17.8′). Help text
never shrinks to fit (P-25); it scrolls.

Fonts: built-in only (`inter`, `inter-medium`, `inter-semibold`, `inter-bold`, `pixel-medium`), so nothing ships with
the theme. CJK falls back to the engine's fusion-pixel face for zh-cn.

### 4.3 Space, grid, zones

- Scale (dp): 4, 8, 12, 16, 24, 32, 48, 64, 96, 160.
- Gutters: Thor top 160, 4:3 top 72, bottom screens 48. Gap 24; grid gap 32.
- **Touch target ≥ 112 x 112 dp** on the bottom screen: 6.8 mm on the Thor, 6.3 mm on the RG DS. The engine's current
  targets are 96 dp rows (5.8 mm) and 72 dp pills (4.4 mm), P-10. Peel's hint capsules are 80 dp drawn inside a 112 dp
  hit box.
- Bottom-screen zones (dp from the top): tab bar 16-128 · content 152-896 · focused-name band 896-944 · hint bar
  944-1056.
- Top-screen zones: status line 24-88 · content 176-1000.
- Grid (v4): **4 x 3 square tiles of min(280, (DW - 96) / 4) dp**, gap 16, edge to edge from y 24 to 896. Art
  fills the square (a cover crop). The hero on the top screen shows the cover in its own aspect. Four columns on every
  screen, because the theme's input step is static (`up: prev:4`, E8). v3 used 3 x 340 cells in the cover's aspect;
  v4 trades aspect for density, as the owner asked ("use up any free space").
- Dock: a 144 dp rail from y 920, with 80 dp capsules in 112 dp hit boxes.
- Home systems grid (boards without the Thor's tabs home): 5 columns of 232 dp (200 on the Thor's bottom).

### 4.4 Radius and elevation

Radius: bar 6, thumb 12, tile 16, cover 20, card 24, capsule 50 %, ring = item + 14. **Elevation on OLED is a lighter
surface step, never a drop shadow** (levels 0-4 = bg, s1-s4). The one shadow in the system is under a cover on black
(y 32, blur 72, 80 % black) because the art floats over media.

### 4.5 Motion

The renderer is software and redraws only what changed (UX-MAP 7.2), so the motion budget is spent in pixels redrawn,
not only in milliseconds.

| Token | ms | Easing | Where |
|---|---|---|---|
| focus | 90 | easeOut | ring fades in on the new item |
| scroll | 80 | exponential (time constant) | grid / tab glide (`behavior.scrollMs`) |
| select | **0** | — | the top screen swaps its detail instantly when the selection moves |
| view | 200 | easeOut | a view arrives, rising 16 dp |
| sheet | 240 | easeOut in / easeIn out | quick menu, options, dialogs |
| launch | 320 | easeInOut | the "Starting…" bar fills; the bottom screen fades to black (`behavior.launchMs`) |
| settle | 400 | — | frames kept after a move (`behavior.settleMs`) |

Rules: animate position and opacity only. Never animate blur, saturate or mask values (each frame re-runs the filter).
Never read `time` in anything persistent. **Reduced motion**: the `motion` hook = 0 sets every duration to 0. The
launch bar still fills, because that is progress, not decoration. E11 extends this to the engine's own fades.

**Why "select" is 0.** v2 crossfaded the top screen over 120 ms on every move, which redrew the whole 1920x1080 panel
for 8 frames per step: 3.1 ms average and 14 % of pixels redrawn. An instant swap halves it (§7).

### 4.6 Focus states (the most important component)

| State | Visual | Pad | Touch |
|---|---|---|---|
| **Focused** (tile, cover) | 6 dp accent ring, 8 dp clear of the item, radius item + 14; the cover at 100 % (others 80 %) | arrives with the D-pad; fades in 90 ms | first tap focuses |
| **Focused** (row) | s4 surface + 6 dp accent bar or 4 dp ring (engine: `pick: outline`) | ↑↓ | first tap focuses (one-tap acting: E3) |
| **Pressed** | scale 0.97, surface one step lighter, 90 ms | A down | finger down |
| **Disabled** | 38 % opacity, **still focusable**, the top screen says why | skipped by nothing | tap shows why |
| **Loading** | content replaced by s1 with a 6 dp progress bar along the foot | — | — |
| **Error** | critical-colour 2 dp edge + icon, the reason on the top screen, "A Retry" | — | — |
| **Idle** (20 s) | ring at 40 %, focused cover at 50 % | any input restores | any touch restores |

On light: accent ring plus a 2 dp ink keyline inside it.

### 4.7 Iconography and button glyphs

- **Button glyphs are the pad's own shapes**: A B X Y round (56 dp in hints), L R shoulder tabs (1.4:1, rounded top),
  Start / Select / Home capsules with the word. The letter art is Thor OLED's 5x7 pixel letters (`thor-oled/key-*.png`,
  tinted). Default fill ink and letter `#121214` (17:1); the primary action's glyph is the accent with onAccent. No
  "F" on the Thor (P-14): the Thor's glyph set has Home.
- Line icons: Thor OLED's `ui/<name>-32/-88.png` set (tinted). Peel adds `peel/search-64.png` and `peel/grid-64.png`.
- System icons: the systems' pixel art, scaled in whole multiples (`pixelContain`).
- Favourite is always a heart (P-21: today a star on the tab).

---

## 5. Components

Sizes in dp. "Thor B" is the Thor's bottom (1240 wide), "4:3" both RG DS sizes (1440 wide).

### 5.1 Game tile / cover grid
**Purpose:** pick a game by its art. **Anatomy:** a 340 cell; the art box in the cover's aspect, standing on the
floor; 16 radius; 2 dp hairline; a favourite badge (48 circle, 70 % black, pink heart) at the top right; the ring.
**No art → cartridge:** the system's colour mixed into s1 at the top fading to black, a 10 dp label slot, the
system's pixel icon, and the title in pixel-medium 36 (two lines). **States:** focused (ring, 100 %), unfocused (80 %),
idle (50 %), downloading (6 dp bar at the foot: E5), missing (38 % with a "!" badge). **Pad:** ←→ one, ↑↓ a row (3),
A play, X options, Y favourite (today) / search (E2). **Touch:** tap focuses, tap again plays; a drag scrolls (E3).
**Sizes:** Thor B: 3 x 340 (1084 wide). 4:3: 3 x 340, centred. **Do:** keep the art's aspect, keep names off unfocused
tiles (the band under the grid names the focused one). **Don't:** crop a tall box to a square, or put text on top of
art.

### 5.2 List row
**Anatomy:** a 112 dp row (today the engine's 96, E3), s1 with a hairline, a 72 icon tile, the label (control 34,
ink), the value right-aligned (ink2), and a chevron › for pages. **States:** focused (s4 + ring), pressed, disabled,
destructive (critical label, opens a confirm). **Pad:** ↑↓, ←→ change, A change / open. **Touch:** one tap acts for
non-destructive rows (E3).

### 5.3 Section header
Pixel-medium 52 on the bottom ("Systems"), with a counter (meta 32, ink3, right-aligned: "3 / 12"). On the top
screen: an eyebrow (caption 30, caps, +2 tracking, ink3) over a display title.

### 5.4 Tab bar
**Anatomy:** 112 tall: L glyph (64), five visible tabs centred on the current one, R glyph, a 2 dp hairline under
them. Tab labels are pixel-medium 40. The current one is ink with a 56 x 6 accent bar; the others are ink3 (not colour
alone: weight, bar). **Pad:** L / R. **Touch:** the L / R glyphs (112 hit) and the tabs. **Thor B / 4:3:** the same
with tab width (DW - 304) / 5.

### 5.5 Button hint bar
**Anatomy:** capsules 80 tall in a 112 hit box: a 6 lead-in, the glyph (56), the verb (control 34) or a 32 icon, and a
14 tail; s1 fill, 2 dp hairline, 12 gap. Least important on the left, the primary action (accent glyph) at the right
edge. **States:** pressed (s2), disabled (hidden: a hint is shown only if it works). **Sizes:** up to five on Thor B
(two glyph-only); the RG DS has 1440 dp and shows labels on all.

### 5.6 Toggle
A 88 x 48 track, s3 off / accent on, a 40 knob (ink off, onAccent on), and the word "On" / "Off" beside it (not colour
alone). A or a tap flips it.

### 5.7 Slider
A 12 dp track (s3) with the accent fill and a 32 knob when focused. The value is in pixel-medium on the right. ←→
steps 5 % (L2/R2 25 %). A touch drag sets it directly. The quick menu's sliders are 80 tall (engine today: ✓).

### 5.8 Choice list
A bottom sheet of radio rows (112). The current one carries a ✓ and the accent bar, and the focused choice's help is
on the top screen. A sets and closes, B closes unchanged, ←→ on the row still cycles in place (E7).

### 5.9 Sheet / quick menu
Rises from the bottom screen's foot in 240 ms over a 70 % black scrim. A 24 radius top, s1, a drag handle (64 x 6,
ink3). Its title is pixel-medium 52. **Quick menu** (Start in the menu, Home tap in a game): the time and battery,
three 80 dp sliders (top, bottom, volume), then tiles three to a row (Wi-Fi, Performance, Fan, Lights, Settings, Sleep)
and in a game **Resume / Save state / Load state / Quit** (Quit opens a confirm). B or Home closes it.

### 5.10 Dialog
Centred on the bottom screen, 960 wide, s2, 24 radius. Title pixel-medium 48, one sentence of body, two buttons:
B Cancel on the left, A <Verb> on the right (critical fill for destructive). **Focus starts on Cancel** for destructive
actions (E9). The top screen repeats what will happen, in full.

### 5.11 Toast
A 96 tall capsule centred over the foot of the top screen: s2, a semantic 12 dot, one line (control 34). It slides 16
dp and fades in 160 ms, holds 2.4 s, fades out 200 ms, and never takes focus. An actionable toast offers "X Details".

### 5.12 Progress (Steam download)
**Anatomy:** title (control 34), a 12 dp bar (s3 track, accent fill), "37 % · 1.2 of 3.4 GB · 2 min left" (meta 32,
ink2), and Stop as its own row. **States:** queued (striped s3), running, paused, **failed** (critical bar, the reason,
"A Retry", "X Log"), done (good, "A Play"). The library tile mirrors it as a 6 dp bar. **AUX-04:** "0 %" with no
movement for 20 s and no process becomes *failed* with the reason (E5). The engine shows "Stop the download 37 %"
today (`thor-pc-dl-v3.png`).

### 5.13 On-screen keyboard
The keys as s2 tiles (88 high on Thor B, 8 gap), the focused key ringed, A types, B deletes, X shift, Y space,
L symbols, Start done. Fields that hold a password are masked with "X Show" (P-19). The top screen shows the field
large, what it is for, and the network or account name in full.

### 5.14 Empty and error states
**Empty:** a pixel-medium 56 sentence that names the place ("No games here yet"), one line saying why and what to do
in the place's own words (E6: one text per collection), and the primary action as a hint ("Y Search", "Start
Settings"). The top screen keeps the system's art. **Error:** the critical dot, what failed and what the user can do,
and "A Retry"; the reason itself goes under "X Details", never as a raw log line.

---

## 6. Key screens

All real renders at the Thor's sizes and 1024x768 (`screens/INDEX.md`). The 640x480 RG DS draws the same layout,
since the dp grid scales.

| Screen | Thor | RG DS Plus | Notes |
|---|---|---|---|
| Home / library | `thor-home-v4` (systems home), `thor-lib-v4`, `thor-favs-v4` | `rgds-home-v4`, `rgds-lib-v4` | v4: systems home on every board (Peel `"home": null`); hero top, 4 x 3 grid + dock bottom |
| Game, no media | `thor-noart-v4` | `rgds-noart-v4` | generated backdrop + cartridge |
| Game detail | `thor-libdetail-v3` (with a screenshot under a scrim) | `rgds-libdetail-v3` | top: cover in its aspect, title in pixel, three stats, achievements bar, "A Play" cue |
| Launch | `thor-launch-v3` | | "Starting…" bar; the bottom fades to black |
| In-game quick menu | `thor-quick-v3` | | engine board in Peel's colours; target content §5.9 |
| Settings | `thor-settings-v4` (E4 patch), `thor-settings-v4-stock-engine`, target `thor-settings-top-v3-mockup` | `rgds-settings-v4` | the board of values is in the E4 patch; live previews to do |
| Wi-Fi | `thor-wifi-v3` | `rgds-wifi-v2` | Connections group |
| First boot | `thor-setup-v3`, `thor-setup-steam-v2` | `rgds-setup-v2` | engine-drawn slides in Peel's palette |
| Steam / PC | `thor-pc-v3`, `thor-pc-dl-v3` | `rgds-pc-v2` | progress target §5.12 |
| Light | | `rgds-lib-light-v4`, `rgds-home-light-v4` | peel-light |
| Before | `*-before.png` | `rgds-*-before.png` | Thor OLED on the Thor, Dark on the RG DS Plus |

**Store.** The Store is a separate program (`rocknixds-store-ui`, UX-MAP 1.9) that banana-ui can't theme. The system
asks it for the same tokens: true black, a 3-column cover grid of app icons with the ring, the hint bar (A Install /
Open, X Details, Y Search, B Back), and the top screen showing the app's screenshots, description, size and an
install progress bar (§5.12). Until it reads `tokens.json`, it stays as it is. That is listed as a follow-up for its
owner, not for banana-ui.

---

## 7. Performance (measured)

`bench 120 10 right` (120 frames at 60 Hz, a move every 10th) on the Thor's sizes, the tabs home, a shared x86 host,
same session for both themes:

| Theme | Avg | p95 | Worst | Frames > 16.7 ms | Pixels redrawn |
|---|---|---|---|---|---|
| Thor OLED | 1.66-1.85 ms | 8.4-10.7 ms | 22 ms | 1 | 7.4 % |
| Peel v2 (120 ms top crossfade) | 3.08-3.24 ms | 11.9-13.2 ms | 28 ms | 2-5 | 14.1 % |
| **Peel v3 (instant top swap)** | **1.40-1.70 ms** | **7.4-9.5 ms** | 16-21 ms | 0-3 | **7.5 %** |
| Peel v3, RG DS Plus 1024x768 | 0.89 ms | 3.3 ms | 9 ms | 0 | 7.6 % |

Idle: 0.43 ms and 0 % redrawn (no frames at rest). The UX map's 10.9 ms average for Thor OLED came from its own run
on a busier host, so compare rows within this table. The worst frames are the move frame itself: a full redraw of the
1920x1080 top (new cover, blurred light, text). The remaining lever is the blurred backdrop, which is decoded off the
main thread (the worker's 220 ms) but composited at full size. On the Thor's A510 cores, add the PanelFit blit
(UX-MAP 7.2).

### v4 (full-bleed hero, 4 x 3 grid, dock)

Same bench and host, Peel v4 vs Thor OLED (tabs home) in the same session:

| | Avg | p95 | Worst | > 16.7 ms | Redrawn |
|---|---|---|---|---|---|
| Thor OLED, tabs home | 1.31 ms | 6.4 ms | 16.6 ms | 0 | 7.4 % |
| Peel v4 first cut, home | 4.41-4.68 ms | 39-44 ms | 94-96 ms | 7 | 8.3 % |
| **Peel v4, home** | **2.27-2.31 ms** | **10.7-11.3 ms** | 76-85 ms | 1 | 8.3 % |
| **Peel v4, library** | **2.27-2.42 ms** | **13.2-14.0 ms** | 94-101 ms | 2 | 5.7 % |

What the A/B runs found (`bench` on variants of the theme): a full-screen gradient whose colours follow the system is
remade on every move (home 4.4 → 1.9 ms without it). It became a solid tint under one fixed gradient, which is made
once. The tinted pattern and the cover's blurred shadow cost about 1 ms each: the pattern is now untinted (cached
once) and the shadow a hard 16 dp offset. The one long frame per run is the first frame after the full-screen
softened cover arrives from the picture worker. ENGINE-CHANGES E18 asks for those backdrops to be made at quarter
size and drawn scaled (they are blurred anyway). Peel v4 averages under a third of the 8 ms target; its p95 is about
2x Thor OLED's.

## 8. OLED burn-in policy (measured)

1. **No static white.** Text tops out at ink `#ececE8`, the status line uses chrome `#a3a39e`, and capsules are s1.
2. **Drift.** The status line moves 0-6 dp right and 0-3 dp down with the minute, at no frame cost (from `clock`;
   the menu already redraws at each minute, main.cpp:4322).
3. **Idle dim (top and bottom).** After 20 s with no selection or view change: the top screen's content goes to
   50 % and drifts 2 dp a minute (up to ±6 dp x, ±4 dp y); the focused cover and the ring dim; the bottom content
   goes to 70 % and covers to 40-50 %. Any move restores it in the same frame. Today it engages at the first minute
   tick after 20 s; E10 makes it exactly 20 s with a 2 s fade.
4. **Screensaver** after 60 s (Thor default; Thor OLED's moving logos, inherited). PERF-01 asks for a cheaper saver
   (E10).
5. **Launch:** the bottom screen fades to black.

Measured with two shots a minute apart (`thor-burnin-v3.png`). "Static bright" = pixels above 40 % luminance in both
shots; "static load" = mean luminance of the darker of the two (a proxy for wear per hour):

| Screen | Before (v2, no idle policy) | After (v3, idle) |
|---|---|---|
| Thor top: static bright | 11.1 % | **0.65 %** |
| Thor top: static load | 10.4 % | **5.0 %** |
| Thor bottom: static bright | 12.5 % | **2.6 %** |
| Thor bottom: static load | 13.1 % | **6.1 %** |

**v4** (full-bleed hero with a screenshot, same method; `burn5` shots):

| Screen | v4 active | v4 after 20 s idle |
|---|---|---|
| Thor top: static bright | 10.5 % | **1.7 %** |
| Thor top: static load | 15.9 % | **9.4 %** |
| Thor bottom: static bright | 12.3 % | **2.3 %** |
| Thor bottom: static load | 12.1 % | **6.2 %** |

Full-bleed media raises the top screen's load: 9.4 % idle against v3's 5.0 %. The idle dim is the mitigation.
Recommended with E10: dim media to 35 % (not 50 %) when idle, and let the screensaver take over after 60 s as it
does now.

The idle policy halves the wear rate of whatever stays on screen, and the drift spreads its edges. The remaining lit
pixels on the bottom are the dimmed covers and the focus ring, which move with the selection.

![Burn-in before and after](screens/thor-burnin-v3.png)

## 9. Inspiration: Android launchers on the Thor

Sources: Retro Game Corps' dual-screen guide, Gardiner Bryant's Thor Lite piece, Galaxus/Digitec's review, and iiSU's
Patreon progress notes (fetched November 2026). The rest is from general knowledge of these apps; owners' opinions
were not surveyed first-hand (Reddit was not reachable from the search). **Nothing is copied**: no layouts, assets,
branding or theme files.

| Launcher | Two screens | What owners like | What they complain about |
|---|---|---|---|
| **Cocoon** | built for it: 3DS-like, a "Now Playing" screen, the lower screen as a trackpad | cohesive look, made by UI/UX and audio designers, fast on low-end hardware | beta; AYN firmware quirks it has to work around |
| **iiSU** | "DS mode": browsing on the bottom, artwork on the top; one button moves the UI to the big screen | XMB-like home, dual-screen first | alpha; keeping focus consistent across two Android displays is hard (its developer) |
| **ES-DE** | single-screen; a companion app gives a "rudimentary" second screen | stable for years, scraping, huge theme ecosystem, video snaps after a pause | the second screen is an afterthought |
| **Daijishō** | single screen | clean, quick to get into a game, platform wallpapers | not made for two screens |
| **Beacon** | one screen at a time | simple, SteamGridDB art | no dual-screen use |
| **Console Launcher** | dual-screen in beta | "a really clean navigation experience", game icons as home focus | early dual-screen |
| **Pegasus** | via themes | fully themeable (QML) | setup effort |
| **AYN Odin launcher** | stock | ships with the device | generic; owners replace it |

**What we adopt and why:**
1. **Artwork top, browsing bottom** (iiSU, Cocoon). This is already the BananaOS rule, and owners choose the
   launchers that commit to it. Peel commits fully: no browsing UI on the top screen at all.
2. **A "Now Playing" / Continue moment** (Cocoon, Console Launcher). Hence the Home tab with Continue first (E6), and
   on the RG DS the Continue card on the system hero.
3. **Media after a pause, not instantly** (ES-DE's video snaps). The screenshot shows at once under a scrim; video
   (E8) would start after 900 ms of rest, muted.
4. **Category switching on shoulder buttons** (XMB-like). L/R tabs with the strip centred on the current one.
5. **Focus never lost between screens** (the iiSU / Cocoon pain point). Only the bottom screen ever holds focus; the
   top screen is never focusable.
6. **Clean over clever** (Daijishō, Console Launcher praise). One accent, no glow, no gradients, instant detail swap.

**What we avoid:** ES-DE's second-screen afterthought, Beacon's one-screen-at-a-time, and alpha-grade stability. A
launcher on Android fights the OS for two displays; banana-ui owns both panels, which is the advantage to keep.

Sources: [Retro Game Corps dual-screen guide](https://retrogamecorps.com/2025/10/27/dual-screen-android-handheld-guide/),
[Gardiner Bryant: The AYN Thor Lite revisited](https://gardinerbryant.com/the-ayn-thor-lite-revisited/),
[Galaxus: AYN Thor review](https://www.galaxus.ch/en/page/ayn-thor-im-test-zwei-displays-unendliche-moeglichkeiten-41611),
[iiSU progress (Patreon)](https://www.patreon.com/posts/iisu-progress-ui-144170369),
[SteamDeckHQ on iiSU](https://steamdeckhq.com/?p=41962).

---

## 10. Review findings and UX-MAP problems: where each is handled

| Finding | Where |
|---|---|
| SETX-01 / P-1 (PC page taps hit hidden rows) | E1, tested patch |
| P-2 / T-4 (Home tap / hold shown backwards) | E2.1 (strings) |
| P-3 (no exit / no Settings hint on the Thor's home) | Peel: Start capsule ✓; E2.2 B, E6 Home tab |
| P-5 / PERF-01 (screensaver drain) | E10.3 |
| P-6 / AUX-04 (Steam 0 %) | §5.12, E5 |
| P-8 / P-9 (4:3 pages on the Thor) | E12 |
| P-10 / CORE-05 (small targets, two-tap, multitouch) | §4.3, E3 |
| P-11 (top screen empty in Settings) | E4, mockup |
| P-12 (button meanings) | §3, E2 |
| P-13 (wrong empty text) | E6.3 |
| P-18 / P-19 (A-again confirms; clear password) | §5.10, §5.13, E9 |
| P-20 (scroll cost) | §7: Peel ≤ Thor OLED |
| P-21 (star vs heart) | §4.7 |
| A-1 (contrast) | §4.1: every pair ≥ 4.5:1; light ring keyline |
| A-2 (colour-only states) | §4.6, §5.4 |
| A-4 (no reduced motion / text size) | `motion` honoured by Peel; E11 |
| T-1 (burn-in) | §8 |
| P-4 (mixed-language sentences) | Peel's own words are few ("Play", "Plays", "Last played", "Starting…"); E-tasks require whole-string fallback |

## 11. For theme authors

- Start from `peel.json` with `"extends": "peel"`. Change `vars` (`bg`, `s1`-`s4`, `ink*`, `cap`, `capInk`, `chrome`)
  and `colors` (the engine's pages), as `peel-light.json` does in 40 lines.
- Write every measure as `"=N * p"` in dp and read `DW`, `wide` and `narrow` to reflow.
- Keep the hint bar truthful: a capsule only for a button that does something here, with `onTap` set to that button.
- Don't read `time`. Read `motion` and the `idle`/`dimK`/`idx`/`idy` vars to keep the burn-in policy.
- Validate with `python3 -I tools/theme-studio/tests/schema.test.py` and render with the headless commands in
  THEMES.md.
