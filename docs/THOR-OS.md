# BananaOS for the AYN Thor (the Buildroot image)

> **Status:** this is a plan or history document. What the Thor actually runs and what works on it is in
> [THOR-STATUS.md](THOR-STATUS.md) (2026-11-29), which wins where the two disagree.

BananaOS's own image for the AYN Thor (Snapdragon 8 Gen 2: the Base, Pro and Max). It is built with Buildroot like
the RG DS's, from `buildroot/configs/banana_thor_defconfig`, and boots to BananaOS's menu on both screens with nothing
else running that the menu doesn't need.

There are two ways to run BananaOS on a Thor in this repository:

| | This image | The ROCKNIX route (`docs/THOR-ROCKNIX.md`) |
|---|---|---|
| What it is | BananaOS itself, built for the Thor | ROCKNIX's image with BananaOS's menu as its frontend |
| Idle memory | lowest: no compositor, no systemd, no EmulationStation | ROCKNIX's services plus sway under the menu |
| Emulators | BananaOS's packages (`docs/THOR-EMULATORS.md`) | everything ROCKNIX ships |
| State | written, checked on a PC, **never booted** | written, checked on a PC, **never booted** |

**Nothing here has run on a Thor.** What was checked without one is listed at the end.

## How it is put together

- **Boot.** OpenABL (flashed once to the Thor's `abl_a`/`abl_b`, the stock ABL backed up first) starts the kernel from
  the card's boot partition. The kernel is mainline 7.2 with ROCKNIX's SM8550 patches. The system is a read-only
  squashfs in one of two slots (3 GB each), updated A/B with a trial boot and an automatic rollback (banana-slot,
  below); the rest of the card is the exFAT data partition, readable on any computer.
- **Init.** busybox init and one script (`rcS`): syslogd, `banana-thermald` (the fan, the stick lights, the clock
  profiles), udev, the data partition, `slot boot` (an update on trial), D-Bus's system bus, the sound server,
  `bananad` (power key, lid, volume, sleep, backlights); Wi-Fi (`banana-netd`) and the rest after the menu's start. init starts the menu's session (`banana-ui-session`) beside `rcS`, not from it; the
  session reads the hardware profile itself (`usr/libexec/banana/hw-env`). No systemd, no login, no display manager.
- **The menu.** `banana-ui` draws on both panels through KMS itself: the top 1920x1080, the bottom 1240x1080, each
  turned as the kernel says. The Thor's default theme is **Thor OLED** (true black for the AMOLED panels).
- **Games.** RetroArch runs on KMS too, on one panel through a DRM lease while the menu keeps the other for its game
  panel (save, load, the companions).
- **Programs that need a window.** A standalone emulator with a Qt window, the web browser and Wine draw through
  Wayland. `run-wayland` starts a compositor around that one program, on both panels, and it is gone when the
  program ends. The compositor is **banana-wl** (`system/banana-wl`): wlroots' scene graph with `run-wayland`'s rules
  built in, no configuration file, bar or key bindings, and no wakeups while nothing on screen changes. sway
  (`package/sway-lite`, no longer selected in the defconfig) is used only where an image has it and banana-wl is
  missing or can't start (`docs/review/09-compositor.md`). A window titled like a second screen ("Bottom",
  "Screen 2", "GamePad"...) goes to the bottom panel, the rule ROCKNIX uses, so melonDS's, Azahar's and Cemu's
  two-window modes land right.

## Memory

The aim is the smallest idle footprint that still has every piece a handheld needs. What runs while the menu is up:

