# BananaOS on the AYN Thor against Android: the gaps, and the plan to close them

The Thor ships with Android 13 and AYN's own layer over it ("Thor Settings", the control centre on the bottom screen,
the floating side bar). This page lists what that gives its owner, what BananaOS's own image (`docs/THOR-OS.md`) has
for each, and what is being built to match it and go past it. It is the working plan of four parallel streams; each
keeps its own section below up to date as its items land.

**Nothing here has run on a Thor.** Every item is written and checked on a PC (headless renders of the menu, tools
against a stand-in `/sys`), and says so. States, as in `docs/THOR-LINEAGE-PARITY.md`:

| State | Meaning |
|---|---|
| **had** | BananaOS did this before the plan |
| **done here** | written, with a host test; on a Thor **unverified** |
| **partly** | some of it written; what is left is said |
| **open** | planned, not started |
| **not possible** | no route on this kernel or hardware; why is said |

## Ground rules for every item

- A feature is a row or page in Settings (or a tile of the quick menu), a tool in `usr/libexec/banana/` that does the
  work and can be tested against stand-ins (`BANANA_SYS`, `BANANA_DATA`, `BANANA_RUN`), and a test. No feature without
  a test that fails when the feature is taken out.
- Nothing resident for a feature that is off (THOR-OS.md, "Memory"). A daemon is the last resort; `bananad` and the
  menu already run.
- A row appears only where the hardware has the thing (the `handheld caps` pattern): the RG DS's menus must not
  change. `make test` stays green for the RG DS sizes.
- Hardware names come from the hardware profile (`etc/banana/hw/thor.conf`), not from the scripts.
- "Better than Android" is said concretely per item: what the owner can do here that they can't there.
- What can't be proven without the handheld is marked **unverified**, with what to look at on a Thor.
- The Thor has two routes (`docs/THOR-OS.md`: BananaOS's own image; `docs/THOR-ROCKNIX.md`: ROCKNIX with the menu
  as its frontend, the one that runs on a Thor today). The tools are shared: each item says which route it covers,
  and covers both where it can.

## To fix (found while planning)

