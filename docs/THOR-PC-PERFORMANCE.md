# PC games on the AYN Thor: performance levers

> **Status:** a plan with code. Nothing here has been measured on a Thor. What the Thor actually runs is in
> [THOR-STATUS.md](THOR-STATUS.md), which wins where the two disagree. Written 2026-12-01 (branch `cloud/08-pc-perf`).

PC (Windows) games run as x86-64 Wine 11.0 (Kron4ek's wow64 build) on Box64, with DXVK 3.1.1 and VKD3D-Proton 3.0.1
turning Direct3D into Vulkan for Turnip, and Wine's X11 driver drawing through sway's Xwayland (`pc-games`, `run-pc`).
This page lists the levers that can make those games faster or smoother, ranked by expected gain against risk. For
each one it gives the source or the reasoning, what this branch changed, and how to A/B it on the Thor.

Where it lives:

- `usr/libexec/banana/pc-perf` holds the levers. Each one is a key of a game's `.pc` file. `/data/pc/perf.conf` (the
  same `key = value` lines) sets the owner's default for every game, and the built-in default applies after that.
  `pc-games run` evaluates `pc-perf env` before the memory mode's variables and before the game's own `env =` line,
  and both of those win over it. `run-pc` wraps the game through `pc-perf wrap` for `scale`.
  Tests: `system/tests/pc-perf-test.sh`.
- `usr/libexec/banana/pc-bench` is the measurement tool (below). Tests: `system/tests/pc-bench-test.sh`.
- Both are in `rocknix/extra-tools.list`, so the sideload ships them.

**Defaults:** nothing that changes scheduling, rendering or pacing is on by default. Two things changed for every
game, both on the same evidence as the code they fix:

- Box64's code cache goes in the runtime's cache folder.
- DXVK's shader cache path is set: the state-cache variable it replaces has done nothing since DXVK 2.7.

`sync = ntsync` only loads a kernel module that Wine 11 would use anyway if it were loaded. Everything else waits for
the owner's numbers. Once a lever wins, one line in `/data/pc/perf.conf` turns it on for every game.

## The keys and their precedence (a stable interface)

Other tools write these keys and should not need a parallel set. Per-game profiles (cloud/12-steam-profiles) are one
of them. The names and the order below stay fixed; a new lever adds a key and renames none.

| Key | Values | Built-in default | What it sets |
|---|---|---|---|
| `cores` | `all`, `big` (3-7), `prime` (5-7), a taskset list | `all` | taskset of the game's shell, `BOX64_MAXCPU` |
| `server` | `normal`, `high` | `normal` | Wine's server at nice -5 on the game's cores |
| `sync` | `ntsync`, `server` | `ntsync` | `modprobe ntsync` (or not) |
| `fps` | a number, `off` | `off` | `dxvk/dxgi/d3d9.maxFrameRate`, `VKD3D_FRAME_RATE` |
| `latency` | 1-16 | DXVK's | `dxgi/d3d9.maxFrameLatency`, `VKD3D_SWAPCHAIN_LATENCY_FRAMES` |
| `present` | `fifo`, `mailbox`, `immediate`, `relaxed` | Mesa's | `MESA_VK_WSI_PRESENT_MODE` |
| `compile` | a number (0: all cores) | DXVK's | `dxvk.numCompilerThreads` |
| `dynacache` | `on`, `off`, `ro` | `on` | `BOX64_DYNACACHE` (1/0/2), its folder in the runtime |
| `box64rc` | `system`, `none`, a file | `system` | `BOX64_NORCFILES` / `BOX64_RCFILE` |
| `scale` | `off`, `540p`, `720p`, `900p` | `off` | gamescope with FSR around the game (run-pc) |

pc-games' own keys sit beside these and keep their meaning: `preset`, `mem`, `ksm`, `d3d`, `hud`, `env` and `args`.

**Precedence, from the strongest to the weakest:**