| Process | Why | Rough resident size |
|---|---|---|
| `banana-ui` | the menu (software-drawn, two full-HD-class canvases) | 60-90 MB |
| `pipewire` + `wireplumber` | sound: the Thor's audio DSP needs its routing set up from a UCM profile, and Bluetooth headphones | 20-30 MB |
| `bananad` | keys, lid, sleep, brightness | 2 MB |
| `udevd`, `dbus-daemon` | modules and firmware as devices appear; PipeWire's and BlueZ's bus | 5 MB |
| `banana-thermald` | the fan, the stick lights, the clock profiles (a supervisor and a worker) | under 1 MB each (estimate: libc only) |
| `banana-netd` | Wi-Fi, from the first time it is switched on | 2 MB (measured on a PC) |
| `wpa_supplicant`, `udhcpc` | only while Wi-Fi is on (banana-netd's children) | 5 MB |
| `bluetoothd` | only while Bluetooth is on | 4 MB |

These are estimates from the same programs on the RG DS and on a PC, not measurements on a Thor; `free -m` and
`ps` on the handheld will replace them. The total should sit near 150 MB of the Base model's 8 GB.

What keeps it there:

- **No compositor at idle**, and none under RetroArch. banana-wl exists only around a program that needs it.
- **Nothing resident for features not in use**: the browser, Wine, Box64, the Store and file sharing start when asked
  for and leave nothing behind. Of PC games' runtime only Box64 is in the image; Wine and the rest are fetched
  onto the card (below).
- **zram.** Compressed swap in memory, half the RAM (4 GB on the Base, 8 GB on the Max; `HW_ZRAM` in `hw.conf`), for
  the heaviest emulators and PC games. LZ4 going out, zstd for pages that stay idle. It costs nothing while unused.
  This and the other memory, CPU, card and sound settings, with what ROCKNIX does and how to measure each on a Thor,
  are in `docs/THOR-TUNING.md`.
- **PC games get a memory mode of their own** (`pc-memory`, below): the GPU has no memory of its own, so a game's
  "video memory" is this same RAM.
- **The sound server stays.** Plain ALSA would save about 25 MB, but the Thor's sound is a DSP graph that PipeWire
  sets up from ROCKNIX's UCM profile, with the jack and Bluetooth codecs handled. That is worth the memory.

## What is in it

| | How | Notes |
|---|---|---|
| Both screens in the menu | `banana-ui` on KMS, each panel its own shape | touch on both |
| Theme | Thor OLED, from the owner's mockup | the other BananaOS themes stay selectable |
| Emulators | RetroArch with 49 cores, and Dolphin, ARMSX2, Azahar, PPSSPP, Vita3K, Flycast and ScummVM under `run-wayland` | 54 systems, and PC games; `docs/THOR-EMULATORS.md` has the list and what is left out (Wii U, PS3, Switch, Xbox, Xbox 360) |
| PC games | Box64 + Wine + DXVK + VKD3D-Proton, and your Steam library | below |
| Home button | a tap: the quick menu over the running game; held 2 s: the menu over a frozen game and back | below |
| First-time setup | language, Wi-Fi, time zone, name, RetroAchievements, home server, Steam, the fan and lights, box art | Settings > System > First-time setup runs it again. The Steam step (and Accounts' Steam rows) is on every board but the RG DS family's (`rgds`, `rgds-plus`, `universal`); the home server step is left off there too |
| Tuning | `docs/THOR-TUNING.md` | what ROCKNIX does for this chip and what this image does |
| Sound | PipeWire + WirePlumber over AudioReach (UCM) | speakers, jack, Bluetooth (SBC, Opus; LDAC and aptX where built) |
| Wi-Fi | `banana-netd` driving `wpa_supplicant` (WPA2/WPA3), the WCN7850 on `ath12k` | Settings > Network; below |
| Bluetooth | BlueZ: pads (classic and LE), headphones through PipeWire | Settings > Network > Bluetooth |
| Web browser | WPE WebKit with Cog | below |
| RomM | `banana-sync`: games, box art and saves from a RomM (or Romhost) server | Settings > Network > Home server; pairing by code |
| Files, file sharing, SSH | Files' servers (SMB, SFTP, FTP), ksmbd, dropbear | as on the RG DS |
| Store, Activity, Bshare, PortMaster | as on the RG DS | |
| Updates | A/B slots from GitHub releases, each update on trial until its menu comes up (banana-slot) | the Thor's own packages; below |
| Fan, stick lights | `banana-thermald`: the fan by the hottest CPU or GPU zone (ROCKNIX's curves), the rings' colour, brightness, battery mode and breathing; `handheld` is the interface Settings calls | Settings > Sleep & power > Fan, lights & speed; below. No GPU boost: Linux 7.2's table for the Adreno 740 ends at 680 MHz, so Settings hides the row (`docs/THOR-TUNING.md`) |
| Performance modes | per-cluster caps: `banana-perf`, applied by `banana-thermald` | per system and per game |
| GPU | Mesa 26.2.8: freedreno (OpenGL ES) and Turnip (Vulkan) for the Adreno 740, with ROCKNIX's autotune patches | `docs/review/19-gpu-stack.md` |

## PC games

The PC games tile opens a hub instead of a plain shelf (`ui/src/settings_pc.cpp`): the games on the card and the ones
of the Steam library in one list, with their covers on the top screen. A opens a game's sheet: **Play**, or
**Download** for a game that is only in the library (its progress shows in the list, and it goes on while something
else is played), and what would otherwise be edited by hand in its `.pc` file: Compatibility (how careful Box64 is),
Overlay (DXVK's frame rate display), Direct3D (DXVK or Wine's own), which program starts, and Remove from the card
(asked twice). Y filters the list, X reads the Steam library again. The page only asks the `pc-games` and `steam`
tools; an image without them shows the shelf as before.

Under it, what GameNative and Winlator do on Android, without Android underneath:

- **Box64** (in the image, built for the Snapdragon 8 Gen 2) recompiles x86_64 code for the Thor's cores and passes
  calls into Vulkan, Wayland and ALSA straight to the system's own libraries. Its Box32 side runs 32-bit games: the
  Thor's big cores can't run 32-bit ARM code, so Wine's WoW64 mode is used. The few x86 libraries Box64 runs as
  x86 code instead (libunwind for Wine's ntdll, libgcc_s, libstdc++) come with it, in
  `/usr/lib/box64-x86_64-linux-gnu` and `/usr/lib/box64-i386-linux-gnu` (about 16 MB). Wine's Wayland driver also
  needs libxkbregistry from the system, an option of libxkbcommon that `buildroot/buildroot-patches` adds.
- **Wine** 11.0 (x86_64, WoW64), **DXVK** 3.1.1 (Direct3D 8-11) and **VKD3D-Proton** 3.0.1 (Direct3D 12) are fetched
  once from their projects' releases, with their SHA-256 checked, by **PC games > Set up PC games** (about 100 MB
  down, 1 GB unpacked). They draw through Vulkan on Turnip, Mesa's driver for the Adreno 740.
- Wine needs symbolic links and permissions, which the card's exFAT doesn't have. The runtime and Wine's prefix live
  in one ext4 image file on the card (`pc/pc.ext4`, 6 GB), mounted while a PC game runs.
- **Your games**: copy a game's folder into `roms/pc` on the card. The shelf shows it; its main program is guessed
  (the largest `.exe` that isn't an installer or a helper) and written to a small `<Game>.pc` file you can edit
  (`exe`, `args`, `env`, `d3d = wined3d` for a game DXVK draws wrong).
- **Your Steam library**: sign in to Steam in the first-time setup or in Settings by scanning a QR code with the
  Steam app on your phone (nothing to type), or with the account name, password and Steam Guard code. Your games
  appear on the PC games shelf with Steam's own
  box art; picking one that isn't on the card downloads its Windows build to `roms/pc/<Game>` and starts it. A
  download that fails or is cut (Wi-Fi lost, the card full) doesn't mark the game ready: picking it again goes on
  from what is on the card. The login and the downloads are DepotDownloader's (a native ARM64 program, fetched
  once with its SHA-256 checked, no Wine under it). A login token is kept on the card, never the password.
  `usr/libexec/banana/steam` is the tool.
- A game that needs Steam itself running (Steam's DRM, its multiplayer, cloud saves) won't start this way. For those
  the shelf's **Steam** entry installs and runs Steam's own Windows client in the prefix. Whether that runs
  acceptably on Box64 on this chip is untested, and it is the part most likely to need work.
- **Box art** for PC games: Steam's library covers by app id; a game copied by hand is looked up by its folder's name
  in Steam's store search; with a SteamGridDB API key (Settings > System > Accounts) that site is asked for what
  Steam doesn't have.

**Memory.** Around every PC game (and Steam's client) `run-pc` runs `pc-memory on` and, when the game ends or is
quit, `pc-memory off`. In between: DXVK reports 30% of the RAM as video memory (`HW_PC_VRAM`; Wine's own Direct3D gets
the same through its `VideoMemorySize`) instead of Turnip's three quarters, so a game doesn't size its textures for a
desktop card (a game's own `dxvk.conf` still wins); swappiness goes to 150 and memory
is compacted before the start; a second zram of a quarter of the RAM is added for the game's length; file sharing
and SSH are stopped while nobody is connected; and a guard watches the memory pressure (PSI) and writes each game's
peak to `banana/pc-memory.tsv` (`pc-memory report` reads it). A game's `.pc` file takes `mem = auto` (the default),
`tight` (two thirds of that video memory, and KSM merging) or `off`, and `ksm = on` for KSM alone; `pc-games set`
writes them. Writing zram's idle pages to a file on the card is off unless `zram_writeback = on` is in
`banana/settings.conf` and `pc-memory backing make` made the file. None of it has run on a Thor:
`docs/review/20-pc-memory.md` has the budget, each setting's expected effect and the test plan.

Expect what the Android apps deliver on the same chip: older and lighter Windows games play well, recent heavy ones
don't. Anti-cheat games won't start.

## The Home button

Two buttons are Home, and both are the menu's while a game runs: the AYN key under the bottom screen and the pad's
own home key.

- **A tap** brings the quick menu up onto the bottom screen with a bounce: Quit game first, then brightness,
  performance mode, the fan and the stick lights. The game is not stopped and the top screen is never touched: a
  3DS game goes on playing there while the sheet covers the bottom one. The Home button or B drops it back down. Over
  a game that draws on both panels the sheet is an overlay plane of the bottom panel that the menu keeps out of the
  game's lease (`Display::sheetOpen`); over the game panel it is drawn on the menu's own screen. Only on a display
  with no free plane is the game stopped and its bottom panel borrowed instead. While the sheet is up the buttons
  and the touchscreen are the menu's. Unproven on a Thor: that the plane sits above the game's (its `zpos` is
  raised where the driver allows).
- **Held for two seconds**, it stops the game where it is and shows BananaOS's menu on both screens. Nothing is
  saved and nothing ends: the game's process is frozen. **A tap**, or picking the same game, goes back into it at the
  same frame. Picking another game ends the frozen one first (it gets the signal to write its saves).

The freeze is the kernel's: the game runs in a control group of its own and every process in it stops at once, an
emulator inside the compositor included (a signal to the launcher alone would have left it playing).

It is quick because nothing is started or torn down. The menu never gives the display device away: a game draws
through a DRM lease of the panels (RetroArch on one panel beside the game panel, as on the RG DS; everything else on
both), and the menu, which owns the lease, puts its own picture on the panels and later the game's back. That is one
page flip each way. `home_switch = off` in `banana/settings.conf` gives a game the display device directly, as
before, with the Home button off.

While the menu is over a game:

- **The menu holds the pad and the touchscreens for itself** (an exclusive grab, taken on each device once nothing
  is held down on it), so what is pressed in the menu isn't replayed into the game afterwards. Devices that carry the
  power key, the volume keys or a switch stay shared with `bananad`. The game may still see one stray release of the
  Home button as it goes on.
- **Home + volume** (`bananad`'s brightness combination) doesn't work then: `bananad` doesn't hear the pad.
- **It dims and sleeps when idle** like the plain menu. `bananad` takes a game with `/run/banana/game.held` beside
  its `game.pid` for the menu, and that file's time, which the menu sets on every press and touch, for the last input.
- **A sleep** stops the launcher's process group as any game's, and leaves it stopped at the wake; the menu continues
  it, after thawing the control group, when the game goes on. A shutdown thaws and continues a held game first so it
  can write its saves.
- **A panel the game had switched off** (a PC game's bottom screen) is switched off again when the menu gives the
  screens back.

Which buttons they are comes from the hardware profile (`HW_HOME_KEY` in `etc/banana/hw/thor.conf`, kernel key
codes, comma-separated): `316,194`. 316 is `BTN_MODE`, the pad driver's home key (rsinput, "AYN Odin2 Gamepad"); 194
is `KEY_F24`, the AYN key, which the device tree puts alone on a gpio-keys device of its own (`gpio-keys-ayn`) and the
LineageOS route measured as `KEY_F24`. The menu opens that device only because the line names its key. On ROCKNIX the
profile (`hw-thor.conf`) adds 102, the `KEY_HOME` InputPlumber's keyboard sends for the same key. Unverified on this
image: that the pad's home key and the AYN key are two buttons (`evtest` on both devices says so); a code that no
device sends costs nothing.

## System daemons

Three of the Thor's subsystems are small C daemons written for BananaOS instead of shell loops. Each keeps the older
path as its fallback, and none has run on a Thor yet; each design doc ends with the checks to make on the handheld.

- **banana-thermald** (`system/banana-thermald`; `docs/review/15-banana-thermald.md`, review `22`). Started by rcS
  right after syslogd, before udev and the card, so the fan is under control from the start; `-d` returns once the
  worker is up (1 s at most). A supervisor (`oom_score_adj` -1000) restarts the worker (-900) when it dies, and writes
  a safe fan speed (PWM 153) in between. The fan follows the hottest `cpu*`/`gpuss*` thermal zone on ROCKNIX's curves
  (quiet, moderate, aggressive, or `fan_curve = T:pwm,...` in `settings.conf`), steps up at once and down one step per
  5 s, and runs at 153 when no zone can be read, 255 at 95 °C. The stick lights' colour, battery mode (on
  power-supply uevents) and breathing are its too, and so are the clock profiles (`banana-perf`). Settings still calls
  `handheld`, which forwards to it (`banana-thermald ctl ...`) and starts it when it isn't running. `banana-thermald ctl
  status` shows the fan's zone, temperature, PWM and the worker's restarts. Every key is in `etc/banana/hw/thor.conf`
  (`HW_FAN_*`, `HW_STICK_LEDS`, `HW_LED_ORDER`, `HW_GPU_DEVFREQ`); `HW_THERMALD=no` there goes back to `handheld`'s
  own loops.
- **banana-netd** (`system/banana-netd`; `docs/review/17-banana-netd.md`, review `24`). The `wifi` script forwards to
  it, so Settings is unchanged. It owns wpa_supplicant and udhcpc, waits for the WCN7850's `wlan0` however late ath12k
  brings it up (netlink, no polling), renews DHCP after a drop or a sleep, and sleeps in `poll()` while connected.
  `banana-netd ctl state` and `/run/banana/wifi-state` say what it is doing; `grep banana-netd /run/banana/messages` has its log.
  `BANANA_NETD=0` in the `wifi` script's environment goes back to the script alone.
- **banana-wl** (`system/banana-wl`; `docs/review/09-compositor.md`, review `18`): the compositor above.
  `banana/logs/run-wayland.log` says which compositor each program got.

**Updates: banana-slot** (`usr/libexec/banana/slot`; `docs/review/16-banana-slot.md`, review `23`). As on the RG DS
(`docs/ARCHITECTURE.md`, "Updates"): an update is the default on trial, kept once its menu has been up 10 s, and the
third boot of one whose menu never came up goes back to the version before. On the Thor's card `slot` also switches
the BLS entry (`loader/entries/banana.conf`: its `linux`, `devicetree`, `options` and `version` lines), which
OpenABL v1.2 tries before `extlinux.conf`; the device-model copy in `dtbs/` only with `HW_SLOT_DTBS=yes` (OpenABL
prefers the entry's own device tree). A kernel that dies
before rcS is not caught: OpenABL has no boot counter that is known yet, so `panic=10` on the command line and the recovery by hand in
`docs/FIRST-BOOT.md` are all there is until that is settled on a Thor (THOR-PORT M0).

## USB connection

Settings > System > USB connection says what a computer plugged into the USB-C port gets (`usr/libexec/banana/usb-mode`,
also run at boot):

- **Charge only**: nothing; the port charges.
- **Files**: the card's `roms`, `saves`, `states`, `screenshots` and `bios` folders as a media device (MTP, through
  umtprd), which Windows, Linux and macOS (with OpenMTP or Android File Transfer) open without drivers. MTP and not a
  USB drive on purpose: the card is in use by the system, and a computer writing to it as a disk at the same time
  would damage it.
- **Debugging**: `usr/libexec/banana/usb-debug`: a network card (the Thor is `10.55.0.1`: `ssh root@10.55.0.1`), a
  serial port with a root shell (`screen /dev/ttyACM0 115200`) and adb. **Anyone with the cable is root.**
- **As the image says**: `HW_USB_MODE` in `etc/banana/hw/thor.conf`. This bring-up build says `debug`; **an image
  meant for other people sets `HW_USB_MODE=charge` and takes out `HW_USB_DEBUG=yes`.**

When a computer's port (not a charger) is plugged in, a notice says which of these it gets now. Unverified on a Thor:
that umtprd binds, and that the charger's USB supply tells a computer's port from a charger.

## Notices

Any tool can post a short notice: `usr/libexec/banana/notify [--icon <glyph>] [--game] <title> [text]`. The menu shows
it at the top of the top screen for 4 s and keeps the last 100 in Settings > System > Notices (newest first; X twice
clears them). While a game plays, notices wait and show when the menu is back; with **Notices in games** on, those
posted with `--game` show on the game panel (the bottom screen beside a one-screen game). **Do not disturb** keeps them
in the list only.

## Date and time

**Automatic time** takes the clock from the network whenever Wi-Fi connects; **Date & time** sets it by hand with the
pad (year, month, day, hour, minute), writes it to the clock chip and turns the automatic time off
(`usr/libexec/banana/datetime`).

## Storage

Settings > System > Storage shows the card's free space and what fills it: each system's games, box art, saves, save
states, screenshots, PC games, BIOS files, the caches (X twice clears one) and the ten largest games. The count runs in
the background and is kept for 10 minutes (`usr/libexec/banana/storage`); A counts again. The Thor's own storage holds
Android, encrypted: BananaOS runs from the card and never touches it.

## Report, safe start, backup

- **Make a report** writes `banana/reports/report-<date>.tar.gz` (the logs, `hw-probe`'s report, the kernel's messages,
  the settings without keys or passwords, the hardware profile) and a notice says where. Wi-Fi passwords and accounts
  are never in it; it is a plain archive, so read it before sharing it.
- **Safe start**: when the menu stops by itself three times in a row as it starts, the next start uses the built-in
  theme, starts nothing extra and switches the flight recorder on, and says so. **Restart in safe mode** (System, A
  twice) does the same once.
- **Back up now** puts the settings, saves and save states in one file, `banana/backups/backup-<date>.tar` (the three
  newest are kept); **Back up every week** makes one when the menu starts and the newest is a week old; **Restore the
  last backup** (A twice) puts it back and restarts the menu. A first boot with a backup on the card says so in a
  notice. Games aren't in a backup. A backup holding anything but saves, states and settings, or a link, isn't restored.

## Sound

**Mono sound** (both ears hear everything) and **Balance** (left or right, in quarters) are in Display & sound; they
apply to the speakers, the jack and Bluetooth (PipeWire's channel volumes, kept through every volume change). The
volume is kept per output by WirePlumber already. Unverified on a Thor.

## Network: flight mode, VPN, hotspot

- **Flight mode** takes Wi-Fi, Bluetooth, the hotspot and the VPN down and blocks every radio; off brings back what
  was on.
- **VPN** shows when `banana/wireguard.conf` is on the card (the file a WireGuard server or provider gives): all
  traffic through it, its DNS server used (`usr/libexec/banana/vpn`; the kernel's WireGuard module).
- **Hotspot**: the Thor as a Wi-Fi network for devices near it (Bshare, a phone, netplay), its name and password in a
  notice. It shares no internet (one radio, and no NAT in this kernel), and Wi-Fi is off while it runs. Unverified that
  the Wi-Fi chip's driver runs an access point.

Bluetooth is the WCN7850's, powered only while it is on (its driver unloaded and its radio blocked when off).

## Lock and a child's handheld

**Lock** (System) is 4 to 8 presses of the pad's buttons and directions, asked for when the menu starts and after a
sleep; nothing (the quick menu, a page, the Home button) gets past it, and guessing waits after three wrong tries. Only
a salted hash is kept, in `banana/lock.conf`. It guards the handheld in someone's hands, not the card: any computer
reads the card, and removing that file removes the lock. A sleep during a game holds the game under the menu, which asks for it before the game goes on (a game with the screens on a terminal of its own, BananaDS, is ended instead).

**A child's handheld** (with a lock set): every page of Settings asks for the lock (the quick menu doesn't), and **Play
time a day** ends the game a minute after the day's minutes are used up, with a notice. Systems are hidden with Shown
systems.

## Moonlight

A PC's games streamed (Sunshine, or NVIDIA GameStream), from the Moonlight tile on the Apps tab, under the compositor
(`usr/libexec/banana/run-moonlight`, Moonlight Embedded with the processor decoding the video). Settings > Network >
Moonlight takes the PC's address and pairs: a notice shows the PIN to type in Sunshine's web page. The package was
written from upstream's build files and **never built here**.

## The web browser

WPE WebKit with Cog: one full-screen page on the top screen, no desktop toolkit under it. An on-screen keyboard
(wvkbd) is on the bottom screen for as long as the browser runs (it doesn't wait for a text field). It is driven by
touch; the keyboard's own layers have the arrows and Alt
(Alt+Left goes back). The start page has an address and search box and bookmarks. It is the largest thing in the
image (WebKit is about 60 MB on disk), and it uses no memory unless opened.

## Battery, heat and sleep

The battery, the fan, the speed and sleep (stream B of docs/THOR-VS-ANDROID.md). Each is on a Thor only, absent on an
RG DS, and none of it has been tried on a Thor: each line says what to look at there.

- **Battery page** (Sleep & power > Battery): the charge, the time left from the last ten minutes' draw (the driver's own
  estimate until there is enough history), health (capacity left against the design), cycles, temperature, the power
  now, a bar graph of the last 24 hours and each game's draw as watts and hours a full charge lasts at that pace.
  `usr/libexec/banana/battery` reads qcom_battmgr's battery; the menu adds a line to `banana/battery-history` each
  minute it is up, bananad while a game holds the display, `game.d/30-battery` counts each game on the battery. To look
  at on a Thor: the driver's properties and the sign of its power.
- **Stand-by instead of suspend** (thor.conf's `HW_STANDBY`): suspend on this chip is unproven, so asleep the handheld
  stays awake and dark: panels off, the game stopped, Wi-Fi, Bluetooth and sound down, fan and stick lights off, each
  CPU cluster at its lowest clock (`sleep.d/40-standby`); the power key or the lid brings everything back, Power off
  after sleeping counts by the clock and a nearly empty battery shuts down cleanly. With the lid shut nothing else
  wakes it. To look at on a Thor: what it draws in stand-by.
- **Fan curve** (Fan, lights & speed > Fan curve): five points moved with the pad or a tap, the temperature it follows
  (processor, graphics, the hottest), the temperature, fan % and rpm now. The last point is always 100 % and from
  85 degrees the fan runs full whatever the curve says. `handheld fan custom` runs it on this image; ROCKNIX's own
  custom curve doesn't read it. To look at on a Thor: the fan's rpm (`fan1_input`) and the zones' names.
- **A game's profile** (the game page's Game profile row, the quick menu's tile): the fan, the stick lights, the
  screens' brightness and the top screen's refresh for one game, put in force as it starts and Settings' own back when
  it ends (`game.d/31-profile`, `backlight push/pop profile`); a wake in the game keeps it.
- **Battery saver** (at 15, 20 or 30 %): stick lights off, the screens at half the owner's level, 60 Hz asked of the top
  screen, games on lower clocks (`game.d/32-saver`), said in a notice; off on the charger. A wake keeps it.
- **Charge limit** (80, 85, 90 % or full): only where the battery has `charge_control_end_threshold` (looked for when
  Settings opens; this kernel's patches don't add it), put back at each start and wake. Charging past the battery
  ("play from the charger") isn't offered: the kernel has no node for it.
- **Monitor strip** (Monitor strip in games, or a Home combination): the processor, graphics, fan, watts, battery and
  memory in the game panel's header while a one-screen game plays; **Performance log** writes the same every 2 s to
  `banana/logs`.
- **Memory** (System > Memory): the RAM in use, what zram holds and into how much, and the three largest programs.
  Nothing to clean: nothing runs that isn't asked for.

## The two screens

What the menu does with the panels beyond drawing on them (stream A of docs/THOR-VS-ANDROID.md). All of it is in
Settings > Display & sound on a Thor and absent on an RG DS. None of it has been tried on a Thor: each line says what to
look at there.

- **Night light and Colour filter.** Warmer colours always or between two times (fading over ten minutes), on both
  screens or one; Greyscale, three colour-blindness corrections or Vivid. The menu's picture is changed as it goes to
  the panels (`Display::present`, `nightlight.cpp`), so it works on this image and under sway alike and costs nothing
  when off. A game on a lease of the menu's display gets the same as the CRTC's colour matrix (CTM), following the
  clock while it plays; a game given the display itself, or one under sway, gets nothing. To look at on a Thor:
  whether the DPU takes a CTM.
- **Pixel shift** (on by default): the whole picture a pixel off its place, round four places, one every three
  minutes, so the status bar doesn't wear into the OLEDs. **The screensaver** also comes up over a game held under
  the Home menu; Home there wakes it and goes back into the game.
- **Brightness** goes down to 1% in ones on the Thor. Other features dim for a while through `backlight push <who>
  <top> <bottom>` and `backlight pop <who>`, which put the owner's level back exactly; the owner's own change (Settings)
  wins over them, and a screen a game darkened stays dark until the game ends.
- **Screens in the menu**: both, top only or bottom only, the other panel's backlight off. **Bottom screen in games**
  (auto, on, off), and per system from the quick menu's Bottom screen tile, is done by `game.d/20-screens` here and by
  `run-rocknix` on ROCKNIX.
- **Refresh rate.** The menu's top screen at the panel's own, 60 or 120 Hz (`refresh_top`, from the menu's next start).
  In games: a game's own rate from the quick menu's Refresh rate tile, else the system's (Refresh rate in games), handed
  to RetroArch (`video_refresh_rate`), to sway in `run-wayland`, and to ROCKNIX's sway by `run-rocknix`
  (`refresh-for`). To look at: whether RetroArch's KMS driver picks its mode by that rate.
- **Screenshots**: the quick menu's Screenshot tile over a game saves both screens as one picture, top above bottom,
  in `screenshots/<system>/` on the card; Files shows a picture under the cursor on its top screen. Over a game the
  picture is read from the leased panels' buffers (linear 32-bit RGB only; a compressed one is refused with a
  notice) or with grim under sway. To look at: which buffers a Thor's games use.
- **A monitor on the USB-C port** (DisplayPort) shows the top screen's picture, fitted, when it is plugged in while
  the menu runs. Handheld screens when docked: lit, dimmed or dark; Games on the monitor when docked lends a game on the
  top screen the monitor instead of the top panel. The menu keeps `/run/banana/docked` while docked. Never tried.
- **Wallpapers**: a picture of your own from `banana/wallpapers` behind each screen of the Thor's themes, at 40%.
  **Text size** Large: Settings' rows and explanations larger where they fit.
- **Record the screens** (Display & sound): the menu on both screens to `recordings/` on the card as an MPEG-4 video,
  half size, 10 frames a second, through the image's FFmpeg; games are never recorded. To look at: whether the
  encoder keeps up on the Thor's CPU.

## Building it

```sh
git clone https://github.com/buildroot/buildroot -b 2026.02.3 ../buildroot
make BUILDROOT_DIR=../buildroot thor
```

The first build takes hours (Qt, WebKit, Mesa, the emulators) and wants 100 GB of disk. The image is
`output/thor/images/banana-thor.img.gz`. `docs/BUILD-THOR-IMAGE.md` is the full guide (`make thor` clones and patches
Buildroot by itself); writing the image to a card and the one-time OpenABL step are there and in `docs/THOR-PORT.md`.

## What was checked, and what wasn't

Checked on a PC:

- the defconfig loads in Buildroot 2026.02.3 and keeps every option it sets; the new packages' dependencies resolve;
- Box64's package was cross-compiled for the Thor's CPU with this configuration (an ARM64 `box64` with Box32, built
  by Buildroot from the recipe here; the recipe installs its x86 helper libraries since, which was not rebuilt);
- the kernel with its device tree and modules, Mesa with Turnip (26.2.6; 26.2.8's patches were checked to apply and
  Turnip built with them, `docs/review/19-gpu-stack.md`), wlroots, sway-lite (no longer selected), wvkbd, the menu, `bananad`
  and 34 of the 35 new cores (all but SAME_CDI) were cross-compiled the same way (`docs/THOR-EMULATORS.md`, "Build
  state"); the SwanStation and Flycast cores need a rebuild since their recipes changed. The standalone emulators,
  Qt 6, WPE WebKit and PipeWire were never compiled. None of it has run;
- `run-wayland` under a headless sway with two outputs: the environment, the exit status, the second-screen rule,
  `--keep-bottom`, SIGTERM (`system/tests/run-wayland-test.sh`); and the same with banana-wl, built on a PC against
  wlroots 0.19.2, at the Thor's panel sizes (`system/tests/banana-wl-test.sh`). banana-wl was not cross-compiled;
- banana-thermald against a made-up `/sys` with the Thor's names, with AddressSanitizer and UBSan, and
  cross-compiled for aarch64 (`make -C system/banana-thermald check`); banana-netd against a stand-in wpa_supplicant
  and netlink (`system/banana-netd/tests/run.sh`); banana-slot's boots, rollback and power loss
  (`system/tests/slot-test.sh`, `ui/tests/update-apply.sh`); `pc-memory` against made-up 8, 12 and 16 GB Thors
  (`system/tests/pc-memory-test.sh`);
- `pc-games` against stand-ins: downloads refused on a wrong checksum, the unpacking, the prefix's setup calls, the
  game scan and a run's arguments (`system/tests/pc-games-test.sh`); the three real archives were downloaded once to
  record their checksums and layouts;
- `steam` against stand-ins: the login's states (a wrong password, Steam Guard's code wrong then right), the token
  read back, the library's entries, the covers, a download and its program, a download that fails or is stopped,
  the logout
  (`system/tests/steam-test.sh`). Steam's store search, its cover addresses and DepotDownloader's release were
  fetched for real; no account was logged in;
- the emulator packages: the configuration resolves with all of them on, every pinned commit exists upstream and
  ROCKNIX's patches apply to their sources. No standalone emulator was compiled;
- the theme at the Thor's screen shapes, in the menu's headless renderer.

Not checked, and the first things to look at on a Thor:

- the whole image has never been built end to end, and never booted;
- the hardware profile's names (`etc/banana/hw/thor.conf`), which come from the device tree and the drivers'
  sources: the bottom touchscreen's bus (`HW_TOUCH=98c000.i2c`) and the panels' backlights
  (`HW_BACKLIGHT_TOP=ae96000.dsi.0`, `HW_BACKLIGHT_BOTTOM=ae94000.dsi.0`);
- the panels' rotation and the touchscreens' mapping under banana-wl (`HW_WL_ROTATE=90`,
  `HW_WL_TOUCH_TOP="0:0:top_touchscreen"`, `HW_WL_TOUCH_BOTTOM="0:0:bottom_touchscreen"`);
- Wine under Box64 on this kernel and Mesa; Steam's client in Wine;
- a real Steam login, by QR code or by password: the code is read out of what the downloader draws for a terminal
  and the account out of its token store, both written from its source and tried only on stand-ins. The library's
  list comes from Steam's web API with the downloader's token, which was written
  from how those are documented to work and never run against an account. If the list doesn't come,
  `pc/steam/library.tsv` (`<app id><tab><name>` lines) can be written by hand and the rest works from it;
- USB debugging: the gadget's tree is checked against plain folders; whether the Thor's port comes up as a device,
  and each of the three ways in, needs the handheld and a cable;
- the Home button. It needs a display device with leases, which a PC without the panels doesn't give, so none of it
  has run: the lease of both panels to a compositor (banana-wl opening the lease through the preloaded shim), the menu
  drawing over a stopped game, the pad's grab, and the game's picture put back. If a standalone emulator doesn't
  start on the Thor, `home_switch = off` is the first thing to try;
- Cog's flags and the on-screen keyboard's placement;
- every standalone emulator's first start (`docs/THOR-EMULATORS.md` marks each one's state);
- the fan's sensor and PWM paths and the rings' sysfs names (banana-thermald and `handheld` are tested against a
  made-up `/sys`);
- which boot entry and device tree OpenABL reads, and whether a trial update rolls back on the Thor
  (`docs/review/16-banana-slot.md`, section 5).