| # | What | Where | Stream |
|---|---|---|---|
| F1 | `bluetooth` loads the RTL8821CS's modules on uart1; the Thor's WCN7850 is QCA on its own UART and is bound by the device tree | `usr/libexec/banana/bluetooth` | D |
| F2 | CI's "Shell scripts parse" runs `sh -n` on `tools/rocknix-sideload.sh`, a bash script: the step fails | `.github/workflows/ci.yml` | D |
| F3 | `rocknix/tests/thor.sh`'s usb-debug checks fail or flake ("status: down", "a second up") | `rocknix/tests` | D |
| F4 | `hwd-test.sh` fails under a long `TMPDIR` (the socket's path) | `android/system/hwd/tests` | D |
| F5 | The sleep tests fake only the RG DS's `/sys`: no Thor fixture (two backlights by DSI name, clusters, the fan, the rings) | `system/bananad/tests` | B |
| F6 | The Home key: `thor.conf` says 316 (`BTN_MODE`), the LineageOS layer measured the button under the screen as `KEY_F24` on `gpio-keys`, ROCKNIX's route reads `gpio-keys-ayn` | `thor.conf`, `ui/src/input.cpp`, `main.cpp` | C |
| F7 | RG DS assumptions left in the menu: splash and border sizes, `/dev/dri/card0`, panel millimetres in `nds/overlay.cpp`, `speaker_eq.cpp`, `bshare.cpp`. **Done here:** Bshare answered phones as an "RG DS Plus" (now "AYN Thor", tested); the DS overlay's tap margin takes the Thor's bottom screen as 75 mm across 1240 px. Fine as they are: the splash (any canvas but the RG DS's two gets the OLED boot), `kms.cpp` (every `/dev/dri/card*`), `speaker_eq.cpp` ("Handheld Tuned", no Thor profile yet), `sync.cpp` (the Thor's model isn't an RG DS's: the host name). The borders are RetroArch's (`run-retroarch`, F8) | `ui/src` | A |
| F8 | RG DS assumptions left in launchers: `run-ps1`, `run-gw`, `run-bank` read card0's mode; `run-retroarch`'s model check; `one-panel`'s Rockchip addresses | `usr/libexec/banana` | B |
| F9 | The pad in games: RetroArch's autoconfig for "AYN Odin2 Gamepad", the analog triggers, the standalone emulators' pad files | `usr/libexec/banana/run-*`, `buildroot/board/thor` | C |
| F10 | USB debugging gives root to anyone with a cable and is on by default with no sign of it in the menu | `usb-debug`, Settings | D |
| F11 | `rocknix/ROCKNIX` and `buildroot/board/thor/ROCKNIX` pin different ROCKNIX commits, unexplained | docs | D |
| F12 | `make test` fails before any change on the planning machine (7 checks): the Thor's screensaver ("the top screen's logos don't move", "the menu didn't come back after it"), the flight recorder ("no 'settings closed'", "no 'menu library: '"), and three network checks behind this machine's proxy ("ota: nodns", "sync: a bare address didn't find https on 443", "didn't try 8092 first"). Each is either a bug or a check that depends on the machine: found out and fixed. ("systems.history is out of date" was the shallow clone: it passes with the full history.) Because `make test` stops at the first failing script, Bshare's and Files' servers' tests did not run at all | `ui/tests/run.sh`, `ota.sh`, `sync.sh` | A, B, D |

## Stream A: display and the two screens

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| A1 | Night Light with a schedule; Extra Dim | Screen colours (a fixed adjustment, through the display's gamma table, which the Thor's display driver likely doesn't have) | **Night light**: warmth in steps, on by the clock (from/to) or always, fading in over minutes; each screen can be left out (a DS game's bottom screen stays true). The menu's own picture is tinted as it is drawn (works on KMS and under sway); in a game through the display's colour matrix (CTM) where the driver has one | **partly**: Display & sound > Night light (Thor only): Off / On / By the clock (from, to), warmth, screens; the menu's picture is multiplied per channel in `Display::present`'s copy of the damaged part (KMS and sway alike; off: no pass at all), checked once a second, fading over ten minutes in one-minute steps (tested headless by pixels with a fixed clock); a quick-menu tile steps Off / On / By the clock. In games the same tint goes to the CRTC's colour matrix (CTM) as a panel is leased to a game (set at the lease and at the game's return from the Home menu, taken off when the menu draws there; the conversion unit-tested): only on BananaOS's own image, only for games on a lease of the menu's device, never under sway or for a game given the device, nothing where the CRTC has no CTM. Left: the tint follows the clock only at a game's start. Unverified on a Thor (whether the DPU's CTM takes it) |
| A2 | Brightness slider per screen in the Mode tab; adaptive (no sensor on the Thor) | 10 steps per screen | Finer steps at the low end (OLED: 1 to 10% in ones), "both together" link, a floor for games in the dark | **partly**: the Thor's brightness rows and quick-menu sliders go 1% to 10% in ones, then in tens (the RG DS's ten steps as they were); `backlight push <who> <top> <bottom>` / `pop <who>` give other streams a named temporary level over the owner's, put back exactly (tested); Settings' and the quick menu's brightness go through `backlight set` wherever the tool is (both boards), and the owner's change takes that screen back from every push, so a pop never jumps back (tested). Left: the "both together" link, a floor for games. Unverified on a Thor (that 1% of its AMOLEDs' range is visible) |
| A3 | 60/120 Hz toggle for the top screen, uneven pacing at 120 | none | **Refresh rate** of the top screen (the panel has 120 and 60 Hz modes; the bottom one 60 only), per system and per game: the menu at the one chosen, each game at the rate its system runs at, put back after | **partly**: Display & sound > Top screen refresh (the Thor's own image): the panel's / 60 / 120 Hz, `refresh_top`; `Display::open` takes the top panel's mode of the same size nearest that rate (refresh.cpp, unit-tested on the Thor's panels' modes), from the menu's next start or a game's end. Left: per system and per game (RetroArch's `video_refresh_rate`, run-wayland's sway mode), ROCKNIX (sway sets the mode). Unverified on a Thor |
| A4 | Mode tab: top only, bottom only, both; long-press turns the bottom screen off | "Bottom screen in games" on ROCKNIX only | **Screens**: which screens are lit in the menu and per system, from Settings and a quick-menu tile; a dark OLED panel draws nothing | **partly**: Display & sound > Screens in the menu (Thor): Both / Top only (`screens`; the bottom one dark through `backlight off 1` now, at the menu's start and after every game, on ROCKNIX too). Games: "Bottom screen in games" (auto/on/off) and per system `bottom_in_games.<system>` from the quick menu's Bottom screen tile over a game (Auto/Lit/Dark), done by `game.d/20-screens` on BananaOS's own image (decided at the start and again as the game goes on after the Home menu; lit for the menu over a held game) and by run-rocknix on ROCKNIX (at the next game's start); the Thor only. Tested (24 hook checks with a stand-in backlight, the row and the tile headless). Left: bottom only in the menu (the menu's lists and touch are on the bottom screen), `one-panel` (the RG DS's, Rockchip-only). Unverified on a Thor |
| A5 | DP output modes, "turn off handheld screen", "no auto sleep" docked | none | **External display**: the top screen's picture on a monitor or TV when one is plugged in, the handheld's screens dimmed or off, no idle sleep while docked | **partly**: on BananaOS's own image (KMS) a monitor on the USB-C port's DisplayPort, connected when the menu opens the display (its start, a game's end), shows the top screen's picture fitted with black bars, on a CRTC the panels don't use, one buffer updated with the top's damage (`openExternal`; BANANA_EXTERNAL=off never, =on any connector type); the fitting tested, the DRM side not. Left: hotplug while the menu runs, a game on the monitor, "Handheld screens when docked", no idle sleep docked (bananad's: asked of stream B), ROCKNIX (sway). Unverified on a Thor |
| A6 | Screenshot of one screen (both only with Mjolnir); markup | none | **Screenshots of both screens as one picture** (or each), from a button combination anywhere, kept on the card per game, shown in Files, with a notice | **partly**: both screens as one PNG (top above bottom, centred, black between) in `<card>/screenshots/<system>/<game>-<time>.png` (the card: the roms folder's parent), from the quick menu's Screenshot tile over a game, with a notice; in the menu from its own canvases (tested headless), over a game from the leased panels' scanout buffers (KMS, BananaOS's image: linear XRGB/ARGB/XBGR/ABGR8888 only, a compressed (UBWC) buffer says "this game's picture can't be captured") or grim (ROCKNIX, sway; the bottom shows the quick sheet). Unverified on a Thor. Left: the button combination (stream C wires main.cpp's `takeScreenshotNow`), Files shows the PNGs as files with no preview |
| A7 | Screen recording; AYN's game recording | none | Recording the menu and, where the display allows it, a game to a file on the card. Last in the stream: the image's FFmpeg has no H.264 encoder and the chip's hardware encoder is not configured (`MEDIA_SUPPORT` off) | open |
| A8 | Anti-image-retention sweep line (mistaken for a fault); "OLED Ultra Black" | screensaver of falling bananas | **OLED care**: the status bar and the game panel's fixed parts shift a pixel now and then; the screensaver also while a game is held; no sweep line | **partly**: Display & sound > Pixel shift (on by default on the Thor, `oled_shift`): the whole menu picture one pixel off its place, round four places, one every three minutes, done in the same pass as Night light (`Display::present` moves the damage with it; the uncovered strip black), tested headless by pixels. Left: the game panel's fixed parts in games (the same pass covers it while the menu draws the bottom screen), the screensaver while a game is held. Unverified on a Thor |
| A9 | Colour correction, inversion, greyscale (accessibility); colour modes | Screen colours | Colour filters as presets of Screen colours: greyscale, three colour-blindness corrections, saturation ("Natural / Vivid" for the AMOLED) | **partly**: Display & sound > Colour filter (Thor only): Off, Greyscale, Red-weak, Green-weak, Blue-weak (daltonising: Machado et al.'s simulation, Fidaner's shift, in sRGB values), Vivid; a 3x3 matrix in the same software pass as Night light (KMS and sway), tested headless by pixels. In games through the CTM as Night light (same limits). Left: a row of its own rather than inside Screen colours. Unverified on a Thor |
| A10 | Font and display size | fixed | **Text size**: the menu's and Settings' text in three sizes | open |
| A11 | Wallpaper per screen (bottom-only wallpaper since 1.0.0.360) | themes | **A picture of your own** behind each screen of the Thor's theme, from the card, dimmed for the OLED | open |

## Stream B: battery, charging, heat, speed

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| B1 | Charge limit; "Charge Separation" (bypass), badly explained | none | **Charge limit** (80/85/90/100%) and **play from the charger** where the kernel offers them, each explained in one line, with what happens asleep | open |
| B2 | Battery usage per app, percentage; health only from Android 15 | icon and % | **Battery page**: health (capacity against design), cycles, temperature, watts now, time left from the last minutes' draw, a day's graph, and what each game drew (watts and hours per charge) | open |
| B3 | Fan Quiet/Smart/Sports, custom, editable curve, CPU or GPU as the reference | three curves and custom (ROCKNIX's) | **Fan curve editor**: five points dragged on the bottom screen, the reference chosen (processor, graphics, the hottest), the fan's speed shown live; silent below a temperature | open |
| B4 | Three performance modes; no per-game profiles (OdinTools adds them) | performance mode per system and per game | **A game's profile**: performance, fan, lights, brightness and refresh rate together, put back when the game ends | open |
| B5 | Battery Saver with a schedule | none | **Battery saver** at a chosen level: lower clocks, dimmer, lights off, 60 Hz, said in a notice, undone on the charger | open |
| B6 | Live monitor (FPS, temperatures, fan, clocks, watts, RAM) floating over a game | the quick menu's meters | **Monitor strip**: the meters as a strip on the bottom screen while a one-screen game plays (nothing over the game's picture), and a log to a file for comparing settings | open |
| B7 | Lid fixes: power button off when closed, no wake on a charger when closed | lid sleeps | The same guarantees, tested, on BananaOS's own image (bananad): closed means asleep whatever is plugged or pressed. (Turning off when warm in a bag would need the clock chip's wake, which the Thor doesn't have) | open |
| B8 | Scheduled power off and on (some OEMs) | power off after sleeping | Kept. Waking by the clock is not possible: this kernel has no RTC wake alarm on the chip (`docs/THOR-PORT.md`) | had |
| B10 | Sleep that works (with complaints: woke in a pocket, uneven wake) | bananad's suspend, unproven on this chip; ROCKNIX's own sleep on its route | **Stand-by** that needs no kernel suspend: screens off, the game frozen, radios down, the lowest clocks, fan and lights off, power off after the chosen time; the power key or the lid brings everything back | open |
| B9 | "Clean memory", virtual RAM | zram, nothing resident | A memory row in About (used, compressed, the largest programs); nothing to clean by design | open |

## Stream C: controls

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| C1 | Gamepad test, stick calibration | none | **Controller test** on both screens (sticks, triggers' travel, every button, both touchscreens' points) and **calibration** (centre, range, dead zone) that holds in every game, not only in the menu | open |
| C2 | Controller style Xbox/Standard; L2/R2 analog, digital or both; back-key remap | Swap A/B and X/Y for the DS; confirm button on ROCKNIX | **Button layout** for everything (Nintendo or Xbox positions) and triggers analog or digital, set where each emulator takes it; then any button to any other per system and per game (a remapper that runs only while a mapping is on; not on ROCKNIX, whose InputPlumber owns the pad) | open |
| C3 | Virtual mouse (a stick as the pointer) | touch only in the browser and Wine | **Stick as a mouse** in the browser and PC games: pointer on a stick, clicks on the triggers, the wheel on the other stick | open |
| C4 | Touch-to-button "screen mapping" | none | **Keys for PC games**: the pad as keyboard and mouse per game from templates (WASD and mouse, arrows, point and click), edited in the game's sheet | open |
| C5 | Vibration strength, four levels | none | Vibration strength and a test, where the kernel has the motor | open |
| C6 | Hotkeys fixed by each app | a Hotkeys page (read only) | **Home + button** shortcuts chosen by the owner: screenshot, quick save and load, fast-forward, the monitor strip, brightness | open |
| C7 | Controller focus follows the last-touched screen ("dead" controls) | the pad is always the game's or the menu's | Nothing to build: say it in the docs | had |
| C9 | Gyro as an input (sensor API) | none | Nothing: the Thor's motion sensor sits behind the audio DSP's sensor hub, which mainline Linux doesn't reach | not possible |
| C8 | External pads and keyboards; a keyboard layout chooser | pads by hot-plug; Bluetooth pads | A second player's pad order page; a USB or Bluetooth keyboard drives the menu and types in text fields | open |

## Stream D: system, storage, network, notices, access, safety

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| D1 | Notification shade, history, Do Not Disturb | a low-battery notice | **Notices**: any tool can post one; shown small on the top screen in the menu, held back while a game plays (no pop-ups over a game unless asked for), kept in a list | open |
| D2 | Date and time: network or manual | time zone only | **Date & time**: from the network when there is one, set by hand when there isn't, written to the clock chip | open |
| D3 | Storage: usage by kind, free up space, format SD | none (second SD page) | **Storage**: the card by system, saves, box art, PC games, caches; clear a cache; the largest games; eject and format the second card | open |
| D4 | USB mode: file transfer (MTP), charge only, tethering | USB debugging (root) always on | **USB connection**: charge only, the card to a computer, debugging; asked for in a notice when a cable goes in; debugging off unless switched on (F10) | open |
| D5 | Airplane mode; hotspot; VPN; Private DNS | Wi-Fi and Bluetooth switches | **Flight mode** (one switch, remembered). A hotspot and a WireGuard connection from a file on the card need kernel options the image turns off (netfilter and NAT, WireGuard, TUN) and packages it doesn't have: added to the Thor's fragment and defconfig, the tools written against stand-ins, last in the stream | open |
| D6 | Google backup | saves to a home server (RomM) | **Backup**: settings, saves and states into one file on the card or a server of Files, by hand or weekly; restored from the first-time setup | open |
| D7 | Mono audio, balance; a volume per output | one volume | Mono sound and left/right balance; the volume remembered per output (speakers, the jack, each Bluetooth device), so headphones never start at the speakers' level | open |
| D8 | PIN lock; guest and restricted users; Family Link | none | **Lock**: a PIN (buttons, not digits to type) at wake and start; **a child's handheld**: systems hidden, Settings behind the PIN, play time per day from Activity's count | open |
| D9 | Developer options; bug report; safe mode | flight recorder | **Report**: one file with the logs, `hw-probe` and the settings, made from the menu onto the card; a safe start (a button held at boot: default theme, no extras) | open |
| D10 | "Thor OTA"; changelog on Discord | A/B update from GitHub | What is new shown before installing; kept | open |
| D11 | Per-app language | menu language | Kept | had |
| D12 | Game streaming apps (Moonlight, Steam Link): for many the main use of the handheld | none | **Moonlight** in the image: a PC's games streamed, started from the Apps tab under the compositor, paired from the menu. A package recipe and launcher that can't be built or tried here | open |

## Left out of this plan, and why

| Android has | Why it isn't here |
|---|---|
| Android apps (streaming video, the Play Store) | A different system: BananaOS has the web browser, the Store and PortMaster. An Android container (Waydroid) needs kernel options and a 1 GB image; not planned |
| Steam Link, GeForce Now | Closed programs with no ARM Linux build to ship; Moonlight (D12) is the open route |
| A video and music player | The image has FFmpeg; a player page in Files is after this plan |
| Miracast, Quick Share | Bshare (LocalSend) covers files; casting is not planned |
| Alarms, timers, widgets | Not a handheld's job; themes cover the home screen |
| Find My Device, Play Protect, Family Link's cloud side | Need an account service BananaOS doesn't have and doesn't want |
| Gyro | Not reachable on this kernel (C9) |
| The internal storage | It holds Android, encrypted. BananaOS runs from the card and leaves it alone; Storage says so |
| Charging while switched off | The bootloader's business (OpenABL starts the system when power comes); to look at on a Thor |
| Waking by the clock, turning off when too warm in a bag | No RTC wake alarm on this kernel |

## The order of work

Each stream starts with its fixes, then takes its items in this order (what an owner would miss first, and what
can be proven on a PC, first):

- **A**: F12 (the screensaver's check), F7, A6 screenshots, A1 night light, A4 screens, brightness's one interface
  with A2, A8 OLED care, A9 colour filters, A11 a picture of your own, A3 refresh rate; last A5 external display,
  A10 text size, A7 recording.
- **B**: F12 (the recorder's check), F5, F8, B2 battery page, B10 stand-by, B3 fan curve, B4 a game's profile, B5
  battery saver, B1 charge limit, B6 monitor strip; last B7 lid, B9 memory row.
- **C**: F6, F9, C1 controller test and calibration, C6 shortcuts, C5 vibration, C2 button layout; last C3 stick as
  a mouse, C4 keys for PC games, C8 pads and keyboards.
- **D**: F2, F3, F4, F12 (the network checks), F1, D1 notices, D2 date and time, D3 storage, D4 USB connection with
  F10, D9 report and safe start, D6 backup, D7 mono and balance, flight mode; last D8 lock, D12 Moonlight, D10, F11, the
  hotspot and WireGuard.

Rounds of about ninety minutes; between them the lead merges the four branches, runs `make test` and the system
tests, and reviews each stream's diff before the next round starts from the merged branch. The last round is review
fixes, the translations' extraction (`tools/lang-extract.py`) and the docs (`docs/THOR-OS.md`, the README's Thor
part).

## How the work is run

Four streams work at once, each in its own git worktree, on files it owns: new pages go in new files
(`ui/src/settings_<name>.cpp`), new tools in new files, new tests in the stream's own script
(`ui/tests/thor-<stream>.sh`, `system/tests/<name>-test.sh`). Shared files (`settings.cpp`, `settings.h`, `main.cpp`)
get only the few lines that hook a new file in, each under its stream's marker comment. What a feature does around
a game (a profile applied and put back, the battery's count per game) is a file in `usr/libexec/banana/game.d/`,
run by the menu through `game-hook` when a game starts, ends, is held under the menu and goes on. The menu does
what must also work on the ROCKNIX route, where `bananad` doesn't run. Each item is one commit with its test, and the stream's rows above
updated. The streams are merged into the branch between rounds, after `make test` and the system tests pass.
