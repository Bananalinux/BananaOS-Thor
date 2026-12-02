# Steam game profiles on the AYN Thor

The owner asked for "an automatic system that applies the best settings for each Steam game, so we can minimize any
potential tinkering to get Steam games to work". This page describes what was built for that, written 2026-12-01.
A Steam game is picked in the Steam app and started. BananaOS gives it a profile made for it, and nothing has to be
edited. The owner can still change a few settings on the game's page, and "Reset to recommended" undoes that.

- The tool: `usr/libexec/banana/steam-profile`.
- The database: `usr/share/banana/steam-profiles/` (`defaults.conf`, `engines.conf`, `games.conf`).
- The hook: `rocknix/sideload/start_steam_nested.sh`.
- The menu page: `ui/src/settings_steamprofile.cpp`.
- The tests: `system/tests/steam-profile-test.sh`.

## The launch chain as it really is

Per docs/THOR-STATUS.md, the Steam app is the only Steam route on the Thor. The menu's own Steam downloader (`steam`)
and Windows Steam under Wine (`pc-games steam`) are gone or switched off. Here is what runs when a game is picked on
the Steam tab:

1. The menu's Steam tab entry is ROCKNIX's `.desktop` file (`Exec=steam steam://rungameid/<id>`). ROCKNIX's
   `runemu.sh` starts `/usr/bin/start_steam_arm64.sh`. `banana-steam-nested.service` bind-mounts the sideload's
   `start_steam_nested.sh` over that script.
2. `start_steam_nested.sh` sources ROCKNIX's `start_steam.sh`. It sets up FEX's binfmt and Proton
   (`steam_arm64_binfmt_and_proton_prep`), sets `STEAM_COMPAT_GRAPHICS_PROVIDER` to FEX's Arch Linux root file
   system, and starts **gamescope nested in sway** (`--backend wayland`, on the top screen, `--mangoapp`). Inside
   gamescope runs **Steam's ARM64 client** (`steamrtarm64/steam -gamepadui`). **New:** just before that, it runs
   `steam-profile sync`.
3. Steam starts the game with its launch options. **`sync` rewrites every installed game's launch options**: after
   it they are `<steam-profile> run %command%`, with the owner's own options kept around the hook. It records each
   game's original text first (`/data/pc/steam-profiles/launch-options-orig.json`), and `steam-profile unsync` puts
   it back exactly. Even after Steam has rewritten the file, the restore works; a game whose options the owner changed
   in Steam since keeps them as changed, with only the hook taken out. Where there is no Python, `unsync` takes
   the hook (and the `%command% ` it put in front) out with sed. Uninstalling the sideload runs `unsync`. So
   **`steam-profile run` is the first thing in the game's process tree**. It puts the profile's variables and
   arguments in, then runs Steam's own command: the reaper, the Steam Linux Runtime and **Proton**.
4. **FEX** translates Proton's x86-64 code to ARM64. That covers Wine, the game, and the runtime's tools; FEX is the
   ROCKNIX binfmt entry Steam's script registers. Box64 is **not** in this chain: it is the translator of the menu's
   PC games shelf (`pc-games`), not of Steam's.
5. Inside Proton, Direct3D 8-11 goes through **DXVK** (or WineD3D with `PROTON_USE_WINED3D=1`) and Direct3D 12 goes
   through **VKD3D-Proton**. Both draw with Vulkan on **Turnip** (Mesa, the Adreno 740), and the frames go to
   gamescope's Xwayland.
6. When the game ends, `steam-profile run` writes down how long it ran and how it ended (the learning, below), then
   exits with the game's own code.

Each piece's own per-game files keep working underneath. The table names them because each can change what a game
does:

