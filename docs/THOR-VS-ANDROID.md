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
| F6 | The Home key: `thor.conf` says 316 (`BTN_MODE`), the LineageOS layer measured the button under the screen as `KEY_F24` on `gpio-keys`, ROCKNIX's route reads `gpio-keys-ayn`. **Done here**: the own image's profile names both, `HW_HOME_KEY=316,194` (the pad's `BTN_MODE` and the AYN key's `KEY_F24` on `gpio-keys-ayn`, from the device tree), as ROCKNIX's `316,102,194`; an unreadable line now means 316, not `KEY_ESC`; tested in `input-test` and `thor-c.sh`; unverified on a Thor (`evtest` on both devices) | `thor.conf`, `ui/src/input.cpp`, `main.cpp` | C |
| F7 | RG DS assumptions left in the menu: splash and border sizes, `/dev/dri/card0`, panel millimetres in `nds/overlay.cpp`, `speaker_eq.cpp`, `bshare.cpp`. **Done here:** Bshare answered phones as an "RG DS Plus" (now "AYN Thor", tested); the DS overlay's tap margin takes the Thor's bottom screen as 75 mm across 1240 px. Fine as they are: the splash (any canvas but the RG DS's two gets the OLED boot), `kms.cpp` (every `/dev/dri/card*`), `speaker_eq.cpp` ("Handheld Tuned", no Thor profile yet), `sync.cpp` (the Thor's model isn't an RG DS's: the host name). The borders are RetroArch's (`run-retroarch`, F8) | `ui/src` | A |
| F8 | RG DS assumptions left in launchers: `run-ps1`, `run-gw`, `run-bank` read card0's mode; `run-retroarch`'s model check; `one-panel`'s Rockchip addresses | `usr/libexec/banana` | B |
| F9 | The pad in games: RetroArch's autoconfig for "AYN Odin2 Gamepad", the analog triggers, the standalone emulators' pad files. **Partly**: the image had no RetroArch profile for the Thor's pad (only the RG DS's and plugged-in pads'): `ayn_odin2_gamepad.cfg` now, buttons by place, L2/R2 as their axes (analog only in the driver), Home as the hotkey; the menu takes Home pressed with another button as a combination, not a tap (Home + Start quits RetroArch without the quick menu coming up); the standalone emulators already read SDL's line for the pad. Tested by `system/tests/pad-test.sh` (the profile against the kernel driver's keymap, the device tree's ids and SDL's line) and `input-test`. Left: Other systems > Buttons' L2/R2 jobs don't fire on the Thor (bananad reads `BTN_TL2`, the Thor's triggers are axes; bananad isn't on ROCKNIX); a trigger is pressed past three quarters of its travel in RetroArch. Unverified on a Thor; own image only (ROCKNIX ships its own profiles for InputPlumber's pad) | `usr/libexec/banana/run-*`, `buildroot/board/thor` | C |
| F10 | USB debugging gives root to anyone with a cable and is on by default with no sign of it in the menu | `usb-debug`, Settings | D |
| F11 | `rocknix/ROCKNIX` and `buildroot/board/thor/ROCKNIX` pin different ROCKNIX commits, unexplained | docs | D |
| F12 | `make test` fails before any change on the planning machine (7 checks): the Thor's screensaver ("the top screen's logos don't move", "the menu didn't come back after it"), the flight recorder ("no 'settings closed'", "no 'menu library: '"), and three network checks behind this machine's proxy ("ota: nodns", "sync: a bare address didn't find https on 443", "didn't try 8092 first"). Each is either a bug or a check that depends on the machine: found out and fixed. ("systems.history is out of date" was the shallow clone: it passes with the full history.) Because `make test` stops at the first failing script, Bshare's and Files' servers' tests did not run at all | `ui/tests/run.sh`, `ota.sh`, `sync.sh` | A, B, D |

