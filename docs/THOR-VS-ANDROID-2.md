# BananaOS on the AYN Thor against Android, round 2: from "written" to "better on the handheld"

> **Status:** this is a plan or history document. What the Thor actually runs and what works on it is in
> [THOR-STATUS.md](THOR-STATUS.md) (2026-11-29), which wins where the two disagree.

Round 1 (`docs/THOR-VS-ANDROID.md`) wrote Android's features for BananaOS on a PC. On 2026-11-23 that work was merged
with the build the owner's Thor runs and installed there (`docs/THOR-HANDOFF.md`, PR #1). This page is the plan for
what comes next: what to check, what to add, what to improve, and how to tell that the Thor is better with BananaOS
than with the Android it ships with.

## What round 1 taught

1. **The Thor that exists runs the ROCKNIX route** (the menu sideloaded onto ROCKNIX, `docs/THOR-ROCKNIX.md`).
   BananaOS's own image has never booted on a Thor. Round 1 wrote many features for the own image only; on the
   handheld they are rows that don't show.
2. **A PC check is not a check.** The first hour on the handheld found seven faults no host test could: a stale
   `power_now`, `systemctl` doing nothing in the menu's chroot, ROCKNIX's fan service never reading the curve, the
   games on another file system than the menu, the saves beside the games (so the backup held none), a quick menu too
   tall, a busybox without `flock -w`. Each stand-in `/sys` was a guess; the real one differed.
3. **ROCKNIX already ships much of what round 1 planned to build.** Read on the Thor: `moonlight`, `mpv`, `vlc`,
   `rclone`, `syncthing`, `wg` (the kernel has WireGuard, TUN and NAT), Steam, and `mem_sleep` offers `s2idle` and
   `deep`. Moonlight, a VPN, a hotspot and a media player are a tile and a page there, not a package to write.
4. **"Better than Android" was never measured.** Nothing in round 1 has a number against Android on the same Thor,
   and the Thor boots both.

So round 2 has four parts, in this order: prove, carry over, go past, measure.

States as in round 1, with one more: **checked** = seen working on the owner's Thor, on the panels.

## Ground rules (added to round 1's)

- **ROCKNIX's route first.** An item is done when it works on the sideload. The own image gets it where the tool is
  shared; an item that only the own image can have waits until that image boots.
- **Every item ends on the handheld**: a step-by-step check on the panels, screenshots of both, and what was seen
  written into its row. Not the top panel while a game runs (a grab there has wedged the display twice).
- **Stand-ins are made from the handheld.** A new tool's test data is read from the Thor first (`hw-probe`, the real
  `/sys` attributes), not imagined. `system/tests/thor-sys.sh` is corrected to the real Thor in P1.
- **Use what ROCKNIX has** before building: its tools, its services, InputPlumber, PipeWire. The menu's tools reach
  its systemd now (`banana-ns`).
- **One agent on the handheld at a time.** PC-only work can run in parallel streams; device checks are a queue.
- No kernel, device tree or bootloader changes. Findings there are written down, not built.
- Stress ROMs for emulator work; games only as the last validation.

## Part 1: prove what is written (the verification debt)

Nothing new is built here. Each row is checked on the Thor; what fails is fixed with a test that fails first.