1. The game's own `env =` line in its `.pc`. Its variables are exported last and win over everything.
2. A key that the game's own `dxvk.conf` sets (its folder's, or the one `DXVK_CONFIG_FILE` names). It is never
   overridden by `fps`, `latency` or `compile`, nor by the memory mode.
3. The memory mode's variables (`mem`, pc-memory). They set other DXVK keys than pc-perf does. On the same key, the
   one exported or placed later wins: pc-perf's `DXVK_CONFIG` entries go after pc-memory's.
4. **The game's `.pc` key** (`pc-games set <file.pc> <key> [value]`; no value takes it away).
5. **`/data/pc/perf.conf`**: the defaults for every game, as `key = value` lines.
6. The built-in default (the table).

`pc-perf get <file.pc> <key>` prints the value as it applies after 4-6. `pc-bench` writes every key's value into its
record, so a learned profile can be read back from `banana/pc-bench.tsv`.

## First, on the Thor: what the system offers

```sh
/usr/libexec/banana/pc-perf status
```

This prints:

- whether `/dev/ntsync` exists, or only its module;
- whether `taskset` and `gamescope` are installed;
- whether Mesa's overlay layer is installed (pc-bench's frame source);
- Box64's version, its rc file and how many sections that file has for Wine's own processes;
- the clusters' governors;
- perf.conf.

Paste it into the PR. Several levers below depend on it.

## The levers, ranked

