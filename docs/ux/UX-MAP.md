# BananaOS UI/UX map

The menu as it is in this branch (`claude/great-mayer-w4c0fz`, 0.5.3). It is the input for a new UI/UX system and
does not propose one. It covers banana-ui (`ui/src`, `ui/rnds`), its themes and translations, the Thor port and the
RG DS family.

**Screenshots.** Every picture in `screens/` was rendered for this document by banana-ui's own headless mode: a
host build (`make -C ui host`), the test library from `ui/tests/fixture.sh`, and stand-ins for Wi-Fi, Bluetooth,
Steam, the handheld tool and the home server from `ui/tests/`. Each PNG shows the **top screen above the bottom
screen**, scaled to 800 px wide (720 px for the RG DS Plus). The prefixes are:

| Prefix | Device | Theme |
|---|---|---|
| `thor-oled-` | AYN Thor, 1920x1080 top and 1240x1080 bottom, `BANANA_BOARD=thor` | Thor OLED, the Thor's default (`user:thor-oled`): a layout theme, `"stage": "screen"`, `"home": "tabs"`, `"panels": "material"` |
| `thor-dark-` | AYN Thor | Dark, the default everywhere else (ROCKNIXDS Pixel's engine): a 640x480 canvas fitted into each screen |
| `thor-carts-` | AYN Thor | Carts (Banana's 3D cartridge shelf, `carts.cpp`) |
| `rgdsplus-dark-` | RG DS Plus, 1024x768 both screens, `BANANA_BOARD=rgds-plus` | Dark |
| `rgdsplus-carts-`, `rgdsplus-thor-oled-` | RG DS Plus | Carts; Thor OLED on a 4:3 board (no tabs home) |
| `thor-oled-es-`, `thor-oled-fi-` | AYN Thor | Thor OLED in Spanish and Finnish |

A name in backticks such as `thor-oled-home` is the file `screens/thor-oled-home.png`. The key ones:

| Thor OLED home | Thor OLED Settings | Thor quick menu | Thor game panel | RG DS Plus home (Dark) |
|---|---|---|---|---|
| ![](screens/thor-oled-home.png) | ![](screens/thor-oled-settings-display.png) | ![](screens/thor-oled-quick-menu.png) | ![](screens/thor-oled-game-panel.png) | ![](screens/rgdsplus-dark-home.png) |

Things a headless render can't show: a game's own picture (the top screen behind the quick menu stays whatever
was drawn before), the Store and Activity (separate programs, see 1.9), real box art, the screen panels'
brightness, and motion. Covers in the shots are the fixture's made-up gradients.

Contents:
1. [Inventory](#1-inventory)
2. [Flows](#2-flows)
3. [Input model](#3-input-model)
4. [Information architecture](#4-information-architecture)
5. [Visual system as it exists](#5-visual-system-as-it-exists)
6. [Problems, ranked](#6-problems-ranked)
7. [Constraints a redesign must keep](#7-constraints-a-redesign-must-keep)
8. [Appendix: how the screenshots were made](#8-appendix-how-the-screenshots-were-made)

---

## 1. Inventory

The menu has three drawing systems, and every screen belongs to one of them. This matters more than anything else
in this map, because they look, lay out and take input differently:

| System | What it draws | Source | Theme control |
|---|---|---|---|
| **The shelf engine** | Home, library, launch: the browsing views | Dark and Light: `ui/rnds/RndsUI.cpp` (ROCKNIXDS Pixel, imported unchanged). Carts: `ui/src/carts.cpp`, `cart3d.cpp`. Layout themes (Thor OLED, canvas, the ten Theme Studio themes): `ui/src/layout.cpp` | Total in layout themes (`screens`), palette and pictures only in Dark and Light, none in Carts |
| **Settings' pages** | Settings, the first-time setup, every list page (Wi-Fi, Bluetooth, languages, themes, updates, Files, Bshare, servers, PC games), the keyboard, the dialogs, the game page, the quick menu, the game panel | `ui/src/settings*.cpp` | Colours, fonts, and the `settings.*` and `panels` switches only (THEMES.md, "Settings, the setup and the moments between screens"). The layout is code |
| **Full-screen moments** | Boot animation, first-boot arrival, Welcome card, shutdown, fades, iris | `splash.cpp`, `arrival.cpp`, `main.cpp` (`Intro`, `mixScreens`) | `transitions: "fade"`, `accentLogo` |

Two further programs draw on the panels themselves after banana-ui lets go of them: the **Store**
(`rocknixds-store-ui`, `usr/libexec/banana/run-store`) and **Activity** (`run-activity`).

### 1.1 The browsing views

| Screen | Top screen | Bottom screen | Reached by | Shots |
|---|---|---|---|---|
| **Home: tabs** (Thor + Thor OLED only; `layout.cpp:464`) | Status bar (BananaOS chip, version, date, clock, Wi-Fi, battery). The selected game's cover tilted, system name, title in the pixel face, Plays / Last played / Play time. Backdrop: the game's screenshot dimmed, else a gradient of the cover's colour | Tab strip of systems with games (short names: SNES, GB, GBA, DS) plus ★ Fav, Recent, Apps, between L and R keycaps. A bubble with title and system. The shelf: the selected tile on the accent plate with "▶ Start", neighbours as plain covers. A progress line and "n / N". Hint pills: SELECT Search, X Options, Y Add to / Remove from favourites | Boot, after the setup, after a game, Home held in a game | `thor-oled-home`, `thor-oled-home-tab2`, `thor-oled-home-favourited`, `thor-oled-home-tab-favourites`, `thor-oled-home-tab-recent`, `thor-oled-home-tab-apps`, `thor-oled-home-offline` |
| **Home: shelf** (Dark, Light, Carts, any layout theme on an RG DS) | Status bar (Wi-Fi, battery, logo, ALPHA badge, date/time). The system's icon, Games / Played / Time, a "Last played" chip | Header "L Recently played … Game Boy R" (neighbours), a bubble with the system name, the shelf of system icons with the selected one on the accent plate ("START"), scroll track, hints: Y Fav, START Settings, SELECT Search, X Resume | Boot (RG DS), B from a library | `rgdsplus-dark-home`, `rgdsplus-dark-home-gba`, `thor-dark-home`, `rgdsplus-carts-home`, `thor-carts-home`, `rgdsplus-thor-oled-home` |
| **Library** (one system's games) | The game's box art, title, system, Plays / Last played / Time | Header "L ◂ previous system … next system ▸ R", bubble with the game, shelf of covers with "START" on the plate, track, hints: B Back, X Options, SELECT Search, Y Fav | A on a system (shelf home); is the home itself on the Thor's tabs home | `rgdsplus-dark-library`, `thor-dark-library`, `thor-carts-library` |
| **Launch** | As the library; the plate pressed, then a fade (Thor OLED: 290 ms, `behavior.launchMs`) or the iris | The plate pressed down, the cartridge "insert" sound cue | A on a game | `thor-oled-launch`, `thor-dark-launch`, `rgdsplus-dark-launch` |
| **Search results** | As the library | A "SEARCH" tab first on the strip (Thor) or a Search shelf first (shelf home), the matches | SELECT, type, START | `thor-oled-search-result` |
| **Home over a frozen game** | Status bar shows "‖ <game> · Home to return" (`paused` hook) | The home as usual | Home held 2 s in a game (Thor) | `thor-oled-home-game-paused` |
| **Empty shelf** | "Nothing here yet" / "No games yet" + a hint | The same in the bubble, no tiles | A collection or system with nothing in it | `thor-oled-home-tab-apps` (rendered before the fixture had apps: shows the wrong hint, see P-13) |
| **Apps tab** (Thor) | The app's icon, name, and the same Plays / Last played / Play time as a game | Tiles for every entry of the app-like systems: Files, Bshare, Store, Activity, Web browser, PC games, Ports, Tools, store apps (`library.cpp:845-955`) | L from the first tab, or R past Recent | rendered in `raw` only; see `thor-oled-files` for what A on Files opens |

The **screensaver** (`thor-oled-screensaver`) replaces both screens with falling bananas after 60 s untouched on the
Thor (`screensaver` row, Thor only); any button or touch brings the menu back. The RG DS's themes have no saver.

### 1.2 Settings

Opened with START from the browsing views (and from the Home menu over a frozen game). A grid of six group tiles,
then a list per group; B goes back up, START closes from anywhere in the list. The top screen is always the
*explanation* of what is selected on the bottom screen: a crumb ("Settings · Display & sound"), the row's name as a
title, its help text, and under it the help for the current value. The bottom screen is the *control*.

| Screen | Top | Bottom | Reached by | Shot |
|---|---|---|---|---|
| Groups grid | "Settings · 7 settings", the group's name, its rows listed as prose | 3x2 tiles: Nintendo DS, Other systems, Display & sound, Network, Sleep & power, System; hints B Close, Y Power, A Open | START | `thor-oled-settings-groups`, `thor-dark-settings-groups`, `rgdsplus-dark-settings-groups` |
| Power | Sleep / Restart / Shut down's help ("Press A twice") | 3 rows | Y on the groups grid | `thor-oled-settings-power`, `rgdsplus-dark-settings-power` |
| A group's list | Crumb, row title (96 px on Thor), help, value help | Title "Settings", the path at the right ("Sleep & power > Fan, lights & speed") and "n / N" when the list scrolls; seven 96 px rows (Thor) with an icon tile, label, and value as text, chevrons `‹ value ›` on the picked row, a switch, a 5-bar meter, or `›` for a subpage | A on a tile | `thor-oled-settings-nds`, `-other`, `-display`, `-network`, `-sleep`, `-system` |
| A subpage | as above | as above; B returns to the row that opened it | A (or RIGHT) on a `›` row | `thor-oled-settings-menulook`, `-fan`, `-bananads`, `-superdrastic`, `-second-screen`, `-picture`, `-bluetooth`, `-file-sharing`, `-updates`, `-boxart`, `-accounts`, `-home-server`, `-hotkeys`, `-shown-systems`, `-ds-buttons`, `-developer` |
| About | Version, card space, kernel | System list on About | System > About | `thor-oled-settings-about` |

The full tree is in section 4.

### 1.3 Pages inside Settings (own layouts)

| Page | Top | Bottom | Reached by | Shot |
|---|---|---|---|---|
| Theme gallery | Theme name, "In use", two thumbnails of the theme (home and shelf) | 3-column grid of theme thumbnails, "18 / 22"; B Back | A on Display & sound > Theme | `thor-oled-page-themes`, `thor-dark-page-themes`, `rgdsplus-dark-page-themes` |
| Wi-Fi networks | "Network · Not connected", title, help | Network rows with lock and 4-bar signal, "5 networks"; B Back, A Password / Join | A on Network > Network; the setup's Wi-Fi slide | `thor-oled-page-wifi-networks`, `thor-dark-page-wifi-networks`, `rgdsplus-dark-page-wifi-networks` |
| Keyboard | "Password for" (the network's name is in the crumb), the text field with a counter, help ("A types the key, B deletes, X capitals, L symbols, Y a space, START joins. Or tap the keys.") | Field again, 4 rows of 10 keys + Shift, #+=, Space, Del, Join; hints change: B Back when empty, B Delete once typed | A on a locked network; search; names (Files, accounts, Steam, Home server code, Bshare PIN, game name) | `thor-oled-keyboard-wifi`, `thor-oled-keyboard-wifi-typed`, `rgdsplus-dark-keyboard-wifi-typed` |
| Search keyboard | "Search games", the field, "1 game matches", help | Field with match count, keyboard; START Done | SELECT anywhere in the browsing views | `thor-oled-search`, `thor-oled-search-typed`, `thor-dark-search-typed`, `rgdsplus-dark-search-typed` |
| Bluetooth devices | "Network · Bluetooth is off / Nothing connected", help | Device rows with kind (Headphones, Controller); A Pair; X search; Y forget | Network > Bluetooth > Bluetooth devices | `thor-oled-page-bluetooth-off`, `thor-oled-page-bluetooth-devices` |
| Update | "System · Running 0.5.3", help | "Update packages", Check for updates, Beta channel, packages found; status line | System > Updates > Update | `thor-oled-page-update` |
| Language list | The language's name, help | Native names with English names at the right, "1 / 6" | RIGHT or A on System > Language | `thor-oled-page-language`, `thor-oled-page-language-picker` |
| Speaker EQ | A frequency-response chart (drawn in the 4:3 canvas, overlapping the status bar on the Thor) | Speaker EQ On, Profile, eight band sliders 250 Hz-16 kHz; B Cancel, A Keep | Display & sound > Speaker EQ | `thor-oled-page-speaker-eq` |
| Screen colours | Grey-step test pattern on both screens (not the theme's layout) | Screen, Red, Green, Blue, Gamma, Brightness, Black; B Cancel, A Keep | Display & sound > Screen colours | `thor-oled-page-screen-colours` |
| Credits | Scrolling credits | B Back | System > Credits | (not rendered: no credits file on the host) |
| Game page ("Options") | "This game's performance · As its system's", the game's title, help of the row | "This game": Performance, (DS: Emulator, Shader, 3D, Mic…), Name, Sort title, Box art, Delete game… ; B Back, A Done | X on a game | `thor-oled-game-options`, `thor-dark-game-options`, `rgdsplus-dark-game-options` |
| Box art picker | Candidates for the game | — | Game page > Box art | (not rendered) |
| Choose games / Home server systems | — | List of server games with checkboxes | Network > Home server > Choose games | (not rendered: needs a server) |

### 1.4 First-time setup

Ten slides on the Thor (eight on `rgds`, `rgds-plus`, `universal`: no Home server and no Steam). Top: "First-time
setup · Step n of 10 · state", title, help. Bottom: the slide's title, a progress line, its choices as rows; hints
B Back, START Skip, A OK.

| # | Slide | Choices | Shot |
|---|---|---|---|
| 0 | Boot animation, then the **arrival** ("BananaOS", "Welcome, Let's get you set up") | A or START skips | `thor-oled-boot-animation-start`, `thor-oled-boot-animation-end`, `thor-oled-first-boot-arrival` |
| 1 | Language (translators credited on the top) | Next / Language | `thor-oled-setup-1-language`, `rgdsplus-dark-setup-1-language` |
| 2 | Wi-Fi | Choose a network / Skip for now | `thor-oled-setup-2-wifi`, `thor-dark-setup-2-wifi`, `rgdsplus-dark-setup-2-wifi` |
| 3 | Time zone | Next / Time zone ‹ UTC › | `thor-oled-setup-3-timezone` |
| 4 | Controls (Thor: fan, stick lights) | Next / Fan / Stick lights / Light brightness | `thor-oled-setup-4-controls` |
| 5 | Thor name / DS name | Type a name / Skip for now | `thor-oled-setup-5-name` |
| 6 | Home server (RomM / Romhost) | Pair / Skip for now | `thor-oled-setup-6-home-server` |
| 7 | RetroAchievements | Log in / Skip for now | `thor-oled-setup-7-retroachievements` |
| 8 | Steam | Sign in with the Steam app (QR) / Type the name and password / Skip for now | `thor-oled-setup-8-steam`, `thor-oled-setup-8-steam-qr` |
| 9 | Box art | Try again / Skip for now (fetches from libretro) | `thor-oled-setup-9-boxart` |
| 10 | All set: a checklist (✓ done, ? not) | Finish | `thor-oled-setup-10-done`, `thor-dark-setup-10-done`, `rgdsplus-dark-setup-done` |
| — | Welcome card, then the iris or a fade into the menu | — | `thor-oled-setup-welcome-card` |

### 1.5 In a game

| Screen | Top | Bottom | Reached by | Shot |
|---|---|---|---|---|
| **Game panel** (the second screen while a RetroArch game plays on the other; `settings_gamepanel.cpp`) | The game | Thor OLED: the game's name and system, six 320 px tiles with words (Save "Quick save", Load "The last quick save", Save states, Menu "The emulator's menu", Fast, Quit "Back to the library"), the latest achievement, and the Home button's two actions as pills. Dark: tiles labelled with the F-combo under each ("F + R") and "Tap a tile, or hold F with the button under it" | Other systems > Second screen = Game panel | `thor-oled-game-panel`, `thor-oled-game-panel-pressed`, `thor-dark-game-panel`, `rgdsplus-dark-game-panel` |
| Pokémon / game companion pages | The game | Status, map, bag… pages (`nds/`, `gba/`, `gamecomp.cpp`) | The panel's Companion button (L2 / back) | (covered by `ui/tests/out/nds-pages/`, not repeated here) |
| **Quick menu** (Thor) | The game keeps playing (not drawn by the menu) | A sheet that slides up: time, date, game name; Top screen, Bottom screen, Volume as wide sliders; tiles Quit game, Game mode, Fan, Stick lights, Light level, Light effect; CPU / GPU / Memory / Power meters (sysstat, once a second); B Close, A Change | **Tap** of the Home button in a game | `thor-oled-quick-menu`, `thor-oled-quick-menu-volume`, `thor-dark-quick-menu` (a plain row list in Dark: Quit game drawn as a choice row) |
| **Home menu** (Thor) | Home over the frozen game, status bar "‖ game · Home to return" | Home | **Hold** the Home button 2 s | `thor-oled-home-game-paused` |
| In-emulator menus | SuperDrastic's, BananaDS's, RetroArch's own | — | F / Home / the panel's Menu tile | out of scope (other programs) |

### 1.6 Apps drawn by banana-ui

| Screen | Top | Bottom | Reached by | Shot |
|---|---|---|---|---|
| Files: cards | "Files · 43 GB free of 252 GB", "This card", long help | Cards and servers; B Close, START Settings, A Open | Apps > Files (Thor); the Files tile (RG DS) | `thor-oled-files`, `thor-dark-files`, `rgdsplus-dark-files` |
| Files: a folder | Folder name, "Folder · 2 items", help | Rows with kind; B Back, Y Mark, X Actions, A Open | A on a card | `thor-oled-files-folder`, `rgdsplus-dark-files-folder` |
| Files: actions | The action's help | Copy, Move, Rename, Delete, New folder (…Paste here, Unpack, Mark all); B Back, A Choose | X | `thor-oled-files-actions` |
| Files: job, conflict ask, servers, Add a server, Download options | — | — | a paste; START on the card list | (covered by `ui/tests/run.sh`'s `files-*` shots) |
| Bshare | "Bshare · Receive", "Get files from a phone or computer with LocalSend", "Seen as RG DS Plus while this page is open" | Receive, Send, Options; B Close, A Open | Apps > Bshare | `thor-oled-bshare`, `rgdsplus-dark-bshare` |
| PC games hub (Thor) | The game's name, "On the card · 1 MB", help | "All games", rows with size or "Download"; B Back, X Steam library, Y Filter, A Open | Apps > PC games | `thor-oled-pc-games` |
| PC game sheet | as above | Play, Compatibility, Overlay, Direct3D, Program, Remove from the card; B Back, A OK | A on a game | `thor-oled-pc-game-sheet` |

### 1.7 Overlays, dialogs, toasts

| Overlay | Where | Behaviour | Shot / source |
|---|---|---|---|
| **Low battery** toast | A bubble over the bottom of the top screen, over Settings too | At 20, 10, 5 %; 8 s; any button hides it; the status bar battery grows 3x | `thor-oled-toast-low-battery`, `rgdsplus-dark-toast-low-battery` |
| **Language ask** ("Change the menu's language?" No, keep it / Yes, change it) | Bottom, in the language being switched to | After a language is picked | `settings.cpp:5901` |
| **Hotkey ask** | Bottom | Changing a hotkey that collides | `pressHotAsk` |
| **Armed action** ("Press A again") | The row's value | Every ACTION row (Restart, Shut down, Sleep, Reset…, Delete, Remove, Forget) needs A twice | `settings.cpp` `armed` |
| **Files conflict** (Keep both / Replace / Skip those) | Bottom | A paste over existing names | ARCHITECTURE.md "Files" |
| **Notices** from banana-fetch (download finished), sd2 card offered ("roms folder found") | Top bubble | `fetchNotice`, `offerSd2Roms` | `main.cpp` |
| **Achievement pop-up** on the game panel | Bottom | Lights a dimmed panel | `gameWake()` |
| **Theme debug** | Red text on the top screen | `"debug": true` in a theme | THEMES.md |
| "Can't read the card's games" | Home | The data partition didn't mount | FIRST-BOOT.md |

### 1.8 Full-screen moments

Boot animation (bananas fall on the top screen, the cartridge goes in on the bottom), dissolve or fade into the
menu, the first boot's arrival, the Welcome card, a game ending (fade from black, 220 ms), shutdown (the outro).
Shots: `thor-oled-boot-animation-start`, `thor-oled-boot-animation-end`, `thor-dark-boot-animation-end`,
`rgdsplus-dark-boot-animation-end`, `thor-oled-first-boot-arrival`, `thor-oled-shutdown-animation`. A rendered GIF
of the RG DS's is `docs/img/boot-animation.gif`; the Thor tour video is `docs/showcase/thor-tour.mp4`.

### 1.9 Separate programs

- **Store** (`run-store`: `rocknixds-store-ui`, both panels, KMS or SDL windows): browse and install apps; installed
  apps appear on the Apps shelf. Its look: `docs/img/readme/shot-store.png` and
  `web/preview/assets/screens/shot-store.webp`. It has its own input model and theme; nothing in banana-ui's theme
  reaches it.
- **Activity** (`run-activity`): play-time history.
- **Emulators** (SuperDrastic, BananaDS, RetroArch, Dolphin, PPSSPP…), each with its own menu.
- **Web browser**, **Steam's own client**, **PortMaster** under `run-wayland`.

---

## 2. Flows

Each flow: the steps, the inputs, and where people get lost or stuck. "Thor" means the Thor with its default Thor
OLED theme; "RG DS" the RG DS family with Dark.

### 2.1 First boot and setup

1. Power on. Boot animation (2-3 s; the first boot also formats the card's data partition first, a few seconds of
   black).
2. The arrival animation, then slide 1. **A or START skips** the animation.
3. Slides 1-10 (1.4). On each: UP/DOWN pick a choice, A does it, LEFT/RIGHT change a value row (time zone,
   fan), START skips the step, B goes to the previous slide. Touch: one tap on a row does it; a tap on a value row's
   left or right half steps it; the hint strip is three tap zones (B, START, A) (`settings.cpp:2049-2064`).
4. Wi-Fi: "Choose a network" opens the network list; A on one opens the keyboard; START joins; the slide runs a real
   test (address, internet, clock).
5. Home server: Pair searches the network, then asks for a code on the keyboard (or an address).
6. Steam: the QR slide (scan with the Steam app's Steam Guard) or the name, password and Guard code typed.
7. All set: a checklist, Finish. The Welcome card, then the menu.

Stuck or lost:
- **START means Skip here, Settings elsewhere, Join on the keyboard, Done in search.** A user who learned START =
  Settings in the menu presses it on a slide and silently skips the step.
- The step count changes: the Steam slide reads "Step 8 of 10" on one run and "Step 7 of 9" on another (with the
  network up or not), because slides come and go by board and state (`thor-oled-setup-8-steam`,
  `thor-oled-setup-8-steam-qr`).
- The bottom screen holds two or three rows on a 1080 px tall screen and leaves the lower two thirds empty, while the
  top screen holds four lines of small help (`thor-oled-setup-2-wifi`).
- The name slide on the Thor is "Thor name" and says "the DS games ask for it as a real DS does": the reason for the
  step isn't obvious to someone who isn't playing DS games.
- RetroAchievements "Log in" opens two keyboards in a row (name, then password) with no screen between telling which
  is which except the title.
- A restart mid-setup (a language change restarts the menu) comes back to the slide reached without the arrival:
  correct, but there is no "you are on step n" orientation besides the crumb.
- Enterprise and WEP networks are listed but can't be joined from here ("can be written in banana/wifi.conf on a
  computer").
- RG DS docs (FIRST-BOOT.md) still describe an older setup ("a ScreenScraper account"; "B skips it").

### 2.2 Add games

There is no in-menu "add games" entry point. Ways in:
1. **Card in a computer**: copy into `roms/<system>/` on the `BANANA` drive (README.txt on the card lists the folders).
2. **File sharing** (Settings > Network > File sharing on): `\\<address>\banana` (SMB, guest or name/password).
   Games copied in appear once copying has been quiet for 2 s, while the menu shows its home.
3. **Bshare** (Apps > Bshare > Receive): LocalSend from a phone or computer.
4. **Files** (Apps > Files): copy/move from the second SD card, or download from SMB/SFTP/FTP servers added in
   Files' settings (START on its card list).
5. **Home server** (Network > Home server > Pair, Choose games, Sync now): RomM or Romhost.
6. **Steam / PC games** (2.7).
7. **Store** (apps, not games).

Then **Box art** (System > Box art > Box art: Start) fetches covers from libretro, or per game from the game page.

Stuck or lost:
- An empty system isn't shown on the home row/tabs ("With games" default in Shown systems), so a new user sees only
  what they already have and nothing says where to put more. The empty state "No games yet" (Dark: "Copy .nds files
  to roms/nds") exists only for systems set to Always.
- The **address for file sharing is only in help text** (Network > Wi-Fi's description, File sharing's help with a
  literal `\\<address>\banana`), not shown as a value.
- File sharing's help prints the default login on screen ("Name banana, password linux"); NET-05/06 in the review
  note the same login on every handheld.
- Games copied while a game runs appear only after it ends; moved or renamed games lose their play time and
  favourite (the page says so in help text).
- Files has three entry ways to servers (Files' START, Network > Home server, Bshare) with different vocabulary
  (server, home server, LocalSend).

### 2.3 Browse and launch a game

Thor (tabs home):
1. The home *is* the first system's library. L/R change the tab (system), LEFT/RIGHT move along the shelf, UP/DOWN
   jump 10.
2. A starts the selected game: the plate is pressed (290 ms), the menu rises and fades, the game starts.
3. X opens the game's **Options** (performance, emulator, name, sort title, box art, delete). Y stars it.
4. SELECT opens search: type, START shows matches as a SEARCH tab.
5. START opens Settings. **Nothing on screen says so** (the hints show SELECT, X and Y only:
   `thor-oled-home`).

RG DS (shelf home):
1. Home row of systems (LEFT/RIGHT), A opens a library, B returns home. UP/DOWN in Dark page the row.
2. In a library LEFT/RIGHT move, L/R page five games, A starts, X Options, Y Fav, B back.
3. X on the home row resumes the system's last game.

Stuck or lost:
- **Thor: there is no "back" to a home.** B does nothing in a library on the tabs home (`layout.cpp:2167`), and
  the Apps (Files, Bshare, Store, PC games) live in a tab reachable only by L/R past the systems, Fav and Recent.
  A user looking for Settings or Files has no visible way there.
- Tabs show only systems with games; with many systems the strip scrolls and the short names (`3DS`, `PS1`, `NGPC`)
  are the only cue.
- The "★ Fav" tab uses a star; the tiles, the game's top line and the hint use a **heart** for the same thing
  (`thor-oled-home-tab-favourites`).
- On an app tile the top screen still shows Plays / Last played / Play time ("0 Never 0m"), and the hint offers
  "Add to favourites" on Files (`raw` apps shots; `library.cpp` treats apps as games).
- The game tile's label is "▶ Start" while the hint strip has no A hint at all: A's meaning is on the tile.
- Dark's home hint says "X Resume" (RG DS) or "X Start" (Thor in Dark): the same key, two words.

### 2.4 In-game: quick menu, Home menu, returning

Thor (the Home button under the bottom screen; `main.cpp:3384-3398`):
- **Tap Home**: the quick menu slides up over the bottom screen while the game keeps running on the top. LEFT/RIGHT
  or a tap changes a slider/tile at once; B or Home drops it.
- **Hold Home 2 s**: the game freezes (cgroup freezer) and the whole menu appears on both screens, on the game in
  its library; the status bar says "‖ <game> · Home to return". Home again (or A on the same game) resumes at the
  same frame; starting another game ends the frozen one (it saves first).
- **Game panel's Quit tile**, the quick menu's **Quit game** tile, or the emulator's own menu end the game.

RG DS: no Home button. F (the function key) + a button is each emulator's hotkey (F + START quit, F + R save…), and
the game panel's tiles show those combinations.

Stuck or lost:
- **The Home button's two actions are documented three ways**: the code (tap = quick menu, hold 2 s = menu;
  "the owner's call, 2026-11-14"), the game panel's own pills ("Home Menu", "Home Hold: quick settings",
  `settings_gamepanel.cpp:1074`, `thor-oled-game-panel`), and THOR-OS.md:136-141 and `settings_quick.cpp:1`
  ("held for three seconds" brings the quick menu). The panel tells the user the opposite of what happens.
- "Home to return" in the status bar is the only cue that a game is frozen; Settings opened from there has no such
  cue.
- Leaving Settings' Speaker EQ or Screen colours open when the game resumes keeps the unsaved preview (SETX-07).
- On a game that takes both panels through another VT (BananaDS on the Thor), Home is left to the game: the
  behaviour differs by emulator.
- The quick menu calls performance "Game mode" ("System's"); the game page calls it "Performance" ("As its
  system's"); THOR-OS.md calls it "performance mode".
- Quit game in the quick menu is one tile among sliders with no confirmation in Thor OLED, and a choice row with
  chevrons in Dark (`thor-dark-quick-menu`).

### 2.5 Settings, section by section

Common pattern: START → grid (D-pad, A) → list (UP/DOWN; LEFT/RIGHT or A change; A on `›` opens a subpage; B
up one level; START closes). Each change is saved at once; there is no Apply except on Speaker EQ and Screen colours
(B Cancel / A Keep) and the game page (A Done).

| Group | What's there (Thor) | Snags |
|---|---|---|
| **Nintendo DS** | Emulator, Widescreen, Buttons ›, BananaDS ›, Quick resume, DS language, Thor name (RG DS adds SuperDrastic ›, DS name) | Widescreen is never saved on the Thor (SETX-02). The Thor's own image offers "melonDS" that runs DraStic and hides SuperDrastic (SETX-05; the render shows "Emulator: DraStic"). Help texts name the RG DS ("4x4 on the RG DS Plus, 2x2 in a frame on the RG DS") on a Thor (`thor-oled-settings-bananads`) |
| **Other systems** | Buttons ›, Picture & sound ›, Quick resume, Screen, Second screen ›, Emulators ›, Frontend, RetroAchievements, Reset RetroArch | "Screen" and "Second screen" side by side; "RetroAchievements" here is Softcore/Hardcore, while System > Accounts > RetroAchievements is the login. Emulators › appears only when a system has a choice of cores |
| **Display & sound** | Volume, Speaker EQ ›, Top/Bottom brightness, Theme, Accent colour, Screensaver (Thor), Shown systems ›, Menu sounds, Screen colours ›, Menu look ›, Text on accent | 12 rows, the longest top-level list; the look (Theme, Accent, Text on accent, Menu look) is split from Shown systems by sound rows. Volume runs the tool on the UI thread (SETX-08) |
| **Network** | Wi-Fi (switch), Network ›, Bluetooth ›, Home server ›, File sharing › | "Network" inside "Network" is the list of Wi-Fi networks. Wi-Fi's help reads "Wi-Fi: Off…" then "Wi-Fi on" for the same state (`thor-oled-settings-network`) |
| **Sleep & power** | Sleep when idle, Closing the lid, Dim when idle, Power off after sleeping, LEDs, Waking up, Fan, lights & speed › | Dim and Screensaver (Display & sound) are the same idea in two groups; Fan is also in the quick menu and the setup |
| **System** | Updates ›, Language, Time zone, Box art ›, Accounts ›, Hotkeys ›, About, Credits, First-time setup, Reset system settings, Reset emulator settings, (Developer options after tapping About) | Hotkeys here is a read-only reference of the system's keys ("F + volume", "Menu: START"); BananaDS/SuperDrastic also have a Hotkeys page that is editable |
| **Power** (Y) | Sleep, Restart, Shut down | Only reachable by Y on the grid; the hint "Y Power" is the only clue |

### 2.6 Wi-Fi and Bluetooth pairing

Wi-Fi: Settings > Network > Wi-Fi on > Network › > list (X rescans, Y forgets a saved one) > A > keyboard >
START joins > the row shows Connected. Snags: the keyboard shows the **password in clear** with no hide toggle
(`thor-oled-keyboard-wifi-typed`); the title reads "Password for" with the name split off into the crumb above it;
the hint says "L symbols" while the key is labelled "#+="; non-ASCII SSIDs fail on the ROCKNIX image (SET-08);
company networks can't be joined in the menu.

Bluetooth: Network > Bluetooth › > Bluetooth (switch) > Bluetooth devices › > X search > A pair (Just Works only:
keyboards and PIN devices don't pair) > A connect/disconnect, Y forget; Bluetooth audio picks the codec. Snags:
the device page says only "Bluetooth is switched off. X switches it on and searches" when off, so X is overloaded;
every pairing reports "Couldn't pair" on ROCKNIX (AUX-01); headphones aren't called back after sleep on PipeWire
boards (AUX-02); no progress indicator while searching other than the count.

### 2.7 Steam and PC games (Thor)

1. Sign in: the setup's Steam slide or System > Accounts > Steam (QR with the Steam app, or name, password, Guard
   code; B while the QR waits cancels).
2. Apps > PC games: one list of games on the card and in the Steam library ("Download"); Y filters (all / on the
   card / to download), X re-reads the library.
3. A on a game: Play, or Download; Compatibility, Overlay, Direct3D, Program, Remove from the card (twice).
4. First PC game: "Set up PC games" fetches ~100 MB of runtime.

Stuck: **taps on the PC games page fall through to the hidden Settings list** and can change volume, theme, Wi-Fi or
power the handheld off (SETX-01, high); a download that fails before it starts sits at "downloading 0%" forever and
ignores Stop (AUX-04); two downloads overwrite each other's progress (AUX-05); a game needing Steam's DRM won't
start and nothing says why until it fails; the hub's top screen shows only text unless covers were fetched.

### 2.8 Updates

System > Updates › > Update › > A Check for updates (GitHub, Wi-Fi needed) > a newer one: A Download (B leaves it
running, A cancels) > A twice installs into the other slot > A restarts. Previous version (A twice) switches back.
Update check: Off / Daily. Test versions: pre-releases (on by default).

Snags: the page row is "Update" inside "Updates", whose first row opens a page titled "Update packages" with a
"Beta channel" row, while the list has "Test versions": two names for the pre-release switch. There is no rollback
if the new system doesn't boot (SYS-01). Deleting old packages calls `sync()` on the UI thread (SETX-09).

### 2.9 Store

Apps > Store (Thor), the Store tile (RG DS): banana-ui hands both panels to `rocknixds-store-ui`; installed apps
appear as tiles on the Apps shelf. Snags: a different UI with its own look and buttons; nothing in the theme
applies; the trust model is open (EXT-02, EXT-03).

### 2.10 File sharing and Bshare

File sharing: Network > File sharing › > File sharing on; Sharing login (Guest / Name and password); Sharing name
and password; SSH. The address is in help text. Bshare: Apps > Bshare > Receive (the handheld appears in LocalSend
on the phone) / Send (pick files, pick a device) / Options (PIN). Snags: Bshare tells peers the Thor is an "RG DS
Plus" and says so on screen ("Seen as RG DS Plus while this page is open", `thor-oled-bshare`; SET-05, LIB-14);
any device on the Wi-Fi can crash it (LIB-01); a received file is reported even when its rename failed (LIB-11).

### 2.11 Themes

Display & sound > Theme: A opens the gallery (3 columns of thumbnails, 22 themes on the Thor), A applies (the
engine is rebuilt), B back. Accent colour cycles the theme's accents (Thor OLED names them Banana, Lime, Sky, Coral,
Violet). Text on accent: Auto / Dark / Light. Own themes: JSON in `banana/themes/` on the card, made with the Theme
Studio (browser or desktop), sent over file sharing. Snags: a broken theme silently falls back to Dark (the reason
is only in `banana-ui.log`); Carts ignores colour themes; on the Thor, Dark, Light, Carts and most Theme Studio themes
draw a 4:3 canvas in the middle of a 16:9 screen (`thor-dark-home`, `thor-carts-home`); a changed file needs the
theme picked again.

### 2.12 Sleep, lid and power

| Input | Result |
|---|---|
| Power, short press | Sleep (a game stops with SIGSTOP and continues on wake) |
| Power, held 2 s | Shut down (the game saves first) |
| Lid closed (RG DS; Thor if it reports `SW_LID`) | Sleep, per Closing the lid; a download holds the sleep but darkens the panels |
| 2 min idle | Both panels dim to 30 % |
| 60 s idle (Thor) | Screensaver (both panels animate) |
| 10 min idle in the menu | Sleep (never on the charger: PERF-02) |
| Settings > Y > Power | Sleep / Restart / Shut down, A twice each |
| Power off after sleeping | After N minutes asleep: the game saves a resume state, the handheld powers off, the next boot resumes it |
| Battery 20/10/5 % | Toast; 3 % shuts down |

Snags: the Thor's screensaver redraws both full panels at 30 fps with the little cores at top clock for up to nine
minutes, forever on the charger (PERF-01, high); there are four related idle settings in two groups (Dim when idle,
Sleep when idle, Screensaver, Game panel when idle) with different units; the shutdown/restart confirmation is a
second A with no dialog.

---

## 3. Input model

### 3.1 Buttons per context

| Context | D-pad | A | B | X | Y | L / R | START | SELECT | Home (Thor) |
|---|---|---|---|---|---|---|---|---|---|
| Home, shelf (Dark/Light, `RndsUI.cpp:2402`) | ←→ system; ↑↓ page | open system / start app | — (nothing) | resume last game | star system | one system | Settings | Search | — |
| Library, Dark/Light | ←→ game; ↑↓ page | start | home | Options (game page) | star | 5 games | Settings | Search | — |
| Home, layout theme default (`layout.cpp:500`) | all four move | open | — | resume | star | move | Settings | Search | — |
| Library, layout theme default | ←→ 1; ↑↓ 10 | start | home | Options | star | previous / next system | Settings | Search | — |
| Tabs home (Thor OLED) | ←→ 1; ↑↓ 10 | start | **nothing** | Options | star | tab | Settings (no hint) | Search | (in a game only) |
| Launch | — | — | — | — | — | — | — | — | — |
| Settings grid | move (3 columns) | open | close | — | Power | prev/next tile | close | — | — |
| Settings list | ↑↓ row (wraps); ←→ change value | change value forward / open `›` / arm then run an action | up one level | — | — | a page of rows (stops at the ends) | close | — | — |
| Keyboard | move key | type key | delete (back when empty) | Shift | space | (L: symbols, per the help) | join / done / search | (Files: leave unchanged) | — |
| Wi-Fi list | ↑↓ | password / join | back | rescan | forget | — | — | — | — |
| Bluetooth devices | ↑↓ | pair / connect | back | search (and switch on) | forget | — | — | — | — |
| Files list | ↑↓ row; ←→ a page | open | up / close | actions | mark; stop job (twice) | first / last row | Files' settings | — | — |
| PC games | ↑↓ | sheet | back | Steam library | filter | — | — | — | — |
| Setup slide | ↑↓ choice; ←→ value | do | previous slide | — | — | — | **skip step** | — | — |
| Theme gallery | grid | apply | back | — | — | — | — | — | — |
| EQ / Screen colours | ↑↓ ←→ | keep | cancel | (EQ: X back to profile) | — | another pattern | — | — | — |
| Quick menu (Thor) | ↑↓ ←→ | change | close | — | — | — | — | — | close |
| Game panel | — | — | — | — | — | — | — | — | tap: quick menu; hold 2 s: Home menu |
| In a game (Thor) | game | game | game | game | game | game | game | game | as above |
| In a game (RG DS) | game; F + button = emulator hotkeys (F + START quit, F + R save…) | | | | | | | | |

Two-press confirmations: every ACTION row (Sleep, Restart, Shut down, Previous version, Reset…), Delete game,
Remove from the card, Forget, Files' Delete and Replace, Files' Stop (Y twice in 3 s), Steam log out. RIGHT never
fires an action, a held key never repeats into one (`settings.cpp:1874-1876`).

Hardware keys outside the menu: volume keys (anywhere), F + volume (brightness, RG DS), power (sleep, hold to shut
down). `Settings > Display & sound > Confirm button` (A/B swap) exists only on the ROCKNIX image.

### 3.2 Touch (bottom screen only)

| Context | Tap | Swipe / drag |
|---|---|---|
| Dark/Light shelf (`RndsUI.cpp:2426`) | Tap a tile selects; tap the selected opens; fav/resume/back badges; arrows | Horizontal swipe > 56 units moves one; the rail (track) drags the cursor |
| Layout themes (`layout.cpp:2200`) | Elements with `onTap` act as a button; a list item: tap selects, tap again opens | **None** (a move over 24 units cancels the tap; "Dragging a list with a finger" is listed as unsupported) |
| Settings list (`settings.cpp:2088-2110`) | First tap selects a row, second tap changes it: left 400 units of the value steps back, the rest forward | Vertical swipe > 40 units scrolls a page within the group |
| Settings grid | First tap selects a tile, second opens | — |
| Hint strip (y 418-466 of the 640x480 canvas) | Left half = B, right half = A; grid and setup: three zones (B / Y or START / A) | — |
| Keyboard, lists, EQ, colours, themes, Files, Bshare, servers, updates, quick menu, game panel | Each has its own handler | Mostly none |
| PC games | **Falls through to the hidden Settings list** (SETX-01) | — |
| Game panel | A touch anywhere counts toward the tiles; the panel dims after idle and wakes on touch | — |

What touch cannot do: anything on the top screen (the Thor's top touchscreen is used only under sway for windowed
programs; the menu reads the bottom one, `HW_TOUCH`); scroll a layout theme's list; long-press; pinch; two fingers
(CORE-05: a second finger moves or releases the first); type into a field without the on-screen keyboard; reach
START or SELECT's functions (Settings, Search) on the Thor OLED home except through visible pills (SELECT Search is
a pill; Settings has none).

### 3.3 Inconsistencies

1. **B on the home**: does nothing on every home; on the Thor's tabs home B does nothing in what *looks* like a
   library (the hint strip of Thor OLED's library set even lists "B Back", THOR theme `hints.library`, but the tabs
   home drops it).
2. **L/R**: one system (shelf home), five games (Dark library), previous/next system (layout library), a tab (Thor),
   a page of rows (Settings), first/last row (Files), a tile (Settings grid), patterns (Screen colours), symbols
   (keyboard).
3. **UP/DOWN**: page of the row (Dark home), move (layout home), ±10 (layout library), rows (lists).
4. **X**: resume (home), Options (library), actions (Files), rescan (Wi-Fi), search (Bluetooth), Steam library (PC),
   Shift (keyboard).
5. **Y**: favourite, Power (grid), mark (Files), forget (Wi-Fi/Bluetooth), filter (PC), space (keyboard), stop.
6. **START**: Settings, close Settings, Skip (setup), Join/Done (keyboard), search (search keyboard), Files' settings.
7. **A on a choice row** cycles forward (so A and RIGHT do the same), except on Theme (opens the gallery) and
   Language (opens the list).
8. **The Home button**: tap/hold meanings contradicted on screen (3.1, 2.4).
9. **Confirm button**: A and B swap only on ROCKNIX; on the Thor's Buildroot image the Nintendo layout is fixed.
10. **Touch confirms differently**: single tap acts on setup rows and languages; tap-to-select-then-tap-to-act on
    Settings rows, tiles and shelves; tap anywhere on the game panel.
11. **"F" is named on the Thor** (Dark's game panel "hold F with the button under it", Hotkeys "F + volume", DS
    buttons "as F + SELECT") though the Thor's equivalent key is Home.

---

## 4. Information architecture

### 4.1 Menu tree

```mermaid
flowchart LR
  Boot[Boot animation] --> Setup{{First-time setup<br/>10 slides}}
  Setup --> Home
  Boot --> Home

  subgraph Browse
    Home[Home<br/>Thor: tabs = libraries<br/>RG DS: system row]
    Home --> Lib[Library]
    Home --> Fav[★ Favourites]
    Home --> Rec[Recently played]
    Home --> Apps[Apps tab<br/>Thor]
    Lib --> Launch[Launch → game]
    Lib --> GP[Game page: Options<br/>X]
    Home --> Search[Search keyboard<br/>SELECT]
    Apps --> Files[Files]
    Apps --> Bshare[Bshare]
    Apps --> PC[PC games hub]
    Apps --> Store[Store<br/>separate program]
    Apps --> Activity[Activity<br/>separate program]
  end

  Home --> S[Settings grid<br/>START]
  S --> NDS[Nintendo DS]
  S --> OTH[Other systems]
  S --> DSP[Display & sound]
  S --> NET[Network]
  S --> SLP[Sleep & power]
  S --> SYS[System]
  S --> PWR[Power<br/>Y]

  NDS --> NDSb[Buttons ›<br/>DS buttons] & BDS[BananaDS ›] & SDR[SuperDrastic ›<br/>RG DS only]
  BDS --> BDSh[BananaDS hotkeys]
  SDR --> SDRh[SuperDrastic hotkeys]
  OTH --> OB[Buttons ›<br/>Other systems buttons → per system]
  OTH --> PS[Picture & sound ›] & SS[Second screen ›] & EM[Emulators ›]
  DSP --> EQ[Speaker EQ page] & SH[Shown systems ›<br/>one row per system] & SC[Screen colours page] & ML[Menu look ›] & TH[Theme gallery]
  NET --> WL[Network › Wi-Fi list → keyboard]
  NET --> BT[Bluetooth ›] --> BTD[Bluetooth devices page]
  NET --> HS[Home server ›] --> HSS[Home server systems ›] & CG[Choose games page]
  NET --> FS[File sharing ›]
  SLP --> FAN[Fan, lights & speed ›]
  SYS --> UPD[Updates ›] --> UPP[Update page]
  SYS --> BA[Box art ›] & AC[Accounts ›] & HK[Hotkeys ›] & LANG[Language list] & DEV[Developer options ›<br/>hidden]
  SYS --> SetupAgain[First-time setup] --> Setup

  Launch -. Home tap .-> Quick[Quick menu sheet]
  Launch -. Home hold .-> Home
  Launch -. second screen .-> Panel[Game panel → companions]
```

### 4.2 Depth and breadth

| Measure | Value |
|---|---|
| Top-level groups | 6 tiles + Power (Y) |
| Rows per group (Thor) | Nintendo DS 7, Other systems 8 (+ per-system rows), Display & sound 12, Network 5, Sleep & power 7, System 9-11 |
| Subpages | 22 named in `settings.cpp:1541-1563` plus one "buttons" page per RetroArch system |
| Largest lists | Shown systems: 63 rows on the Thor (every system in `systems.conf`); BananaDS 15; Home server 10; SuperDrastic 10 |
| Deepest path | Settings > Other systems > Buttons > Game Boy Advance buttons > L2 (4 levels below the grid); Settings > Network > Home server > Systems > Game Boy (4) |
| Settings rows in all | ~250 on the Thor build (558 help texts counted by `helpcheck`, rows and values) |
| On-screen strings | 2,267 English lines in banana-ui (`tools/lang-extract.py`): 376 menu, 1,862 settings, 29 systems |

Each page shows seven rows on the Thor's bottom screen; at 12-15 rows a list needs two to three pages of scrolling,
and the 63-row Shown systems list needs nine.

### 4.3 Naming and wording problems (from the English source strings)

| Problem | Examples |
|---|---|
| **A row named like its page, or a page like its group** | Network > Network; Bluetooth > Bluetooth; File sharing > File sharing; Second screen > Second screen; Box art > Box art > "Box art" (value "Didn't work"); Updates > Update > "Update packages" |
| **Two names for one thing** | Favourite / Favourites (Thor OLED, `hints`) vs Favorite / Favorites (library shelf name `library.cpp:873`, layout defaults `layout.cpp:507`, Carts); Test versions vs Beta channel; Game mode vs Performance vs performance mode; Quick menu vs "quick settings"; Shut down vs Power off vs Turn off; Sign in (Steam) vs Log in (RetroAchievements) vs Pair (Home server); Thor name vs DS name; Emulator vs Emulators vs Frontend vs core; Second screen vs Game panel vs bottom screen; Box art vs cover vs art |
| **One name for two things** | RetroAchievements (Other systems: Softcore/Hardcore) vs RetroAchievements (Accounts: login); Hotkeys (System: read-only reference) vs Hotkeys (BananaDS/SuperDrastic: editable); Shader (BananaDS, SuperDrastic, Picture & sound: three different shader lists); Quick resume (Nintendo DS and Other systems) |
| **Hints that change meaning by state** | B "Back" then "Delete" on the keyboard; A "Change", "Open", "OK", "Done", "Keep", "Choose", "Pair", "Start", "Check", "Password", "Sleep" |
| **Help that describes the wrong device** | "4x4 on the RG DS Plus, 2x2 in a frame on the RG DS" (shader help on the Thor); "Seen as RG DS Plus" (Bshare on the Thor); "F + volume" (Hotkeys on the Thor) |
| **Instructions in prose instead of in the UI** | "Press A twice" (help), "X on a game in the library picks one for that game alone", "A asks GitHub (Wi-Fi needed)", the file-sharing address |
| **Long help** | 542 characters is the longest line; 30 lines are over 300 characters. The top screen shrinks the text to fit (`helpFit`), so the type size varies row to row |
| **Truncation** | Long titles end in "…" on the top screen (Shown systems: "Nintendo Entertainment S…", `thor-oled-settings-shown-systems`) |
| **Mixed spelling** | British (colour, favourite) and American (Favorites, color in the theme schema) side by side |

### 4.4 Duplicated and orphaned settings

| Setting | Where | Note |
|---|---|---|
| Brightness (top, bottom), Volume | Display & sound; quick menu; F + volume / volume keys | Intended duplicates, different controls (5-bar meter, wide slider) |
| Fan, stick lights | Sleep & power > Fan, lights & speed; quick menu; setup Controls | Three places, three layouts |
| Performance | Game page (per game); quick menu (per game, "Game mode"); per system in `systems.conf` (no UI) | |
| Idle behaviour | Sleep when idle, Dim when idle (Sleep & power); Screensaver (Display & sound); Game panel when idle and idle time (Other systems > Second screen) | Four timers, two groups |
| RetroAchievements | Other systems (mode), Accounts (login), setup slide, game panel (latest achievement), top screen badges | |
| Quick resume | Nintendo DS, Other systems | Same name, per-emulator family |
| SuperDrastic ›, SuperDrastic hotkeys, Reset DraStic | Hidden on the Thor (`board_() != "thor"`, `settings.cpp:769`) but still built and reachable by `section` | Orphaned on the Thor |
| Developer options | Unlocked by tapping About several times | Undiscoverable by design |
| Confirm button | ROCKNIX image only | Not on the Thor's Buildroot image |
| Emulators › | Only when a system has more than one core | Appears and disappears |
| Credits | Only when a credits file exists | |
| Second SD card, Games go to | RG DS Plus only (sd2 slot) | |
| Thor name / DS name | Thor: "Thor name"; RG DS: "DS name" (`ORDER` lists both) | |
| Text on accent | Display & sound, last | Belongs with Accent colour |

---

## 5. Visual system as it exists

### 5.1 What a theme can set

Two kinds of theme (THEMES.md, MAKE-A-THEME.md, `system/rootfs/usr/share/banana/themes/README.txt`,
`docs/theme.schema.json`):

**Colour theme** (no `screens`): over the Pixel look (Dark/Light) and Settings.
- `name`, `author`, `base` (`dark` / `light`), `accent` (one colour, a named one, or five: base, light, dark, band,
  low), `accents` (rename the six and add an `own`, each with `ink`), `accentLogo`.
- `colors`: 50-odd palette keys grouped by what they paint: screen (`screenBg`, `screenBand`, `screenFrame`,
  `ditherA/B`, `rule`), text (`ink`, `muted`, `line`, `edge`, `navy`, `red`), panels (`panelBand/Body/Low`,
  `chipBand/Body`, `bubbleBand/Body/Low`), shelf (`sheetBase/Hi/Lo`, `track*`, `railBg`, `slotOn`, `faceMuted`,
  `floor`, `glint`), box art (`frameBorder`, `frameBg`, `slotDark`, `slotLip`, `cartLabel`), favourites (`fav*`),
  other (`meterBg`, `brandBg`, `kbdBg`, `kbdInk`, shades), Settings (`onPick`, `onPickAccent`).
- Files: `background.top/bottom` (+ `dither`), `logo`, `icons.<system>`, `fonts.regular/medium` (TTF), `sounds`
  (`scroll`, `select`, `back`, `fav`, `ready`, `insert`: WAV or "off").

**Layout theme** (`screens`): all of the above, plus:
- `screens.home|library|launch|all|settings|saver` each `top` and `bottom`: trees of `rect`, `text`, `image`,
  `group`, `list`, `video` elements with position (`x y w h right bottom anchor`), `scale`, `opacity`, `clip`,
  `states`, `smooth` (eased properties), `onTap`, `use`/`with` components.
- Values: literals, `=` expressions (maths, easing, colour mixing, text functions), `{}` templates; hooks for the
  view, screen size, time, clock, battery, Wi-Fi, accent and palette, selection (`cursor`, `scroll`, `moved`,
  `entered`, `dir`), launch progress, the selected system (`sys.*`) and game (`game.*`: art, box, cart, label,
  RetroAchievements state, video, screenshot), list items.
- `vars`, `components`, `extends` (four deep), `systems` (own words per system: `short`, `year`).
- `input.<view>.<button>` (prev, next, first, last, open, back, fav, resume, prevSystem, nextSystem, none),
  `hints.<view>`, `behavior` (`launchMs`, `scrollMs`, `settleMs`, `fps`, `wrap`, `extraHints`, `cues`).
- `stage: "screen"` (lay out on each screen's real shape), `home: "tabs"` (Thor only), `transitions: "fade"`.
- For Settings' pages: `panels` (`flat`, `material`), `settings.top/left/icons/pick/hints/header/bodyFont/layout/
  glyphs/plate/state/texture/help`, and the material look's ~60 colour keys (`matTop`… `cardRim`).

What a theme **cannot** do: lay out Settings, the setup, the keyboard, dialogs, quick menu or game panel; rotate
anything but a picture; blur what's behind; blend modes; masks beyond rounded corners; drag-scroll a list; list
anything but systems, games, hints, tabs and a range; style Carts or the Store.

### 5.2 Palettes

**Dark** (default on the RG DS; `RndsUI.cpp:175-200`): screen `#17161c` with a white dot dither (14 % / 7 %), band
`#2e2b33`, ink `#f1ede2`, muted `#a39d8e`, line `#8a8374`, edge `#e8e2d3`, red `#ff3b4a`, panels `#3a3540` /
`#17161c` / `#0b0a0d`, favourites `#5a2430` / `#ff8a96`, keyboard `#f1ede2` on `#17161c` (inverted keys).

**Light**: screen `#f3efe6`, ink `#2a2620`, muted `#7a7262`, line `#a69d8c`, panels white / `#f6f2ea` /
`#d8d0c0`, the selected slot in the accent.

**Accents** (`RndsUI.cpp:15-22`, base / light / dark / band / low): yellow `#f0b429` (default), blue `#4a9fe0`, red
`#e8574d`, green `#56bf6b`, purple `#a07ae6`, pink `#ec6fa8`. Text on accent is chosen by contrast
(`inkOn`: `#17161c` or white) unless set.

**Thor OLED** (`thor-oled.json`): true black screen (`#000000`, no dither), ink `#efe9de`, ink2/muted `#aaa398`,
dim `#8a847a`; surfaces as warm near-blacks: `#0f0e0d` surface, `#181715` raised, `#23211e` raised2, material
gradient `#1f1e1b` → `#141311` → `#100f0e`, picked `#2a2824` → `#1d1c19`; hairlines `#efe9de` at 8 % and 14 %; a
2 px lit top line `#fffaf0` at 7 %; favourite pink `#f27fb2`; ok green `#4cc38a`; danger `#c93338` / text `#f0767c`;
key caps `#fffaf0` → `#efe9de` with ink `#141312`. The plate is the accent mixed in OKLab with 18 % white at the top
and 18 % black at the bottom with a 6 px lip. Accents renamed: Banana (yellow, ink `#17120a`), Lime `#9be15d`, Sky
`#4cb8ff`, Coral `#ff6f61`, Violet `#a98bff`. Variants: Thor White, Thor Clear Purple (a grain texture), Thor
Rainbow (A B X Y in four colours) extend it.

Contrast (WCAG 2 ratio, computed from the palette):

| Pair | Ratio |
|---|---|
| Thor OLED ink on black | 17.4 |
| Thor OLED ink2 on a surface `#141311` | 7.4 |
| Thor OLED dim `#8a847a` (inactive tabs, secondary labels) on black / on a surface | 5.7 / 5.0 |
| Banana accent on black; ink on the accent plate | 11.3; 10.0 |
| Dark ink / muted / line on `#17161c` | 15.4 / 6.7 / 4.8 |
| Dark `faceMuted` `#45403d` (unselected face buttons) on `#17161c` | **1.8** |
| Light muted / line on `#f3efe6` | 4.1 / **2.3** |
| The yellow accent on Light's background (selection ring, track) | **1.6** |

### 5.3 Type

Faces: **Pixelify Sans** (`pixel`, `pixel-medium`: names, titles, numbers, the Dark theme everywhere) and **Inter**
(`inter`, `-medium`, `-semibold`, `-bold`: Thor OLED's labels, values, hints and help). Theme TTFs may replace them.

Sizes measured from the renders (px of the panel; Dark is laid out at 640x480 units and multiplied by the panel
scale: x1.6 on the RG DS Plus, x2.25 on the Thor's top, x1.9375 on the Thor's bottom):

| Element | RG DS (640x480) | RG DS Plus (1024x768) | Thor, Dark | Thor OLED (top 1920x1080 / bottom 1240x1080) |
|---|---|---|---|---|
| Status bar text | ~9 | ~14 | ~20 | ~26 (top) |
| Settings top title | ~13 (pixel, in a card) | ~21 | ~29 | 96, smaller when long (pixel) |
| Settings crumb | ~7 caps | ~11 | ~16 | ~30 (Inter) |
| Help text | ~8-9, shrunk to fit | ~13-14 | ~19 | ~32-36, shrunk to fit |
| Row label / value | ~9 (pixel) | ~14 | ~18 | 34 (Inter, `settings_v3.cpp:520`) |
| Hint pills | ~8 | ~13 | ~16 | 72 px pills, ~30 text |
| Shelf title (bubble) | ~12 | ~19 | ~25 | ~48 (pixel) |
| Tab labels | — | — | — | ~22 (pixel), dim when unselected |

At the Thor's densities (top 6" 1920x1080 ≈ 367 ppi, ~14.4 px/mm; bottom 3.92" 1240x1080 ≈ 419 ppi, ~16.5 px/mm)
Thor OLED's 30 px crumb is ~2.1 mm tall and the 34 px row label ~2.1 mm, comfortable at 30-40 cm; Dark scaled
onto the Thor puts its help text at ~19 px (≈1.3 mm) and its hint keys at ~16 px (≈1 mm).

### 5.4 Spacing and layout grid

- **The canvas**: 640x480 units on every device. The RG DS Plus scales it by 1.6. On the Thor a canvas theme is
  fitted into each screen (top: 107 units of extra width each side; bottom: 39 units above and below) and filled
  past its edges only where the theme reads `screenX/W` (`thor-dark-home`, `thor-carts-home`).
- **`stage: "screen"`** (Thor OLED): each screen's own shape: 853.3x480 units on the top, 640x557.4 on the bottom;
  Thor OLED works in design pixels through vars `u` (bottom) and `v` (top).
- **Settings, material + `layout: "screen"`** (Thor): 64 px margins, rows 96 px tall on a 112 px pitch from y 142,
  the grid tiles 320 px tall with 24 px gaps in three columns, hint pills 72 px, icon tiles 64 px, glyphs 32 and 88 px
  (`settings_v3.cpp:483-520`; THEMES.md).
- **Quick menu board**: 64 px margins, sliders 80 px on a 96 px pitch, tiles 104 px three to a row, meters 128 px
  two to a row, 24 px gaps (`settings_quick.cpp:27-46`).
- **Game panel**: six 320 px tiles (Thor OLED); five 56-unit tiles in Dark.
- Pages not moved to the screen layout still draw in the 4:3 canvas on the Thor: Speaker EQ (its chart overlaps the
  status bar) and Screen colours (`thor-oled-page-speaker-eq`, `thor-oled-page-screen-colours`).

### 5.5 Motion

| Motion | Where | Timing |
|---|---|---|
| Boot animation, dissolve into the menu | `splash.cpp` | ~2-3 s; 4-step ordered dither, or a 260 ms fade (`transitions: fade`, always on the Thor) |
| Arrival | `arrival.cpp`, `main.cpp` (`ARRIVAL_*`) | 3.8 s |
| Iris (open/close a game, setup to menu) | `main.cpp` | Replaced by fades on the Thor |
| Game end | fade from black | 220 ms |
| Shutdown | outro, fade to black | 200 ms |
| Shelf scroll, selection glide | `behavior.scrollMs`, `smooth` | Thor OLED 60 ms; `settleMs` 700 ms |
| Launch | plate pressed, rise, fade | 290 ms (Thor OLED), `cues.insert` at 140 ms |
| Top screen "gentle movement and shine" | Display & sound > Menu look > Motion | On by default; Off holds it still |
| Settings rows/tiles glide | `settle` | — |
| Quick menu sheet | slides up with a bounce | — |
| Screensaver | falling bananas, 30 fps | from 60 s idle (Thor) |

There is no system-wide reduced-motion setting: "Motion" covers only the top screen's drift; fades, bounces and the
saver stay.

### 5.6 Iconography and sound

- System icons: the theme's `systems.cfg` icons, pixel art PNGs; the DS ROM's own banner icon (`game.romIcon`).
- Settings group icons (Dark): pixel art (DS console, gamepad, picture, phone, moon, gear, music).
- Thor OLED line glyphs (`thor-oled/ui/<name>-32.png` and `-88.png`, tinted): save load menu fast quit keys states
  trophy sun speaker palette drop motion clock globe wifi info user trophy cloud text toggle sliders open bolt power,
  next/prev chevrons.
- Key caps drawn as the buttons: round A/B/X/Y with a 5x7 pixel letter, shoulder L/R, boxed START/SELECT.
- States: the selection is the accent plate (tiles) or an accent ring (rows); switches; 5-bar meters; ✓ / ? in the
  setup summary; a heart for favourites; a lock and four bars for networks.
- Sounds: scroll, select, back, fav, ready, insert (theme WAVs; Thor OLED ships its own); Menu sounds On/Off.

### 5.7 How the two screens divide the work

The rule everywhere: **the top screen explains or shows, the bottom screen is where you act** (and the only one
that takes touch).

| View | Top | Bottom |
|---|---|---|
| Home / library | The selected item, big: cover, title, stats, backdrop | The shelf, tabs, hints |
| Settings | Crumb, title, help, the value's help, a preview (theme thumbnails, accent caps) | The controls |
| Setup | The step's explanation and state | The choices |
| Keyboard | What is being typed and why | The field again and the keys |
| In a game | The game | Game panel / quick menu / companion |

Consequences on the Thor: the top screen is the larger, sharper screen and holds mostly prose; in Settings two
thirds of it is black (`thor-oled-settings-display`). The field being typed appears on both screens. The RG DS's
screens are the same size, so the split was balanced there.

---

## 6. Problems, ranked

Ranked by how many people hit it and how badly. Evidence is a screenshot in `screens/`, a code reference, or a review
finding ID (`docs/review/`).

### Severe

| # | Problem | Evidence |
|---|---|---|
| P-1 | **Taps on the PC games page change hidden Settings rows** (volume, theme, Wi-Fi off, Restart, Shut down) and never open the game. Every Thor user who touches that page hits it | SETX-01; `settings.cpp:1996-2110` has no `PCGAMES` case |
| P-2 | **The Home button's meaning is shown backwards.** The game panel's pills say "Home: Menu" and "Hold: quick settings"; the code does tap = quick menu, hold 2 s = menu. THOR-OS.md and `settings_quick.cpp` say "held for three seconds" | `thor-oled-game-panel`; `settings_gamepanel.cpp:1074`; `main.cpp:3395-3397`; `docs/THOR-OS.md:136-141` |
| P-3 | **No way back, and no visible way to Settings or the apps on the Thor's home.** B does nothing (`layout.cpp:2167`); START is never hinted; Files, Bshare, Store and PC games are in an "Apps" tab at the end of the strip | `thor-oled-home`, `thor-oled-home-tab-apps` |
| P-4 | **Mixed languages on screen.** Only es is near complete (~97 %); fi, it, ru, zh-cn cover ~55 % of the 2,267 lines. Untranslated sentences get single words swapped ("Your juego pauses", "Quit juego"), and Thor-only rows ("Fan, lights & speed", the quick menu, "Add to favourites") stay English even in Spanish | `thor-oled-es-settings-sleep`, `thor-oled-es-quick-menu`, `thor-oled-es-home`; `ui/assets/lang/*.tsv` line counts |
| P-5 | **The screensaver drains the Thor** (both panels at 30 fps, little cores at top clock, up to 9 min; forever on the charger) | PERF-01; `thor-oled-screensaver` |
| P-6 | **Steam download stuck at 0 %**, Stop ignored, no reason shown | AUX-04, AUX-05 |
| P-7 | **The menu freezes up to 60 s** reopening Choose games / Server during a request | SETX-04 |

### Major

| # | Problem | Evidence |
|---|---|---|
| P-8 | **Three drawing systems, three looks.** Shelf (theme JSON), Settings (code + switches), Store (separate). On the Thor, Speaker EQ and Screen colours still draw in the 4:3 canvas; the EQ chart overlaps the status bar | `thor-oled-page-speaker-eq`, `thor-oled-page-screen-colours`, `docs/img/readme/shot-store.png` |
| P-9 | **Most themes are 4:3 on the Thor.** Dark, Light, Carts and the ten Theme Studio themes draw a centred 640x480 canvas: pillar-boxed on the 16:9 top, small type (help ~19 px) | `thor-dark-home`, `thor-dark-settings-display`, `thor-carts-home` |
| P-10 | **Touch targets under recommended sizes on the Thor's bottom screen** (~16.5 px/mm): Settings rows 96 px = 5.8 mm tall; hint pills 72 px = 4.4 mm; tab labels ~60x30 px = 3.6x1.8 mm. Two-tap select-then-act on rows; no drag scrolling in layout themes; one finger only | `settings_v3.cpp:488`; CORE-05; THEMES.md "What it can't do" |
| P-11 | **The top screen is under-used on the Thor.** Settings, setup and Files put ~5 lines of help on a 1920x1080 panel and leave ~2/3 black, while the bottom screen scrolls 7 rows at a time | `thor-oled-settings-display`, `thor-oled-setup-2-wifi`, `thor-oled-files` |
| P-12 | **Button meanings change per screen** (3.3): START is Settings / Skip / Join / Done; X and Y have 7 meanings each; L/R 9 | 3.1 |
| P-13 | **Wrong empty-state text**: every collection (Recent, Apps) says "Y on a game adds it here" | `library.cpp:1284`; `thor-oled-home-tab-apps` |
| P-14 | **Thor screens say "RG DS"**: Bshare "Seen as RG DS Plus", shader help "4x4 on the RG DS Plus", Hotkeys "F + volume", game panel (Dark) "hold F" | `thor-oled-bshare`, `thor-oled-settings-bananads`, `thor-oled-settings-hotkeys`, `thor-dark-game-panel`; SET-05, LIB-14 |
| P-15 | **Naming collisions and duplicates** (4.3, 4.4): Network > Network, Box art > Box art > Box art, two RetroAchievements, two Hotkeys, Game mode vs Performance, Test versions vs Beta channel, Favourite vs Favorite | screenshots in 4.3 |
| P-16 | **Settings saved where nothing reads them / wrong lists on the Thor**: DS Widescreen, the DS emulator list ("DraStic"/melonDS) | SETX-02, SETX-05; `thor-oled-settings-nds` |
| P-17 | **Unsaved previews leak** into a resumed game (EQ, screen colours) | SETX-07 |
| P-18 | **Destructive actions confirmed only by "press A again"** with the hint in help text (Shut down, Restart, Delete game, Remove from the card, Reset) | `thor-oled-settings-power` |
| P-19 | **The Wi-Fi password is shown in clear** with no hide option; the title "Password for" loses the network name to the crumb | `thor-oled-keyboard-wifi-typed` |
| P-20 | **Scrolling Thor OLED's shelf is expensive** even on a desktop CPU: 10.9 ms average, 20 ms p95, 8 of 120 frames over 16.7 ms, 72 % of pixels redrawn (Dark on the same screens: 0.66 ms). On the Thor's cores this will drop frames | `bench 120 10 right`, section 7.2 |

### Minor

| # | Problem | Evidence |
|---|---|---|
| P-21 | Favourite shown as a star on the tab and a heart elsewhere | `thor-oled-home-tab-favourites` |
| P-22 | App tiles show game stats (Plays / Last played / Play time) and offer "Add to favourites" | Apps renders |
| P-23 | Setup step count varies ("8 of 10" / "7 of 9") | `thor-oled-setup-8-steam`, `thor-oled-setup-8-steam-qr` |
| P-24 | Long titles truncate on the top screen even with room to wrap | `thor-oled-settings-shown-systems` |
| P-25 | Help text shrinks to fit, so type size varies per row | `helpFit` (`settings.cpp:2953`) |
| P-26 | Wi-Fi's help contradicts itself ("Wi-Fi: Off…" over "Wi-Fi on") | `thor-oled-settings-network` |
| P-27 | Dark's quick menu draws Quit game as a choice row with chevrons | `thor-dark-quick-menu` |
| P-28 | Keyboard help says "L symbols", the key says "#+=" | `thor-oled-keyboard-wifi` |
| P-29 | The default login appears on screen in File sharing's help | `thor-oled-settings-file-sharing`; NET-05/06 |
| P-30 | Panels stay black after a game until a button press when DRM master is late | CORE-04 |

### Accessibility

| # | Problem | Evidence |
|---|---|---|
| A-1 | **Low-contrast states**: Dark's unselected face buttons 1.8:1; Light's line 2.3:1 and the yellow accent 1.6:1 on its background (the selection ring and track); Thor OLED's raised2 edges 1.3:1 define every card and row | 5.2 |
| A-2 | **Colour-only states**: inactive tabs are dimmer text only; the selected row is an accent ring only (Thor OLED `pick: outline`); a network's signal is bars in two greys; the low-battery LED colour | `thor-oled-home`, `thor-oled-page-wifi-networks` |
| A-3 | **Small text** in canvas themes on the Thor (help ~19 px ≈ 1.3 mm, hint keys ~16 px ≈ 1 mm); variable help size; the pixel face for titles and numbers (low legibility at small sizes, no lowercase distinctions) | `thor-dark-settings-display` |
| A-4 | **No text-size, contrast or reduced-motion setting**: Motion covers only the top screen's drift; fades, the bounce and the saver remain | 5.5 |
| A-5 | **Touch-only and gamepad-only gaps**: SETX-01's page is broken by touch; layout themes' lists can't be scrolled by touch; one finger only (CORE-05) | 3.2 |
| A-6 | **Sound as the only cue**: none found; every sound has a visual counterpart | — |

### Thor-specific

| # | Problem | Evidence |
|---|---|---|
| T-1 | OLED burn-in risk: the status bar (logo chip, version, clock), tab strip, L/R keycaps and the hint pills are static and bright on true black on both panels; the saver mitigates at the cost of P-5 | `thor-oled-home` |
| T-2 | The top screen is 16:9 and sharp but carries prose; the bottom (touch) carries everything interactive, at sub-6 mm targets | P-10, P-11 |
| T-3 | The 120 Hz top panel switches to 60 Hz and back around RetroArch games | PERF-07 |
| T-4 | The Home button is the Thor's only "system" key, and its two meanings are inverted on screen | P-2 |
| T-5 | Thor OLED's tabs home exists only on the Thor; the same theme on an RG DS has a different home (shelf) and hints (START Settings shown there, not on the Thor) | `rgdsplus-thor-oled-home` vs `thor-oled-home` |
| T-6 | Many systems (63 in the Thor's `systems.conf`) make the tab strip and Shown systems long | `thor-oled-settings-shown-systems` |

---

## 7. Constraints a redesign must keep

### 7.1 The theme format and the engine

- **The JSON theme format is a public contract**: users and the banana-themes repository have themes in the wild.
  Colour themes (`base`, `accent`, `colors`, `background`, `logo`, `icons`, `fonts`, `sounds`) and layout themes
  (`screens`, elements, expressions, hooks, `input`, `hints`, `behavior`, `extends`, `stage`, `vars`, `components`)
  must keep loading. `docs/theme.schema.json`, THEMES.md and the Theme Studio (browser and desktop) depend on it; the
  Theme Studio's live preview is banana-ui itself compiled for the web.
- New screens a theme should style need new hooks or `screens.<name>` entries; anything else stays code.
- **Elements** are rect, text, image, group, list, video; no rotation of boxes or text, no backdrop blur, no blend
  modes, no arbitrary masks, no drag lists (THEMES.md "What it can't do").
- **Fonts**: TTF through FreeType; Pixelify Sans and Inter built in. Pixel art must stay whole multiples
  (`pixelContain`).
- **Images**: PNG/JPEG up to 4096 px a side; decoded off the main thread by up to three workers.
- Colour themes don't reach Carts or the Store; any new look must say what happens to them.
- A theme that fails to load falls back to Dark silently (error in the log, or red text with `debug`).
- `home: "tabs"` is honoured only when the board is `thor`.

### 7.2 Performance budget

- **Software renderer** (`soft.cpp`): no GPU in the menu. Each screen's draw list is diffed against the last frame and
  only changed rectangles are redrawn; textures are run-length encoded so opaque runs are `memcpy`. Whatever is
  designed must be cheap to *not* redraw: still screens cost nothing, anything that reads `time` redraws at
  `behavior.fps`.
- **Measured** (this machine, a shared x86 host, `bench 120 10 right` = 120 frames scrolling every 10th):

  | Theme / device | Scrolling avg / p95 | Idle avg | Pixels redrawn while scrolling |
  |---|---|---|---|
  | Thor OLED, Thor screens | 10.9 / 20.1 ms (8 frames > 16.7) | 0.22 ms | 72 % |
  | Dark, Thor screens | 0.66 / 0.91 ms | 0.38 ms | 1.4 % |
  | Dark, RG DS Plus | 3.82 / 7.09 ms | 0.28 ms | 58 % |

  The Thor's frame also pays `PanelFit::blit` (rotating the 1440x1080 canvas into the portrait panel: ~2.5 ms on a
  PC, "several ms on an A510", review 08). The RG DS has four A55 cores; the Thor's menu runs on the A510s unless the
  clock boost is fixed (PERF-04). Budget: 16.7 ms a frame at 60 Hz including the blit; full-screen blended layers,
  scaled alpha sprites and continuously animated backgrounds are what break it (PERF-01, CORE-02).
- **Wakeups and battery**: the idle menu should not wake (CORE-01, CORE-07, PERF-06, PERF-08, PERF-09); a click
  sound keeps the DSP up 20 s (PERF-03).
- **Memory**: texture caches have budgets (8 MB at 1x times panel area); a game starting calls `trim()`.

### 7.3 Translations

- Strings are English in code and translated at draw time by lookup (`lang.cpp`, `ui/assets/lang/<code>.tsv`,
  columns part/context/English/translation). **Any wording change invalidates every language's line** for it;
  `tools/lang-extract.py` lists what's missing; translators work from a .docx (`tools/lang-to-docx.py`).
- Five languages: es (Pixelado Dev), fi, it, ru, zh-cn (CJK glyphs needed in the fonts).
- Placeholders (`{n}`, `{game}`, `%d`) must survive; layouts must fit longer languages (Finnish, Russian, Spanish run
  20-40 % longer; `helpcheck` checks help fits, at the cost of shrinking it).
- A theme's own `settings.help` texts are not translated.

### 7.4 Both device families

| | RG DS | RG DS Plus | AYN Thor |
|---|---|---|---|
| Panels | 2x 640x480 (4:3) | 2x 1024x768 | 1920x1080 AMOLED top + 1240x1080 AMOLED bottom, both portrait panels rotated |
| Touch | both screens | bottom only | bottom (menu); top under sway |
| Keys | D-pad, ABXY, L/R (L2/R2), START, SELECT, F, volume, power; no Home | + L3, no R3 | + sticks, L2/R2/L3/R3, Home under the bottom screen |
| Lid | yes (hall) | yes | clamshell (lid support depends on its hall sensor, unconfirmed in `hw/thor.conf`) |
| Default theme | Dark | Dark | Thor OLED (tabs home) |
| Board-only UI | SuperDrastic page | Second SD card | Screensaver, quick menu, Home menu, PC games, Steam, Home server and Steam setup slides, fan/lights |

A design must work at 640x480 (the smallest: ~9 px text today) and at 1920x1080 + 1240x1080 from one theme, or say
which theme each device gets. The 640x480 canvas units, `stage: "screen"` and the `u`/`v` vars are how that works now.

### 7.5 Gamepad-only operation

Every screen must be fully usable with the D-pad and face buttons: the RG DS Plus has a touchscreen only at the
bottom, external controllers have none, and the Thor's touch is a convenience. Held keys repeat (LEFT/RIGHT page in
lists) but never repeat into an action; actions are A alone and destructive ones need a second A. START and SELECT
are global in the browsing views (Settings, Search) and the Home button belongs to the system in a game. Navigation
must never trap the user: B must always lead out (today's exception: the Thor's tabs home, P-3).

### 7.6 Other fixed points

- The game handoff: banana-ui releases the panels (or leases them) to a game and takes them back; the quick menu is
  an overlay plane over a running game's bottom panel; anything drawn over a game must be cheap and must not stop it.
- The A/B boot slots and update UX (`update` script states), the setup's state file (`setup-step`), settings files'
  formats (`settings.conf`, `bananad.conf`, `superdrastic.conf`), and `systems.conf` (`run = banana:<page>` tiles).
- Headless rendering (`--headless --script`) is how the tests check the UI (`ui/tests/run.sh`, `ux.sh`,
  `setup-thor.sh`): pixel checks at given coordinates will need updating with any layout change.

---

## 8. Appendix: how the screenshots were made

```sh
make -C ui host                      # (a copy of ui/ built in a scratch directory)
ui/tests/fixture.sh /tmp/fx          # the made-up library
BANANA_BOARD=thor BANANA_THEMES=system/rootfs/usr/share/banana/themes \
BANANA_WIFI=ui/tests/fake-wifi.sh BANANA_BLUETOOTH=ui/tests/fake-bluetooth.sh BANANA_STEAM=ui/tests/fake-steam.sh \
BANANA_HANDHELD=<a script printing "fan leds gpuboost"> BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
ui/banana-ui --headless out/thor- --size 1440x1080 --screens 1920x1080,1240x1080 \
  --assets ui/assets/rnds --splash ui/assets/splash --banana ui/assets/banana \
  --systems buildroot/board/thor/systems.conf --roms /tmp/fx/roms --data /tmp/fx/data \
  --script "home 0; wait 2400; shot home; press start; settle; shot groups; section Display & sound; settle; shot display"
```

For the Apps tab the Thor `systems.conf`'s `/usr/share/banana/apps/<x>` folders were pointed at a scratch folder
holding `Files.app`, `Bshare.app`, `Store.app`, `Activity.app`, `Web browser.app`. The RG DS Plus renders use
`--size 1024x768` and `BANANA_BOARD=rgds-plus` with `system/rootfs/etc/banana/systems.conf`. Script commands used:
`home`, `press`, `wait`, `settle`, `shot`, `section`, `setup`, `setupat`, `card`, `quick`, `gamepanel`, `gshot`,
`gdown`, `pcgames`, `search`, `type`, `battery`, `saver`, `paused`, `splash`, `trans`, `outro`, `bench`,
`helpcheck` (`main.cpp:1202-1830`). Pairs were stacked top over bottom with ImageMagick and reduced to 256 colours.
