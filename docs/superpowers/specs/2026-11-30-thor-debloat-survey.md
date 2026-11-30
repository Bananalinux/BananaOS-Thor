# AYN Thor: what ROCKNIX runs that BananaOS doesn't need (debloat survey)

Date: 2026-11-30. Status: survey; the owner's answers are in section 7, the build plan in docs/superpowers/plans/2026-11-30-thor-debloat-plan.md.
Builds on: the 2026-11-29 survey (plan doc, memory `thor-survey-1129`) and `docs/THOR-STATUS.md`.

Thor state when measured: ROCKNIX nightly 20261113 (kernel 7.2.0), sideload 0.5.3.4-sideload.202611301048, up 1 h 41 min,
0 DSI errors. The coordinator's AzaharPlus benchmark queue held `/run/thor-panels.lock` throughout, so every number
below was taken **read-only over ssh with an Azahar process in `games.slice` and the menu running behind it** (Azahar
itself was nearly idle, ~2-4 % of one core, so this is close to "menu at rest"). Methods: `systemctl`,
`systemd-analyze`, `journalctl -b`, `/var/log/boot.log`, two `/proc/*/stat` snapshots 160 s apart, cgroup `cpu.stat`
deltas over 91 s, a 90 s new-process watcher (Python, 10 ms `/proc` polling, attributed by cgroup), `du`, `lsmod`,
`netstat`. No tracefs on this kernel, so no powertop/perf wakeup tracing; "wakeups" below = context switches/s per
process and new processes (forks) per second.

## 1. Short answer

- **RAM is not where the bloat is.** Every ROCKNIX daemon that BananaOS could drop together holds < 15 MB of 7.4 GB.
  Unused emulators, cores, Wine, MAME etc. sit in the compressed read-only `SYSTEM` image and cost **nothing at
  runtime**; removing them only matters for the image size (and `/flash` has 515 MB free, see section 6).
- **What it costs is boot time and background churn:**
  - Boot to menu is **19.4 s** (kernel 2.1 s, userspace to sway 7.1 s, sway to menu panels 8.8 s). About **5 s of it is
    ROCKNIX doing things for EmulationStation or for other devices**: a bottom-panel on/rotate/off dance in ROCKNIX's
    sway config (~2 s plus the menu's 1.5 s wait for it), recreating 145 empty ROM folders on the card at every boot
    (1.2 s), and scanning ~120 internal UFS partitions with `blkid` to find the games card (~1 s, estimate).
  - **~20 new processes per second** at rest, from shell loops that poll (`sleep` + `awk`/`cat` every 0.25-5 s).
    The biggest forker is BananaOS's own `osd-watch` (4.4/s), then ROCKNIX's `powerstate` (1.3/s), `output_monitor`,
    `fancontrol` and `touchkeyboard` (that last one for a feature that is switched off).
  - ROCKNIX's `input.service` is **killed and restarted twice per game** (start and quit) by a udev rule that fires on
    every input device appearing, including the virtual keyboard `gptokeyb` makes for each game. 27 restarts this boot.
    That is a likely cause of the open "input.service restart loop (QA #12)" item.
- **The single biggest CPU user at rest is BananaOS's own menu**: banana-ui redraws ~26 frames/s (draw 8 ms + copy
  4 ms each) = **~53 % of one core**, continuously. That is more than every ROCKNIX daemon put together (~7 %).
  Not ROCKNIX, but it belongs in a debloat plan (section 5).
- Two things that aren't bloat but showed up and need an owner decision: **SSH accepts root with a password and the
  root password is ROCKNIX's default**, and ROCKNIX **reports install statistics** to stats.rocknix.org 5 min after every
  boot.

## 2. What runs (inventory)

### 2.1 Services running, with measured cost

cpu% = share of ONE core averaged over the window (cgroup `cpu.stat`, includes short-lived children); forks/s from
the process watcher; RSS from the cgroup (`memory.current`) or `/proc`.

