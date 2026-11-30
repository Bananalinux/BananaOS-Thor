# In-game menu for the AYN Thor: design (2026-11-30)

Owner's request: "create a better in-game emulator menu instead of the BananaOS default one." This is the design-gate
document: what exists today, three approaches, a recommendation, and the questions only the owner can answer. Nothing
is built yet. Mockups are in `2026-11-30-ingame-menu/` (PIL drawings at the panels' real sizes in the Thor OLED
theme, made by `mockups.py`; the game pictures are synthetic). `now-quick-bottom.png` is a headless banana-ui render
of today's quick menu over a game (`--screens 1920x1080,1240x1080`, BANANA_BOARD=thor).

## 1. What exists today

### How it opens

The Thor's Home button (`HW_HOME_KEY=316,102,194`, main.cpp `homeWait` / `HomeTap` in input.h):

| Gesture in a game | What happens |
| --- | --- |
| Tap | **Quick menu**: a sheet slides up on the bottom panel. The game keeps running (not frozen), and the top panel is not touched |
| Hold 2 s | **Full menu** on both panels. The game is frozen in its cgroup and the library is shown |
| Home + button | The owner's shortcut from Settings > System > Hotkeys (`home_<button>`). On the Thor: up/down = brightness, select = screenshot, L3 = monitor strip. `save`/`load`/`ffwd` only work over RetroArch's command pipe |

(settings_quick.cpp's header still says "held for 3 s" opens the quick menu, which is wrong: input.h says a tap
opens it.)

### What draws it

banana-ui itself (`ui/src/settings_quick.cpp`, the `QUICK` page of Settings, the "material" board in Thor OLED).
Over a RetroArch game the board is 15 entries (`now-quick-bottom.png`):

- three full-width sliders: top brightness, bottom brightness, volume
- tiles: Quit game, Game mode (performance), Night light, Refresh rate, Wi-Fi, Bluetooth, Screenshot, Power off
- the extra tiles that appear in some cases: 3DS screen (AzaharPlus running), Bottom screen (two-screen systems),
  Game profile, Running apps
- CPU and GPU meters from `sysstat`, polled once a second

The **3DS screen** tile (`-10` → `settings_azahar.cpp`, page `AZSCREEN`) is the only per-emulator page. It writes
`rocknix-options set`, then `azaharplus-config` into qt-config.ini, then sends `SIGUSR1` to the pid in
`/run/banana/azaharplus.pid` (AzaharPlus patch 0006 reloads the config without stopping the game).

### Other in-game menus

Besides the quick menu, each emulator has a different in-game menu:

| Emulator (Thor) | How it is reached | What it offers | How banana-ui talks to it |
| --- | --- | --- | --- |
| RetroArch (ROCKNIX's, every libretro core) | Its own menu: hotkey button 10 + X (`input_menu_toggle_btn = 2`). Load/save: hotkey + L/R (4/5). Quit: hotkey + Start | Everything RetroArch has (states with thumbnails, cheats, core options, shaders, overrides) | **Game panel** (`settings_gamepanel.cpp`, setting `retroarch_panel = panel`, the owner's is on): bottom tiles for save, load, menu, fast-forward and quit, plus a state list and achievements, for single-screen games. The commands go down a pipe to `ra-netcmd` and then to RetroArch's UDP 55355. ROCKNIX's runemu.sh turns network commands **and save-state thumbnails** on for dual-screen devices |
| BananaFront | Pipe commands like RetroArch's | — | It reads the panel's pipe itself |
| BananaDS (the DS default, `nds_emulator = bananads`) | Runs on **its own VT** with DRM master (KMS route). banana-ui sees another VT and **leaves Home to the game** (main.cpp: "its own Home button handling"). Its own menu is `menu.c` | Its own two-panel menu in BananaOS colours: Resume, Save, Load (slots 1-8 with pictures, slot 9 = undo), Quick settings (volume, brightness, mic, emulator options, **Action Replay cheats**), Hotkeys page, Restart, Quit with or without saving | None while it runs (the companion uses /run/banana) |
| DraStic | Its own menu (its menu key) | DraStic's states, options and cheats | None (Quit and freezing only) |
| AzaharPlus (3DS) | No in-game menu of its own on the Thor (Qt main window) | — | SIGUSR1 + qt-config.ini (3DS screen page). States through Azahar's Qt hotkeys, not wired up |
| PPSSPP | Its own pause menu; ROCKNIX maps save/load state to Guide + pad buttons (`controls.ini`: `Save State = 10-196:10-192`) | PPSSPP's states (with .jpg thumbnails), settings, cheats | None |
| Dolphin, Flycast, Vita3K, ARMSX2, ScummVM… | Their own UIs; ROCKNIX writes hotkey combos (Hotkeys.ini with Guide/Back as enable) | Varies | None |

