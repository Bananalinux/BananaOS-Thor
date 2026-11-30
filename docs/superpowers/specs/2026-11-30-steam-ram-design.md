# Steam games on the AYN Thor's 8 GB: findings and design (steam-ram)

Status: DRAFT for the design gate (2026-11-30). Branch `thor/steam-ram` (~/bl-thor-steam-ram, from thor/azahar-settings
49aa0eb2): six bug-fix commits, PC tests only, **nothing deployed**. Device work so far = measurement runs with test
files in `/storage/stress/steamram` (each run puts back what it touched; list in section 8).

Owner's request: "optimize Steam games that run through Steam to work better on the device, which only has 8 GB RAM."

## 0. Summary

- The biggest problems found are not RAM: **Steam from the Steam tab still stops sway and the menu** (the 11-29 nested
  fix only covered the Apps tile), **native Linux Steam games can't reach Steam's API** (Half-Life quits at once),
  and the Steam tab had **no Thor-button way out** (hence "quitting Steam needs a restart"). All three are fixed on the
  branch with regression tests; they need the owner's OK to deploy.
- RAM: the Steam client (nested, idle in the library) costs **about 1.25 GB**; 1.1 GB of that is Steam's web UI
  (steamwebhelper, CEF: 0.80 GB of process memory + 0.33-0.38 GB of GPU buffers), and it doesn't shrink while a game
  runs. With the menu, sway and ROCKNIX's services up, **a game can hold about 4.3-4.5 GB before MemAvailable reaches
  500 MB** - without zram being touched - and a 5 GB stand-in still ran stall-free with zram taking the cold memory of
  Steam's UI and the menu. GPU memory is ordinary RAM that cannot be swapped.
- ROCKNIX's memory settings (zram lz4 at 100 % of RAM, swappiness 100, MGLRU, systemd-oomd on the games slice) held up;
  zstd compresses better but stalls more: no change proposed. The real levers are Steam's own footprint
  (`-cef-disable-gpu`: ~0.2 GB, as an option) and what the menu keeps while a game runs (~0.2-0.4 GB, menu-side task).

## 1. How Steam and its games run today (read from the device)

| Layer | What it is on the Thor |
|---|---|
| Client | Valve's **native ARM64** Steam client (`steamrtarm64/steam`, `linuxarm64` beta manifest, built 2026-11-13), Big Picture (`-deckard -steamos3 -gamepadui -noshaders`), its UI in a native ARM64 CEF (`steamwebhelper`: 8 processes, pinned to CPUs 2-6 by `steamwebhelper.sh`) |
| Compositor | Meant to be: gamescope **nested in sway** (`--backend wayland`, sideload `start_steam_nested.sh`), `--xwayland-count 2 --mangoapp`, full screen on DSI-2, sway + the menu stay up. **Actually from the Steam tab: ROCKNIX's script** (gamescope `--backend drm`, `systemctl stop sway`, `systemctl start essway` after) - see 2.1 |
| x86 Linux games | Valve's own "FEX" compatibility tool (Steam app 3127680, **FEX-2607-76-g37265b1**, `FEX_PORTABLE=1`: ROCKNIX's `/storage/.config/fex-emu` is NOT used; per game a fresh `compatdata/<app>/fex-emu/Config.json` from its template) + Steam Linux Runtime soldier / scout-on-soldier; x86 Mesa from ROCKNIX's FEX RootFS (`STEAM_COMPAT_GRAPHICS_PROVIDER`) |
| Windows games | Proton for ARM64 in `compatibilitytools.d` (GE-Proton11-12-aarch64, proton-cachyos-11.0-20261015-slr-arm64): ARM64 Wine, x86 code through FEX as Wine's ARM64EC/WOW64 emulator, DXVK/VKD3D-Proton on host Turnip (Mesa 26.2.4). Not measured: no Windows game installed |
| Process placement | `systemd-run --scope --slice=games.slice --unit=steam-bigpicture`, Steam `oom_score_adj` 500; Steam starts games through `steam-launch-wrapper --oom-score-adjust 900` |
| Installed games | Half-Life (70, native Linux i386 GoldSrc) only; Steam Cloud on for its `SAVE/` |

## 2. Bugs found on the way (fixed on the branch, not deployed)

### 2.1 Steam from the Steam tab stops sway and the menu (P0: the top-panel wedge path)

- Reproduced 2026-11-30 11:00 (Thor time) through the menu's launch file with `Steam.desktop`: journal
  `Started steam-bigpicture.scope` / `Stopping sway.service`; gamescope ran `--backend drm --prefer-output DSI-2,DSI-1`;
  2 panel hand-overs (start, end), DSI errors stayed 0, the menu came back through essway.
