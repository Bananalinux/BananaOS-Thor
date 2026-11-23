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
| F1 | `bluetooth` loads the RTL8821CS's modules on uart1; the Thor's WCN7850 is QCA on its own UART and is bound by the device tree. **Done here** (BananaOS's own image; ROCKNIX's path, its systemd units, unchanged): the modules come from hw.conf (`HW_BT_MODULES`), the Thor's profile adds `HW_BT_RFKILL=yes` (its radio unblocked at up, blocked at down), rcS unloads what udev loaded at boot while Bluetooth is off (`bluetooth off`), no D-Bus of its own on a PipeWire board, and the chip's firmware (`qca/hmtbtfw20.tlv`, `hmtnv20.*`, which no package installed) joins thor-gpu-firmware's files. Test `system/tests/bluetooth-test.sh`. Unverified on a Thor: that hci0 appears and the firmware loads (`dmesg | grep -i qca`), that the rfkill entry is type `bluetooth` | `usr/libexec/banana/bluetooth` | D |
| F2 | CI's "Shell scripts parse" runs `sh -n` on `tools/rocknix-sideload.sh`, a bash script: the step fails. **Fixed**: `tools/shell-parse.sh` parses each script with the shell its `#!` line names (bash or sh; Python skipped); test `system/tests/shell-parse-test.sh` | `.github/workflows/ci.yml` | D |
| F3 | `rocknix/tests/thor.sh`'s usb-debug checks fail or flake ("status: down", "a second up"). **Fixed** as far as reproduced: on a plain path it passed 30 runs here (also 4 at once); the same failures came from a temporary folder with a space in its name (the stand-ins' unquoted paths, `usb-debug`'s unquoted `$UG`) and from a `BANANA_USBGADGET`/`BANANA_SYSTEMCTL` left in the caller's environment (the stand-ins were found on PATH). Test `system/tests/rocknix-usb-debug-test.sh` | `rocknix/tests` | D |
| F4 | `hwd-test.sh` fails under a long `TMPDIR` (the socket's path). **Fixed**: the socket goes in a short folder of its own in /tmp when the trees' folder is deeper than 80 bytes; test `system/tests/hwd-long-tmpdir-test.sh` | `android/system/hwd/tests` | D |
| F5 | The sleep tests fake only the RG DS's `/sys`: no Thor fixture (two backlights by DSI name, clusters, the fan, the rings) | `system/bananad/tests` | B |
| F6 | The Home key: `thor.conf` says 316 (`BTN_MODE`), the LineageOS layer measured the button under the screen as `KEY_F24` on `gpio-keys`, ROCKNIX's route reads `gpio-keys-ayn` | `thor.conf`, `ui/src/input.cpp`, `main.cpp` | C |
| F7 | RG DS assumptions left in the menu: splash and border sizes, `/dev/dri/card0`, panel millimetres in `nds/overlay.cpp`, `speaker_eq.cpp`, `bshare.cpp` | `ui/src` | A |
| F8 | RG DS assumptions left in launchers: `run-ps1`, `run-gw`, `run-bank` read card0's mode; `run-retroarch`'s model check; `one-panel`'s Rockchip addresses | `usr/libexec/banana` | B |
| F9 | The pad in games: RetroArch's autoconfig for "AYN Odin2 Gamepad", the analog triggers, the standalone emulators' pad files | `usr/libexec/banana/run-*`, `buildroot/board/thor` | C |
| F10 | USB debugging gives root to anyone with a cable and is on by default with no sign of it in the menu. **Partly fixed** (D4): it is a visible choice in Settings > System > USB connection, with the warning in its help; on by default only through `thor.conf`'s one `HW_USB_MODE=debug` line while the image is in bring-up (a release sets `charge`) | `usb-debug`, Settings | D |
| F11 | `rocknix/ROCKNIX` and `buildroot/board/thor/ROCKNIX` pin different ROCKNIX commits, unexplained. **Intended** (commit b27b183 and docs/THOR-ROCKNIX.md: the route was moved to ROCKNIX's next `4fc79d7c` and checked against it; the Buildroot kernel's pin `6cf94dba` moves only with its kernel patches). Now each pin file says so and names the other, and the kernel sync keeps that comment; test `system/tests/rocknix-pins-test.sh` | docs | D |
| F12 | `make test` fails before any change on the planning machine (7 checks): the Thor's screensaver ("the top screen's logos don't move", "the menu didn't come back after it"), the flight recorder ("no 'settings closed'", "no 'menu library: '"), and three network checks behind this machine's proxy ("ota: nodns", "sync: a bare address didn't find https on 443", "didn't try 8092 first"). Each is either a bug or a check that depends on the machine: found out and fixed. ("systems.history is out of date" was the shallow clone: it passes with the full history.) Because `make test` stops at the first failing script, Bshare's and Files' servers' tests did not run at all. **The network checks (D): the machine, not bugs, fixed.** "nodns" ran through the sandbox's HTTPS proxy, which looks the name up itself, so curl never saw a DNS failure: the case now runs without proxy variables, as on the handheld. The bare-address checks ran in a network namespace whose loopback `ip` should bring up, and this machine has no `ip`: Python's SIOCSIFFLAGS call does it where `ip` is missing, and the case is skipped (not failed) if neither can | `ui/tests/run.sh`, `ota.sh`, `sync.sh` | A, B, D |

## Stream A: display and the two screens

| # | Android / AYN | BananaOS before | What is built, and how it is better | State |
|---|---|---|---|---|
| A1 | Night Light with a schedule; Extra Dim | Screen colours (a fixed adjustment, through the display's gamma table, which the Thor's display driver likely doesn't have) | **Night light**: warmth in steps, on by the clock (from/to) or always, fading in over minutes; each screen can be left out (a DS game's bottom screen stays true). The menu's own picture is tinted as it is drawn (works on KMS and under sway); in a game through the display's colour matrix (CTM) where the driver has one | open |
| A2 | Brightness slider per screen in the Mode tab; adaptive (no sensor on the Thor) | 10 steps per screen | Finer steps at the low end (OLED: 1 to 10% in ones), "both together" link, a floor for games in the dark | open |
| A3 | 60/120 Hz toggle for the top screen, uneven pacing at 120 | none | **Refresh rate** of the top screen (the panel has 120 and 60 Hz modes; the bottom one 60 only), per system and per game: the menu at the one chosen, each game at the rate its system runs at, put back after | open |
| A4 | Mode tab: top only, bottom only, both; long-press turns the bottom screen off | "Bottom screen in games" on ROCKNIX only | **Screens**: which screens are lit in the menu and per system, from Settings and a quick-menu tile; a dark OLED panel draws nothing | open |
| A5 | DP output modes, "turn off handheld screen", "no auto sleep" docked | none | **External display**: the top screen's picture on a monitor or TV when one is plugged in, the handheld's screens dimmed or off, no idle sleep while docked | open |
| A6 | Screenshot of one screen (both only with Mjolnir); markup | none | **Screenshots of both screens as one picture** (or each), from a button combination anywhere, kept on the card per game, shown in Files, with a notice | open |
| A7 | Screen recording; AYN's game recording | none | Recording the menu and, where the display allows it, a game to a file on the card. Last in the stream: the image's FFmpeg has no H.264 encoder and the chip's hardware encoder is not configured (`MEDIA_SUPPORT` off) | open |
| A8 | Anti-image-retention sweep line (mistaken for a fault); "OLED Ultra Black" | screensaver of falling bananas | **OLED care**: the status bar and the game panel's fixed parts shift a pixel now and then; the screensaver also while a game is held; no sweep line | open |
| A9 | Colour correction, inversion, greyscale (accessibility); colour modes | Screen colours | Colour filters as presets of Screen colours: greyscale, three colour-blindness corrections, saturation ("Natural / Vivid" for the AMOLED) | open |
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
| D1 | Notification shade, history, Do Not Disturb | a low-battery notice | **Notices**: any tool can post one; shown small on the top screen in the menu, held back while a game plays (no pop-ups over a game unless asked for), kept in a list. `usr/libexec/banana/notify [--icon <glyph>] [--game] <title> [text]` drops a file in `/run/banana/notices`; the menu takes them once a second, keeps the last 100 in `banana/notices.log`, shows each for 4 s as a banner on the top screen (a press hides it and those waiting), and Settings > System > Notices lists them newest first (X twice clears). While a game plays the menu's loop doesn't run, so they wait and come when it is back. Do not disturb and Notices in games rows (Thor only). Both routes (the menu is the same; `notify` is in ROCKNIX's tool list). Left: a `--game` notice over a running game (the row is there; it waits for the menu as the others for now), the icon on the banner, the existing ad-hoc notices not converted. Test `ui/tests/thor-d.sh` | partly |
| D2 | Date and time: network or manual | time zone only | **Date & time**: from the network when there is one, set by hand when there isn't, written to the clock chip. Settings > System (the Thor, BananaOS's own image; hidden on ROCKNIX, whose services keep the time): Automatic time (`time_auto`; `wifi` skips its ntpd when off, on again syncs at once) and a Date & time page (year, month, day, hour, minute with the pad; A runs `usr/libexec/banana/datetime set`: `date -s`, then `hwclock -w`, and turns the automatic time off). Tests `system/tests/datetime-test.sh`, `ui/tests/thor-d.sh`. Left: the Time zone row stays where it was (not moved onto the page); `wifi`'s skip is untested (its paths are fixed). Unverified on a Thor: the clock chip written (`hwclock -r` after a reboot) | partly |
| D3 | Storage: usage by kind, free up space, format SD | none (second SD page) | **Storage**: the card by system, saves, box art, PC games, caches; clear a cache; the largest games; eject and format the second card. `usr/libexec/banana/storage` counts the card in the background (each system's games without its box art, box art, saves, states, screenshots, PC games, BIOS, the menu's and the browser's caches, free and total) into `/run/banana/storage.usage`; `usage` answers at once and recounts when the count is over 10 minutes old; `clear-cache menu|browser`. Settings > System > Storage (Thor, both routes: `/data` is a link on ROCKNIX, followed): the card's bar, the kinds largest games first with bars, X twice clears a cache, A counts again, and a line on the internal storage (Android's, encrypted, untouched). Tests `system/tests/storage-test.sh`, `ui/tests/thor-d.sh`. Left: the largest single games, the second card's eject and format on this page (the second SD page has them) | partly |
| D4 | USB mode: file transfer (MTP), charge only, tethering | USB debugging (root) always on | **USB connection**: charge only, the card to a computer, debugging; asked for in a notice when a cable goes in; debugging off unless switched on (F10). Settings > System > USB connection (Thor, BananaOS's own image; hidden on ROCKNIX, whose usbgadget owns the port): As the image says / Charge only / Files / Debugging (`usb_mode`), applied by `usr/libexec/banana/usb-mode` (rcS's boot too): one gadget at a time; Files is MTP (umtprd over FunctionFS, `BR2_PACKAGE_UMTPRD` added to the Thor's defconfig) with the card's roms, saves, states, screenshots and bios folders, because the card's data partition is mounted here and mass storage of it would corrupt it. **The default is one line**: `thor.conf`'s `HW_USB_MODE=debug` while the image is a bring-up build; **a release image must set `HW_USB_MODE=charge` and drop `HW_USB_DEBUG=yes`**. Test `system/tests/usb-mode-test.sh` (the gadget trees and the switching; umtprd itself is never run here), `ui/tests/thor-d.sh` (the row). Left: the notice asking when a cable goes in; never built, unverified on a Thor (that umtprd binds, that Windows and macOS see it) | partly |
| D5 | Airplane mode; hotspot; VPN; Private DNS | Wi-Fi and Bluetooth switches | **Flight mode** (one switch, remembered). A hotspot and a WireGuard connection from a file on the card need kernel options the image turns off (netfilter and NAT, WireGuard, TUN) and packages it doesn't have: added to the Thor's fragment and defconfig, the tools written against stand-ins, last in the stream. **Flight mode done here** (Settings > Network, Thor's own image; `flight`): `usr/libexec/banana/flight on` takes Wi-Fi and Bluetooth down and soft-blocks every rfkill radio, `off` unblocks and brings back what their own settings have on; rcS starts neither (and blocks the radios after udev) while it is on. Tests `system/tests/flight-test.sh`, `ui/tests/thor-d.sh`. **VPN written** (Settings > Network > VPN, shown only when `banana/wireguard.conf` is on the card; `vpn`): `usr/libexec/banana/vpn` does wg-quick's part without bash (wg setconf with the lines wg knows, the addresses, all traffic through the tunnel but the endpoint for a 0.0.0.0/0 peer, the DNS server, all put back at down); `CONFIG_WIREGUARD=m` in the Thor's fragment, `BR2_PACKAGE_WIREGUARD_TOOLS` in its defconfig (never built). Tests `system/tests/vpn-test.sh`, `ui/tests/thor-d.sh`. Left: the hotspot (needs netfilter/NAT, hostapd, dnsmasq and AP mode on ath12k: not begun), IPv6 routes through the VPN; switching Wi-Fi on by hand while in flight mode isn't stopped | partly |
| D6 | Google backup | saves to a home server (RomM) | **Backup**: settings, saves and states into one file on the card or a server of Files, by hand or weekly; restored from the first-time setup. Settings > System > Back up now (Thor, both routes) runs `usr/libexec/banana/backup make`: `banana/backups/backup-<date>.tar` with saves, states and banana/'s settings files (no logs, caches, reports or games), the three newest kept, a notice when done; `backup restore <file>` puts them back and refuses an archive holding anything else. Tests `system/tests/backup-test.sh`, `ui/tests/thor-d.sh`. Left: to a server of Files (banana-fetch has no upload here: card only), weekly, restore from the menu and the first-time setup | partly |
| D7 | Mono audio, balance; a volume per output | one volume | Mono sound and left/right balance; the volume remembered per output (speakers, the jack, each Bluetooth device), so headphones never start at the speakers' level. **Mono sound** (Settings > Display & sound, Thor's own image; `sound_mono`): `sound-server mono on|off` sets WirePlumber's `node.features.audio.mono`, applied again at each `sound-server up`. The volume per output is WirePlumber's own already (kept per device in banana/sound-state). Tests `system/tests/sound-mono-test.sh`, `ui/tests/thor-d.sh`. Left: balance (no wpctl verb for it; a channelVolumes param through pw-cli, unwritten), ROCKNIX's route, the RG DS's ALSA path. Unverified on a Thor: that the image's WirePlumber (0.5) has that setting | partly |
| D8 | PIN lock; guest and restricted users; Family Link | none | **Lock**: a PIN (buttons, not digits to type) at wake and start; **a child's handheld**: systems hidden, Settings behind the PIN, play time per day from Activity's count. Settings > System > Lock (Thor, both routes): 4 to 8 buttons or directions, entered twice, kept by `usr/libexec/banana/lock` as a salted SHA-256 in `banana/lock.conf` (the sequence goes over stdin, never on a command line); asked for over the menu when it starts (B is a button of the sequence there, Select starts again); changing or removing it asks for the current one. Honest about it: it guards the menu, not the card (any computer reads the card, and deleting lock.conf removes it). Tests `ui/tests/thor-d.sh` (set, asked at the start, a wrong one refused, removed). **Asked at wake too**: the menu notices a sleep by the boot clock jumping over the monotonic one (both routes) or bananad's SIGUSR1 after a wake (its own image). While it is asked nothing gets past it: Settings stays open whatever closes it, every key and page opened over it (the quick menu, a settings page) go to the lock, touches are ignored, and the Home button doesn't resume a held game. Checked headless (`ui/tests/thor-d.sh`: the quick menu, a page, B, a touch over it; a faked sleep). Left: a child's handheld; B10's stand-by without a kernel suspend makes no jump (it would need to say so) | partly |
| D9 | Developer options; bug report; safe mode | flight recorder | **Report**: one file with the logs, `hw-probe` and the settings, made from the menu onto the card; a safe start (a button held at boot: default theme, no extras). Settings > System > Make a report (Thor, both routes) runs `usr/libexec/banana/report make`: `banana/reports/report-<date>.tar.gz` with the logs (last MB of each), hw-probe's report, dmesg, the settings without any key/token/password/secret line, the hardware profile, version, processes, disks and memory; never wifi.conf or accounts.conf; a notice says where it is. Tests `system/tests/report-test.sh`, `ui/tests/thor-d.sh`. **Safe start** (BananaOS's own image; no held button, the pad is stream C's): `banana-ui-session` counts menu starts that end badly within 60 s (`banana/crashes`); after 3 in a row, or after Settings > System > Restart in safe mode (A twice: a one-shot `banana/safe-next`), the next start is safe: `BANANA_SAFE=1` (the built-in theme and accent, Bshare's receiving not started), the flight recorder switched on in bananad.conf, and a notice. Tests `system/tests/safe-start-test.sh` (a stand-in banana-ui that crashes), `ui/tests/thor-d.sh`. Not on ROCKNIX's route (its start script execs the menu) | done here |
| D10 | "Thor OTA"; changelog on Discord | A/B update from GitHub | What is new shown before installing; kept. **Already there**: `update check` keeps the release's notes (their first paragraph, `notes=`), and Settings > System > Updates draws them under the offer before Install (settings.cpp's Updates page); checked by `ui/tests/ota.sh` ("notes=" of a newer release). On ROCKNIX's route ROCKNIX's own releases aren't offered (HW_UPDATE=local) | had |
| D11 | Per-app language | menu language | Kept | had |
| D12 | Game streaming apps (Moonlight, Steam Link): for many the main use of the handheld | none | **Moonlight** in the image: a PC's games streamed, started from the Apps tab under the compositor, paired from the menu. A package recipe and launcher that can't be built or tried here. **Written, never built**: `buildroot/package/moonlight-embedded` (v2.7.1 pinned by commit, its submodules with the git download; the SDL platform with FFmpeg's software decoder: no Qt Quick in the image for moonlight-qt, and the Iris decoder isn't configured), in the Thor's defconfig; `usr/libexec/banana/run-moonlight` streams the tile's app (the desktop by default) from the PC in `/data/moonlight/host` under run-wayland, a notice when there is none; a Moonlight tile in the Thor's systems list (Apps). Test `system/tests/moonlight-test.sh` (the launcher and the tile; moonlight itself never run). Left: pairing from the menu (today `moonlight pair <address>` by hand), the PC's address chosen in the menu; BananaOS's own image only | partly |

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