| Piece | Its own per-game configuration | What steam-profile does with it |
|---|---|---|
| Steam | the launch options (`userdata/<user>/config/localconfig.vdf`), the compatibility tool (`config/config.vdf` CompatToolMapping) | writes the hook into the first, keeping the owner's own options around it; writes the profile's Proton into the second, but never over a choice the owner made in Steam |
| Proton | `PROTON_*` variables, `user_settings.py` in the Proton folder | sets `PROTON_USE_WINED3D`; leaves `user_settings.py` alone (it is global, not per game; the profile's `env` key is the per-game equivalent) |
| DXVK | `dxvk.conf` next to the game, `DXVK_CONFIG` | `DXVK_CONFIG` through pc-perf (the frame cap, latency, compiler threads); a key the game's own `dxvk.conf` sets is left to that file, as pc-perf does |
| VKD3D-Proton | `VKD3D_CONFIG`, `VKD3D_FRAME_RATE`, `VKD3D_SWAPCHAIN_LATENCY_FRAMES` | `VKD3D_CONFIG` from the `vkd3d` key; the other two through pc-perf |
| FEX | `FEX_<OPTION>` variables, `AppConfig/<program>.json` (FEX's own per-program files, shipped with FEX) | `FEX_*` variables from the `preset` key; FEX's shipped AppConfig still applies underneath |
| Turnip / Mesa | `MESA_VK_WSI_PRESENT_MODE`, drirc | the present mode through pc-perf |
| gamescope | its command line (one for the whole Steam session) | nothing per game (see "Not done") |

## Where each key goes in

A profile is a set of `key = value` lines. Under "Goes in as", **pc-perf** means the key is written to a small
`.pc`-style file and handed to `pc-perf env` and `pc-perf start` (guide 08, PR #15). The Steam route therefore uses
the same levers as the menu's PC games, not a second set.

| Key | Values | Goes in as |
|---|---|---|
| `d3d` | `dxvk` \| `wined3d` | `PROTON_USE_WINED3D=1` for wined3d |
| `vkd3d` | VKD3D-Proton's `VKD3D_CONFIG` words, comma-separated (e.g. `nodxr`) | `VKD3D_CONFIG` (added to one already set) |
| `preset` | `compatible` \| `balanced` \| `fast` | FEX: compatible sets `FEX_PARANOIDTSO=1 FEX_X87REDUCEDPRECISION=0 FEX_MULTIBLOCK=0`; fast sets `FEX_X87REDUCEDPRECISION=1`; balanced sets nothing (FEX as ROCKNIX sets it up) |
| `fps` | `<n>` \| `off` | pc-perf: `DXVK_CONFIG` `dxvk/dxgi/d3d9.maxFrameRate`, `VKD3D_FRAME_RATE` |
| `latency` | `1`-`16` | pc-perf: `maxFrameLatency`, `VKD3D_SWAPCHAIN_LATENCY_FRAMES` |
| `present` | `fifo` \| `mailbox` \| `immediate` \| `relaxed` | pc-perf: `MESA_VK_WSI_PRESENT_MODE` |
| `compile` | `<n>` | pc-perf: `dxvk.numCompilerThreads` |
| `cores` | `all` \| `big` \| `prime` \| `<list>` | pc-perf start: taskset on the hook's process, which the game inherits |
| `sync` | `ntsync` \| `server` | pc-perf start: the ntsync module loaded (Proton 10+ uses it when it is there) |
| `mem` | `auto` \| `tight` \| `off` | `pc-memory env <mode>`: the video memory reported and the caches, as for PC games |
| `proton` | a Steam tool name (`proton_9`, `proton_10`, `proton_63`...) | `sync`: Steam's CompatToolMapping, only if that Proton is installed; it takes effect at Steam's next start. A mapping this tool wrote and the owner later changed in Steam becomes the owner's (`compat-ours` keeps the name written) |
| `args` | words | added after Steam's command (and after the owner's own launch options) |
| `env` | `NAME=value` words | exported; never `PATH` or `LD_PRELOAD` (the same rules as a `.pc` file's `env`) |
| `fail_secs` | seconds | a run shorter than this counts as a failed start (default 20) |
| `precompile` | `on` \| `off` | **not a profile key**: it is cloud/11's "Compile shaders before start" for the game's Steam tab entry (ROCKNIX's `prepare_shaders_before_start`, read and written through `rocknix-options`), shown as `(shader option)`. One setting, one place. When it is on, the hook runs `shader-prep before` (below) |
| `engine`, `api`, `name`, `note`, `anticheat`, `support` | words | facts about the game, shown on the page and in the log; `support = unsupported` means a game that won't play (below) |

pc-perf's `scale`, `server`, `dynacache` and `box64rc` keys don't apply here. Steam's gamescope is already around the
game, Wine's server is Proton's, and Box64 isn't in this chain.

## The layers

Each key's value comes from the last layer that sets it. The layers, lowest to highest:

1. **BananaOS's defaults.** `defaults.conf` `[default]`: DXVK, the balanced preset, the `auto` memory mode, and a
   fail time of 20 s. pc-perf's keys are left out on purpose. For those, this layer is the owner's
   `/data/pc/perf.conf`, then pc-perf's own defaults: the same defaults every PC game gets.
2. **Curated.** First, `engines.conf`'s section for the game's engine. Then `games.conf`'s section for its app id,
   which wins. The engine is `games.conf`'s `engine` key. Failing that, it is **detected from the game's files**
   once, and the result is kept in the learned file:

   | Engine | Told by |
   |---|---|
   | `unreal5` / `unreal4` | a `*-Win64-Shipping.exe` (or `Engine/Binaries`); 5 when the program says `UE5+Release` |
   | `unity` | `UnityPlayer.dll`, `globalgamemanagers` or `data.unity3d` |
   | `source2` | `engine2.dll` |
   | `source` | `hl2.exe`, or `bin/engine.dll` with `*_dir.vpk` |
   | `gamemaker` | `data.win` |
   | `rpgmaker-mv` | `rpg_core.js` / `rmmz_core.js` |
   | `rpgmaker` | `Game.rgss*` / `RGSS*.dll` |
   | `renpy` | a `renpy` folder |
   | `xna` | `FNA.dll`, `Microsoft.Xna.Framework*.dll`, `MonoGame.Framework.dll` |
   | `godot` | a `*.pck` beside the program |

   The API is `dx12` when `D3D12Core.dll` (the Agility SDK) is beside the game, or for Unreal 5; otherwise `dx11`.
3. **Learned.** What the handheld found: a step of the fallback chain (below), and a frame rate per step. Kept in
   `/data/pc/steam-profiles/learned/<id>.conf`.
4. **Yours.** The owner's own keys, set on the game's page or with `steam-profile set`. Kept in
   `/data/pc/steam-profiles/override/<id>.conf`.

Two of Steam's own settings sit above all four, and steam-profile leaves both alone:

- The owner's launch options in Steam, kept around the hook. Their variables and arguments therefore still win.
- A compatibility tool the owner forced in Steam's own Properties.

`steam-profile show <id>` prints each key with its layer (`default`, `engine unity`, `curated`, `detected`,
`learned`, `yours`), then the step and the reason. The game's page shows the same.

## The fallback chain

A start that ends within `fail_secs` **with an error** (a non-zero exit code) counts as a failed start. These are not
counted: a quit from the game's own menu (exit code 0), however soon, and Steam or the owner stopping the game (a TERM
to the hook). After a failed start, the next start goes one step down the chain. Each step adds to the one before:

1. `d3d = wined3d`: WineD3D instead of DXVK. Skipped for D3D12 and Vulkan games, because WineD3D has no D3D12.
2. `preset = compatible`: FEX's careful settings.
3. `proton = <the next older Proton installed>`, e.g. from `proton_10` to `proton_9`. The names are Steam's own:
   "Proton 9.0" is `proton_9`, "Proton 6.3" is `proton_63`. This needs Steam's mapping, so
   it applies **from Steam's next start**. The log says so.

A step that once ran longer than `fail_secs` is a "known good" step. Leaving it takes two failed starts in a row,
so one crash doesn't throw away a working profile. At the end of the chain nothing more is tried, and the log says
"nothing left to try". **"Fails to reach its first frame"** is approximated by the time alone. The hook can't see
frames: they go from Proton to gamescope.

**Frame rate.** `steam-profile bench <id> <fps>` records a measured frame rate for the step in force. pc-bench
measures `.pc` games, so for a Steam game the number is MangoHud's (gamescope's `--mangoapp`) or one taken by hand.
When two steps have both run and both have a frame rate, the faster one is used.

## Anti-cheat

Games whose anti-cheat refuses Linux or Proton get `support = unsupported` and a `note` in `games.conf`. Six are
seeded: PUBG, Rainbow Six Siege, Apex Legends, Destiny 2 and Call of Duty are marked unsupported; GTA V gets only a
note, because its online mode is blocked but its story mode plays. Nothing is bypassed, changed or disabled. The game
still starts exactly as Steam starts it, and the reason is written to the log, `/run/banana/steam-profile.notice` and
the game's page. ELDEN RING is marked `eac-proton`: its publisher allows Proton on x86 Linux, and it is untested under
FEX.

## No network

Nothing is fetched at a launch or by any `steam-profile` command. The database comes with the image, so a newer one
comes with an update of the menu. The brief's optional "Update game profiles" action is not built (see "Open").

## The data and its sources

`defaults.conf`, `engines.conf` and `games.conf` were written by hand for BananaOS. They are under the repository's
MIT licence (`SPDX-License-Identifier: MIT` in each file). The seeds:

- **Engine starting points:** Unity (D3D11, 60 fps), Unreal 4 (`-dx11`, 30 fps), Unreal 5 (D3D12 without ray
  tracing, 30 fps), Source (`-novid`), and XNA/FNA (a 45 s fail time for Wine Mono's slow first start). Source 2,
  GameMaker, the RPG Makers, Godot and Ren'Py have notes only. Each value has its reason in the file.
- **26 games by app id:** their engine, their Direct3D version, a launch argument known from the game's own
  documentation (Cyberpunk 2077's `--launcher-skip`), and their anti-cheat status.

The sources are the games' own public facts: the engine, the API, and what the publisher has said about Linux.
**No third-party database was copied.** ProtonDB's data dumps are under the ODbL (share-alike). AreWeAntiCheatYet
was not used either. Copying either would need its licence and attribution here, and neither was needed.

Two third-party sources apply **by themselves, without anything copied**. FEX's own per-program configurations
(`AppConfig`, MIT, shipped with FEX on ROCKNIX) apply under this tool's variables. Box64's per-game rc
(`box64.box64rc`, MIT) applies to the menu's PC games, not to this route.

## Not done, and why

- **gamescope resolution / FSR per game** (`scale`). Steam's gamescope is started once, for the whole session,
  before any game is picked. A per-game size would mean restarting it. A game's own resolution option or `args`
  (Unity's `-screen-width 1280 -screen-height 720`) does that job.
- **The shelf's `.pc` Steam games** (`pc-games run` of an entry with `steam = <id>`). That route is gone from the Thor
  (THOR-STATUS). `pc-games` and `run-pc` are unchanged, and the tests check that they don't call this tool.
- **Steam's per-game shader pre-caching (Fossilize)** is cloud/11's (`shader-prep`, docs/THOR-SHADER-PRECOMPILE.md).
  This tool only reads and writes its setting (`precompile`).

## With cloud/11 (shaders): how the two hooks compose

- **A game started from the menu's Steam tab** goes through `run-rocknix`. It runs `shader-prep before` (when the
  game's option is on), then `runemu.sh`, then `start_steam_nested.sh`. That script runs `steam-profile sync` and
  starts Steam with `-noshaders` dropped when the option is on (cloud/11's change, beside this one's `sync` line; the
  two merge without a conflict). Steam then starts the game through the launch-options hook. Both hooks run, in that
  order. The hook sees that `shader-prep`'s state file is less than 10 minutes old and names this game's entry, so it
  doesn't compile a second time.
- **A game started from Steam's own screens** (the library inside Big Picture) never passes through `run-rocknix`.
  Only the launch-options hook runs, and it calls `shader-prep before steam <the game's .desktop>` when the option is
  on. That is capped at 180 s and never keeps the game from starting, as in run-rocknix.
- The game's `.desktop` entry is found in ROCKNIX's Steam folder (`BANANA_STEAM_DESKTOPS`, `/storage/roms/steam` by
  default) by its `steam://rungameid/<id>`. Without one, `precompile` can't be set, and nothing is compiled from the
  hook.

## Test plan

On the PC: `sh system/tests/steam-profile-test.sh`. It uses a stand-in Steam folder (manifests, game files, three
Protons, `localconfig.vdf`, `config.vdf`), a stand-in game that writes down its environment, and a stand-in pc-perf.
It covers:

- each layer and its label;
- each engine told from the files;
- the chain stepping down after fake crashes, and stopping at its end;
- a known-good step needing two crashes;
- the owner quitting early not counting as a crash;
- the frame rate choosing between two steps;
- the owner's keys over everything, and "Reset to recommended";
- an anti-cheat game left as it is;
- a non-Steam game (`SteamAppId=0`, or a shortcut's id) run untouched with nothing learned;
- `sync` / `unsync`: the owner's options and other keys kept, idempotent, an installed Proton only, and the owner's
  own mapping left alone.

The menu page: `ui/tests/thor-b.sh`'s "steamprofile" run, with screenshots.

### On the Thor (the owner's checklist)

Before anything, check the panel: `dmesg | grep -cE "frame done timeout|tx failed"` must be 0. Steam runs nested, as
always.

0. Note each game's launch options as Steam shows them (Properties > General > Launch options) for one or two games
   that have some. `sync` will rewrite every installed game's launch options.
1. Install the sideload and open the Steam app once, then quit it. Check
   `grep LaunchOptions /storage/.local/share/Steam/userdata/*/config/localconfig.vdf`. Each installed game must have
   `/storage/.banana/root/usr/libexec/banana/steam-profile run %command%`, and any launch options you had must still
   be there around it.
2. Start three games from the Steam tab without touching any setting. **One Unity game** (e.g. Hollow Knight, Cuphead,
   Risk of Rain 2), **one Unreal game** (e.g. Deep Rock Galactic or Hi-Fi RUSH; Unreal 5: Satisfactory or Palworld)
   and **one D3D12 game** (e.g. ELDEN RING offline, or any game with `D3D12Core.dll` in its folder). Play each for a
   few minutes, then quit through Steam.
3. Check each game's log lines:
   `tail -n 40 /storage/.config/banana-data/banana/logs/steam-profile.log`. There must be a line
   `<id> (<name>): step 0 of N: d3d=dxvk (default), ... args=... (engine unity)`, followed by the variables that went
   in (`export ...`) and `ran <n>s ... kept`. The Unity game must show `fps=60 (engine unity)` and
   `-force-d3d11 -screen-fullscreen 1`; the Unreal 5 or D3D12 game `vkd3d=nodxr`. While a game runs,
   `tr '\0' '\n' < /proc/$(pgrep -f 'steam-profile run' | head -n1)/environ | grep -E 'DXVK_CONFIG|VKD3D|FEX_|PROTON_'`
   shows what it got.
4. Open each game's page on the Steam tab (X on the game): **Steam profile** must show "Picked for this game". Its
   top screen must say what applies (DXVK, the frame cap, the translation) and why. Change Frame cap to 40 and go
   back, start the game, and check that the log says `fps=40 (yours)`. Then press Y twice on the
   page (its button says "Recommended": reset to recommended), and check that the next start is back to the recommended values.
5. The fallback chain. A quit, from the game's menu or through Steam, doesn't count as a crash, so make one. On a game
   that already ran, use `steam-profile set <id> fail_secs=600`, start it, and within a minute end it with
   `pkill -9 -f '<its program>.exe'`; do that twice. The log must say `next start at step 1: d3d=wined3d` (or `preset=compatible` for a D3D12
   game), and the page must show it. Start it once more and check `PROTON_USE_WINED3D=1` in its environ (step 3
   above). Undo with Y twice on the page.
6. A non-Steam shortcut in Steam, if there is one: the log must say `not a Steam game (no app id): run as it is`.
7. Shaders (with cloud/11). Check `ls /storage/roms/steam/*.desktop`; if ROCKNIX keeps the entries elsewhere, tell us.
   Turn "Compile shaders before start" on for one game. `steam-profile show <id>` must say `precompile = on (shader
   option)`. Start it from Steam's own library: `steam-profile.log` must have a `shader-prep:` line. Start it from
   the menu's Steam tab: the log must say `shaders compiled before this start already`.
8. Putting the launch options back. Run `steam-profile unsync` with Steam closed. Every game's launch options must be
   exactly what step 0 noted, and there must be no `steam-profile` in
   `grep -c steam-profile /storage/.local/share/Steam/userdata/*/config/localconfig.vdf`. Then open Steam, play a game
   for a minute and close it (Steam rewrites the file). Run `unsync` again: still exactly the originals. Open Steam
   once more to put the hook back (start_steam_nested.sh's `sync`).
9. Tell us any game that didn't start the first time and what the log's step lines say: that is what the next
   `games.conf` entries are made from.

## Open

- **The FEX variables in Proton's ARM64 build.** If ROCKNIX's Proton runs FEX as Wine's WOW64 / ARM64EC module
  instead of through binfmt, check that it reads `FEX_*` from the environment. Step 3 of the checklist shows whether
  the variables reach the game. Whether FEX acts on them is not yet known.
- **Box64 in the Steam route.** None, as far as these files show. If ROCKNIX moves Steam to Box64, `preset` maps onto
  pc-perf's / pc-games' Box64 presets instead.
- **An "Update game profiles" action** (an explicit, optional download of a newer `games.conf`) is not built. Until
  there is a place to fetch from that is signed or checksummed, the database comes with the menu's updates.
- **pc-bench for Steam games:** it measures `.pc` games. A Steam number comes from MangoHud or by hand
  (`steam-profile bench`).
- **PR #15 (pc-perf) is needed on the device** for `fps`, `latency`, `present`, `compile`, `cores` and `sync`.
  Without it the page has no Frame cap row, and the log says `no pc-perf here: ... not put in`. The profile's keys go
  to pc-perf as a game's `.pc` keys would (level 4 of pc-perf's precedence: above `perf.conf`, under a game's
  `dxvk.conf`, the memory mode and `env`).
- **pc-memory on the sideload:** `mem` goes in only where `pc-memory` is beside the tool. The coordinating session says
  the memory mode now ships on ROCKNIX from another branch; until then, the log says `no pc-memory here` for a `mem`
  other than `auto`.
- **Uninstall** (`tools/rocknix-sideload.sh uninstall`) ends Steam if it runs, runs `unsync`, then takes any
  `*/steam-profile run ` out of every `localconfig.vdf` with sed. A hook left behind would stop every game starting.