### Weak points

1. **It is not a game menu.** The quick menu is system quick settings. It has no save/load state, no restart, no
   slot choice, no cheats and no fast-forward. Quit game sits among Night light, Wi-Fi and the other
   system tiles, on the same board as Power off.
2. **Every emulator is different.** In RetroArch games, save/load is on the game panel (only when it is on and the
   game is single-screen) or on hotkeys. BananaDS has a good menu, but it has its own look, its own button handling
   and no system rows. DraStic, PPSSPP and Dolphin have their own menus and hotkeys. AzaharPlus has nothing for
   states. The owner has to remember four or five ways to do the same thing.
3. **The game keeps running under the quick menu.** On DS and 3DS games the sheet covers the game's bottom screen
   while the game goes on, so the player can lose in an action scene. Only the 2 s hold pauses the game, and that
   opens the whole library on both panels.
4. **OLED:** the three sliders are wide, bright accent bars (at 100 % they fill the full 1112 px width in yellow).
   The board has no idle dimming of its own while it is open over a game (none found in settings_quick.cpp; to
   confirm on the device). The clock and the layout are static.
5. **Crowding:** 15 tiles in five rows were squeezed above the B/A chips on 2026-11-23, and every new feature (the
   cheats tile, more per-emulator pages) makes this worse.
6. **Speed:** `openQuick` loads its rows and starts `sysstat` when it opens. On BananaOS that was cut from about
   100 ms, but the time from tap to picture over a game was never measured on the Thor (planned for the build phase,
   read from `home: … up in N ms` in the log).

### Ideas from other menus (behaviour, not looks)

- RetroArch's Quick Menu: Resume first, Restart, Close, states with thumbnails, **Undo load / undo save**, cheats,
  core options. It is deep, and most of it is a list of text.
- BananaDS's own menu (menu.c): big Resume / Save / Load / Restart / Quit tiles, slot pictures, an undo slot, and a
  quit dialog that says whether your spot is kept. This is the closest model, and it is ours.
- Small-handheld frontends (MinUI-style pause lists, Onion-style game switchers): one button press gives Continue /
  Save / Load / Options / Quit with **one slot picture** next to the slot number. They are fast and shallow.
- Steam Deck-style quick-access panel: system rows (brightness, performance, fan) **separated** from the game's own
  menu.

The consistent lesson: game actions first and at the same place every time, system settings one step away, states
shown as pictures, and an undo for loads.

## 2. Common backbone (every approach needs this)

**`game-ctl`, one control tool for all emulators**: `/usr/libexec/banana/game-ctl <verb> [args]`, busybox sh, with
one backend per emulator, chosen from what `run-rocknix` resolved (`emu` / `core`, written to
`/run/banana/game-emu`).

- `game-ctl caps` prints what the running emulator supports, e.g.
  `save load slots=1-8 undo reset pause ffwd cheats menu thumbs=png`. The menu shows only the tiles that work, so
  no tile does nothing.
- Verbs: `save <slot>`, `load <slot>`, `reset`, `pause on|off`, `ffwd`, `emu-menu`, `states` (list: slot, time,
  picture file).
