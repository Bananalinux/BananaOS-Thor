# Plan: the Thor's Game menu (approach B), 2026-11-30

Design: docs/superpowers/specs/2026-11-30-ingame-menu-design.md (approved 2026-11-30, section 7 has the decisions).
Branch thor/ingame-menu (~/bl-thor-ingame-menu). Each step ends with its tests green; device steps under
`flock /run/thor-panels.lock`, DSI errors 0 before/after, both panels grabbed (DSI-2 only with no game running).

## Phase 1 (this build)

1. **game-ctl** (`system/rootfs/usr/libexec/banana/game-ctl`, python3 stdlib, `-I`): reads `/run/banana/game-emu`
   (key=value: emu, core, system, rom, states). Verbs: `caps`, `states`, `save <slot>`, `load <slot>`, `reset`,
   `emu-menu`, `quit-prepare save|nosave`, `quit-finish`. Backends: `retroarch` (UDP 55355; RetroArch 1.22.2 has no
   SAVE_STATE_SLOT, so a save positions the slot with STATE_SLOT_MINUS to -1 then PLUS to the slot, sends SAVE_STATE,
   waits for the written file, and moves it to the slot's name if RetroArch wrote elsewhere (savestate_auto_index);
   loads use LOAD_STATE_SLOT n; Undo = slot 9, saved before every load; Auto = `.state.auto`), `generic` (no caps).
   Test: `system/tests/game-ctl-test.sh` with a fake RetroArch (UDP, slot logic as command.c / retroarch.c 1.22.2,
   writes state files), slot positioning, auto_index on/off, undo, quit nosave restore, unknown emulator.
2. **run-rocknix** writes `/run/banana/game-emu` before runemu.sh and removes it after; its test extended.
3. **banana-ui page GAMEMENU** (`ui/src/settings_gamemenu.cpp`): header (game, system · emulator · paused, clock,
   battery), tab bar (L/R): Game, States, Cheats, <emulator>, System. Game: Resume, Save, Load, Restart, Quit, slot
   strip (Auto, 1-6, Undo; L2/R2 or left/right on the strip). States: 8 slots with pictures and times, A load, X save,
   Y delete (asked). Cheats: `cheatsHook` (std::function set by the cheats work) opens its page; without it one line.
   Emulator: "3DS screen" (AZSCREEN, back returns here) and "Open <emulator>'s own menu" where caps has it. System:
   the quick board under the tab bar (no Quit/3DS tiles, no meters). Quit asks: Save your spot and quit / Quit
   without saving / Keep playing (only Quit / Keep playing where the emulator can't save a state). Busy line while
   game-ctl runs; notice when it fails. OLED: dim after 20 s, black with a moving "Paused" mark after 2 min, content
   shifted a few px per open. Strings through lang::tr.
4. **main.cpp**: on the Thor (`game_menu` default on, BANANA_BOARD/hw) a Home tap over a game opens the Game menu: the
   game frozen (cgroup) as for the full menu but the sheet path kept (top panel untouched), `game.held` written. A
   GAME_CMD result runs game-ctl after a frame is drawn: the game thawed for the command, frozen again (save/delete)
   or the menu closed and the game resumed (load/reset). Quit: QUIT_GAME after quit-prepare, quit-finish after the game
   ends. Test verbs: `gamemenu <rom>`, `gmstate`, `gmtab <name>`.
5. **Headless tests** `ui/tests/thor-gamemenu.sh` (fake game-ctl logging its calls, synthetic state files + pictures):
   every tab rendered at the Thor's sizes, key paths, the quit dialog's three ways, AZSCREEN back, cheats hook,
   System tab's slider/tiles, idle dim. Hooked into ui/tests/run.sh.
6. **Device** (Thor, RetroArch mGBA, a synthetic/stress GBA ROM, never the owner's saves): open time, save to slot 2,
   load slot 2, undo, restart, quit both ways, System tab, 3DS tab skipped (no 3DS stress ROM: say so). Reversible
   deploy (banana-ui via deploy-ui.sh's way, game-ctl + run-rocknix through banana-ns cat >), undone at the end unless
   the coordinator says keep.

## Later phases (not in this build)

- AzaharPlus: patch 0008 control fifo (save/load slot, reset, pause) -> game-ctl backend.
- DraStic, PPSSPP, Dolphin: uinput pad-combo backends (their ROCKNIX hotkeys), each verified on a stress ROM.
- BananaDS (SuperDrastic repo): menu.c restyled to the Game menu's tabs, wording and quit question.
- RetroArch game panel: drop its save/load/quit tiles once the Game menu covers them on the device.