## Stream A: display and the two screens

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| A1 | Night Light with a schedule; Extra Dim | Screen colours (a fixed adjustment, through the display's gamma table, which the Thor's display driver likely doesn't have) | **Night light**: warmth in steps, on by the clock (from/to) or always, fading in over minutes; each screen can be left out (a DS game's bottom screen stays true). The menu's own picture is tinted as it is drawn (works on KMS and under sway); in a game through the display's colour matrix (CTM) where the driver has one | **partly**: Display & sound > Night light (Thor only): Off / On / By the clock (from, to), warmth, screens; the menu's picture is multiplied per channel in `Display::present`'s copy of the damaged part (KMS and sway alike; off: no pass at all), checked once a second, fading over ten minutes in one-minute steps (tested headless by pixels with a fixed clock); a quick-menu tile steps Off / On / By the clock. In games the same tint goes to the CRTC's colour matrix (CTM) as a panel is leased to a game (set at the lease and at the game's return from the Home menu, taken off when the menu draws there; the conversion unit-tested): only on BananaOS's own image, only for games on a lease of the menu's device, never under sway or for a game given the device, nothing where the CRTC has no CTM. Left: the tint follows the clock only at a game's start. Unverified on a Thor (whether the DPU's CTM takes it) |
| A2 | Brightness slider per screen in the Mode tab; adaptive (no sensor on the Thor) | 10 steps per screen | Finer steps at the low end (OLED: 1 to 10% in ones), "both together" link, a floor for games in the dark | **partly**: the Thor's brightness rows and quick-menu sliders go 1% to 10% in ones, then in tens (the RG DS's ten steps as they were); `backlight push <who> <top> <bottom>` / `pop <who>` give other streams a named temporary level over the owner's, put back exactly (tested). Left: the "both together" link, a floor for games. Unverified on a Thor (that 1% of its AMOLEDs' range is visible) |
| A3 | 60/120 Hz toggle for the top screen, uneven pacing at 120 | none | **Refresh rate** of the top screen (the panel has 120 and 60 Hz modes; the bottom one 60 only), per system and per game: the menu at the one chosen, each game at the rate its system runs at, put back after | **partly**: Display & sound > Top screen refresh (the Thor's own image): the panel's / 60 / 120 Hz, `refresh_top`; `Display::open` takes the top panel's mode of the same size nearest that rate (refresh.cpp, unit-tested on the Thor's panels' modes), from the menu's next start or a game's end. Left: per system and per game (RetroArch's `video_refresh_rate`, run-wayland's sway mode), ROCKNIX (sway sets the mode). Unverified on a Thor |
| A4 | Mode tab: top only, bottom only, both; long-press turns the bottom screen off | "Bottom screen in games" on ROCKNIX only | **Screens**: which screens are lit in the menu and per system, from Settings and a quick-menu tile; a dark OLED panel draws nothing | **partly**: "Bottom screen in games" (auto/on/off) now also on BananaOS's own image, done by `game.d/20-screens` (dark for a one-screen system unless the game panel may be there, lit for the menu over a held game, back at the end; ROCKNIX keeps run-rocknix's), tested against a stand-in backlight. Left: the menu's own top-only/bottom-only, per-system choice, the quick tile, `one-panel` (Rockchip-only, unused on the Thor). Unverified on a Thor |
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
| C1 | Gamepad test, stick calibration | none | **Controller test** on both screens (sticks, triggers' travel, every button, both touchscreens' points) and **calibration** (centre, range, dead zone) that holds in every game, not only in the menu | **done here**: the test (Settings > System > Controls on the Thor, `settings_controls.cpp`): both sticks as dots in circles with their raw numbers, L2/R2's travel as bars, 19 buttons lit while held (the AYN key and Home included), a finger's dot on either screen; it reads the raw values input.cpp now keeps (`inputPad()`; the right stick and triggers are unmasked only while the page is up), B three times in a row leaves. Both routes (on ROCKNIX it shows InputPlumber's virtual pad, what games there get). **Calibration**: Start three times on the page, the sticks let go (A), rolled round their edges (A): what was measured goes to `banana/controls.conf` and `banana-pad` (a small C tool, `system/pad`, its own Buildroot package; nothing resident) writes each stick axis's centred range and dead zone onto the pad (EVIOCSABS), so SDL's emulators, Wine and RetroArch read the same centre; again at every game's start (`game.d/40-pad`, so a pad re-registered after a wake or a re-plug gets it back before it matters). Own image only: hidden on ROCKNIX, where games read InputPlumber's virtual pad. Tested in `thor-c.sh` (row only on the Thor, values injected with `padaxis`/`padkey`, the picture, leaving, the wizard's conf and the tool called) and `system/tests/banana-pad-test.sh` (the maths, the conf, the hook). Unverified on a Thor: EVIOCSABS on rsinput, and whether RetroArch's udev driver uses the new range (it reads it at open; its dead zone is its own); also on every input device's arrival (udev rule `61-banana-pad.rules`: the boot's, a wake's re-registration, a pad plugged in), unverified whether /data is mounted by the boot's coldplug (if not, the first game's start applies it) |
| C2 | Controller style Xbox/Standard; L2/R2 analog, digital or both; back-key remap | Swap A/B and X/Y for the DS; confirm button on ROCKNIX | **Button layout** for everything (Nintendo or Xbox positions) and triggers analog or digital, set where each emulator takes it; then any button to any other per system and per game (a remapper that runs only while a mapping is on; not on ROCKNIX, whose InputPlumber owns the pad) | **partly**: Other systems > Buttons > **Layout** (Nintendo: A the right button, as the pad's RetroArch profile; Xbox: A the bottom one) for every RetroArch game on the Thor's own image, a system's own Swap A/B turning it round for that system (`run-retroarch`'s `swap_ab`); tested in `pad-test.sh` and `thor-c.sh`. Not done: the menu's own confirm button on the own image (the Confirm button row exists for ROCKNIX; showing it here changes the first-time setup's controls slide, the lead's call), the triggers analog or digital (RetroArch binds them as axes, which every core reads as buttons too; the standalone emulators take SDL's axes), the standalone emulators' layout, and the any-button remapper. Unverified on a Thor |
| C3 | Virtual mouse (a stick as the pointer) | touch only in the browser and Wine | **Stick as a mouse** in the browser and PC games: pointer on a stick, clicks on the triggers, the wheel on the other stick | **done here**: Settings > System > Stick as a mouse (off by default; the Thor's own image). `game.d/41-mouse` runs `banana-pad mouse` from a PC game's or the browser's start to its end, stopped while the menu is over it: a pointer of its own through uinput ("banana-pad mouse"), the right stick moving it (a dead zone of a sixth, squared for fine moves, up to 1500 px/s), R2 a click, L2 a right-click, the left stick's up and down the wheel. The pad isn't grabbed: the game still has it (so the right stick also does whatever the game does with it). Not on ROCKNIX (InputPlumber has its own mouse mode). Tested in `banana-pad-test.sh` (the pointer's events from a file of the pad's, the hook's start and stop) and `thor-c.sh`. Unverified on a Thor: the compositor taking the uinput pointer, and the processes' control group |
| C4 | Touch-to-button "screen mapping" | none | **Keys for PC games**: the pad as keyboard and mouse per game from templates (WASD and mouse, arrows, point and click), edited in the game's sheet | **partly**: a PC game's `.pc` file takes `keys = wasd` or `keys = arrows` (`pc-games set <file> keys <template>`); `game.d/41-mouse` then runs `banana-pad mouse <template>` for that game: the pad's buttons as a keyboard's (WASD on the left stick, Space, E, R, F, Q, Tab, Shift, Ctrl, Esc, Enter, 1-4 on the d-pad; or the arrows on the stick and d-pad, Enter, Esc, Space, Tab, Page Up/Down) beside the stick as a mouse; point and click is the mouse alone (Stick as a mouse). No gptokeyb in the image to reuse. Tested in `banana-pad-test.sh` (key events from a file of the pad's, the hook picking the game's template) and `pc-games-test.sh`. Left: the row in the PC hub's sheet (it changes `setup-thor.sh`'s expected rows, which this stream doesn't own: for the lead); the pad is not grabbed, so a game that reads the pad too sees both. Unverified on a Thor |
| C5 | Vibration strength, four levels | none | Vibration strength and a test, where the kernel has the motor | **partly**: Settings > System > Vibration (Off, Low, Medium, High) on the Thor where `vibration caps` finds the PMIC haptics or the pad driver's `rumble_enable` parameter; Off switches the driver's rumble off, the others set the haptics device's gain (`banana-pad gain`, EV_FF FF_GAIN; the driver keeps it between 0x4000 and 0x7fff) and buzz once at the new strength as the test (`banana-pad buzz`). Tested in `thor-c.sh` and `system/tests/vibration-test.sh` (stand-in /sys and banana-pad). Applied when the haptics device comes (the same udev rule: `vibration boot`). Left: menu ticks (optional) not done; unverified on a Thor whether a game's own effect strength overrides the gain (patch 1002 sets the gain from an effect uploaded while one plays). Own image; on ROCKNIX the row shows where the same sysfs is there, unverified |
| C6 | Hotkeys fixed by each app | a Hotkeys page (read only) | **Home + button** shortcuts chosen by the owner: screenshot, quick save and load, fast-forward, the monitor strip, brightness | **partly**: Settings > System > Hotkeys has a row each on the Thor for Home + Up, Down, Left, Right, Select, L3 and R3 (the buttons RetroArch's profile leaves free beside its own Home hotkeys): nothing, brighter, dimmer (both screens a tenth, through `backlight`), a screenshot (stream A's `screenshot` tool when it lands; until then it does nothing and says so in the log), save state, load state, fast-forward (RetroArch's, down the game panel's command pipe). The menu's Home timing (`HomeTap`) finds the pair; `home-shortcut` does the rest, not waited for. Both routes (on ROCKNIX the d-pad comes as InputPlumber's hat, so only Select, L3 and R3 pair there; unverified). Tested in `thor-c.sh` (the rows, Thor only, the pair's action and the tool's call) and `system/tests/home-shortcut-test.sh`, `input-test`. Left: the monitor strip (stream B's function), save/load in the standalone emulators, the screenshot itself (A) |
| C7 | Controller focus follows the last-touched screen ("dead" controls) | the pad is always the game's or the menu's | Nothing to build: say it in the docs | had |
| C9 | Gyro as an input (sensor API) | none | Nothing: the Thor's motion sensor sits behind the audio DSP's sensor hub, which mainline Linux doesn't reach | not possible |
| C8 | External pads and keyboards; a keyboard layout chooser | pads by hot-plug; Bluetooth pads | A second player's pad order page; a USB or Bluetooth keyboard drives the menu and types in text fields | **partly**: a keyboard now types in the menu's text fields (Wi-Fi passwords, names, accounts): input.cpp gives each key of a keyboard (a device with A to Z) its character (`keyText`, the US layout, Shift held or not), the menu puts it in the field, Backspace takes one back (held, it repeats), Enter is Start (done). Arrows, Enter, Esc and Page Up/Down already drove the menu. Both routes. Tested in `input-test` (the characters) and `thor-c.sh` (Backspace in the setup's name field, through the `typeback` verb: the key's path from evdev to the field can't be driven headless). Left: other keyboard layouts, and the second player's pad order page. Unverified on a Thor |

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
