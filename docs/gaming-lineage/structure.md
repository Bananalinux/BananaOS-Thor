# HypnOS structure: the map of the OS, how to move through it, and what is missing

This is the information architecture of HypnOS on the AYN Thor: every place a player can be, what they can do
there, how the buttons take them from one place to the next, what a usability review of the launcher and the
Thor menu found, and what should be built next.

**Nothing here has run on a Thor.** The review was made from the code, the other documents in this folder and
host renders of the real drawing code (`android/launcher/tests/preview.sh`, `android/thormenu/tests/build.sh`).
Where a point depends on the device, it says so.

![The map of the OS](img/hypnos-structure-map.png)

![The navigation model](img/hypnos-structure-nav.png)

Both pictures are drawn by `img/make-structure.py` from lists at its head. Change the lists when this document
changes.

## Contents

1. [The device, in one paragraph](#1-the-device-in-one-paragraph)
2. [The map](#2-the-map)
3. [The navigation model](#3-the-navigation-model)
4. [Usability review](#4-usability-review)
5. [What changed with this document](#5-what-changed-with-this-document)
6. [Roadmap](#6-roadmap)

## 1. The device, in one paragraph

Two screens in a clamshell: the top one (1920x1080) is where games play, the bottom one (1240x1080) has touch.
A full gamepad (d-pad, A B X Y, L1 R1, L2 R2, two sticks, Start, Select), a Home button on the pad, the Thor
button under the bottom screen, volume keys, a power key, a lid, and video out to a TV. Most players hold it by
the pad and do not touch the screen, so every place must be reachable and readable with the pad alone.

## 2. The map

State: **exists** (in the build), **partial** (there, but with a gap named in the row), **missing** (not there).
"Needed" in the missing rows is this review's judgement, argued in the roadmap.

### 2.1 Boot and first run

| Place or action | State | Where |
|---|---|---|
| Boot animation, then Home; no launcher chooser, no lock screen | exists | `android/homeboot/`, `home-boot.md` |
| The launcher's entrance after the boot animation | exists | `android/launcher/.../Entrance.java`, `HomeActivity.afterBootAnimation` |
| First run (language, Wi-Fi, time zone, games storage, "You're set") | exists, not run on a device | `FirstRunActivity` in the launcher, after Home is up, once (`firstrun.md`); its last page links to the button guide (R5) when one answers |
| All-files access prompt | exists | `HomeActivity.askFilesAccess` (a sideloaded copy only; the ROM grants it) |
| Emulators installed at first boot | partial | `android/gaming/setup` keeps a status per package and broadcasts it; nothing on screen reads it |
| Welcome: what the buttons do, where games go | missing | |

### 2.2 Home, top screen (games)

| Place or action | State | Where |
|---|---|---|
| Bar: the HypnOS mark, the tab strip, the short date and time, Wi-Fi, battery, the player's avatar | exists (the avatar: the device user's initial, or `player` from `settings.conf`; no name: the HypnOS glyph) | `TopView.drawBar`, `Status.java`, `HomeActivity.player` |
| Tabs: Jump back in, Favourites, Recently added (for a week after something new came), one per system that has games, the dock; L1 and R1 | exists (new) | `TopView.setData`, `Systems.java`, `GamePage.arrived` |
| The scene: the focused game's screenshot (else its cover) behind everything | exists (new) | `TopView.onDraw`, `Art.backdrop` |
| Hero: the system, the focused name, what A does, place in the row, play time | exists | `TopView.drawHero` |
| The row: the tab's games as box art, the focused tile much bigger | exists (new) | `TopView.drawRow` |
| Jump back in: the ten games played last | exists | `HomeActivity.fill`, `Library.recent` |
| Favourites: Y on a game; a tab of their own | exists (new) | `HomeActivity.favourites`, preference `favourites` |
| Game page (X): the screenshot behind, the cover, name, system, play time, last played; pills Play, Favourite, Performance, Emulator, Hide; B back to the row | exists (new, R4) | `TopView.drawPage`, `GamePage.java` |
| Options (START): Rescan games, Game backdrops, Show hidden games (while some are), Android settings | exists (new) | `HomeActivity.options` |
| A failed start: an error chip in the hero for 5 s, "A Set up" where a store has the emulator | exists (new, R1) | `TopView.failed`, `Games.chip`, `Games.setup` |
| Dock of up to six pinned apps: the last tab | exists | `TopView.setData`, `HomeActivity.DEFAULT_DOCK` |
| Button hints: A, X Details, Y Favourite, START Options, SELECT Apps, L1 R1 System; on a long row L2 R2 Page and Up Down Letter, when they fit | exists (new) | `TopView.hints`, `TopView.drawFoot` |
| No games yet | exists | `TopView.drawEmpty` says where games go, the games folder really used and "A Rescan" (`Core.reload`, `Core.romsLabel`) |
| Recently added | exists (new, R4) | `Library.newest`, `GamePage.arrived` |
| Collections | missing | |

### 2.3 Home, bottom screen (apps)

| Place or action | State | Where |
|---|---|---|
| Tabs Apps and Running, changed with L1 and R1 | exists | `BottomView.drawTabs` |
| Apps: alphabetical grid, search (Y), pin to the dock (X or a long press); L2 and R2 a screenful | exists (L2 R2: new, R6) | `BottomView.drawApps`, `BottomActivity.listener` |
| Search: games and apps together, games first; A on a game starts it on the top screen | exists (new, R4) | `BottomView.filter`, `BottomActivity.games` |
| Running: "Now playing" as one large card, the rest under "Also running"; A resumes, X closes; START or the pill closes all | exists | `BottomView.drawRunning`, `Switcher.java`, `Games.playing` |
| Select: the pad goes to the other screen | exists (new, not seen on a Thor) | `Keys.select` |
| Foot line of button hints on both tabs | exists (new) | `BottomView.hints` |
| On a TV: the games layout instead | exists | `BottomActivity.isTv` |
| HypnOS settings hub | exists (new, not seen on a Thor) | `android/thormenu/.../HubActivity.java`, `settings.md`. Opened from START on the top screen and from the Thor menu; the tile in the Apps grid is not done |
| App info and uninstall from the grid | missing | only through Android's Settings > Apps |
| Notifications and downloads list | missing | |

### 2.4 Starting and playing a game

| Place or action | State | Where |
|---|---|---|
| A game starts from the launch table on the screen it was picked from | exists | `LaunchTable.java`, `Games.launch`, `android/system/launch.conf` |
| Loading indicator on the card until the launcher is hidden | exists | `TopView.launching` |
| A game still running is resumed, not started again | exists | `Games.launch` |
| Home button: Home; again from Home: back to the game. Hold: the app before | exists | `home-boot.md` "The Home button", `HomeButton.java` |
| Per-game profile while the game is in front: performance, GPU boost, fan, refresh rate, Do Not Disturb | exists | `android/gaming/profiles`, `gaming.md` |
| Play time and last played | exists | `playstats.tsv`, `Games.launcherBack` |
| A start that fails | partial | the indicator goes away and nothing is said (`HomeActivity.listener.open`: `v.loaded(true)`); a missing emulator looks like a dead button |
| Save states, fast forward, the emulator's menu | partial | each emulator's own, on its own buttons; the OS adds nothing |
| Performance overlay in the game (FPS, temperature, battery) | exists, not run on a device | the Quick tab's "In-game display": Off, Battery and time, Full (`hud.md`); the frame rate is unverified on a Thor and hidden where it gives nothing |
| Achievements and accounts | missing | the emulators' own, where they have them |

### 2.5 The Thor menu

Opened with the Thor button over anything, on the bottom screen (the top one when the bottom is off, the TV when
docked). `android/thormenu/`, `thormenu.md`.

| Place or action | State | Where |
|---|---|---|
| Thor: open and close. Hold 2 s: bottom screen off or on. Screen off: wake | exists | `ThorKey.java`, `KeyHandler.java` |
| **Quick** tab: Performance, Top and Bottom screen brightness, Fan, Volume, Screens, Screen recording | exists (reordered) | `Menu.buildRows` |
| **Apps** tab: running apps and which screen each is on; switch; Close all other apps | exists | `Menu.loadTasks`, `Tasks.java` |
| **Device** tab, in groups: Controller, Display, Power, Connections, System | exists (regrouped) | `Menu.buildRows`, `Row.section` |
| Bar: B Resume, Home, Y Screenshot, X Close game | exists (shortcuts new) | `MenuView.FOOTER`, `FOOTER_KEY` |
| Foot line: what the focused row is, and what the pad does to it | exists (new) | `Row.help`, `MenuView` |
| All settings: Android's Settings on the menu's screen | exists (new) | `Menu.action`, key `settings` |
| Statistics: CPU, temperature, GPU, memory, fan, watts, battery | partial | no FPS in the menu's header; the in-game strip has it (`hud.md`) |
| Per-game profile editing | partial | only the Performance row edits the game in front; fan, refresh rate and DND of a profile are file-only (`game-profiles.conf`) |
| Screen recording | partial | video without sound (`thormenu.md`, "Screen recording") |
| Button remap, dead zones, stick curve, back buttons, mouse mode | exists (new): "More controller settings" opens HypnOS settings' Controller page | `HubModel.controller`, `Remap.java`, `settings.md` |
| Fan curve editor; stick light colour and effect | missing (the daemon has them) | `FAN CURVE`, `LEDS COLOR`, `LEDS EFFECT` |
| Quick Settings tile for the performance mode | exists | `PerfTile.java` |

### 2.6 Settings, storage, system

| Place or action | State | Where |
|---|---|---|
| Android's Settings: network, Bluetooth, display, sound, storage, battery, apps, accessibility, system | exists | the base system. The pages that matter here: Network (Wi-Fi), Connected devices (pads, headphones), Display (font size, dark theme is fixed by the launcher), Storage (the card), Battery (charging limit), System > Buttons (Home hold), Languages |
| The device's own pages: stick calibration, lights | exists, with a trap | the calibration wizard is the only one; its pad and light pages write the same nodes as hypnos-hwd, which writes its own values back (`parity.md`, "One writer") |
| HypnOS's own options in one place | exists (new): HypnOS settings | `settings.md`. It holds what has a backend (the library, the emulators shown, the controller, the navigation bar, updates, about); the tabs' order, hidden systems and the emulator choice still have none |
| Updates | partial | the updater is in the image only when `HYPNOS_OTA_URI` is set at build (`strip.md`); there is no entry to it outside Android's Settings |
| Installing apps and emulators | partial | by edition: a store in the full one, optional in the lite one; emulators by `HYPNOS_EMULATORS` at build (`gaming.md`). No guided path on the device |
| SD card and games folders | partial | Files and Android's Storage page; formatting a card is in the first-run helper only; no "where do games go" page |
| Dual-screen modes: both, top only, bottom only | exists | the Thor menu's Screens row; Thor held |
| Docked: the games on the TV, the panels dark | exists (not seen on a TV) | `Dock.java`, `parity.md` "Dock" |
| Sleep by the power key or the lid; waking returns to the game | exists | `home-boot.md`, "No lock screen" |
| Power menu (power off, restart) | partial | `home-boot.md` leaves `config_longPressOnPowerBehavior` at the base's default, which is not the power menu on every base version; check on the device and set it to the power menu |
| Screenshots | exists | Y in the Thor menu; the base's screenshot key |
| Notifications; Do Not Disturb | partial | DND is switched by a game's profile; reading a notification needs a swipe on a hidden bar |
| Charging: bypass, limit | exists, with a trap | Charge bypass in the Thor menu and the base's charging limit write the same node (`PROTOCOL.md`, `BYPASS`): use one |
| Accessibility | partial | both apps scale text with the system font size and follow the animation scale; no high-contrast option, no larger-focus option, the screen reader gets no labels from the drawn views |
| Help: a button guide | exists (new) | HypnOS settings > Help: the pad drawn with a label per button, three pages (`Guide.java`, `PadArt.java`) |
| Backup of saves and settings | missing | |
| Kids mode, parental limits | missing, not needed now | see the roadmap's last table |

## 3. The navigation model

### 3.1 Two screens, two jobs

- **The top screen is what you play.** Games to pick, then the game. It is driven by the pad and read at arm's
  length: large type, one focus, no small targets.
- **The bottom screen is what you manage.** Apps, running tasks, the Thor menu, settings, the keyboard. It has
  touch, so anything with text entry or many small choices opens there.
- **On a TV** the top screen's layout moves to the TV and the menu opens there. The rules below do not change.
- **One place for each thing.** A setting that changes during play lives in the Thor menu's Quick tab. A setting
  made once lives in its Device tab (hardware) or, when the hub exists, in HypnOS settings. Everything else is
  Android's Settings, reached from "All settings". No setting should be in two of them.

### 3.2 The buttons, everywhere

| Button | Rule |
|---|---|
| A | Does the focused thing. What it does is named on screen (Play, Open, Select, On / off) |
| B | Back one level. In the Thor menu: back to the game. At Home's root: nothing (Home has nowhere to go back to) |
| X | The focused thing's second action: a game's details, close a task, pin an app. In the Thor menu: Close game, asked once |
| Y | Mark or find: a game as a favourite; search apps. In the Thor menu: screenshot |
| L1, R1 | The tabs of where you are: the top screen's (Jump back in, Favourites, the systems, the dock), the bottom screen's and the Thor menu's |
| L2, R2 | A page at a time: on the top screen a screenful along the row, in the bottom screen's Apps grid a screenful down or up (done). Proposed: the next group of the Device tab |
| Left, right on a row | Change its value. Up and down never change a value |
| Select | On Home: the pad goes to the other screen |
| Start | On the top screen: the options (rescan, backdrops, Android settings). On the Running tab: close all. The OS never takes Start or Select inside a game |
| Home | Home from anywhere; pressed again there, back to the game. Hold: the app before |
| Thor | The quick menu over anything; again: close it. Hold 2 s: the bottom screen off or on; docked: back to both screens |
| Power, lid | Tap or close: sleep. Waking returns to the same game. Hold: the power menu |

X and Y in the Thor menu are shortcuts to the bar and are printed on its buttons; everywhere else they act on the
focused item and are printed at the foot. A button that does something is always drawn where it acts.

### 3.3 Depth, and no dead ends

- A game is one press from Home (A on Jump back in's first card).
- A quick setting is two presses from a game: Thor, then left or right on its row (Performance), or Thor, down,
  left or right (brightness).
- Any other setting is at most three levels down: Thor, the Device tab, the row; or Home, the hub, the page.
- B, the Thor button and the Home button each lead out of every place. The Thor menu's last row leads on to
  Android's Settings, so nothing the menu lacks is unreachable from it.
- Focus is always visible: a primary ring, a 1.06 scale and a shape change (`launcher.md`, `thormenu.md`). The
  look and the motion stay as they are: Material 3 Expressive, the HypnOS violet, springs and shape morphing.
  Nothing in this model needs a new visual idea.

### 3.4 Presses to the common tasks

| Task | Before | Now |
|---|---|---|
| Resume the last game from Home | A (1) | A (1) |
| Back from Home to the running game | Home (1) | Home (1) |
| Performance mode, in a game | Thor, L1, right (3) | Thor, right (2) |
| Top screen brightness | Thor, down, right (3) | Thor, down, right (3) |
| Fan | Thor, L1, down, right (4) | Thor, down x3, right (5) |
| Screenshot | Thor, down x5, right x2, A (9) | Thor, Y (2) |
| Close the game | Thor, down x5, right x3, A, A (11) | Thor, X, X (3) |
| Wi-Fi on or off | Thor, L1, down x11, A (14) | Thor, L1, up x6, A (9) |
| From the games to the apps grid, pad only | not possible | Select (1) |

The fan is one press further than before: it gave its place to the brightnesses, which are changed more often.
Wi-Fi is still far; L2 and R2 stepping through the groups would make it Thor, L1, R2 x3, A (roadmap, R6).

## 4. Usability review

Severity: **critical** (a player is stuck or loses something), **high** (a common task is hard or hidden),
**medium**, **low**. "Fixed" means changed in the code with this document; the rest are recommendations.

### 4.1 Thor menu

| Id | Severity | Finding | Fix or recommendation |
|---|---|---|---|
| T1 | critical | "Ban on use" was the third choice of the "Handle style" row. Choices wrap and apply at once, so one press left from the first layout turned the whole pad off, and only a touch could undo it | **Fixed.** The row holds the two layouts; the lock is its own switch, "Lock controller", whose help says how to undo it |
| T2 | high | Closing a game took 11 presses, a screenshot 9: the bar was only reachable by walking down past every row | **Fixed.** X and Y from anywhere; up from the first row reaches the bar |
| T3 | high | No button was named anywhere in the menu: not L1 and R1 for the tabs, not that left and right change a row, not B | **Fixed.** Badges beside the tabs and in the bar's buttons, and the foot line |
| T4 | high | Labels were the stock firmware's translations: "Handle style", "Ban on use", "Direct power supply", "Auto-lock (controller screen)", "Dual-screen display", performance "Standard, Medium, High" (Medium above Standard), fan "Smart, Sports" | **Fixed.** See section 5 |
| T5 | high | The performance mode, the thing most changed in play, was on the third tab under 15 other rows in no order | **Fixed.** It is the first row of the first tab; the third tab is grouped under headings |
| T6 | high | Close game's question ("Press Close game again to close ...") was written in the header's title, far from the button and cut off at the right edge; it never went away | **Fixed.** The button itself says "Press again" in the error color for 3 s |
| T7 | medium | Opened from Home, the menu still offered "Return to game" and "Close game", which did nothing | **Fixed.** "Close menu", Close game dimmed, the title says "No game running" |
| T8 | medium | A game with a profile showed its package name beside "Performance mode" | **Fixed.** "this game only" |
| T9 | medium | The menu was a dead end: no way on to language, accounts, storage or anything else it does not hold | **Fixed.** "All settings" |
| T10 | low | The statistics ended in a bare "82%" | **Fixed.** "Battery 82%" |
| T11 | medium | A row whose backend is absent shows a dash and is dimmed, with no reason given | Recommended: the foot line says why ("Needs the hardware service", "No TV connected") |
| T12 | medium | The Apps tab's rows have no close action on a single app; only "Close all other apps" | Recommended: X on a focused app row closes it (then X must not mean Close game on that tab, or the row needs its own key) |
| T13 | medium | The Device tab is 16 rows; its last group is 9 presses away | Recommended: L2 and R2 step through the groups (R6) |
| T14 | low | The tab names in the code are still `TAB_MODE`, `TAB_TASK`, `TAB_SETTINGS` | Left as they are on purpose (another change is in flight in the same files); rename later |
| T15 | medium | Not checked on a Thor: the bottom panel's real density. Six Quick rows fit at density 2 with 2 dp to spare; at a higher density the sixth row is cut and scrolls | Check `wm density` for the bottom display; if needed drop the row height from 52 to 48 dp |

### 4.2 Launcher

| Id | Severity | Finding | Fix or recommendation |
|---|---|---|---|
| L1 | critical | The pad could not cross from one screen to the other. The pad acts on the screen last touched, so a player who does not touch had no apps grid, no search and no running tasks; and which screen has the pad after a boot is not decided anywhere | **Fixed in part.** Select hops between the screens (`Keys.select`). Still to do on a device: make sure the top screen has the focus after boot (the bottom activity is started second and may take it) |
| L2 | high | The library is read at the launcher's start and after a game ends, never otherwise. Games copied to the card do not appear, and "No games yet" offers no way forward | **Fixed in part.** START on the top screen, "Rescan games" (also from the empty panel). Still recommended: rescan by itself when Home resumes if the games folder changed, and when a card is mounted |
| L3 | high | Only A was named on the top screen. L1, R1 and the hidden dock had to be found by accident | **Fixed.** A foot line names every button that does something (A, X Details, Y Favourite, START Options, SELECT Apps, L1 R1 System); the dock is a tab like the others |
| L4 | high | Pinning an app (X) was named nowhere; the Running tab said "Go back to it" | **Fixed.** The foot line: A Open, X Pin to dock; A Resume, X Close |
| L5 | high | A game that fails to start (no emulator, no file) says nothing: the indicator goes and the card sits there | **Fixed** (R1): an error chip in the hero for 5 s ("No emulator for Dreamcast"), and "A Set up" opening the emulator's store page where a store has it |
| L6 | medium | The dock's defaults name apps that are not in the image (a camera, a music player), so the default dock is Settings, Files and at most two more | Recommended: defaults that exist: Settings, Files, the browser, the emulator front end, the store when there is one |
| L7 | medium | X toggles the pin and the answer is a toast on the bottom screen; whether an app is pinned is not shown in the grid | Recommended: a small pin mark on pinned icons, and the hint reading "Unpin" on them |
| L8 | medium | Systems are in the systems list's order and a system with 300 games is one long row: 150 presses to its middle | **Fixed in part.** L2 and R2 move a screenful, a held D-pad speeds up (2, then 4 tiles a repeat), and up and down jump a letter in a long row; the bottom screen's search finds games (R4) |
| L9 | medium | The top screen's B does nothing even with a game running behind Home | Recommended: B at Home's root returns to the running game, as the Home button does |
| L10 | low | The code calls the Thor button "Home" in places (`Keys.java`, `HomeButton.java`, hwd's `EVENT home`), while the pad's own Home key is the system's. Two names for two buttons, crossed | Recommended: one name each in the code and the documents: "Home" for the pad's key, "Thor" for the button under the bottom screen |
| L11 | low | The hero's hints are 14 sp on-surface-variant: readable in the render, at the low end for arm's length | Check on the panel; raise to 16 sp if needed |

### 4.3 Across the two

| Id | Severity | Finding | Fix or recommendation |
|---|---|---|---|
| C1 | medium | The Running tab (bottom screen) and the Thor menu's Apps tab are two task switchers with different looks and actions | Keep both (one is Home's, one is over a game), but the same words: "Resume", "Close", "Close all". Words aligned now; the menu still lacks a per-app Close (T12) |
| C2 | medium | X means "close or pin the focused item" on Home and "Close game" in the menu | Accepted, because each is printed where it acts; a destructive X always asks once or is undoable |
| C3 | medium | HypnOS's own options have no home (section 2.6) | The settings hub (R2) |
| C4 | low | The badge styles differ slightly (the launcher's 24 dp, the menu's 20 dp) | Share one size when the two apps next share code |

## 5. What changed with this document

Thor menu (`android/thormenu`):

- Tabs **Quick, Apps, Device** (were Mode, Task, Settings).
- Quick, in order of use: Performance, Top screen brightness, Bottom screen brightness, Fan, Volume, Screens,
  Screen recording. Six fit without scrolling.
- Device under headings: **Controller** (Face buttons, Triggers (L2/R2), Controller plays on, Stick lights,
  Stick light brightness, Vibration, Lock controller), **Display** (Refresh rate (top screen), Force landscape),
  **Power** (Charge bypass, Deep sleep), **Connections** (Wi-Fi, Bluetooth, USB), **System** (Close background
  apps, All settings).
- Words: Performance is Power saving, Balanced, High, Max. Fan is Quiet, Auto, Strong, Max. Screens is Both
  screens, Top screen only, Bottom screen only, TV only (docked). Face buttons is "A at the bottom" or "A on the
  right". The backend words did not change (`Options.java`).
- Buttons: L1 and R1 beside the tabs; B Resume, Y Screenshot, X Close game on the bar and from anywhere; the foot
  line; up and down go round through the bar.
- States: Close game asks on its button; no game behind the menu. Later: a dimmed row says why on a
  second line under its label (T11); X on an app's row of Apps asks once ("Press X again"), with X Close at the foot.

Launcher (`android/launcher`):

- Select hops between the two screens.
- Top screen: the spotlight carousel (`launcher.md`): a tab per system on L1 and R1, one row of box art with the
  focused game much bigger over its own picture, and a foot line: A Resume, X Details, Y Favourite, START Options,
  SELECT Apps, L1 R1 System.
- Bottom screen, Running: the game being played as one large card, the rest as small ones.
- Bottom screen: a foot line on both tabs; the grid ends above it.

Tests: `android/thormenu/tests/build.sh` (161 host checks, 0 bytes allocated per frame over 890 frames, 13 motion
checks) and `android/launcher/tests/run.sh` and `preview.sh` (0 bytes per frame on both views, every contrast
pair 4.5:1 or more, 175 checks of the views driven with the pad) pass.

## 6. Roadmap

In order. "Small" is a day or two in one of the two apps; "medium" a week; "large" more, or more than one part
of the system.

### R1. Tell the player when something does not work (small)

**Done** (host-tested, `launcher.md`): the empty panel's "A Rescan" and games folder; the hero's error chip with
"A Set up" (the emulator's store page; no store, or a cause a store cannot fix: no Set up). Not seen on a device.

L2 and L5 together: rescan the library when it changed and offer "Rescan"; say why a game did not start. Both
are in the launcher, both remove a dead end a new owner meets in the first ten minutes.

- Where: the top screen's empty panel and hero.
- Wireframe, empty: the panel as now, with a filled pill under the two lines, "A Rescan", and a second line,
  "Games folder: SD card/roms" (the folder really used, from `Core.pickStorage`).
- Wireframe, failed start: the hero's chips are replaced for 5 s by one error-colored chip, "No emulator for
  Dreamcast", and the action pill reads "A Set up".

### R2. HypnOS settings: one hub (medium)

**Status: built** (`settings.md`), not seen on a Thor. Left: the tile in the Apps grid, and the rows with no backend
yet (the tabs' order, hidden systems, the emulator choice, what the TV shows).

What it is: the one place for HypnOS's own options, which today are in four places (section 2.6). Not a copy of
Android's Settings and not a copy of the Thor menu's Device tab.

- Where: the bottom screen (touch, and room for lists), opened with Start on Home, from a tile that is always
  first in the Apps grid, and from the Thor menu's System group.
- Pages: **Library** (games folder, rescan, game backdrops on or off, the tabs' order, hidden systems), **Emulators**
  (which one starts each system; installed or not, from the setup status), **Controller** (R3), **Screens and
  dock** (top-screen navigation bar, what the TV shows, external display on connect), **Updates** (R7),
  **Help** (R5), **About** (version, edition, storage).
- Wireframe: the Thor menu's own layout, full height: a heading, a list of the pages as rows with a value at the
  right ("Library · 412 games", "Updates · up to date"); A opens a page, which is the same kind of list; B goes
  back; the foot line as in the menu. Two levels, never three.
- It reuses `MenuView`'s row kinds (slider, choice, switch, action, heading), so it needs little new drawing.

### R3. Controller page: remap, dead zones, back buttons (medium)

**Status: built** (`settings.md`, "Controller"), not seen on a Thor. Left: "Calibrate sticks" (the device wizard's
activity name is not known here), and the pad drawing's layout checked against the device.

The daemon already does all of it (`PAD REMAP SET`, `PAD M1`, `PAD M2`, `PAD THRESHOLD`, `PAD MOUSE`); only the
screen is missing, and stock has one.

- Where: HypnOS settings > Controller; the Thor menu's Controller group gets one row, "More controller
  settings", that opens it.
- Wireframe: a drawing of the pad on the left half; the focused control lights up on it. Right half, rows:
  Back button left, Back button right (a choice of functions), Swap A/B and X/Y, D-pad and left stick (normal,
  swapped), Stick dead zone (slider), Stick response (slider), Trigger point (quarter, half, three quarters,
  full), Invert (four switches), Hold Home to go Home (off, 300 ms), Mouse mode (a switch and its
  combination), Calibrate sticks (opens the device's wizard), Reset.
- Remapping one button: A on "Remap a button", "Press the button to change", then "Press what it should be".
  Home and Thor cannot be given away, so there is always a way out.

### R4. Game page, favourites, search (medium)

**Done** (host-tested, `launcher.md`), except the Fan and Refresh rate pills: the game page on X (Y stays the
quick favourite, as the foot says), Recently added, Hide with "Show hidden games" in the options, and the bottom
screen's search over games and apps. The page's Performance pill edits hwd's profile of the game's emulator
package (hwd keys profiles by package, so it is per emulator, not per file). Not seen on a device.

What it is: Y on a game opens its page on the top screen; it is where a game is made a favourite, where its
profile is edited and where its emulator is chosen.

- Wireframe: the hero grows to the full screen: the screenshot behind, the cover at the left, the name, system,
  play time and last played; under them a row of pills: A Play, Favourite, Performance (the profile's value),
  Emulator, Hide. B goes back to the row with the focus where it was. (A first step exists: X opens a details
  sheet with Play and the favourite switch; the profile, emulator and Hide rows are not written.)
- Favourites: **done**: Y on a game; a tab after Jump back in, shown only when it has games. Recently added: a
  tab of the 10 newest files, shown for a week after something new arrives.
- Search: Y on the top screen when no game is focused is not possible (something always is), so search lives on
  the bottom screen: its search pill searches apps and games together, games first, and A on a game starts it
  on the top screen. One search for the whole device.
- Per-game profile: the page's Performance pill and two more (Fan, Refresh rate) write the same profile the
  Thor menu's Performance row does (`PROFILE SET`).

### R5. Help: the button guide (small)

**Status: the button guide is built** (HypnOS settings > Help, `settings.md`). A first-run welcome is not.

What it is: one picture of the Thor with every button's rule from section 3.2, and three lines on where games
go. It is also the last page of a first run.

- Where: HypnOS settings > Help; shown once after the first boot; "Thor held with Select" is not used for it
  (no hidden chords).
- Wireframe: the pad drawn across the bottom screen, a label and a line to each button; L1 and R1 page between
  "At Home", "In a game", "In the Thor menu".

### R6. L2 and R2 as "a page at a time" (small)

**Done in the launcher** (the top screen's row and the bottom screen's Apps grid, each with "L2 R2 Page" at the
foot where it fits); the Thor menu's Device tab is not part of this change.

In the Thor menu's Device tab they step to the next or the previous heading; on the top screen they move a
screenful along the row (done, with the foot's "L2 R2 Page" on a row longer than the screen); in the Apps grid a
screenful down or up. Shown at the foot where they act.

### R7. Updates on screen (medium, needs an update feed)

With a feed (`HYPNOS_OTA_URI`) the base's updater is in the image, but only inside Android's Settings. A row
"Updates" in HypnOS settings shows the installed version, "Check now", and the result; a found update puts a dot
on the hub's tile. Without a feed the row says how to update by hand.

### R8. First run (medium): done, `firstrun.md`

The helper exists (`android/homeboot/firstrun`). The launcher draws four pages in its own style: language,
Wi-Fi, time zone, storage card, then the button guide (R5). Every page has Skip; B goes back a page. It runs
inside the launcher, after Home is up, so a failure cannot block the boot.

### R9. In-game overlay: FPS, temperature, battery (large): done as far as a PC allows, `hud.md`

A thin strip in a corner of the top screen while a game plays, switched from the Thor menu's Quick tab (Off,
Battery and time, Full). It needs the frame-rate source `thormenu.md` describes as not done, and a window that
must never take focus or cost frames. Large because of the frame-rate source, not the drawing.

### R10. Box art download (large, and a policy question)

Covers and screenshots are read from folders beside the games. Fetching them needs a source of art and a
decision about what the OS downloads; until then the library page (R2) should say where to put them and show how
many games have none.

### Considered and not on the list

| Idea | Why not now |
|---|---|
| Kids mode, parental limits | Android's own users and screen pinning cover the need on a personal handheld; a real mode touches the launcher, the menu and Settings for a small audience |
| Achievements and accounts in the OS | They belong to each emulator and service; an OS layer over them would be a second, worse copy |
| Notifications page in the launcher | Do Not Disturb per game and the base's shade cover it; revisit if players miss messages (a count in the status pill would be the first step) |
| Backup of saves | Needed, but it is a storage design (what, where, when), not a menu; it should follow the library page |