| # | What | How it is checked on the Thor | State |
|---|---|---|---|
| P1 | The stand-in `/sys` is the real Thor's | `thor-sys.sh` rewritten from `hw-probe`'s report (battery attributes, input names behind InputPlumber, thermal zones, backlights); every tool test passes on it | open |
| P2 | Lock, and a child's handheld | set a sequence, restart the menu, sleep and wake, wrong tries, remove it; the way back over ssh (`banana/lock.conf`) written in the docs first | open |
| P3 | A game's profile; per-game refresh; the Bottom screen tile | set each for a stress ROM, start it, read the fan, the lights, the top panel's rate and the bottom backlight, quit, read them back | open |
| P4 | Battery saver; charge limit | saver at 30 % on the battery: lights, levels, clocks, the notice, undone on the charger. Limit 80: the thresholds read back, charging seen to stop | open |
| P5 | Home + button shortcuts; vibration; Menu ticks | each shortcut in a RetroArch game; the motor felt by the owner at each level | open |
| P6 | Night light and colour filters while scrolling | frame times with each on against off (the log's draw/copy); a full redraw cost 68 ms once | open |
| P7 | Record the screens; wallpapers; text size; pixel shift | a recording played back on a PC; a picture of the owner's behind each screen; Large text read on the panels; the shift seen to move | open |
| P8 | Notices held during a game | a notice posted in a one-screen and a two-screen game: nothing over the game, shown after | partly (posted over a held game: shown; not posted in an unheld one) |
| P9 | Backup restore | a save changed, the backup restored, the save's checksum as before; on a copy of the card's saves first | open |
| P10 | The first press after an idle menu | START pressed after 5 idle minutes did nothing once: reproduce, log, fix | open |
| P11 | External display | a monitor on the USB-C port under sway: what the menu and a game do | open |

Checked already (2026-11-23): the Battery list and its history page, the Fan curve page and ROCKNIX's fan service
taking the curve, Storage, the Notices banner, the pad test, Night light in the menu, the quick menu over a game, a
game's start and end with the hooks (150 ms together), the report (no secret in it), the backup's contents.

## Part 2: carry over to ROCKNIX what round 1 gave only the own image

| # | Round 1's item | On ROCKNIX today | What to do there | Size |
|---|---|---|---|---|
| R1 | D12 Moonlight (written, never built) | `moonlight` is in ROCKNIX | the Apps tile, the address and PIN page pointed at ROCKNIX's binary; a stream started from the menu, the bottom screen as its game panel | S |
| R2 | D5 VPN (WireGuard) | `wg`, the module and TUN are there | the VPN row shown on ROCKNIX, `vpn` through ROCKNIX's tools; checked against the owner's own endpoint | S |
| R3 | D5 Hotspot (local only, never built) | NAT is in this kernel | the row on ROCKNIX; with NAT, a hotspot that shares the Thor's connection is possible: to try | M |
| R4 | D5 Flight mode | hidden | one switch over ROCKNIX's Wi-Fi and Bluetooth services (which the menu can now restart) | S |
| R5 | D7 Mono sound, balance | hidden (ROCKNIX plays through PipeWire too) | the same WirePlumber settings; heard by the owner | S |
| R6 | C2 the remapper; C3 stick as a mouse; C1 calibration | not on ROCKNIX: InputPlumber owns the pad | through InputPlumber itself (its profiles map any button, and it has a mouse target): a per-game profile written and loaded by `game.d/41-remap`. The uinput route stays the own image's | M |
| R7 | B10 Stand-by | ROCKNIX's fake suspend (the Sleep row) | measure a night's drain with it; try `s2idle` and `deep` (both offered by this kernel) from ssh with the owner beside the Thor, never over Wi-Fi alone; the best one becomes the lid's and the power key's | M |
| R8 | A6 Screenshots of a game | grim, but a grab of the top panel in a game has wedged it | find out whether the grab or the timing wedges it (bottom-only first, then the top with the game held); until known, the tile takes the bottom screen only in a game | M |
| R9 | A1 Night light in games | menu only under sway | sway's gamma control (the outputs have a colour matrix and a gamma table): a tint by the compositor covers every game; one small helper, no daemon while off | M |
| R10 | A3 Refresh per game | the row exists (`top_refresh`) | `refresh-for` applied by `run-rocknix` for every emulator, put back after | S |
| R11 | D2 Date & time by hand | hidden | only if a Thor without a network shows the wrong time: check first | S |
| R12 | A7 Recording a game | menu only | under sway a compositor recorder can take a game; needs R8's answer first | M |

## Part 3: past Android

What a handheld with two screens and an OS made for games can do that Android on the Thor does not. Each says what
the owner gets that Android doesn't give.

### The second screen

| # | What | Better than Android because | Size |
|---|---|---|---|
| S1 | **Save states as a timeline** on the bottom screen while a one-screen game plays: a picture and time for each, a tap loads it, made automatically every few minutes | Android's emulators each hide states in their own menu; none shows them beside the game | M |
| S2 | **The game's manual, map or guide** on the bottom screen (a PDF or pictures beside the ROM, the scraper's manuals) | on Android the second screen shows a launcher or nothing | M |
| S3 | **Achievements live** on the bottom screen: the set, what is close, a toast there instead of over the picture | RetroAchievements pop over the game on Android | S (the list exists) |
| S4 | **The companion for more games** (the DS and GBA Pokémon companions run already): the generic engine's definitions offered per game | no Android frontend reads a running game's memory | M |
| S5 | **An app beside a game**: Discord or the browser on the bottom screen while the game stays on top (the app switcher does Discord today) | Android's AYN layer loses the pad's focus between screens ("dead controls") | S |
| S6 | **Touch keys on the bottom screen** for PC games and streaming: a page of large keys the owner lays out (as the ThorPad for WoW) | Android needs a paid overlay app per game | M |

