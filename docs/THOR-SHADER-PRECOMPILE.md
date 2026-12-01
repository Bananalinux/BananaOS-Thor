# Shaders compiled before a game starts (AYN Thor)

The owner's request (2026-12-01): "Steam games should have a shader pre-compile option that allows users to compile
shaders before launching a game. Same system should be available for emulators as well."

One option, the same everywhere it is real: **Compile shaders before start** on a game's page and on its system's
page (the For row), off by default except where ROCKNIX already has it on. Where the work can happen without the game,
the game's page also has **Compile shaders now**. Caches stay with the game's data. Our launchers never clear them.

The code: `usr/libexec/banana/shader-prep` (the targets, the Steam backend, the launch hook), `rocknix-options` (the
row, from `shader-prep caps`), `run-rocknix` (the hook before `runemu.sh`), `rocknix/sideload/start_steam_nested.sh`
(Steam's shader manager), `ui/src/settings.cpp` (the Compile shaders now row). The 3DS part is
[the AzaharPlus design](superpowers/specs/2026-11-30-thor-3ds-shader-prepare-design.md), whose option this generalises.
Its label changes from "Prepare shaders before start" to the shared one. Its key and setting stay the same.

## What "pre-compile" can mean

No emulator can know every shader a game will ever use. A console's GPU has no shader list, and Windows games make
their pipelines as they go. In every case below, what gets compiled ahead is **what has been seen before**: shaders and
pipelines recorded in an earlier play session, on this handheld or, for Steam, downloaded from Valve. A first play
session still compiles as it goes. The second one is where the gain is.

## The targets

Researched from source on 2026-12-01 (Fossilize, Mesa, DXVK, VKD3D-Proton, Dolphin, PPSSPP, Vita3K, PCSX2, xemu,
Flycast, Azahar, ROCKNIX `next`), and from Valve's linuxarm64 Steam client manifest.

| Target | Mechanism | What is compiled | Expected gain | Cost | Status here |
|---|---|---|---|---|---|
| **Steam** (ROCKNIX's Steam app, the Steam tab) | Fossilize. Steam records each game's Vulkan pipelines (and downloads others' for the same GPU and driver) into `steamapps/shadercache/<app id>/fozpipelinesv*/*.foz`. Steam's own **aarch64** `steamrtarm64/fossilize_replay` replays them into the driver's disk cache. `shader-prep` runs that replay for one game. | Pipelines Steam has recorded or downloaded for this game only. Not ones it never saw. | First-visit hitches in places already played. DXVK 2.x on Turnip (graphics pipeline library) already compiles most shaders at load, so the gain depends on the game. Measure it. | Minutes for a big game, all cores but one. Disk: the driver cache (tens to hundreds of MB). | **Built**: option, Compile now, launch hook. Device check below. |
| **3DS** (AzaharPlus) | Patch 0009: with `BANANA_PREPARE_SHADERS=1`, loading waits until every cached shader is built, queues cached pipelines upstream leaves pending, and waits for the pipeline workers. | Shaders and pipelines in the game's disk cache (`user/shaders/vulkan/transferable/<TID>_*`). | Fewer missing draws and hitches in the first minutes. | A longer start, more the more you've played. | Option and launcher **built** (start_azaharplus.sh). The patch is in `rocknix/azaharplus/wip/shaderprep` and `wip/cand`, staged on the Thor but **not in `patches/`**: without that build the option does nothing. It also has **no cap** on the wait yet (open). |
| **GameCube / Wii** (Dolphin standalone) | Dolphin's "Compile shaders before starting" (GFX.ini `[Settings] WaitForShadersBeforeStarting`). ROCKNIX's `start_dolphin_gc.sh` / `_wii.sh` set it from their own key `shader_precompile` (true/false). | The game's UID cache (shaders it drew before), plus Dolphin's ubershaders when `ShaderCompilationMode` is 1-3. | Removes first-use compiles of cached shaders. | A longer start (seconds to a minute). | **Built**: the row uses ROCKNIX's key, so ROCKNIX's script is the hook. ROCKNIX's SM8550 GFX.ini already has it **on**. The row shows "Default (On)" and Off turns it off. |
| **PSP** (PPSSPP) | `PSP/SYSTEM/CACHE/<disc id>.vkshadercache`, loaded and built at every boot by itself. The game waits on "Booting" while it loads. | Its cached pipelines. | Already there. | | **Not offered**: nothing to add (no placebo). |
| **PS Vita** (Vita3K) | `shader-cache: true` (the default, ROCKNIX's config too): at boot it precompiles every cached shader hash before the game runs. | Its cached shaders. | Already there. | | **Not offered**: already on by default. |
| **PS2** (ARMSX2 / PCSX2) | Vulkan shader and pipeline caches loaded at startup. No precompile step. | | | | **Not offered**: nothing to add. |
| **Dreamcast** (Flycast), **Xbox** (xemu) | Flycast loads `vulkan_pipeline.cache` by itself. xemu's `cache_shaders` is OpenGL only; its Vulkan pipeline cache isn't kept on disk. | | | | **Not offered**. |
| **PC games outside Steam** (pc-games, run-pc) | DXVK 2.7 removed its state cache, and DXVK 3.1.1 (ours) has none to replay. With Turnip's graphics pipeline library it compiles at shader creation (loading screens). VKD3D-Proton keeps `vkd3d-proton.cache` with no offline step. The related lever is cloud/08's pc-perf `compile` key (DXVK's compiler threads), not a second key. | | | | **Not offered**. |
| RetroArch cores, DraStic, BananaDS | Nothing to compile ahead. | | | | **Not offered**. |

## How it works

- **The row.** `rocknix-options rows` asks `shader-prep caps <system> <emulator> <core>`. Where there is a target,
  the game page gets "Compile shaders before start" with the key that emulator's start script reads. That is
  `prepare_shaders_before_start` (on/off) for Steam and AzaharPlus, and ROCKNIX's `shader_precompile` (true/false)
  for Dolphin. The value is kept in ROCKNIX's `system.cfg` like any other row: the game's own, else its system's.
  `rocknix-options get` reads it the same way.
- **The launch hook.** `run-rocknix` calls `shader-prep before <system> <rom> <emulator> <core>` before `runemu.sh`.
  For the emulators that do the work themselves, it returns at once: their start scripts read the key. For Steam, with
  the option on, it replays the game's databases. It stops after `BANANA_SHADER_PREP_CAP` seconds (180), logs to
  `banana/logs/shader-prep.log`, and always exits 0, so a game is never kept from starting. A start where no database
  changed since the last full replay skips the work ("up to date"). A capped or failed start posts a notice. Home >
  Quit during it ends it with the game's process group.
- **Compile shaders now** (Steam games). A on the row runs `shader-prep now steam <game>` in the background. It is
  capped at 30 minutes and goes on if the page is left. A again runs `shader-prep cancel`. Progress is
  `fossilize_replay --progress`'s "Overall <done> / <total>", which shader-prep writes into
  `/run/banana/shader-prep.state`. The row shows "Compiling: 37 %", "Done in 42 s", "Stopped at 30 %", "Time limit: 50 %
  done", "Nothing recorded yet" or "Didn't work (see its log)". One compile at a time: a new one stops the old one.
- **Steam's driver cache.** The replay must fill the cache the game reads. If the game's shadercache folder already
  has `mesa_shader_cache_sf`, shader-prep uses `MESA_SHADER_CACHE_DIR=<that folder>` with
  `MESA_DISK_CACHE_SINGLE_FILE=1`. If it has `mesa_shader_cache`, it uses the same folder in Mesa's default multi-file
  mode. With neither, it uses Mesa's default (`$HOME/.cache`, `/storage/.cache` for Steam). This is the part only the
  Thor can confirm. See the checklist.
- **Steam's shader manager.** ROCKNIX starts Steam with `-noshaders` ("Disable the shader manager", from `steamclient.so`;
  ROCKNIX commit 6f43cbe5cc, 2026-05-22, gives no reason). Without it Steam records and downloads nothing, so there is
  nothing to replay. `start_steam_nested.sh` leaves `-noshaders` out when the option is on for the game being started,
  or for Steam as a whole (the For row, "Every game of its system"). Started from Apps > Steam with no game, Steam
  follows the Steam system's setting. So Compile shaders now finds something only for a game Steam has run with the
  option on (or that Steam downloaded pipelines for while its shader manager was on). Recording without the slower
  start would need a separate Steam setting; left out until the device shows the option helps at all.

## Device checklist (the owner's Thor)

Before anything: `dmesg | grep -cE "frame done timeout|tx failed"` is 0, and again after (THOR-STATUS.md's rules).
Install the branch with `tools/rocknix-sideload.sh install`. `/storage/.config/banana-data/banana/logs/shader-prep.log`
has a line per run.

Time a start with a stopwatch, from A on the game to the first picture (or read `banana-ui.log`'s "game start" line
against the emulator's log). For "the first minutes", play the same route each time: 3 minutes, 2 runs each way,
A/B/A/B. Write down the hitches you see (or the perf log's numbers where there is one).

**Steam (first; the most uncertain)**
1. With the option off, start a game Steam has run before. Note the start time and the hitches on the route.
2. `ls -la /storage/.local/share/Steam/steamrtarm64/fossilize_replay` (does it exist, aarch64?), and
   `ls -R <library>/steamapps/shadercache/<app id>` (any `fozpipelinesv*`, `mesa_shader_cache*`?).
3. Turn the option on for that game (its page) and start it once, then quit. Does Steam run with the option on
   (`ps | grep steam` without `-noshaders`)? Is it stable (ROCKNIX turned the shader manager off for some reason)?
   Did `fozpipelinesv*/*.foz` appear or grow?
4. Compile shaders now on its page. Does the row count up and end on "Done in N s"? Note N, and the disk use of
   `shadercache/<app id>` before and after.
5. Does the replay fill the cache the game reads? Start the game with `MESA_SHADER_CACHE_SHOW_STATS=1` (an
   `azaharplus-test.env`-style override, or by hand from a shell) after step 4. Mesa prints cache hits and misses at the
   end: mostly hits means yes. If it's mostly misses, check whether the game runs on host Turnip through FEX's thunks
   (`STEAM_COMPAT_GRAPHICS_PROVIDER`) or on a Mesa in FEX's root (another driver build: its own cache keys, and then
   the replay can't help).
6. Option on: the start time (with "up to date" the second time) and the route's hitches, A/B/A/B against step 1.
7. Cap and cancel: A again on the row while it runs (it says "Stopped at N %"), Home > Quit during a capped start.

**3DS (AzaharPlus, needs the candidate build with patch 0009)**
1. With `azaharplus-perf.on`, bench5 (Pokémon X outdoor walk) as in the design: option off, then on, A/B/A/B; the start
   time; the perf log's shaders/pipelines/skipped columns; "BananaOS: shaders prepared ... in N ms" in the log.

**GameCube / Wii (Dolphin)**
1. ROCKNIX's default is on. Set a game Off, then On (its page). Check `grep WaitForShaders
   /storage/.config/dolphin-emu/GFX.ini` after each start: False / True.
2. Time the start and a route, Off against On (On shows Dolphin's "Compiling shaders" progress before the game).

**Everything else**: the PSP, PS Vita, PS2, Dreamcast and PC game pages have no "Compile shaders" rows.

## Open

- AzaharPlus patch 0009: no cap on its wait at load (the design asks for one). Not in `patches/` yet, so the shipped
  build ignores the option.
- Steam: whether `fossilize_replay` and the game share one driver cache (checklist step 5) decides whether the Steam
  part helps at all. Why ROCKNIX passes `-noshaders` is unknown: it may have been for stability.
- The launch-time compile (Steam) shows no progress on the screen. The menu hands the panels over before
  `run-rocknix` runs. Its end is a notice when it was capped or failed. Compile shaders now has the progress.
- Steam games started from inside Steam's own UI bypass `run-rocknix`. Only Steam's own background processing (with
  the shader manager on) applies to them.