| Unit (process) | What it does | Used by Thor/BananaOS? (evidence) | cpu % | forks/s | RAM |
|---|---|---|---|---|---|
| bananasway.service (banana-ui) | the menu | yes | **52.7** | - | 153 MB |
| bananasway.service (osd-watch) | BananaOS: volume/brightness level card; polls backlights every 0.25 s | yes (start_banana.sh) | 0.6 | **4.4** | 6 MB |
| sway.service (sway, Xwayland, mako, output_monitor) | compositor; Xwayland is lazy (`-terminate 10`); output_monitor = external display | yes | 2.8 | 0.5 (output_monitor) | 239 MB (sway 92 + Xwayland 58) |
| inputplumber.service | turns the Thor's serial pad (event3, "AYN Odin2 Gamepad") into a virtual **DualSense** that games see; face-button swap profiles | **yes**: the DualSense in `/proc/bus/input/devices` is InputPlumber's target `gamepad0`; `handheld face-buttons` writes its profiles; setsettings.sh keys on "DualSense" | 2.2 | 0 | 27 MB |
| pipewire, pipewire-pulse, wireplumber | sound | yes | 2.4 | 0 | 64 MB |
| panel-guard.service | BananaOS: OLED burn-in guard (grim of DSI-1 at 1/16 scale, `pidof` per app) | yes (owner's OLED rule) | 1.2 | 0.44 | 8 MB |
| powerstate.service | ROCKNIX: every 2 s reads battery status; on AC change sets GPU perf level + charge LED; low-battery beep/flash | partly: GPU level on AC change; LED charging not set on Thor (`DEVICE_LED_CHARGING` unset); BananaOS does its own low-battery shutdown (main.cpp:693) | 0.5 | **1.3** | 2.4 MB |
| fancontrol.service | ROCKNIX: fan curve, `awk` over CPU/GPU temps every 3 s; restarted by runemu.sh at every game start | **yes**: Settings > Fan curve writes its `cooling.profile` / fancontrol.conf (`handheld`) | 0.4 | 0.4 | 3.4 MB |
| touchkeyboard.service (rocknix-touchscreen-keyboard) | ROCKNIX: re-reads its setting every 5 s, starts wvkbd when on | **no**: setting `rocknix.touchscreen-keyboard.enabled=0`; BananaOS starts wvkbd itself (run-discord, run-wayland) | 0.1 | 0.24 | 1.1 MB |
| input.service (input_sense) | ROCKNIX: volume keys, power key (fake suspend), lid, hotkeys, via evtest pipes (≈10 bash processes) | **yes**: BananaOS's volume/brightness/power key path (settings.cpp:1307, osd-watch, `handheld sleep-now`) | ~0 at rest; a restart costs ~0.5-1 s CPU | burst per restart | 7.5 MB |
| systemd-oomd | kills on memory pressure | harmless; keep | 0.2 | 0 | 0.9 MB |
| avahi-daemon | mDNS name `SM8550.local` | no evidence of use (Thor is reached by IP; Samba's discovery uses it when sharing is on) | 0.06 | 0 | 2 MB |
| rpcbind (+ socket on port 111, all interfaces) | NFS portmapper | **no**: no NFS mounts, no `.mount` units | 0 | 0 | 2 MB |
| NetworkManager + iwd | Wi-Fi | yes (BananaOS wifi-nm) | 0.05 | 0 | 17 MB |
| sshd (socket) | ssh | yes (device work) | 0 | 0 | - |
| systemd-resolved, -timesyncd, -logind, -journald, dbus, seatd, udevd | base system | yes | <0.1 | 0 | ~30 MB |

Timers: `rocknix-memory-recompress` (zram, every 10 min, keep), `systemd-tmpfiles-clean` (daily), `udev-trigger-late`
(once, 30 s), **`rocknix-report-stats`** (once, 5 min after boot: POSTs a 12-char machine id, ROCKNIX version, SoC and
device name to https://stats.rocknix.org).

Installed but **not running** (cost 0 until switched on; BananaOS keeps some): smbd/nmbd (BananaOS's `share` uses them
on ROCKNIX), wsdd2, syncthing, tailscaled, zerotier-one, fstrim, entware, sixaxis@, headphones, debugconfig, essway
(EmulationStation; the fallback when the overlay is missing), weston. bluetoothd isn't started
(`controllers.bluetooth.enabled=0`), but the kernel loads the BT firmware at boot (hci0 DOWN).

### 2.2 Boot (systemd-analyze + journal + boot.log)

| Span | Time | What |
|---|---|---|
| kernel | 2.06 s | |
| to `rocknix-autostart` | 2.97 s | |
| `rocknix-autostart.service` | **4.09 s** (critical path) | SM8550 quirks (~1 s), Thor quirks, then starts `rocknix-automount` and waits, then 30 common scripts (~2 s), then `099-banana` |
| inside it: `rocknix-automount` | **2.72 s** | modprobe exfat/vfat/ntfs/ntfs3 (0.1 s), **1.27 s** until the card is found (4× `blkid` over ~120 partitions, the UFS has 129), mount + bind (0.1 s), **"Creating game directories" 1.22 s** (`systemd-tmpfiles --create /usr/config/system-dirs.conf`: 145 folders checked/created on the exFAT card) |
| sway start | 9.19 s | |
| sway to menu panels open | **8.77 s** | ROCKNIX sway config: `output DSI-1 power off`, then an exec: DSI-1 on, sleep 1, transform 90, sleep 1, off (built for EmulationStation's bottom app); start_banana.sh waits for that dance + 1.5 s, powers DSI-1 on again and re-checks for 10 s; then banana-ui's own start (~5 s, not split further here) |
| menu shown | 19.43 s | library 25 shelves in 790 ms |

`banana-root.service` (overlay + libcheck, cached) 0.99 s runs in parallel and isn't on the critical path;
`banana-bootsplash` 1.0 s CPU over 6.5 s.

### 2.3 Autostart scripts (ROCKNIX's `/usr/lib/autostart`, run in series at every boot)

Thor-relevant: SM8550 platform quirks (profile.d vars, fan, governors, LEDs, scanout, `030-suspend_mode`
(suspend off), `096-cpuidle` (**disables cpu0's deeper idle state**: a power cost, probably a stability workaround; not
touched here)), AYN Thor device quirks (stick LEDs, panel calibration, game configs).

Not needed for BananaOS on the Thor (each small, together part of the ~2 s): `001-emulationstation` (symlink),
`001-sync-modules` (rsync of ES "Tools" modules into /storage/.config/modules), `010-moonlight` (moonlight.conf),
`010-pico8`, `010-uimode` (writes weston.ini; weston isn't used), `020-configs` (once), `055-hdmi-check` (`drm_tool`;
Thor has no HDMI), `111-sway-init` (rewrites /storage/.config/sway/config from ROCKNIX's kiosk config at every boot;
section 3, item B3). The rest (controller, display brightness, perf mode, audio, network, usbgadget, network services,
etc.) does work BananaOS relies on. The other ~90 devices' quirk folders are never run on the Thor (the runner only
enters `platforms/SM8550` and `devices/AYN Thor`): zero runtime cost.

### 2.4 Kernel modules

51 loaded, all for present hardware (audio DSP/codecs, ath12k Wi-Fi, BT over UART, Iris video codec, zram, pwm-fan,
battery) except `ntfs` and `ntfs3` (0 users; loaded by automount just in case a card is NTFS; ~500 KB). Nothing to gain.

### 2.5 Disk

| Where | Size | Note |
|---|---|---|
| `/flash/SYSTEM` (squashfs root, read-only) | 1.56 GB compressed (~9 GB unpacked) | libretro cores 2.6 GB (476 cores; MAME alone 0.7 GB), Wine 1.1 GB, libretro-database 350 MB, ScummVM 170 MB, ARMSX2 160 MB, slang shaders 140 MB, 885 programs in /usr/bin |
| `/flash` partition | 2.0 GB, **515 MB free** | see question Q7 (ROCKNIX update in Phase 4) |
| `/storage` | 79.7 GB, 61 GB free | |
| `/storage/.local/share/fex-emu` | 9.1 GB | FEX x86 rootfs for Steam: keep while Steam is wanted |
| `/storage/games-internal/roms/steam` | 19.8 GB | Steam's game library on internal storage (the card is `/storage/roms`): owner's, keep |
| `/storage/pokedaisy` | 3.0 GB | owner's app |
| `/storage/legcord` + `.config/legcord` | 1.0 GB | Discord (owner's app) |
| test leftovers (other agents/sessions) | **~1.26 GB** (`du -sh`) | `rec14` 586 MB (raw .bgra frames), `bxa` 189 MB, `artemis-bench` 140 MB, `artemis.prev` 135 MB, `artemis-bananaos-test` 128 MB, `.debug` 36 MB, `rec` 20 MB, `artemis.bak-androidui` 14 MB, `.banana/banana-ui.prev` / `.before-svg` / `.before-rescan` 16 MB; `.banana/bak` 44 MB is the owner's backups (kept). Earlier sizes here were busybox `du -s` 512-byte blocks read as KB |
| card `/storage/roms` | 145 system folders | non-empty: gba 490, nds 480, pc 383, psvita 15, 3ds 5, ports 4, windows 3, n64 2, steam, psx, pico-8, dreamcast 1 each; the rest are the empty folders `create_game_dirs` makes |

Played systems (playstats.tsv): nds, 3ds, gba, ports (PokeDaisy, Artemis), steam, n64, discord, apps.

## 3. Findings, ranked by benefit / risk

Legend. **How**: S = sideload kit only (a mask/symlink or drop-in in `/storage/.config/system.d`, a udev rule in
`/storage/.config/udev.rules.d` (= `/etc/udev/rules.d`, which overrides `/usr/lib/udev/rules.d`), a ROCKNIX setting,
or a BananaOS script; all reversible, all applied by `banana-kit-apply` as the `sway-touch.service` mask already is).
I = needs a custom ROCKNIX image (the `rocknix/` package route, docs/THOR-ROCKNIX.md). Benefit/risk 1 (low) - 3 (high).

### A. Strip (mask/disable), sideload-only, low risk

| # | Item | Benefit | Risk | Recommendation / how | What could break |
|---|---|---|---|---|---|
| A1 | `touchkeyboard.service` | 1: 0.24 forks/s, 1 MB, a 5 s poll for a feature that is off | 1 | **strip**: mask in system.d | ROCKNIX's own on-screen keyboard toggle (ES fallback only); BananaOS starts wvkbd itself |
| A2 | `rpcbind.service` + `rpcbind.socket` | 1 (+ closes port 111 on the LAN) | 1 | **strip**: mask both | NFS mounts, none in use |
| A3 | `rocknix-report-stats.timer` | privacy, not speed | 1 | **owner's call** (Q2): mask | ROCKNIX loses one install from its anonymous statistics |
| A4 | `avahi-daemon` (+ socket) | 1 | 1 | **owner's call** (Q3); keep if they use `SM8550.local` or Samba discovery | `.local` name and network-browse discovery of the share |

### B. Adapt (keep the feature, cut the waste), sideload-only

| # | Item | Benefit | Risk | Recommendation / how | What could break |
|---|---|---|---|---|---|
| B1 | **input_sense restarts per game**: `/usr/lib/udev/rules.d/99-input.rules` runs `killall input_sense` on every input add/remove/change; gptokeyb's "Fake Keyboard" (and InputPlumber's targets) trigger it at each game start and quit | 2: two restarts per launch (each re-reads ~40 settings; 27 restarts this boot, 50 "killall failed" lines); a candidate cause of QA #12 and of "START ignored once after idle" | 2 | **adapt**: a same-named `99-input.rules` in `/storage/.config/udev.rules.d` that skips virtual devices (`DEVPATH=="/devices/virtual/*"`) and keeps the real hotplug cases | volume/power keys after hot-plugging a real controller (must still restart then); InputPlumber's virtual DualSense is also under /devices/virtual and carries the pad's hotkeys, so its (re)creation must still restart input_sense; test: volume keys, power-key sleep, lid, BT pad plug, 10 game start/quit cycles |
| B2 | **Games card lookup**: ROCKNIX setting `system.gamesdevice` is empty, so automount scans all ~120 UFS partitions 4 times with `blkid` | 2: ~1 s off the critical path (estimate: blkid 0.2-0.37 s each warm, more cold; to be confirmed by one reboot) | 1 | **adapt**: set `system.gamesdevice=/dev/mmcblk0p1` (the script already falls back to the scan when that device is missing) | a card with a different partition layout (falls back to the scan) |
| B3 | **ROCKNIX's sway kiosk config** (built for EmulationStation: DSI-1 on, sleep 1, transform 90, sleep 1, off; `emulationstation` window rules; a DP-1 workspace rule) is copied over `/storage/.config/sway/config` at every boot by `111-sway-init` | 3: **~3 s faster menu at boot** (the dance + start_banana.sh's 1.5 s wait + its 10 s re-check loop) and 3 fewer bottom-panel power transitions per boot | 2 | **adapt**: a BananaOS sway config used only when the overlay is mounted (e.g. `SWAY_DAEMON_ARGS="-c ..."` through a `sway.service` drop-in, or 099-banana rewriting the file after 111-sway-init); keep ROCKNIX's emulator window rules (titles "Bottom/Secondary/[w2]", RetroArch vertical-check, lowerdeck) | the ES fallback must still get ROCKNIX's file; any emulator relying on a ROCKNIX window rule; panel rotation (DSI-1 transform 90 set statically instead) |
| B4 | **145 ROM folders recreated at every boot** (`create_game_dirs`, 1.22 s on the critical path) | 2: ~1.2 s boot | 2 | **adapt** (owner's call, Q5): bind-mount an empty file over `/usr/config/system-dirs.conf` before automount (same pattern as the existing `usr-bin-start_steam_arm64.sh.mount`); BananaOS can create a system's folder when the owner adds games | a new system from a ROCKNIX update gets no folder automatically; Files/Samba users who drop ROMs into a folder that doesn't exist yet |
| B5 | `powerstate.service` polls the battery every 2 s (1.3 forks/s) | 1-2 | 2 | **replace with a BananaOS system**: a udev `power_supply` change rule (or banana-ui's own battery reading, it already has one) calling `gpu_performance_level` on AC change; then mask powerstate | GPU level switch on plug/unplug; low-battery warning (BananaOS has its own shutdown, but no warning sound) |
| B6 | `fancontrol` forks `awk` every 3 s, restarted at each game start (runemu.sh:409/667) | 1 | 2 (thermal) | **keep for now**; later a fork-free loop (shell `read` of the zones) behind the same `cooling.profile` | fan curve = hardware safety; no change without a temperature test under load |
| B7 | `output_monitor` (external display via USB-C DP) | 1 (0.5 forks/s) | 2 | **keep** (External display is on THOR-STATUS's "not yet seen" list) | external display switching |

### C. BananaOS's own costs (not ROCKNIX, but the biggest numbers)

| # | Item | Benefit | Risk | Recommendation |
|---|---|---|---|---|
| C1 | **banana-ui at rest: ~26 frames/s, ~53 % of one core, continuously** (log: `frames: 26 in 1013 ms, draw 7.4 ms, copy 4.2 ms`), measured twice 10 s and 5 s with the same result | **3** (battery, heat, fan noise; more than all ROCKNIX daemons together) | 2 | separate task, own design: find what animates at rest (tabs home / video background / box animation?) and drop to 0 fps when nothing changes. Note: here a game (Azahar from the bench script) ran outside the menu's game hooks, so the menu didn't know a game was up; whether it goes quiet inside a normal launch wasn't measured. Needs a clean "menu idle, no game" sample to confirm the at-rest number (Q8) |
| C2 | `osd-watch`: `sleep 0.25` + two `$(raw ...)` subshells per tick = **4.4 forks/s**, the largest forker | 2 | 1 | adapt: fork-free wait (`read -t` on its own fifo) and inline reads; or hook the brightness change at its source |
| C3 | `panel-guard.py`: `pidof` subprocess per app per tick (0.35/s) + grim every 15 s | 1 | 1 | adapt: scan `/proc` in Python instead of `pidof` |

### D. Keep (evidence that BananaOS or the Thor needs it)

InputPlumber (the game pad itself), input_sense (keys; adapt B1 only), fancontrol, pipewire/wireplumber, NetworkManager +
iwd, sway + Xwayland (lazy) + mako (BananaOS's libcheck toast), seatd, usbgadget (Settings > Network > USB),
smbd/nmbd/wsdd2 (off until File sharing is on), rocknix-memory-manager + zram recompress, systemd-oomd, the SM8550 and
Thor quirk scripts, EmulationStation's binary and `es_systems.cfg` / `es_features.cfg` (BananaOS reads its systems and
per-emulator options from them, and ES is the fallback frontend), ROCKNIX's `runemu.sh`, gptokeyb, ledcontrol /
analog_sticks_ledcontrol / gpu_overclock (Settings > Handheld), Bluetooth stack (controllers; idle when off).

### E. Only with a custom image (no runtime gain)

| # | Item | Benefit | Risk | Note |
|---|---|---|---|---|
| E1 | Drop emulators/cores the owner doesn't use (MAME family 1.2 GB, Wine 1.1 GB, ScummVM, PS2/PS3/Xbox/Switch emulators...) | image size and `/flash` room only (Q7); zero RAM/CPU | 2 | needs a ROCKNIX build with BananaOS's package (`tools/rocknix-banana.sh`) and an emulator list the owner signs off (Q6); every ROCKNIX update then means rebuilding the image |
| E2 | Drop the ES-only autostart scripts (section 2.3) and the other devices' quirks | <1 s boot; quirks: none | 2 | upstream-diverging patches to carry |
| E3 | Drop ROCKNIX's 90-device quirk tree, docs, locales | none at runtime | 1 | not worth an image on its own |

### F. Housekeeping (owner OK, not ROCKNIX)

~1.26 GB of test leftovers in `/storage` (table in 2.5). `/storage` has 61 GB free, so it is tidiness only. Some belong
to other agents' Artemis/benchmark work and `/storage/stress` is in use by the running benchmark queue: delete only
after each owner of the work says so (Q4).

## 4. Approaches

1. **Sideload-only debloat (recommended first).** A1-A2 (+A3/A4 per owner), B1-B4, later B5, as files in the sideload
   kit (`rocknix/sideload/`), applied and undone by `banana-kit-apply` (the `sway-touch` mask is the precedent), guarded
   so they only apply when the overlay is mounted (the ES fallback keeps ROCKNIX as shipped), plus PC tests in
   `rocknix/tests`. Expected: menu ~5 s sooner at boot (19.4 s -> ~14-15 s, to be measured), 2 fewer service restarts
   per game, ~2 forks/s less, port 111 closed. Survives ROCKNIX updates as long as unit names stay (checked by the
   kit at apply time).
2. **Replace ROCKNIX daemons with BananaOS systems.** B5 (powerstate), later input_sense's key handling in a BananaOS
   daemon (a bananad-lite for the Thor). Bigger win in churn and control (e.g. one owner of the power key), bigger
   risk: keys, sleep and battery are things the owner notices at once. Worth it only after approach 1 and the ROCKNIX
   update (Phase 4), since the update changes these scripts.
3. **Custom ROCKNIX image without the unused parts.** Only image size and `/flash` room; no runtime gain; every ROCKNIX
   nightly becomes a rebuild. Not recommended now; revisit if `/flash` space blocks the ROCKNIX update (Q7).

Separately, **C1 (the menu's 26 fps at rest) is the largest single saving** and should be its own task.

## 5. Owner questions

1. **Go ahead with approach 1** (A1, A2, B1, B2, B3, B4), each as its own commit with a device check and an undo?
2. **ROCKNIX install statistics** (stats.rocknix.org, once per boot): keep (helps ROCKNIX count Thor users) or turn off?
3. **avahi / `SM8550.local`**: do you ever reach the Thor by name or browse it on the network? If not, turn it off.
4. **Test leftovers** (~1.26 GB: rec14, artemis-bench, artemis.prev, artemis-bananaos-test, artemis.bak-androidui, .debug,
   bxa, old banana-ui copies): delete, or keep some?
5. **Empty ROM folders**: OK that ROCKNIX stops recreating its 145 system folders on the card at every boot (saves
   ~1.2 s; folders you already have stay; BananaOS would make a folder when needed)?
6. If a custom image is ever built: **which systems do you play** besides DS, 3DS, GBA, N64, PC/Windows, Steam,
   PS Vita, PS1, Dreamcast, PICO-8 and Ports?
7. Before the ROCKNIX update (Phase 4): `/flash` has 515 MB free next to a 1.56 GB SYSTEM. Not yet checked whether a
   newer, bigger SYSTEM fits the update path; to check before Phase 4 (no change needed now).
8. **SSH**: root login with a password is on and the root password is ROCKNIX's default, so anyone on the same Wi-Fi
   can log in as root. Switch to key-only (our PCs already use keys)?
9. The menu at rest (C1): want it as a separate task now? (It needs a clean idle sample with no benchmark running.)

## 6. Not measured / open

- No tracefs, so no per-process wakeup trace; context switches and forks stand in.
- A clean "menu idle, no game" sample was not possible (the benchmark queue ran the whole time); the ROCKNIX daemon
  numbers don't depend on it, the menu's do.
- Boot savings for B2-B4 are from the journal and timing of the pieces; each needs a reboot to confirm (owner OK).
- Banana-ui's own ~5 s start after sway isn't split here.
- Observed for the coordinator, not part of this survey: the benchmark's Azahar (pid 173285) sat at ~2-4 % of a core
  for over 15 minutes (past its 225 s run time) while the queue waited behind it.

## 7. Owner's answers (2026-11-30, through the coordinator)

- Approach 1 approved: A1, A2, B1, B2, B3, B4, only while the overlay is active, EmulationStation's fallback untouched,
  each reversible (built as `banana-debloat`, plan doc above). ROCKNIX's install statistics: **off** (A3).
- avahi stays. SSH: password login kept, no change. Test leftovers: delete after listing the exact paths, nothing
  another agent uses today. Deleted 2026-11-30 11:40 EST: rec14, rec, bxa, .debug, the three old banana-ui copies
  (~836 MB); the four artemis-* folders wait for the coordinator. The menu's 26 fps at rest (C1): its own later task.

## 8. Pre-update check for the ROCKNIX update (Phase 4)

Before installing a newer ROCKNIX: `df -h /flash` and the new release's `SYSTEM` size. Today `/flash` is 2.0 GB with
`SYSTEM` 1.56 GB + `KERNEL` 34 MB and **515 MB free**. Check how ROCKNIX's boot-time update writes the new `SYSTEM`
(in place, or beside the old one first) and that it fits; if it doesn't, stop and ask the owner (options: an update
path that removes the old file first, or a slimmer custom image, E1). Also check after the update: `banana-libcheck`
passes, `banana-debloat status` (unit names it masks may change: touchkeyboard, rpcbind, rocknix-report-stats), the
`99-input.rules` override still matches ROCKNIX's file, and the sway exec text `banana-debloat sway` looks for.