- Backends, as planned (every row is **to verify on the Thor** in the build phase):

| Emulator | Route for the verbs | Thumbnails |
| --- | --- | --- |
| RetroArch | UDP 55355 (already on via runemu.sh): `SAVE_STATE_SLOT`/`LOAD_STATE_SLOT n` (or `STATE_SLOT_*` then `SAVE_STATE`), `RESET`, `PAUSE_TOGGLE`, `FAST_FORWARD`, `MENU_TOGGLE` | RetroArch's `.png` next to each state (runemu.sh turns them on) |
| BananaFront | the same commands down its pipe | as RetroArch |
| BananaDS | Stays on its own menu while it holds the VT (see question 4). Its menu can follow the same structure and labels | its own `.pic` |
| AzaharPlus | A new AzaharPlus patch: a control fifo next to patch 0006's SIGUSR1 (save/load slot, reset, pause) | none (a slot shows its time) |
| DraStic, PPSSPP, Dolphin… | Their own hotkey combos, sent as a virtual pad press (uinput, as `vkbd` already makes a virtual keyboard); `emu-menu` opens their own menu | PPSSPP's `.jpg`; others: time only |
| Anything else | `caps` empty: Quit, Screenshot and System only | — |

**Pausing:** the menu stops the game while it is open. RetroArch and AzaharPlus use their own pause, so a save
command still works. Other emulators are frozen in the cgroup as the full menu does now. For a save or load they
are thawed, sent the command, and frozen again once the state file's mtime changes (with a timeout and a "didn't
save" notice). No thumbnail is taken by grabbing DSI-2 during a game, because that triggers the top-panel wedge.

**Cheats contract** (for the other agent): the menu gives a **Cheats** tab or entry. It is shown when
`game-ctl caps` includes `cheats` or when the cheats work's tool reports a list for this game. The menu passes the
game file, the system and the emulator. The cheats work owns the page's rows and the on/off logic. It should be a
Settings page like `AZSCREEN` (`openCheats(rom, system, emu)`, a `cheatsState()` line for the headless tests). With
no cheats for a game, the tab shows one line saying how to add them. BananaDS already has AR cheats in its own menu,
so the cheats work should tell us whether those stay there.

## 3. Approaches

### A. Quick menu becomes a game sheet (one page)

`A-sheet-bottom.png`, `A-device.png`. Still opened with a Home tap, still a sheet on the bottom panel, but the first
row becomes Resume / Save / Load / Restart / Quit. Under it is a strip of slot pictures, then brightness and volume,
then Cheats, the emulator's own page, Fast-forward and **More** (today's board).

- \+ Least new code: today's sheet, slide and touch code. One page, nothing to learn.
- \+ One press to save or load.
- − The page is full already. Each new feature goes behind More, which makes it a second, hidden menu.
- − Per-emulator pages (3DS screen) and cheats are one tile each, with no room to grow.

### B. Tabbed game menu on the bottom panel (recommended)

`B-game`, `B-states`, `B-cheats`, `B-3ds-screen`, `B-system` (`-bottom.png`), `B-device.png`. A Home tap pauses the
game and opens a full-height menu on the bottom panel. The top panel keeps the game's last picture and nothing is
drawn there, so there is no DSI-2 risk and no burn-in risk from the menu. L / R move between tabs, and the menu
always opens on **Game**:

| Tab | Contents |
| --- | --- |
| **Game** | Resume (large, first), Save, Load, Restart, Quit ("Spot kept" or the plain truth). Below them a slot strip: Auto, 1-n, Undo, with L2 / R2 to change the slot |
| **States** | All slots as pictures with times, Undo (the game as it was before the last load), A = load, X = save here, Y = delete |
| **Cheats** | The cheats work's page (placeholder in the mockup) |
| **⟨emulator⟩** | The running emulator's page under its own name: "3DS screen" (today's AZSCREEN rows), "mGBA" (core options that make sense live, shader), "PPSSPP"… plus "Open ⟨emulator⟩'s own menu" for everything else |
| **System** | Today's quick board, smaller: brightness, volume, game mode, refresh, fan, Wi-Fi, screenshot, Power off |