- Also found while testing: gamescope's nested window doesn't always have app_id `gamescope` (run n4: app_id null,
  titled "Half-Life"), so the window helper finds it by gamescope's pid (`09ab5e1a`). start_banana.sh's sway rule
  `for_window [app_id="^gamescope$"] ... fullscreen enable` may miss such a window: to check on device after deploy.
- Cause: the menu starts games inside `banana-ns` (its own mount namespace; `systemd-run --scope` keeps it).
  `banana-steam-nested.service` bind-mounts the nested script over `/usr/bin/start_steam_arm64.sh` in ROCKNIX's own
  namespace only: md5 of that path = the nested script outside, ROCKNIX's script inside banana-ns. The Apps tile works
  because its `systemd-run --unit` service runs in ROCKNIX's namespace.
- Fix `df538569`: the sideload's stage also installs the nested script into the menu's overlay as
  `/usr/bin/start_steam_arm64.sh` (as it does `start_azaharplus.sh`); the bind mount stays for ROCKNIX's own view.
  (Alternative considered: a bind mount inside banana-ns - every banana-ns call would need it, and an update package
  wouldn't carry the script with its version.)

### 2.2 The nested start moved sway's focus to the top panel

- `swaymsg focus output DSI-2` before gamescope; the same command in the AzaharPlus launcher logged top-panel DSI
  timeouts (2026-11-30). Fix `479d8ddc`: no focus command; a helper moves gamescope's window with `move window to
  output DSI-2` if it opened elsewhere. (The menu's own sway rule from start_banana.sh already moves and fullscreens
  `app_id=gamescope` on DSI-2; the helper covers EmulationStation's path.) Seen on device: the window is on DSI-2.

### 2.3 Native Linux Steam games can't load Steam's API (Half-Life quits at once)

- Reproduced (run n2): `SteamAPI_Init(): Sys_LoadModule failed to load: /storage/.steam/sdk32/steamclient.so ...
  Failed to initalize authentication interface. Exiting...`. Valve's `steam.sh` makes `~/.steam/sdk32` / `sdk64`
  (links to `linux32` / `linux64`); ROCKNIX starts the client binary directly, so they never existed.
- With the two links made by hand (run n3, removed after): `SteamAPI_Init(): Loaded '.../linux32/steamclient.so' OK`,
  the game got to the map load, then **crashed loading c1a0** (open, see 2.5).
- Fix `217fdda0`: the nested start makes the links when missing (a real folder there is left alone).

### 2.4 "Quitting Steam needs a restart"

- Hypotheses checked: (1) the Thor-button helper `steam-thorbtn.py` was started only by the Apps tile - **confirmed**
  (code; journal: no helper unit this boot). (2) InputPlumber takes the button - **not now**: its composite device's
  only source is the pad (event3); `gpio-keys-ayn` and `gpio-keys` can be grabbed (nobody holds them). (3) the menu's
  Quit leaves Steam's scope alive - **refuted for the nested start**: SIGTERM to the launcher's process group ended
  gamescope and Steam within 15 s (run q1). **Confirmed for the Apps tile** (run q2, its shape: `systemd-run
  --unit=steam-launch --wait`): the SIGTERM ended only the systemd-run client; 15 s later the unit was active and
  gamescope, Steam and 8 webhelpers were up - Steam keeps running behind the menu.
- Root cause: from the Steam tab, ROCKNIX's script stopped the menu (no Home menu, no Quit) and there was no helper:
  only Steam's own Power menu was left; from the Apps tile, Quit game left Steam running. Fixes: `fabf1b2a` (the
  nested start starts the helper, once; the Apps tile no longer does), `8f1ddf40` (the Apps tile runs start_steam.sh in
  its own process instead of a systemd-run unit, so Quit game ends it - possible since `df538569` puts the nested start
  in the menu's overlay). With 2.1 the menu stays up, so its Home > Quit game works from both.
- Workaround today (verified in q2): Steam's Power > "Switch to Desktop" runs ROCKNIX's `steamos-session-select`
  (`killall gamescope steam FEX`): Steam, gamescope and the webhelpers were gone 10 s later. On the DRM path ROCKNIX's
  script then starts essway (the menu) again.

### 2.5 Open: Half-Life crashes loading a map under FEX

After the API fix the engine starts (GL shaders compile, Steam auth, `Spawn Server c1a0`, WADs load), then the process
ends without a message (Steam: "Game process removed" 6 s after start). Not investigated further: it is a FEX / x86
Mesa compatibility question, not memory. Started without `+map` (run n4) it ran 120 s at its main menu without a
problem (the measurement in section 4).

## 3. Memory settings today (ROCKNIX's `rocknix-memory-manager`, `/etc/swap.conf`)

- zram0: 100 % of RAM (7.3 GB), primary **lz4**, zstd registered for recompression (only on `--optimize` /
  `--recompress`, which nothing calls), `mem_limit` 50 % of RAM. No zswap, no swap file.
- vm.swappiness 100, page-cluster 0, watermark_scale_factor 100, compaction_proactiveness 40, overcommit 1,
  min_free_kbytes 45056, MGLRU on, THP `madvise`/`defer`, KSM running with 0 pages shared (nothing opts in).
- **systemd-oomd active** on `games.slice` (Steam and the games): the whole slice is killed at memory pressure > 60 %
  for 30 s or swap > 90 % used. The menu and sway are in `system.slice`. Kernel OOM order: Steam's games 900, Steam
  500, everything else ~0.
- tmpfs `/tmp`, `/var`, `/dev/shm`, `/run` nearly empty at rest.

## 4. Where the RAM goes (measured)

Method: `memmon.py` on the Thor (1 s system samples: meminfo, zram, PSI, vmstat, temperatures; every 5 s each process's
PSS/RSS/swap from `smaps_rollup` and its GPU memory from DRM `fdinfo`). GPU memory on the Thor is shmem pinned by the
GPU (`Shmem`/`Unevictable` in meminfo): it counts against the 8 GB and can't be swapped. A compositor's GPU figure
includes buffers it imported from clients, so per-process GPU numbers overlap.

| State (MB) | MemAvailable | Steam processes PSS + GPU | Menu (banana-ui) PSS + GPU | sway PSS + GPU | Other services PSS |
|---|---|---|---|---|---|
| Menu at rest, no Steam | 6014-6039 | - | 136-146 + 177-194 | 61-121 + 103-129 | 167-189 |
| Steam alone, ROCKNIX DRM path (today, menu + sway stopped) | 5181 (min 4806 at start) | 1132 + 574 | stopped | stopped | 163 |
| Steam alone, nested (fixed path), idle in the library (4 runs) | 4752-4890 (min 4342-4430 at start) | 1083-1130 + 487-537 | 140-220 + 146-185 | 48-60 + 136-159 | 180-200 |
| Steam + Half-Life at its main menu (FEX, GoldSrc GL), nested | 4362 | 1162 + 593 (+ game 274 + 210) | 222 + 146 | 48 + 186 | 221 |

Steam's share, nested: steamwebhelper **800 PSS + 328 GPU** (8 processes, 471 of it anonymous), the client 177 + 28,
Xwayland x2 66 + 78, gamescope 40 + 53, mangoapp ~28 + 22. The scope's peak (systemd) was 1.7-2.0 GB including file
cache. Starting Steam takes ~2 min of CPU and peaked the CPU at 86-92 C. No swap was used in any of these runs; PSI
memory stall ~0.

For scale: a 3DS game in AzaharPlus holds 1.15 GB of GPU memory + 0.71 GB of its own.

The game itself (Half-Life's main menu under FEX) is small: 248 MB PSS (the FEX process) + 26 MB of FEX helpers + 210 MB
of GPU memory. **The Steam web UI does not shrink while a game runs** (848 + 371 MB during the game). Frame times:
mangoapp's log (MangoHud `autostart_log`) wrote nothing under nested gamescope, so there are no frame-time numbers
for the game; stalls under memory pressure were measured with the balloon's own pass times instead.

**Memory pressure** (a stand-in for a big game: `balloon.py` holds N MB of anonymous memory, each page half random /
half zeros, ~2:1 compressible, 40 % of it re-read every second; Steam up and idle; 150 s). P1 ran with the first,
unguarded balloon; after the Thor's services went down at 12:2x (cause: another agent's mount change, not this test,
coordinator) every later run used the guarded one: it grows only while MemAvailable stays >= 500 MB and frees
everything when MemAvailable < 500 MB or memory PSI full > 10 %; no oom_score_adj changes.

| Run | Balloon held | zram | Pass p50 / p99 / max (ms) | Passes > 1 s | MemAvailable min | Swap used max | zram stored -> compressed | PSI full | Swapped out (largest) |
|---|---|---|---|---|---|---|---|---|---|
| P1 | 5000 MB (unguarded) | lz4 (today) | 69 / 75 / 83 | 0 | 280 MB | 839 MB | 529 -> 142 MB (3.7:1) | 0.61 s | webhelpers ~320 MB, banana-ui 118, steam 99, Xwayland 29 |
| P5 | 4544 MB (floor reached, aborted after 15 s) | lz4 | 84 / 90 / 90 | 0 | 512 MB | 0 | - | 0.07 s | - |
| P2 | 4544 MB of 5000 (floor) | zstd | 88 / 98 / 104 | 0 | 556 MB | 516 MB | 389 -> 54 MB (7.2:1) | 1.04 s | banana-ui 65, webhelpers ~67, steam 30, Xwayland 48, gamescope 19 |
| P6 | 4288 MB (floor, aborted) | zstd | 81 / 94 / 94 | 0 | 504 MB | 3 MB | - | 0.06 s | - |
| (P3) | 6500 MB, unguarded | lz4 | invalid: Steam didn't start (the outage began) | | | | | | |

What this shows:
- **With Steam up and the menu kept, a game can hold about 4.3-4.5 GB before MemAvailable reaches 500 MB, and zram
  isn't even touched up to there**: the kernel drops file cache first (5.3 -> ~1 GB).
- Past that (P1: 5 GB) the kernel swaps the coldest anonymous memory into zram - Steam's web UI, the menu and the Steam
  client, exactly what should go - and the game's working set still ran without a single stall; no OOM kill, no
  systemd-oomd action, DSI 0 in every run.
- zstd stores about twice as densely (7.2:1 vs 3.7:1 on this data) but cost more: PSI full 1.04 s vs 0.61 s, passes
  ~20 ms slower, CPU up to 87.6 C. With 7.3 GB of zram and well under 1 GB of it used, density isn't the limit on
  this device: **lz4 (ROCKNIX's default) stays**.
- Frame times of a real game under pressure are still missing (Half-Life's maps crash).

**Half-Life A/B** (the owner's standard Steam test game from now on; its main menu for 120 s, the only scene that
runs - maps crash, 2.5; the Steam API test links made for the run and removed after; same boot, same order):

| | A: today | B: Steam UI without GPU (`-cef-disable-gpu`) |
|---|---|---|
| MemAvailable, game running | 4155 MB | 4251 MB |
| MemAvailable, lowest of the run | 4094 MB | 4186 MB |
| steamwebhelper PSS + GPU | 777 + 382 MB | 948 + 8 MB |
| Half-Life (FEX) PSS + GPU | 240 + 210 MB | 241 + 214 MB |
| Steam scope CPU time (systemd, whole run ~4 min 53 s) | 3 min 52 s | 3 min 38 s |
| CPU / GPU temperature, game phase max (mean CPU) | 73.5 / 53.6 C (58.6) | 77.4 / 54.8 C (59.5) |
| Steam scope memory peak (systemd) | 2.2 GB | 1.4 GB |

B saves ~0.2 GB (and 0.8 GB of peak) with no measured CPU cost while the game runs. **Frame times: none** - gamescope's
mangoapp writes no MangoHud log (tried `autostart_log` with and without `log_duration`); a frame-time source for
nested gamescope is still to be found (MangoHud's Vulkan layer in the game, or gamescope's own stats). How Steam's
screens feel without GPU hasn't been looked at (no top-panel grabs while Steam runs).

Also seen: banana-ui grew from ~140 MB PSS at boot to ~290 MB after half an hour of these runs (menu SIGSTOP/CONT
cycles, screensaver) - worth a look by the menu's side (lever 4).

## 5. Levers, ranked (measured benefit / risk)

Noise between identical runs is about +-100 MB of MemAvailable, so single-digit-percent levers can't be told apart from
it; the per-process figures are steadier.

| # | Lever | Measured benefit | Risk / cost | Verdict |
|---|---|---|---|---|
| 1 | Section 2's fixes (nested start from the Steam tab, API links, ways out of Steam) | the menu isn't stopped and restarted (no panel hand-overs); native Linux games can start; Quit / Thor button end Steam | low; owner-visible | **do** (needs OK) |
| 2 | Steam's web UI without GPU (`-cef-disable-gpu`, runs L2 and the Half-Life A/B) | webhelper GPU ~340-380 -> 8 MB, its PSS +120-170: **~0.2 GB net** (MemAvailable +96 MB with Half-Life, +~100 MB idle), Steam's peak 2.2 -> 1.4 GB; no extra CPU time measured | the Steam UI drawn on the CPU: menus / Quick Access may feel slower; not yet looked at on screen | **offer as a setting**, default off until the owner has seen it |
| 3 | No `--mangoapp`, one Xwayland (`--xwayland-count 1`, run L1) | mangoapp ~50 MB + one Xwayland ~50 MB: **~100 MB** | no Steam performance overlay; some games want the second X server | no (small) |
| 4 | The menu lets go of its GPU memory and caches while a game runs | banana-ui holds 140-220 MB + 146-185 MB GPU during Steam/games, sway 130-186 MB GPU (partly imported): **up to ~0.2-0.3 GB** | menu code change; the way back to the menu redraws from scratch | propose as its own task (menu side) |
| 5 | zram lz4 -> zstd | zstd 7.2:1 vs lz4 3.7:1, but more stall time (PSI full 1.04 vs 0.61 s) and heat; zram never close to full | CPU and heat | **no** (lz4 stays) |
| 6 | OOM order: the menu kept, the game first | 0 MB; the menu is `oom_score_adj` 0 today (sway, pipewire, inputplumber -500; Steam 500, games 900) | low | **do**: menu -500 like sway |
| 7 | ROCKNIX services off during games (debloat agent) | ALL other services together ~180-220 MB PSS | features break | leave to the debloat survey |
| 8 | FEX memory (code cache) | the game's FEX process was 248 MB PSS for GoldSrc; Valve's FEX 2607 has no disk cache yet (FEX 2609+) | per-game config files Steam rewrites | not now; revisit with a big x86 game |
| 9 | Closing the Steam client during play | would free ~1.2-1.7 GB | Steamworks games need the client; Steam's UI doesn't shrink in-game (measured) | no |
| 10 | swappiness, THP, KSM, min_free | ROCKNIX's values held up in P1 (no stall, cache dropped before anon) | - | no change |

## 6. Proposal for the sideload kit

A. **Deploy the fixes** (six commits) on `thor/steam-ram` (df538569, 479d8ddc, 217fdda0, fabf1b2a, 8f1ddf40, 09ab5e1a) with
   the next sideload install. On-device checks after: Steam from the Steam tab AND the Apps tile: journal without
   "Stopping sway", gamescope `--backend wayland`, window full screen on the top panel, DSI 0; Home > Quit game and a
   3 s Thor-button hold each end Steam; `/storage/.steam/sdk32` and `sdk64` exist; Half-Life starts to its menu.
B. **Steam memory saver setting** (Settings > Steam, or the game page of the Steam system): "Steam's screens without
   GPU" (`-cef-disable-gpu`), off by default; the nested start reads it. Saves ~0.2 GB.
C. **Menu kept alive under pressure**: banana-ui `oom_score_adj` -500 (as sway) from bananasway.service / start_banana.sh.
D. Separate task for the menu (not in this branch): free the menu's GPU textures and caches while a game runs.
E. Keep ROCKNIX's zram/vm settings as they are (lz4, 100 % of RAM, swappiness 100, MGLRU, systemd-oomd): measured
   fine (section 4). Nothing to change.
Not proposed: closing Steam during play, mangoapp/Xwayland changes, FEX tuning, kernel or boot changes.

## 7. Questions only the owner can answer

1. OK to deploy the Steam fixes (A)? They change how Steam starts from both the Steam tab and the Apps tile (the menu
   stays up behind Steam; Quit game ends Steam).
2. Which Steam games do you want to play on the Thor (native Linux or Windows/Proton, how big)? Half-Life is the only
   one installed; a real heavy game is needed to measure frame times and a Windows title to measure Proton's share.
   May I install a free game or demo of a few GB for tests (which one)?
3. Do you want the "Steam's screens without GPU" setting (B), knowing Steam's menus may get slower? I'd show it to you
   on the device first.
4. Half-Life crashes when loading a map (FEX/graphics, not memory): worth a separate look?
## 8. Test files and state on the Thor

`/storage/stress/steamram`: memmon.py, balloon.py, steam-run.sh (stub) + steam-run.sh.real, steam-run2.sh,
start_steam_test.sh (the fixed nested script, test copy), start_steam_lever.sh, quit-test.sh, pressure-run.sh,
zram-set.sh, run folders. balloon.py there is the UNGUARDED first version used for P1/P3 (6.5 GB on 8 GB with
oom_score_adj 1000) was replaced by the guarded version (MemAvailable floor 500 MB with automatic abort, PSI full > 10 %
abort, no oom_score_adj change) after the 12:2x outage; P2, P5, P6 used the guarded one. Nothing of the sideload changed. Every run restores MangoHud.conf and Half-Life's cfg/SAVE
(md5 checked); the sdk32/sdk64 test links are removed after each run; zram is put back to lz4 / swappiness 100.
