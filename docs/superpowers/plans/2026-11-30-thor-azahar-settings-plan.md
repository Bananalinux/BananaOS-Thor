# Plan: Thor Azahar settings (design: ../specs/2026-11-30-thor-azahar-settings-design.md)

Branch thor/azahar-settings (~/bl-thor-azset), from thor/survey-fixes 82ca748d (PR #2). One commit per step.
Task state (reliable-coding): SPECIFY -> see acceptance criteria.

## Acceptance criteria (oracle -> evidence)

| AC | Observable | Check |
|---|---|---|
| AC-1 | A 3DS game started from the menu runs OUR AzaharPlus (not /usr/bin/azahar) and reads its own config folder | `ps` exe path + log line; config file mtime |
| AC-2 | Settings > Nintendo 3DS rows (resolution, main layout, second display layout, swap, small screen position, large screen proportion, gap, aspect ratio, enable second display) written into our qt-config.ini at launch; ROCKNIX's start_azahar.sh not involved | host test of the start script on a fixture ini (busybox sh); device grep |
| AC-3 | Game page override wins over the system value; empty = system's | host test (rocknix/tests) + headless menu render |
| AC-4 | Second display layout: bottom panel shows what the row says (other screen / top / bottom / side by side / original / hybrid / large) | stress ROM on device, screenshot of DSI-1 + bottom per value (no DSI-2 grim mid-game: use the menu recorder / Azahar's own screenshot) |
| AC-5 | Live apply: during a game, changing a row in the quick sheet changes the picture within 1 s, game keeps running (frame counter keeps advancing), 0 DSI errors | stress ROM frame counter before/after, DSI count, recording |
| AC-6 | Rows that can't apply live are marked "applies on restart"; Restart game now = save state -> relaunch -> load state | device run with stress ROM, state frame number matches |
| AC-7 | No modeset/refresh change/DSI write from any row change | DSI count 0 + kms debug / sway output unchanged |
| AC-8 | ROCKNIX's Azahar still selectable as fallback and untouched | game page emulator row, launch it once |
| AC-9 | Quality gate final PASS; translations TSV extended; theme studio OK | quality_gate.py --profile final |

## Steps

1. **Kit in the branch.** Cherry-pick thor/azaharplus WIP 9e8d2d6a; finish its README; `build.sh all` (incremental
   relink); baseline: run the bundle on the Thor with the 3DS stress ROM (does 2126.2-A stall like 219d743?). If it
   stalls, try the newest AzaharPlus release (upstream.conf bump) before going on. [device, owner idle]
2. **Patch 0004 second display layout (Qt).** Main window: Android's landscape layouts via layout_option; second window:
   `secondary_display_layout` through the core's framebuffer_layout code; `enable_secondary_display` = window stays
   mapped, draws black when off. PC check: Xvfb two-window run with the stress ROM, screenshot each value.
3. **Patch 0005 control hook.** SIGUSR1 (self-pipe -> QSocketNotifier, Qt thread): re-read qt-config.ini's
   [Layout]/[Renderer], apply as OnConfigure does (layout update both windows, resolution). Report which keys applied
   live in the log; measure each on PC first, then device. Rows not live -> list for AC-6.
4. **Launch path.** `start_azaharplus.sh`-style launcher in the sideload (busybox sh): own config dir
   (/storage/.config/azaharplus), writes qt-config.ini from BananaOS settings (system + per game), no scan-out scaling,
   no sway output changes; `emulators-extra.conf` line `3ds azaharplus azaharplus default`; ROCKNIX's azahar stays.
   Host test in rocknix/tests with a fixture ini.
5. **Menu: settings pages.** settings.cpp: Nintendo 3DS section with the rows (Android names/order); game page rows +
   "For" scope; storage; lang::tr strings + TSV lines (drafts marked); headless render tests (ui/tests).
6. **Menu: in-game.** Quick sheet page for a running 3DS game: rows write the game's override (or system with For),
   then signal Azahar (pid from the launcher's pid file). Full menu: queue until thaw. "Applies on restart" rows +
   Restart game now (save state slot, relaunch, load).
7. **Device verification** (banana-device-test rules: owner idle, /run/thor-panels.lock, DSI 0 before/after, no DSI-2
   grim mid-game, OLED refresh hourly, screenshots + recordings): AC-1..AC-8 with the stress ROM; resolution speed per
   factor; last: one real game.
8. **Gate + handoff.** quality gate final; push branch only when the owner says; PR against the Thor repo.

## Risks
- AzaharPlus 2126.2-A never ran on the Thor (step 1 may need a version bump or fixes).
- Resolution change live may need renderer reinit; if unsafe -> "applies on restart".
- Second window must never unmap (sway "Secondary" rule powers the bottom panel).