| # | Lever | Key (default) | Expected gain | Risk |
|---|---|---|---|---|
| 1 | Frame cap at a divisor of 120 Hz | `fps = 40` / `60` / `30` (off) | Smoothness: even frame pacing; less heat, so sustained clocks | Low |
| 2 | Lower render resolution | in-game setting; `scale = 720p` (off) | GPU-bound games: up to ~2x fewer pixels | Low (in-game); medium (gamescope, unverified nested) |
| 3 | NTSync | `sync = ntsync` (on) | CPU-bound, many-threaded games: fewer wineserver round trips (each one is emulated code) | Medium: Box64 passing the ioctls through is unverified |
| 4 | Box64 preset `fast` | `preset = fast` (balanced) | CPU-bound games: bigger blocks over Windows code, fewer barriers | Medium: crashes or glitches in some games |
| 5 | Box64 rc files win over presets | `box64rc = system` | Correctness of every A/B of 4 | None (a check) |
| 6 | Box64 DynaCache | `dynacache = on` (on) | Start time and the first minutes' stutter | Low: up to 2 GB on disk |
| 7 | DXVK shader cache path | (always) | Second-run compile stutter | None |
| 8 | Big cores only | `cores = big` (all) | Main thread never lands on an A510 | Medium: well-threaded games lose 3 cores |
| 9 | Wine's server priority | `server = high` (normal) | Lower latency of server calls under load | Low |
| 10 | DXVK compiler threads | `compile = 4` (DXVK's: all) | Compile stalls don't take the game's cores | Low: shaders take longer to finish |
| 11 | Frame latency | `latency = 1` (DXVK's) | Input latency in GPU-bound games | Low: can cost fps |
| 12 | Present mode | `present = mailbox` (Mesa's FIFO) | Lower latency, uncapped | Low: more GPU work and heat; pair with `fps` |
| 13 | Clock profile | menu's per-game performance mode | Long sessions: less throttling | Low |
| 14 | Memory mode on ROCKNIX | `mem = auto` (now shipped) | Games near 8 GB: video memory sized to the RAM, the guard | Low (done, below) |

### 1. Frame cap at a divisor of the refresh rate (`fps`)

- **Why.** Under sway the top panel runs at 120 Hz (review 08, PERF-07). A game that makes 45-55 fps shows each frame
  for 2 or 3 refreshes in no fixed order, which reads as judder even at a good average. Capped at 60, 40 or 30, each
  frame is shown for 2, 3 or 4 refreshes, evenly. This is the Steam Deck's 40 fps idea. The cap also leaves the cores
  and the GPU idle part of each frame. Less heat means the clocks hold for longer (rank 13).
- **Source.** DXVK 3.x has no `DXVK_FRAME_RATE` any more: it is in v2.7.1 and gone from v3.0. The limits are DXVK
  config keys now: `dxvk.maxFrameRate` (new in 3.x), `dxgi.maxFrameRate` and `d3d9.maxFrameRate` (DXVK v3.1.1's
  `dxvk.conf`). VKD3D-Proton's README: "The `VKD3D_FRAME_RATE` environment variable can be used to limit the frame
  rate."
- **Changed.** `fps = <n>` writes all three DXVK keys into `DXVK_CONFIG` and sets `VKD3D_FRAME_RATE`. A key the game's
  own `dxvk.conf` sets is left to that file (the same rule as pc-memory's PM-10). wined3d / OpenGL games get no cap.
- **A/B.** `pc-bench -l nocap Game`, then `pc-games set Game.pc fps 40`, then `pc-bench -l fps40 Game`.
  - Look at the 1% low. Expect it to rise toward 40.
  - The average falls to about 40 by design.
  - Look at the temperature and the X3's average clock over a 10-minute run (`-t 600`).
  - Judge the judder by eye too: the numbers are window averages.

### 2. Render resolution

- **In the game's own settings, no code.** Wine's X11 driver changes the mode through RandR. Xwayland (21.1 and later)
  emulates the mode with a `wp_viewport` on the game's window, and sway scales it to the panel. Source: Xwayland's
  `hw/xwayland/xwayland-window.c`: "This path gets hit by most games / libs (e.g. SDL, SFML, OGRE)". 1280x720 is 44%
  of the pixels of 1920x1080. This is the first thing to try for a GPU-bound game. Check that the picture fills the
  top screen: if it sits in a corner, the emulation didn't apply.
- **`scale = 540p | 720p | 900p` (gamescope, FSR).** ROCKNIX already runs gamescope nested in sway for Steam
  (`rocknix/sideload/start_steam_nested.sh`: `gamescope --backend wayland -f -W ... -w ...`).
  - `pc-perf wrap` starts the game in `gamescope --backend wayland -f -W 1920 -H 1080 -w 1280 -h 720 -F fsr`.
  - Wine is pointed at gamescope's own Xwayland: its socket is handed to pc-games through `BANANA_PC_X11`, which
    otherwise picks sway's `X0`.
  - The result is a sharper upscale than the bilinear above, at the cost of gamescope's memory and a compositor pass.
  - Unverified on the Thor: the pads and input through the nested gamescope, and `start_banana.sh`'s window rule
    (`app_id` gamescope already goes full screen on the top screen).
- **Not available:** Wine's "fullscreen hack" FSR (`WINE_FULLSCREEN_FSR`) exists only in Proton's and GE's Wine, not in
  Kron4ek's vanilla build.
- **A/B.** The same scene at 1080p and at 720p in the game's settings, then `scale = 720p` with the game at 1080p.

### 3. NTSync (`sync`)

- **Why.** Every Windows wait, event and mutex used to be a round trip to `wineserver`. Under Box64 both sides are
  recompiled x86 code, so each trip costs several times what it costs on a PC. With NTSync they are ioctls on
  `/dev/ntsync`, handled in the kernel.
- **Source.** Wine 11.0's ANNOUNCE: "The NTSync Linux kernel module is used when available… shipped with the Linux
  kernel starting from version 6.14." `server/inproc_sync.c` just opens `/dev/ntsync`, so there is no variable to turn
  it on or off. `WINEESYNC` and `WINEFSYNC` do nothing in vanilla Wine 11: `pc-games` still sets both to 0, harmless.
- **Changed.** `pc-perf start` runs `modprobe ntsync` when the device isn't there and logs whether it is.
  `sync = server` skips the modprobe. An already loaded module can't be refused per game, short of `rmmod`.
- **Unverified:**
  - that ROCKNIX's 7.2 kernel builds `CONFIG_NTSYNC` (`pc-perf status`);
  - that Kron4ek's build was compiled with `linux/ntsync.h`;
  - that Box64 0.4.4 passes the ioctls through unchanged. The structures have the same layout on x86-64 and arm64,
    so this is likely.
- **A/B and check.**
  - During a game, `ls -l /proc/$(pgrep -f wineserver | head -n 1)/fd | grep -c ntsync` should be above 0.
  - Then `pc-bench -l ntsync`, `rmmod ntsync`, `pc-games set Game.pc sync server`, and `pc-bench -l server`.
  - Expect the gain where many threads wait on each other: Unity's job system, UE4's task graph.

### 4. Box64's preset (`preset`, already there)

- **Source.** Box64 at v0.4.4 / main (`src/include/env.h`, `docs/USAGE.md`). The defaults are BIGBLOCK=2,
  STRONGMEM=0, CALLRET=2 (0 in WowBox64), SAFEFLAGS=1, FASTNAN=1, FASTROUND=1, X87DOUBLE=0 and FORWARD=128.
  BIGBLOCK=3 extends bigger blocks to "all type of memory, useful for Wine programs". So `balanced`'s BIGBLOCK=2
  covers Wine's ELF parts, not the game's own PE code.
  - `balanced` (pc-games' default) sets BIGBLOCK=2, STRONGMEM=1 (stricter than Box64's 0: a barrier on stores, for
    Unity-style threaded games) and CALLRET=1.
  - `fast` sets BIGBLOCK=3, STRONGMEM=0, SAFEFLAGS=0, FASTNAN=1, FASTROUND=1, CALLRET=1 and FORWARD=1024.
  - `WEAKBARRIER` was removed from Box64 on 2026-11-30, so it is not used.
- **Not changed:** the presets themselves.
- **A/B.** `pc-bench -l balanced Game`, then `pc-games set Game.pc preset fast`, then `pc-bench -l fast Game`. Also
  watch for crashes, missing geometry and physics going wrong. If `fast` wins on most games, a candidate for
  `balanced` is BIGBLOCK=3 with STRONGMEM=1 kept: the block size without the memory-order risk. Measure it as a game's
  `env = BOX64_DYNAREC_BIGBLOCK=3` first.

### 5. Box64's rc files win over the presets (`box64rc`)

- **Source.** Box64's USAGE.md: "Settings priority… `~/.box64rc` > `/etc/box64.box64rc` > environment variables". The
  code agrees (`src/tools/env.c`, `ApplyEnvFileEntry`). `BOX64_RCFILE` replaces `/etc` and the built-in rc, but
  `~/.box64rc` is still read. On ROCKNIX, `/etc/box64.box64rc` links to `/storage/.config/box64.box64rc`
  (ROCKNIX `packages/compat/box64`).
- **What it means.** A section in that file that matches a Wine process, such as `[wine64-preloader]`, `[wineserver]`
  or a `[*]` section, silently replaces what a preset or a game's `env` sets. An A/B of rank 4 then measures nothing.
- **Changed.**
  - `pc-perf status` counts the sections for Wine's own processes.
  - `box64rc = none` sets `BOX64_NORCFILES=1`. This is for a clean A/B; it also drops Box64's per-game fixes.
  - `box64rc = <file>` sets `BOX64_RCFILE` to a file of the owner's.
- **Check.** `pc-perf status`, and `grep -n '^\[' /storage/.config/box64.box64rc ~/.box64rc`.

### 6. Box64's DynaCache (`dynacache`)

- **Source.** Box64 CHANGELOG: v0.3.8 introduced DynaCache, off by default. v0.4.4: "DynaCache is now enabled by
  default. It will compress the files and use up to 2GB of disk space." The variables are `BOX64_DYNACACHE` (0/1/2,
  where 2 means read only) and `BOX64_DYNACACHE_FOLDER`. The folder defaults to `$XDG_CACHE_HOME/box64` or
  `$HOME/.cache/box64`. ROCKNIX ships Box64 v0.4.4 (`PKG_VERSION="2f130fab…" # v0.4.4`, built with `-DSD8G2=On`).
- **Changed.** The folder is `<runtime>/cache/box64`, beside DXVK's, VKD3D's and Mesa's caches. On ROCKNIX that is
  `/data/pc/runtime/cache` on ext4: removing the runtime removes the cache too. On BananaOS's own image HOME is `/`,
  read-only, so before this the cache couldn't be written at all. `dynacache = off | ro` per game.
- **A/B (start time).** Clear the cache with `rm -rf /data/pc/runtime/cache/box64`. Then time from the menu's start
  to the game's first frame, twice. The second run should be faster. `dynacache = off` gives the comparison.

### 7. DXVK's shader cache path (always)

- **Source.** DXVK removed its state cache in 2.7: `DXVK_STATE_CACHE_PATH` is in v2.6.2 and absent from v2.7 on. The
  replacement is `DXVK_SHADER_CACHE_PATH`.
- **Changed.** pc-games sets `DXVK_SHADER_CACHE_PATH` to the runtime's cache folder, overridable from a game's `env`.
  The old variable stays, harmless. Before this, DXVK 3.1.1 kept its cache wherever its default put it.
- **Check.** After a run, `ls /data/pc/runtime/cache` shows DXVK's cache files.

### 8. Big cores only (`cores`)

- **Why.** The Thor has 3 A510s (cpu0-2), 4 A715/A710s (cpu3-6) and an X3 (cpu7). ROCKNIX pins its heavy emulators to
  3-7 (`FAST_CORES="taskset -c 3-7"`, `quirks/platforms/SM8550/040-affinity`; docs/THOR-TUNING.md). Box64's
  recompiler and a game's main thread on an A510 run at a fraction of an X3's speed.
- **Changed.**
  - `cores = big` (3-7), `prime` (5-7) or a list pins the game's shell before Wine starts (`taskset -p`), so the
    game, Wine's server and every helper inherit it.
  - `BOX64_MAXCPU` is set to the same count. Wine reports `sysconf(_SC_NPROCESSORS_ONLN)`, not the affinity mask, and
    Box64 caps that with MAXCPU (`src/os/sysinfo.c`), so the game sizes its worker pool to the cores it really has.
    `WINE_CPU_TOPOLOGY` is Proton-only.
  - Without `taskset` the game runs unpinned, and the log says so.
- **A/B.** `cores = all` against `big`. Watch the X3's and the A715s' average clocks in the summary, and
  `ps -eLo tid,psr,pcpu,comm | sort -k3 -rn | head` during play.

### 9. Wine's server priority (`server`)

- **Why.** With NTSync off, or for what NTSync doesn't cover (messages, handles, files), every thread that asks the
  server waits on it. The server is one recompiled process, and under load the scheduler can make it wait behind the
  game's own threads.
- **Changed.** `server = high` waits out any running server (`wineserver -w`), then starts the game's own at nice -5
  (`wineserver -p 30`, ended by pc-games after the game) on the same cores.
- **A/B.** `server = normal` against `high`, best with `sync = server` as well, to see the effect alone.

### 10-12. DXVK's compiler threads, frame latency, present mode

- `compile = <n>` sets `dxvk.numCompilerThreads` (DXVK's default 0 means every core). Review 19 suggests trying 4.
- `latency = <1-16>` sets `dxgi.maxFrameLatency` and `d3d9.maxFrameLatency` (DXVK's `dxvk.conf`: "Supported values :
  0 - 16"), plus VKD3D-Proton's `VKD3D_SWAPCHAIN_LATENCY_FRAMES` (read in `libs/vkd3d/swapchain.c`; its default is
  3).
- `present = fifo | mailbox | immediate | relaxed` sets `MESA_VK_WSI_PRESENT_MODE` (Mesa's `envvars.rst`).
  - Guide 05 (`cloud/05-run-wow`) found `mailbox` better for WoW in its arm64 mode on the Thor (2026-12-01). It is a
    shared lever.
  - Mesa 26.2 removed `vk_xwayland_wait_ready` (off by default since 24.1), so there is no Xwayland knob left to try.
- **A/B.** One key at a time, each against no key. Run `compile` across a scene change or a new area, where compile
  stalls show as 1% lows.

### 13. The clock profile while a PC game runs

- **Now.** The menu's `[pc]` system has `perf = performance` (`es-systems-to-banana.py`):
  - the X3 and the A715s on the `performance` governor at their top clocks;
  - the A510s on schedutil with a 55% floor;
  - the GPU's devfreq on `performance` (680 MHz: the kernel's top OPP; docs/THOR-TUNING.md).
- **The A/B.** For a long session, `steady` (schedutil with a 55% floor) may hold more fps than `performance` once the
  X3 heats and throttles. Set it with the menu's per-game performance mode (per-game-perf.conf), not here.
- **Measure.** `pc-bench -t 600`: the X3's average clock, the hottest zone and the fps in the second half against
  the first (samples.tsv).

### 14. The memory mode on ROCKNIX (done: shipped, the owner's decision of 2026-12-01)

- **What was wrong.** `run-pc` starts `pc-memory` around every game, but neither `tools/rocknix-sideload.sh`'s list
  nor `rocknix/extra-tools.list` shipped it. On the Thor `[ -x "$L/pc-memory" ]` was false, so no PC game got the
  memory mode:
  - DXVK was told of Turnip's heap, 75% of the RAM, as video memory;
  - there was no guard and no `pc-memory.tsv` record;
  - the menu's PC games option "Memory" (Auto / Tight / Off) did nothing there.
- **Changed.**
  - `pc-memory` is in `rocknix/extra-tools.list`. It calls nothing else of the sideload's: `share` and `ssh` only
    for `HW_PC_STOP`, which a systemd profile never uses (PM-15).
  - `hw-thor.conf` (rocknix-device appends it to `/run/banana/hw.conf`, which `/etc/banana/hw.conf` links to) gets
    the keys that fit ROCKNIX: `HW_PC_VRAM=30%`, `HW_PC_SYSCTL="vm.swappiness=150"`, `HW_PC_COMPACT=yes` and
    `HW_PC_GUARD=10`. `HW_GAME_CGROUP` (games.slice) was already in ROCKNIX's hw.conf, so the guard counts run-pc's
    scope.
  - `pc-memory status` (new) prints:
    - the mode, with its guard;
    - the sysctls it holds;
    - each zram's size and use;
    - memory, swap and PSI;
    - KSM;
    - the game's processes;
    - the video memory figures.
- **ROCKNIX against pc-memory's assumptions, step by step:**

  | Step | ROCKNIX | What pc-memory does there |
  |---|---|---|
  | The profile | `/etc/banana/hw.conf` → `/run/banana/hw.conf` (rocknix-device: hw.conf + hw-thor.conf) | reads it as on the own image |
  | `vm.swappiness` | ROCKNIX's memory manager sets 100 at boot | 150 for the game, put back only if still 150 (PM-08) |
  | `compact_memory` | written only if the file is writable | skipped otherwise |
  | Second zram | zram0 already as big as the RAM (rocknix-memory-manager "Auto") | `HW_PC_ZRAM` not set: none made |
  | KSM | ksmd already running on 8 GB+ | `run` is 1, so its settings are left alone; `ksm = on` and `tight` still mark the game's memory (`exec-ksm`, Python's ctypes; ROCKNIX has Python 3.14) |
  | Services | systemd's | never stopped (PM-15) |
  | Guard | needs `/proc/pressure/memory` (PSI) and `setsid` | no PSI: no guard and no record, but the game runs; no `setsid`: started in the background as it is |
  | The game's memory | the run-pc scope under `games.slice` | `HW_GAME_CGROUP` |
  | A crash | run-pc killed outright | the guard sees its owner gone and puts everything back (PM-01) |

  No step can stop a launch. run-pc ignores pc-memory's exit status, and every write is guarded.
- **Tests.**
  - `rocknix/tests/pc-sideload.sh` (new) stages libexec as the sideload does. Without the fix it fails with "the
    staged overlay has no pc-memory", and the game ran with swappiness 100 and no record. With it, it runs the staged
    run-pc on ROCKNIX's profile: the game runs with swappiness 150 and compaction done, everything is put back after,
    no zram is made, KSM is untouched, the guard's record of the game is in games.slice, and `status` reads back.
  - `system/tests/pc-memory-test.sh` gained a ROCKNIX-profile section with a crash of run-pc. It had 3 FAILs before
    the keys and `status`, and none after.
- **Device check (the owner).** Run each step in a second SSH session: pc-memory never stops SSH on ROCKNIX.
  1. Before a game:
     - `pc-memory status` should say "mode: off";
     - note `free -m`, `cat /sys/block/zram0/mm_stat` and `cat /proc/sys/vm/swappiness`.
  2. During the game, `pc-memory status` should say:
     - "mode: on for <game> (guard: running";
     - `vm/swappiness = 150`;
     - the game's processes in games.slice.
     Note "available", the zram use and "the game's processes". The game's headroom is RAM minus the peak used, and
     its swap is in `pc-memory report`.
  3. After it ends:
     - `pc-memory status` should say "mode: off", with swappiness back at 100;
     - `pc-memory report` has the game's line.
  4. Crash check: start a game, `kill -9` its run-pc (`pgrep -f run-pc`), and within the guard's tick (2 s) status
     should say "mode: off".
  5. A/B: `pc-bench` of a heavy game with `mem = auto` and `mem = off` (`pc-games set <game>.pc mem off`). Compare
     the RSS peak, swap and fps.
- **Guide 05's arm64 mode.**
  - 05's `pc-games mem` makes an arm64 entry `tight` unless it says otherwise. run-pc then starts the mode with KSM
    merging, and DXVK gets two thirds of the video memory, `trackPipelineLifetime` and Turnip's heap at half the RAM.
  - On ROCKNIX this now takes effect for WoW too. `BOX64_DYNAREC_PURGE` from `tight` is harmless there: there is no
    Box64 in arm64 mode.

## Considered and left out

- `WINE_LARGE_ADDRESS_AWARE` and the fullscreen-hack FSR: Proton's and Staging's Wine only.
- `WINE_CPU_TOPOLOGY`: Proton only; `BOX64_MAXCPU` does the job (rank 8).
- A native arm64 `wineserver` with x86-64 Wine, as Hangover does: a new binary and a version-locked protocol. Out of
  scope.
- `DXVK_FRAME_RATE` and `DXVK_STATE_CACHE`: gone from DXVK 3.x (ranks 1 and 7).
- `TU_DEBUG=forcecb` and the autotune A/B: covered in review 19 (P1) for every Vulkan program. Use `env =` and
  pc-bench to try them on a PC game.
- Changing `balanced`'s Box64 values: waits for rank 4's numbers.

## pc-bench: the measurement

```sh
/usr/libexec/banana/pc-bench [-t seconds] [-w warm-up] [-l label] [-s overlay|wine] [-k] <game.pc | game name>
/usr/libexec/banana/pc-bench report [game]
```

**How a run goes:**

1. It starts the game through `run-pc`, as the menu does: the scope, the memory mode where it exists, the levers.
2. It leaves `-w` seconds out (default 45) for the start and the loading.
3. It measures `-t` seconds (default 60).
4. It ends the game with `wineserver -k`, and run-pc's own clean-up runs after. `-k` leaves the game running.

**Frames.**

- The source is Mesa's overlay layer, where it is installed: `no_display`, a row every 250 ms with fps and frames.
  The layer is enabled with `VK_LOADER_LAYERS_ENABLE` and `VK_INSTANCE_LAYERS`. Box64 runs the native Vulkan loader,
  so it loads the native layer.
- Otherwise it is Wine's own `fps` debug channel: a line a second in `pc-games.log`, which pc-bench turns on with
  `WINEDEBUG=-all,+fps`.
- Each value is a window's average. "1% low" is the mean of the slowest 1% of the windows (at least one), so a single
  hitch shorter than a window is diluted.
- Compare runs of the same source only. The summary names the source.

**Also recorded, a sample a second:**

- the clocks of policy0, 3 and 7, and the GPU's;
- the hottest `cpu` or `gpu` thermal zone;
- the RSS of every Wine and Box64 process;
- the least `MemAvailable` and the most swap in use;
- the battery's draw (meaningless on the charger).

**Output.**

- `banana/logs/pc-bench/<game>-<date>[-label]/`: `summary.txt`, `samples.tsv`, `fps.txt` and the overlay's
  `frames.csv`.
- A line in `banana/pc-bench.tsv`, with the game's preset, pc-perf keys and memory mode, so a run says what it ran
  with.

### The A/B procedure (every lever above)

1. **The same scene.** Use a built-in benchmark if the game has one (put its switch in the `.pc`'s `args`), or a save
   next to a fixed walk. Set `-w` so that the run starts there.
2. **Cool to start.** Each run starts with the hottest zone under 50 °C (`cat /sys/class/thermal/thermal_zone*/temp`),
   off the charger, with the same brightness.
3. **Alternate.** A, B, A, B, A, B: three of each, with labels (`-l A`, `-l B`). Change only the one key, with
   `pc-games set Game.pc <key> <value>`; `pc-games set Game.pc <key>` with no value takes it away.
4. **Compare.** `pc-bench report Game`. A difference under ~3% is noise (docs/PERFORMANCE-0.5.0.md saw 2-3%
   run-to-run on another handheld). For a smoothness lever (1, 12), the 1% low and the eye count more than the average.
5. **Check the display after each session:** `dmesg | grep -cE "frame done timeout|tx failed"` must stay 0
   (THOR-STATUS's wedge rule). pc-bench never grabs the panel.
6. **Make a winner the default:** a line in `/data/pc/perf.conf` (e.g. `fps = 40`), and a note in this page's table.

**The first session (suggested order):**

1. `pc-perf status`.
2. A baseline of two games: one GPU-bound (a 3D D3D11 game), one CPU-bound (Unity or UE4).
3. Rank 3: NTSync. Check that the device is in use first.
4. Rank 5, then rank 4: look at the rc file before the presets.
5. Ranks 1 and 2 on the GPU-bound game.
6. Ranks 8 and 9 on the CPU-bound one.
7. Rank 6: two cold starts each way.

## Coordination with guide 05 (`cloud/05-run-wow`, the arm64 mode)

- **Separate hunks.** The two branches touch `pc-games`, `run-pc` and `rocknix/extra-tools.list` in separate hunks:
  `git merge-tree` of this branch with `cloud/05-run-wow` is clean.
- **Tests on the merged tree.** `pc-games`, `pc-perf`, `pc-memory`, `launchers` and `run-wow` all pass.
- **The arm64 mode is left alone.**
  - `pc-games`' new block runs only on Box64's path: `[ -z "$A64" ]`.
  - `run-pc` wraps only a `pc-games run` command, never `run-wow`.
  - A `.pc` key of guide 05's is never read here.
- **Shared levers:**
  - `present` (05 sets `MESA_VK_WSI_PRESENT_MODE=mailbox` for arm64);
  - the memory mode (05 makes arm64 entries `mem = tight`; pc-memory now ships on ROCKNIX, so it takes effect: rank 14);
  - `fps`, `latency`, `compile` would apply to 05's aarch64 DXVK the same way, if 05 calls `pc-perf env`.