- \+ Every emulator gets the same menu in the same place. The emulator-specific part is one tab. Cheats and future
  pages get room.
- \+ The game is paused, so the bottom screen of DS and 3DS games can be covered safely.
- \+ It reuses today's pieces: the sheet, the board's rows, AZSCREEN, the material drawing, touch.
- − The most work: tabs, the slot strip and states page, `game-ctl` and its backends, and pausing per emulator.
- − A tap now pauses. A player who wants to change brightness without pausing would use Home + up/down (already
  there) or the System tab (one L press). The 2 s hold for the full library menu stays.

### C. Slim action bar, emulators' own menus behind it

`C-bar-bottom.png`, `C-device.png`. A Home tap shows a 300 px bar at the foot of the bottom panel: Save, Load, Fast,
Shot, **Emulator** (opens RetroArch's, DraStic's or PPSSPP's own menu), Quick (today's board), Quit. The game runs on.

- \+ Smallest and fastest to open. It doesn't hide much of a DS bottom screen.
- \+ The emulators' own menus keep their full depth.
- − Inconsistent: the depth is still five different menus with five looks, which is the owner's complaint.
- − One slot only (no pictures, no undo). Saving while the game runs is a race in action games.

## 4. Recommendation

**B.** Build it in steps that can each be tested on their own:

1. `game-ctl` + RetroArch/BananaFront backend + the Game tab (Resume/Save/Load/Restart/Quit, slot strip) and System
   tab (today's board moved). Headless renders + `ui/tests/thor-ingame.sh` with a fake emulator, as thor-azahar.sh
   does with a fake `azahar`.
2. States tab with pictures and Undo.
3. Emulator tab: AZSCREEN moved in; AzaharPlus control-fifo patch.
4. uinput hotkey backends (DraStic, PPSSPP, Dolphin), verified one by one on stress ROMs.
5. Cheats tab wired to the cheats work.

**OLED rules in the design:** true black everywhere. The bright accent plate is only on the selected item, and
sliders are thin tracks instead of wide bars. After 20 s without input the menu dims to about 40 %, and after 2
minutes the bottom panel goes black with a small "Paused" mark that moves every 10 s (the game stays paused). The
content shifts a few px each time the menu opens. Nothing is drawn on the top panel.

**Speed target:** tap to picture under 100 ms. The menu's rows and the `game-ctl caps` answer are read when the game
starts, not when the menu opens. The state list is read in the background. This will be measured on the device
(`home: … up in N ms`).

## 5. Questions for the owner

1. **Approach:** B (tabs, game paused), A (one page) or C (bar + emulators' own menus)?
2. **Tap pauses?** With B, a Home tap pauses the game. Is that what you want, or should System changes still be
   possible without pausing (e.g. hold Home + L for System without pausing)?
3. **Name:** "Game menu", or something else? Today it is called "the quick menu".
4. **BananaDS:** it draws its own menu on its own VT, and banana-ui can't draw there. Should we (a) keep BananaDS's
   menu and make it match B's tabs and wording, or (b) move BananaDS to the SDL route under sway so this menu covers
   it too (and measure what that costs in speed)?
5. **The RetroArch game panel** (bottom tiles while a GBA/SNES game plays on top): keep it as it is, or let the new
   menu replace its save/load/quit tiles and leave the panel to achievements and companions?
6. **Quit:** always write a resume state ("your spot is kept", as BananaDS does) where the emulator can, or ask each
   time?
7. **Slots:** how many per game? BananaDS has 8 + undo, and RetroArch can do any number. The proposal is Auto +
   1-6 + Undo everywhere.

## 6. Out of scope for this design

The cheats engine itself (the other agent's), new emulator features, any kernel/DTS work, and the RG DS / RG DS Plus
(the design is for the Thor's two panels; the RG DS keeps its menus).

## 7. Decisions (2026-11-30)

Owner (through the coordinator):
1. **Approach B** (tabbed bottom-panel menu): approved.
2. **A Home tap pauses the game**: yes.
3. **BananaDS keeps its own menu**, restyled to match this menu's look and behaviour (no move to the SDL route).
4. **Quit asks each time**: "Save your spot and quit" / "Quit without saving" (and "Keep playing"); nothing automatic.

Coordinator's calls (the owner may overrule):
- **Name: "Game menu"** (my call, as asked).
- **The RetroArch game panel keeps its tiles** until the Game menu covers everything they do.
- **Slots: Auto + 1-6 + Undo.**

Found while planning (RetroArch 1.22.2's command.c / retroarch.c, ROCKNIX setsettings.sh on the Thor):
- RetroArch has `LOAD_STATE_SLOT n` but **no `SAVE_STATE_SLOT`**. A save to a slot is `STATE_SLOT_MINUS` down to -1
  (it stops there: "Slot -1 is (auto) slot"), `STATE_SLOT_PLUS` up to the slot, then `SAVE_STATE`. When
  `savestate_auto_index` is on (ROCKNIX sets it unless `incrementalsavestates` is 0), RetroArch saves into a new index
  instead, and game-ctl moves that file to the slot's name.
- `global.autosave=1` on the owner's Thor: RetroArch writes `<game>.state.auto` on quit and loads it at start. "Quit
  without saving" keeps the previous `.state.auto`: game-ctl copies it aside before QUIT and puts it back after the
  game ends (or removes the new one if there was none).
- States live in `/storage/roms/savestates/<system>/` (`savestate_directory`, sorting off) with `.png` pictures.
- The cheats work (branch thor/cheats) owns the Cheats page. This menu provides the tab and `cheatsHook`, a
  `std::function` the cheats work sets: it gets the game, the system and the emulator, and opens its page (back
  returns to the Game menu).

Plan: docs/superpowers/plans/2026-11-30-ingame-menu.md.

## 8. Phase 2 (2026-11-30, after phase 1 was accepted)

- **DraStic:** game-ctl presses DraStic's own save / load state keys (drastic.cfg `controls_a`, `s` / `l` as ROCKNIX
  sets them) on a virtual keyboard, `game-pilot` ("BananaOS game pilot", made only while it presses; banana-ui skips it
  by name, as the ScreenScraper pilot's pad). DraStic's hotkeys keep one state, `<rom>_0.dss`, so the Game menu shows
  Save / Load on a "Quick slot", with no States tab and no Undo. On the Thor, `s` from the virtual keyboard wrote the
  state (the DraStic window has the focus on DSI-2).
- **PPSSPP and Dolphin: not built.** Their hotkeys are bound to one controller: PPSSPP's `controls.ini` to pad 0
  (`Save State = 10-196:10-192`, device 10 = the first pad), Dolphin's `Hotkeys.ini` to a named SDL device with Guide as
  the modifier. A new virtual pad is pad 1 / another device, so it can't press them. A virtual keyboard can, but only
  after keyboard bindings are added to their configs (PPSSPP: `,1-<key>` on Save State / Load State / Next Slot;
  Dolphin: keyboard lines in Hotkeys.ini). That edits the emulators' own files, so it's the owner's call. Neither has a
  test ROM on the Thor (no PSP / GameCube stress ROM), so neither could be checked.
- **AzaharPlus:** a control FIFO in patch `rocknix/azaharplus-gm/0010-*.patch` (save / load slot, reset, info) and
  game-ctl's backend; the coordinator folds the patch in and builds.
- **RetroArch game panel:** with the Game menu on, its tiles are Game menu, Save states, Fast, Keys and Quit (which
  opens the Game menu's quit question); its hints say tap = Game menu, hold = the library.
- **BananaDS:** its own menu restyled (SuperDrastic repo, branch `bananads/thor-gamemenu`, local): tabs (Game, States,
  Cheats, Settings), the Game page, X saves on States, the three-way quit question.
