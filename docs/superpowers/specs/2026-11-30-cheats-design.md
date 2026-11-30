# Thor: cheats for every emulator, one Cheats page

Status: APPROVED 2026-11-30 (approach A; decisions below). Branch `thor/cheats` (~/bl-thor-cheats). Plan:
`docs/superpowers/plans/2026-11-30-cheats.md`.

## Intent

The owner: "get cheat support for all emulators." This design adds one Cheats page in BananaOS. It shows the cheats for
the game, and they can be turned on and off before the game starts (from its game page) and while it runs (from a
"Cheats" item in the in-game menu, which another agent is redesigning). It works for every emulator on the Thor that can
take cheats. For the ones that can't, the page says so and offers a way round.

## Goals

- **One page, one look, every emulator.** The page shows the game, the emulator, how many cheats are on, and when a
  change takes effect: **Live**, **On restart** or **Not supported**.
- **Cheats come from what is already on the card.** No database is downloaded without asking (see Databases).
- **The emulator's own files are the record.** A cheat turned on in BananaOS shows as on in the emulator's own menu,
  and the other way round.
- **Live where the emulator allows it.** Otherwise the change applies at the next start, with a "Restart game" button
  that saves a state first.
- Honest "Not supported", with the closest emulator that can take cheats as an offer.

## Non-goals

- Making cheat codes (searching memory). RetroArch already has that in its own menu.
- PC games, Steam, Windows, ports, PICO-8, ScummVM, streaming (Moonlight/Artemis): cheats don't apply to these.
- The full-image (Buildroot) build. This targets the Thor sideload. The RG DS already has BananaDS's own Cheats page.

## Anti-goals (a failure even if it works)

- A cheat ruins a save with no way back. Turning the first cheat on in a session makes a save state first
  (owner question 3).
- Hardcore RetroAchievements are broken quietly. RetroArch pauses hardcore when a cheat is applied. The page says so
  before the first toggle when hardcore is on (it is off on the Thor today: `global.retroachievements.hardcore=0`).
- A toggle wedges the top panel. Nothing here modesets or touches the display. Live changes are file writes, signals or
  RetroArch network commands, and a restart uses the normal launch path.

## What exists today (found 2026-11-30, read-only on the Thor + repo)

**Cheat databases already on the card (ROCKNIX ships them):**