### Play without thinking about it

| # | What | Better than Android because | Size |
|---|---|---|---|
| G1 | **Continue**: the last game back where it was, from the power button, in seconds (quick resume for every RetroArch system, BananaDS's state) | Android resumes an app if it wasn't killed; here it survives a power-off | M |
| G2 | **Saves that follow the owner**: two-way sync with the home server (RomM / Romhost has the server side; no client yet) at each game's end, and an `rclone` target for those without a server | Android needs Syncthing set up per emulator folder | M |
| G3 | **A profile suggested from what was measured**: after a game's first hour, the battery page knows its draw and the monitor its load; offer the mode that holds full speed at the least power | Android's three global modes know nothing of the game | M |
| G4 | **Updates without a PC**: the sideload's update packages from a feed, with what is new shown, and Previous version | AYN's OTA is rare and all-or-nothing | S (the package format exists) |
| G5 | **Install without a PC**: one script on the card that ROCKNIX runs, or a ROCKNIX image with the menu in it | flashing is the only way in today | M |

### The handheld as more than an emulator box

| # | What | Better than Android because | Size |
|---|---|---|---|
| H1 | **A player in Files**: video on the top screen with the controls on the bottom one, music with the screens off (`mpv` is there) | the one area Android wins outright today | M |
| H2 | **A streaming shelf**: Moonlight (R1), Steam's own streaming through the Steam that is installed, each PC a tile with its own keys page (S6) | parity, with the second screen as the controller | M |
| H4 | **Linux apps from Flathub** (the owner's idea, 2026-11-23): a Flathub shelf in the Store (search, install, update, remove), each app a tile in Apps, started on either screen through the app switcher | Android has the Play Store; this gives the Thor the desktop Linux catalogue (browsers, players, emulators' own builds, tools) with no account, each app in its own sandbox | L, a spike first (below) |
| H3 | **Android's apps**: not in this plan. Waydroid needs binder in the kernel (not in ROCKNIX's) and kernel changes are ruled out. Said plainly in the docs: for Netflix and the Play Store, boot Android (hold Volume Up) | honest about the one thing that stays Android's | none |

### H4 in detail: Flathub

Read on the owner's Thor (ROCKNIX 20261113): the kernel has what Flatpak's sandbox needs (user, PID and network
namespaces, seccomp filters, FUSE), glibc is 2.44, sound is PipeWire with its PulseAudio socket, the screen is sway
(Wayland). **Not there**: `flatpak`, `bwrap`, `ostree`, `xdg-dbus-proxy`, and no desktop portal. ROCKNIX's root is
read-only, so they can't be installed the usual way.

The route: a **Flatpak kit under /storage** (the four programs and the libraries ROCKNIX lacks, built with the Thor's
Buildroot toolchain or unpacked from an arm64 distribution's packages into a folder of their own with its own library
path), started through a wrapper as the Discord and Steam launchers are. Apps install per user
(`flatpak --user`, in /storage: nothing touches ROCKNIX's root), so a ROCKNIX update leaves them alone and removing
the kit removes everything.

The spike, before anything is promised (one session on the Thor):

1. the kit runs: `flatpak --user remote-add flathub`, one small app installed and started under sway;
2. graphics: a GL and a Vulkan app on the Adreno through the runtime's own Mesa (freedreno and turnip are in
   Flathub's arm64 GL runtime; whether they match this kernel's driver is the question);
3. sound out and in; the pad as the app sees it (through InputPlumber);
4. what an app without a portal does when it wants a file chooser;
5. the cost: a runtime is 1 to 2 GB on the handheld's own storage, the first app's download several minutes.

What stands in the way, known now:

- **Not every app has an arm64 build.** The shelf lists only those that do.
- **Desktop apps expect a mouse and a keyboard.** They need the stick as a mouse (R6) and the menu's keyboard, or the
  shelf marks which apps work with a pad. Without that the catalogue is mostly unusable on a handheld.
- **Everything on ROCKNIX runs as root**, the sandbox included: an app is kept from the system by Flatpak's sandbox
  alone. To be said in the Store, as the Store's own apps are.
- **Memory**: a browser from Flathub beside a game takes real RAM; the app switcher's "one app beside a game" rule
  holds.
- On BananaOS's own image the same kit applies (its kernel fragment would need the same options: to check).

If the spike passes: the Store's shelf (a list from Flathub's own index, filtered to arm64), install and update as
background jobs with notices, the apps as `banana-app` scopes, Storage counting them, Backup leaving them out.
If graphics fail: the same shelf limited to apps that draw without the GPU, or the item is cut and the reason kept.

## Part 4: measure it against Android on the same Thor

The Thor boots both systems, so every claim can be a number. One table, kept in `docs/THOR-SCORE.md`, the same Thor,
the same charge, the same game or stress ROM, the same brightness.

| # | Measure | How | Target |
|---|---|---|---|
| M1 | Power button to a playable menu | a phone's slow-motion video of both, frames counted | faster than Android's launcher |
| M2 | Menu to the game's first frame, per emulator | the menu's log here; video on Android | faster |
| M3 | Hours of play per charge, three loads (GBA, DS, PS2 or GameCube) | the battery page's draw here; Android's battery stats there | more, at the same speed |
| M4 | A night asleep (8 h): percent lost | read before and after, each sleep kind (R7) | 3 % or less, and no worse than Android |
| M5 | Free memory with the menu idle | `/proc/meminfo` on both | more (215 MB used here against several GB) |
| M6 | Frame pacing in a DS and a GBA game | presentation times here; a 240 fps video of a scrolling test on both | no repeated or dropped frame in a minute |
| M7 | Button to picture | the same 240 fps video, a LED on a button | no slower |
| M8 | Heat and fan noise at the same load | the SoC's temperature and the fan's speed after 20 minutes | cooler or quieter at the same speed |

A row lost to Android becomes an item of Part 3 or a written reason.

## Known faults that stay outside this plan

- **The top panel's wedge** (`frame done timeout`, about one launch in eight in the worst sessions): the display
  driver's, in the kernel. To be reported to ROCKNIX with the saved kernel logs if the owner agrees; the menu avoids
  what triggers it (no top-panel grab in a game, few restarts).
- **The top screen's boot logo** is OpenABL's.
- **The gyro**: not reachable on this kernel.

## The order

1. **Part 1** whole, on the handheld: about two sessions. P1 first, because every later test stands on it.
2. **Part 4's baselines** (M1 to M5) on both systems, before anything is tuned: one session with the owner, who
   reboots the Thor and films it.
3. **Part 2**, small ones first: R1, R2, R4, R5, R10; then R7 (stand-by, with the owner), R6, R9, R8, R3, R12.
4. **Part 3**: G4 and G2 first (what an owner needs to live on it), then H4's spike (one session: it decides
   whether Flathub is in or out, and it wants R6's stick as a mouse), then S1, S3, S5, G1, H1, then the rest.
5. **Part 4** again at the end; the score goes on the README.

How it is run: as round 1 where it worked (one item, one commit, one test that fails without it; new pages in new
files; hooks in `game.d/`), and unlike round 1 where it didn't: each item is finished on the Thor before the next is
started, and the row says what was seen there.

## For the owner to decide

1. **R7 stand-by**: trying `s2idle` and `deep` can leave the Thor needing a long press of the power button. Try
   them, with you beside it?
2. **The wedge**: report it upstream to ROCKNIX with the logs?
3. **G2 save sync**: the home server (RomM / Romhost) first, or `rclone` to a cloud drive first?
4. **Part 4**: are you willing to boot Android and film both for the baselines?
6. **Flathub (H4)**: the kit is some 100 MB on the handheld and each runtime 1 to 2 GB. Run the spike?
5. **The own image**: keep it in the tree untested, or build and boot it once (an `.img`, which needs your yes) so
   round 1's own-image half can be proven or cut?