| Source | Where | Covers |
| --- | --- | --- |
| libretro-database `cht/` (RetroArch .cht) | `/usr/share/libretro-database/cht` (172 MB), overlaid writable at `/tmp/database/cht` (upper `/storage/database`), which is RetroArch's `cheat_database_path` | 48 systems. DS 4204 files, GBA 515, GB 1496, GBC 960, SNES 2773, NES 2262, Mega Drive 2095, PS1 1964, PSP 2654, N64 1345, Saturn 192, Dreamcast 294... |
| DraStic `usrcheat.dat` (R4 format, 13.7 MB) | `/storage/.config/drastic/usrcheat.dat` | DS, read by DraStic's own cheat menu only |
| PPSSPP `cheat.db` (CWCheat, 8.7 MB) | `/storage/.config/ppsspp/PSP/Cheats/cheat.db` | PSP (PPSSPP's own "import from cheat.db") |
| Dolphin GameSettings | `/usr/config/dolphin-emu/GameSettings` (1870 inis, 924 with `[ActionReplay]`/`[Gecko]` codes) | GameCube / Wii |
| mupen64plus `mupencheat.txt` | `/usr/local/share/mupen64plus/` | N64 standalone |
| 3DS | **nothing** | AzaharPlus / Azahar |

**Name matching (the owner's library, file names only):** for GBA, 7 of 487 games match a database file exactly and 270
more match by title once the region and flags are dropped. For DS it's 168 of 473 exactly and 249 more by title. So
matching has to be loose, as BananaDS's `cheats.cpp` `plain()` already does (USA first, then Europe). Even then about
40 % of the GBA games (many ROM hacks) won't have a file.

**What the emulators do today:**
- RetroArch 1.22.2 (ROCKNIX `runemu.sh`): `quick_menu_show_cheats = true`, `apply_cheats_after_load = false`, cheat
  hotkeys unbound. Network commands are on for dual-screen devices (port 55355, through BananaOS's `ra-netcmd`). At
  content load RetroArch reads `<cheat_database_path>/<core library name>/<rom name>.cht` (its "game-specific cheats":
  `command_event_init_cheats` -> `cheat_manager_load_game_specific_cheats`).
- RetroArch's network commands include `CHEAT_INDEX_PLUS`, `CHEAT_INDEX_MINUS` and `CHEAT_TOGGLE`. They work like
  hotkeys: they trigger on the press edge, at most one per frame, and the index wraps around (`cheat_manager.c`). There
  is no command to load or set a cheat by number.
- Which cores take cheats: the core info files (`/tmp/cores/*.info`, `cheats = true/false`) say true for mgba, vbam,
  snes9x*, fceumm, nestopia, mesen, genesis_plus_gx(_wide), picodrive, gearsystem, gearboy, pcsx_rearmed, beetle_psx(_hw),
  melondsds, desmume, mupen64plus_next, beetle_saturn, yabasanshiro, fbneo, beetle_supergrafx, beetle_supafaust,
  bsnes2014/mercury, skyemu, virtualjaguar, vice_*. They say false for gpsp, ppsspp, dolphin, tgbdual, quicknes,
  vba_next, mame2003_plus, stella, mgba_splitscreen, bsnes, handy, race... They say nothing for gambatte, sameboy,
  melonds, flycast, swanstation, beetle_pce(_fast), mesen-s, parallel_n64, beetle_wswan... (these are checked by test).
- **BananaDS**: has cheats already (SuperDrastic `bananads/src/cheats.cpp`, BananaOS #14). It reads Action Replay codes
  from `<data>/cheats/<game>.mch` (melonDS's format, which keeps which codes are on), and otherwise from a RetroArch .cht
  in `/data/retroarch/retroarch/cheats/Nintendo - Nintendo DS` or `/usr/share/libretro/cheats/Nintendo - Nintendo DS`.
  Its own in-game menu (`menu.c`, SC_CHEAT) toggles them. **On the Thor neither folder exists**, so BananaDS finds no
  cheats there today (`BANANADS_DATA=/storage/bananads`, so the .mch folder is `/storage/bananads/cheats`, also missing).
  Its config keys `cheats.retroarch_dir` / `cheats.system_dir` can point it at ROCKNIX's database. It has no command
  channel. It only takes SIGUSR1 (quit with a resume state).
- **DraStic** (ROCKNIX, `enable_cheats = 1`): custom files `cheats/<rom name>.cht` as `[Name]+` followed by code lines
  (`+` = on), read when the game starts. It has no command channel.
- **AzaharPlus** (our build, thor/azaharplus kit, patches 0001-0007): the user folder is `/storage/.config/azaharplus/user`,
  whose `cheats/` is empty. Cheats are `cheats/<16-hex title ID>.txt` in Gateway format with a `*citra_enabled` line
  under each enabled cheat, loaded when the game boots. Patch 0006 already sets a precedent: SIGUSR1 makes it re-read
  `qt-config.ini`. ROCKNIX's Azahar uses `/storage/.config/azahar/cheats` (empty).
- An orphan: `/storage/roms/cheats/000400000011C500.txt` (the "No outlines (v.1.0)" code for title 000400000011C500, Pokémon Alpha Sapphire, one of AzaharPlus' built-in cheats; put there 2026-11-21).
  No emulator reads that folder.
- **PPSSPP** standalone: `EnableCheats = True`. Cheats are `PSP/Cheats/<GAME ID>.ini` (CWCheat, `_C1` = on), and the
  .ini is read when the game starts (from memory of PPSSPP's code: it reloads only on its own "reload" flag; to be
  verified).
- **Dolphin** (GC/Wii): ROCKNIX's start scripts set `EnableCheats` from the per-game setting `enable_cheats`. Enabled
  codes go in the user GameSettings `<ID>.ini` `[ActionReplay_Enabled]` / `[Gecko_Enabled]`, read at boot.
- **DuckStation** standalone (ROCKNIX's older build, `AutoLoadCheats = true`): `cheats/<title>.cht` in the libretro
  format, read at boot (to be verified on this build).
- **ARMSX2** (PS2): `EnableCheats = false`, `cheats/<CRC>.pnach`. There is no cheat database (`patches.zip` holds game
  fixes).
- **Thor library today**: nds 947 files, gba 487, 3ds 2, psx 1, n64 1. The DS, GBA and 3DS are what matter.

## Per-emulator support table

"Before" = can be set on the game page before launch. "Live" = how a change reaches the running game. Effort: S/M/L.

| System(s) | Emulator | Cheats? | Format / file BananaOS writes | Database on card | Before | Live | Work |
| --- | --- | --- | --- | --- | --- | --- | --- |
| GBA, GB/GBC, SNES, NES, MD/SMS/GG, PS1, N64, Saturn, PCE, arcade (fbneo)... | RetroArch, cores with `cheats=true` | yes | RA .cht: `/tmp/database/cht/<core lib name>/<rom>.cht` (game-specific) | libretro `cht/<system>` | yes | **Live**: `ra-netcmd` walks CHEAT_INDEX to the row and sends CHEAT_TOGGLE, and the file is rewritten so the choice is kept | M |
| same | RetroArch, cores with no info flag (gambatte, sameboy, swanstation, flycast, beetle_pce...) | to test | same | same | yes | Live, if the stress-ROM test shows the code takes effect | S each |
| GBA (gpsp), PSP core, NES (quicknes), GB (tgbdual)... | RetroArch, cores with `cheats=false` | **no** | - | - | - | **Not supported**: offer the system's cheat-capable core (gpsp -> mGBA) | S |
| DS | **BananaDS** | yes (melonDS ARCode engine) | `.mch` in `/storage/bananads/cheats/<game>.mch` | libretro DS (point `cheats.system_dir` at ROCKNIX's) | yes | **Live** after a small BananaDS change: SIGUSR2 = re-read the .mch (SuperDrastic repo) | S (config) + S (signal) |
| DS | DraStic | yes | `cheats/<rom>.cht` (`[Name]+` lines), from the libretro DS .cht (same Action Replay codes) | libretro DS; `usrcheat.dat` only in DraStic's menu | yes | **On restart** (no channel). In-game: "Restart game" (save state, relaunch, load state; to be verified DraStic can load a state at start), else "Open DraStic's menu" | M |
| 3DS | **AzaharPlus** | yes (Gateway) | `user/cheats/<titleID>.txt` with `*citra_enabled` | **none** (owner question 1) | yes | **Live** after our patch 0008: SIGUSR2 = `CheatEngine` reloads the title's file (same pattern as 0006) | M |
| 3DS | Azahar (ROCKNIX, fallback) | yes | `/storage/.config/azahar/cheats/<titleID>.txt` | none | yes | On restart | S |
| PSP | PPSSPP standalone | yes | `PSP/Cheats/<GAMEID>.ini` (CWCheat) from `cheat.db` | cheat.db + libretro PSP | yes | On restart (verify whether a running PPSSPP re-reads the file) | M |
| GC / Wii | Dolphin | yes | user GameSettings `<ID>.ini` `[*_Enabled]` + `enable_cheats=1` for the game | Dolphin GameSettings (924 games) | yes | On restart | M |
| PS1 | DuckStation standalone | yes (to verify on this build) | `cheats/<title>.cht` (libretro format) | libretro PS1 | yes | On restart | S-M |
| N64 | Mupen64Plus standalone | yes, but only through command-line `--cheats` | would need a start-script change | mupencheat.txt | later | - | **Not supported** in v1: offer RetroArch Mupen64Plus-Next |
| PS2 | ARMSX2 | yes (.pnach) | `cheats/<CRC>.pnach` + `EnableCheats` | none | later | - | **Not supported** in v1 |
| Dreamcast, Saturn standalone, ares, mednafen, SkyEmu, NanoBoyAdvance, Vita3K, xemu, Cemu, RPCS3... | standalone | some have cheats in their own UIs | - | - | - | - | **Not supported** in v1, offer the RetroArch core where one exists |
| PC/Steam/ports/PICO-8/ScummVM/Moonlight | - | n/a | - | - | - | - | The menu item is hidden |

v1 scope (recommended): RetroArch, BananaDS, DraStic and AzaharPlus, which cover all of the owner's DS/GBA/3DS games.
PPSSPP, Dolphin and DuckStation come next. N64/PS2 standalone stay "Not supported" in v1.

## Approaches

**A. The emulators' own files are the record, with a backend per emulator (recommended).**
A `banana-cheats` helper (Python, the same shape as `rocknix-options`: `list`, `set`, `apply`) finds the game's cheats:
first the emulator's own per-game file, then the user's file in `roms/cheats/<system>/`, then the card's database. It
reads them into one list (name, section, on/off, live/restart). A toggle rewrites the emulator's own file. For a running
game it calls that emulator's live path: RetroArch network commands, a signal to BananaDS or AzaharPlus. Otherwise the
row is marked "on restart". The banana-ui page draws the list the same way for every emulator.
+ Emulator menus and BananaOS agree. The choice survives switching between BananaOS and the emulator's own menu.
+ Each emulator is a small adapter (parser and writer). Adding one later doesn't touch the page.
- About six file formats to read and write (RA .cht, .mch, DraStic .cht, Gateway .txt, CWCheat .ini, Dolphin .ini). Each
  gets a round-trip test on synthetic files.
- Switching a game from DraStic to BananaDS doesn't carry the choice over. This is acceptable: the page shows the new
  emulator's own state.

**B. BananaOS keeps its own cheat list per game and exports it to the emulator at launch.**
One BananaOS file per game (which codes are on). At launch it is converted into the emulator's format.
+ The choice follows the game across emulators (DraStic <-> BananaDS).
- Two records that drift: a cheat changed in RetroArch's or DraStic's own menu is overwritten at the next launch. That
  feels like a bug.
- It still needs the same writers, plus a store and a merge policy.

**C. The Cheats item just opens the emulator's own cheat menu.**
RetroArch quick menu > Cheats, DraStic's menu, BananaDS's menu, Azahar Qt's cheat dialog.
+ Almost no code.
- Six different looks. Azahar's Qt dialog is a desktop window, unusable by touch on the Thor. RetroArch's menu covers
  the game on the top panel. Nothing before launch. This fails the "one consistent way" goal. It is kept only as the
  last resort ("Open DraStic's menu").

Considered and set aside: **BananaOS applies raw memory writes itself** through RetroArch's `WRITE_CORE_MEMORY` (works for
cores without cheat support). It only covers plain RAM-write codes (no Game Genie / ROM patches, no conditional AR
codes), needs re-writing every frame from outside the emulator, and pauses hardcore. It might come later for
gpsp-style gaps.

**Recommendation: A.** Build order: RetroArch (GBA first, mGBA) -> BananaDS (config + SIGUSR2) -> AzaharPlus (patch
0008) -> DraStic (on restart) -> PPSSPP/Dolphin/DuckStation.

## The page (mockups)

Illustrative mockups at the bottom panel's 1240x1080 in the Thor quick sheet's look. The names and counts are made up.
They are PNGs drawn for this doc, not banana-ui renders. The real page will be a banana-ui page with headless tests.

- `2026-11-30-cheats/cheats-live.png`: RetroArch/mGBA, **Live**. Sections come from the database's heading entries
  ("Miscellaneous Codes"). Master codes are pinned first with a note. A toggles, X turns all off, Y shows only the ones
  that are on. Touch: tap a row to toggle, drag to scroll. Long lists (Pokémon Platinum has 2309 entries) need the
  filter and, maybe later, search.
- `2026-11-30-cheats/cheats-restart.png`: DraStic, **On restart**. A banner explains, changed rows say "on at
  restart", and X = Restart game.
- `2026-11-30-cheats/cheats-unsupported.png`: **Not supported**. It says why and offers the emulator that can (switching
  through the game page's emulator row, `rocknix-options set`). It also says where your own file can go.

Entry points:
1. **In-game menu > Cheats** (owned by the in-game-menu agent; the coordinator connects us). It opens this page on the
   bottom panel and the game keeps running on the top (as in the 3DS screen rows, azahar-settings #7). For DS/3DS
   games, where the emulator uses both panels, the page comes over the bottom panel the same way the quick sheet does.
2. **Game page > Cheats · 2 on** row, before launch. Same page, without the Live/Restart actions.
3. If hardcore RetroAchievements are on: a one-time note before the first toggle.

## Verification plan (after approval)

- PC: round-trip tests per format (read -> toggle -> write -> read, byte-stable where untouched), name matching tests
  (region/flag variants, ROM hacks with no match), and banana-ui headless renders of the three states at both panel sizes.
- Thor, under `/run/thor-panels.lock`, with stress/homebrew ROMs and synthetic cheat files (a code that writes a known
  value into a known RAM address, read back with `READ_CORE_MEMORY` / the companion link): per emulator, before-launch
  works, live works (value appears without restart), the "on restart" path works. DSI error count 0 before and after,
  and both panels grabbed (DSI-2 only with no game running).
- The owner's games only read-only for the final check (e.g. Emerald's list shows). No cheat is applied to their saves.

## Decided (2026-11-30)

The owner, through the coordinator:
1. **3DS cheats: download on request** from a public collection, with its license checked first; nothing bundled.
   AzaharPlus also reading `roms/cheats/` is fine (the coordinator's call).
   **Found after the decision (sent to the coordinator for the owner):** AzaharPlus already has a 3DS cheat list built in
   (`cheats_json` in `src/core/cheats/gateway_cheat.cpp`, part of its GPL-3.0 source, about 2 MB). The owner's
   `roms/cheats/000400000011C500.txt` is one of those cheats turned on (`*azaharplus_built_in`). So v1 lists the
   built-in cheats (extracted from the AzaharPlus source into `cheats-builtin.json` beside the bundle) with no
   download. "Download more" stays open until the owner has seen the built-in list.
2. **v1 = RetroArch + BananaDS + AzaharPlus + DraStic.** PPSSPP, Dolphin and DuckStation come in a second round.
3. **Yes: one automatic save state** before the first cheat goes on in a session.
4. **DraStic: "Restart game for me"**: save a state, relaunch with the cheats, load the state.
5. **Approach A** (the emulators' own files are the record): the coordinator's call, which the owner may overrule.

Interface with the in-game menu (thor/ingame-menu, tabbed menu B): the menu shows a Cheats tab and opens
`Settings::openCheats(romPath, rxSystem, emu, core)`. `banana-cheats caps` tells it whether there is anything to show.
For BananaDS games (its own VT, which banana-ui can't draw over) the in-game page is BananaDS's own Cheats page. It uses
the same `.mch` file, so both stay the same.

## What the feature changes on the device (build notes)

- `apply_cheats_after_load = "true"` in ROCKNIX's `/storage/.config/retroarch/retroarch.cfg`, set by `banana-cheats
  prepare` the first time a RetroArch game with a cheat file starts (ROCKNIX's setsettings.sh never writes the key).
  RetroArch then applies the cheats that are on as it loads a game; a game with no cheats on is unaffected.
- RetroArch's game-specific cheat files in `/tmp/database/cht/<core name>/<game>.cht` (ROCKNIX's writable overlay,
  stored in `/storage/database`): `prepare` copies the database's file there for each RetroArch game started that has
  one, so a live change has the list RetroArch loaded.
- `/run/banana/game-emu` while a game runs (run-rocknix; the in-game menu's file) and `/run/banana/cheats-state`
  (this session: RetroArch's cheat index, whether the safety state was made).
- BananaDS: `.mch` files in `/storage/bananads/cheats`; its session script points it at `roms/cheats/nds` and ROCKNIX's
  DS database unless bananads.conf names its own folders.
- DraStic: `[Name]+` files in `/storage/.config/drastic/cheats`. AzaharPlus: `user/cheats/<title ID>.txt`, the user's
  `roms/cheats/<title ID>.txt` copied there at the first start that has none.
- AzaharPlus' built-in list: `share/cheats-builtin.json` in its bundle. One of its title keys is lowercase
  (`00040000000b6200`); AzaharPlus itself never matches it (its lookup is upper case), and banana-cheats doesn't either.
