# UX review of BananaOS on the AYN Thor, 2026-12

A pass over what a Thor owner sees and does, from first boot to quitting a game, on branch `thor/integ-pr3` (the build
on the owner's Thor). It finds problems, fixes the clear and contained ones in this branch (`cloud/09-ux`), and puts
the larger ones here as proposals. Findings are ordered by how much they cost a Thor owner.

## How this was looked at

- **Renders, not code alone.** Every screen below was drawn by banana-ui's headless mode at the Thor's panel sizes
  (`--size 1440x1080 --screens 1920x1080,1240x1080`), as the Thor runs it: `BANANA_BOARD=thor`, `BANANA_ROCKNIX=1`
  (the menu is ROCKNIX's frontend, THOR-STATUS.md), the default theme Peel, and ROCKNIX's systems list made by
  `es-systems-to-banana.py` from `rocknix/tests/es_systems.cfg` with the sideload's `emulators-extra.conf`. Wi-Fi,
  Bluetooth and the handheld tool are the test stand-ins in `ui/tests/`.
- **Images** in `screens/ux12-*.png`: top screen over bottom screen, reduced to 800 px wide and 256 colours.
- **What a render can't show:** real games, the panels' brightness and colour, motion and timing, touch accuracy, the
  pad's feel, sway's windows (PC games, the Store, Discord), and ROCKNIX's own runemu.sh. Those are in the device
  checklist at the end.
- **Docs read first:** THOR-STATUS.md, UX-MAP.md (0.5.3, section 6's ranked problems), docs/design, docs/review 01, 02,
  03, 10 and 28, THOR-VS-ANDROID*.md, THOR-LINEAGE-PARITY.md, THEMES.md.

## Summary

| # | Finding | Screen | Severity | State |
|---|---|---|---|---|
| UX-01 | A game that fails to start drops back to the menu with no word | any game's launch | major | **fixed** |
| UX-02 | Settings says the DS runs DraStic; every DS game runs BananaDS | Settings > Nintendo DS, game page, setup | major | **fixed** (owner's choice: option 1) |
| UX-03 | Bshare tells you to send to "RG DS Plus"; the phone lists "AYN Thor" | Bshare | major | **fixed** |
| UX-04 | The top screen is two-thirds empty in Settings, setup and every list page | Settings, setup, PC games | major | proposal |
| UX-05 | Display & sound and System are 24 rows each | Settings | major | proposal |
| UX-06 | Four of the five translations cover about 60 % | everywhere | major | open (translators) |
| UX-07 | Wi-Fi's help says "Wi-Fi: Off" beside a switch that is on | Settings > Network | minor | **fixed** |
| UX-08 | The crumb says "Home › Settings" over the game page, PC games, search and the setup | top screen | minor | proposal |
| UX-09 | The home's shortcut buttons and the library's L / R have no label | home, library | minor | proposal |
| UX-10 | Sleep asks "Cancel / Sleep" first | Settings > Power | minor | proposal |
| UX-11 | PC games' terminals say "Press B or wait..."; B does nothing | run-pc | minor | for guide 05/08 |
| UX-12 | Every PC games row has the same ⚡ icon | PC games | polish | proposal |
| UX-13 | Tile labels in three styles (DS, BSHARE, Artemis, ★ Fav with a heart) | home | polish | for guide 06 |

UX-MAP.md's earlier problems, as they stand on `thor/integ-pr3`:

| UX-MAP | State now |
|---|---|
| P-2 Home's meaning shown backwards | fixed: the game panel says "Quick menu" / "Hold: Menu" |
| P-13 every collection says "Y on a game adds it here" | fixed: one text per collection (`library.cpp`) |
| P-19 Wi-Fi password in clear | fixed: X shows or hides it |
| P-26 Wi-Fi's help contradicts itself | fixed here (UX-07) |
| P-14 Thor screens say "RG DS" | Bshare fixed here (UX-03); the rest are own-image rows ROCKNIX doesn't show |
| P-4 mixed languages | open (UX-06) |
| P-11 top screen under-used | open (UX-04) |
| P-15 Network > Network, two Hotkeys... | open: Network > Network still there (`ux12-wifi-help-*`) |
| P-21 star on the tab, heart elsewhere | open: Peel's tile is "★ Fav" over a heart (UX-13) |
| P-18 destructive actions on "press A again" | fixed: a Cancel / do dialog (`ux12-power.png`) |

## Findings

### UX-01: a game that fails to start drops back to the menu with no word (major, fixed)

**Screen:** any launch. **Seen by:** anyone whose game needs a core, an emulator, a BIOS or a file that isn't
there, or whose port script stops with an error.

**Before.** The menu runs the launcher, waits, and when it ends logs `game ended after 1 s (status 256)` and draws the
home again. Launchers say why on stderr (`run-retroarch`: "no core", `run-pc`: the Steam case, `run-vita3k`: "needs
its zRIF key", `run-ps1`, `run-drastic`, `run-pico8`), which goes to banana-ui's log only. On the Thor that looks like
the A press did nothing.

**Fix** (`ui/src/main.cpp`, `SystemNotice::gameFailed`). When a game ends by itself in under 10 s with an exit status
that isn't 0, the top screen's notice banner (the one the update roll-back and the PC memory notices use) says
"<game> didn't start / Its emulator stopped at once. Settings > System > Make a report keeps the reason for a bug
report." It says nothing when:
- the game ran 10 s or more;
- the menu stopped it (Quit game, the lock, the battery, another game picked), whatever its exit status;
- it was killed by a signal, or ended with 143, 130 or 137 from a launcher's trap;
- the launcher posted a notice of its own while it ran, as run-artemis does with the real reason. `notify` called
  from the game's processes (`BANANA_ROM` set) leaves `<run>/game-notified`, which the menu removes at each start.

![after](screens/ux12-game-didnt-start.png)

**Test** (`ui/tests/thor-ux.sh`, UX-01): the script verb `gameended <s> <status> <game>` takes the same path. A
1-second exit 1 is said. An exit 0, a 600 s run and a 143 are not. With a notice from the launcher it stays quiet,
and a notice from outside the game leaves no mark.

### UX-02: Settings says the DS runs DraStic; every DS game runs BananaDS (major, fixed: the owner chose option 1)

**Screens:** Settings > Nintendo DS > Emulator, the DS game page (X), the setup's RetroAchievements slide.

**Before.**
- `rocknix/sideload/emulators-extra.conf` (owner, 2026-11-30): "DS and 3DS: our own emulators only". DraStic,
  melonDS and the RetroArch DS cores are hidden, and "a game or system set to it starts the default instead".
- `run-rocknix` still turns Settings' `nds_emulator` into `--emulator=drastic` unless it is `bananads`. Then
  `rocknix-options resolve` finds DraStic hidden and starts BananaDS.
- So the row offered BananaDS / **DraStic**, and showed **DraStic** on a card that never chose (the default
  `superdrastic` reads as DraStic). Choosing it changed nothing.
- The game page said "As the system's (BananaDS)", which is what runs. A game set to DraStic before showed
  "drastic: drastic-sa (not installed)".
- The setup's RetroAchievements slide said "DraStic and RetroArch unlock achievements".

**Decision (owner, 2026-12-01):** option 1: no Emulator row where BananaDS is the only choice. The rule is derived,
not tied to ROCKNIX, so the row comes back by itself if DraStic is ever offered again.

**Fix.**
- **Settings** (`settings.cpp`, `dsEmulators()`): on the Thor the row is shown only when both emulators it names can be
  chosen. As ROCKNIX's frontend, "can be chosen" uses the game page's own list: `rocknix-options rows nds -`, after
  the hidden ones and without "(not installed)" leftovers, read once per menu start. BananaOS's own image and the RG
  DS keep the row. With BananaDS alone, its page row says "In use".
- **rocknix-options:** a game or system set to a hidden emulator before it was hidden counts as unset, with or
  without a core saved (`is_hidden`). Its page shows what starts ("As the system's (BananaDS)") and that emulator's
  options. `resolve` already started BananaDS.
- **The setup's RetroAchievements help on ROCKNIX:** "the emulators unlock achievements with it".

**An owner who picked DraStic before:** the choice stays in `settings.conf` (and a game's in ROCKNIX's settings),
unused as it already was. BananaDS starts, as it did; the menu stops saying DraStic.

| Before | After |
|---|---|
| ![](screens/ux12-ds-emulator-mismatch.png) | ![](screens/ux12-ds-emulator-row.png) |

The after image shows the Nintendo DS page before (left) and after (right): no Emulator row, BananaDS "In use".

**Test** (thor-ux UX-02):
- the row is absent with BananaDS alone and with neither emulator;
- it is there with both, and on the RG DS;
- a game set to DraStic, with or without a core, resolves to BananaDS and its page shows BananaDS.

Red on the old code: the row was there, and the page showed DraStic "not installed".

### UX-03: Bshare tells you to send to "RG DS Plus"; the phone lists "AYN Thor" (major, fixed)

**Screen:** Bshare (a home tile on the Thor). Unless the owner typed a Thor name, the page says "Seen as RG DS Plus"
and "send to RG DS Plus". Its helper, banana-bshare, has answered LocalSend's phones as "AYN Thor" since 2026-11
(`bshare.cpp`, checked by thor-a's F7), so the name the page tells you to look for is not on the phone's list.
`settings_bshare.cpp`'s `name()` knew only the RG DS boards.

**Fix:** the same board-to-model rule as banana-bshare (`BANANA_BOARD` in tests, else `/etc/banana/board`). A Thor
name set by the owner still wins. **Test:** thor-ux UX-03, `bsharename: AYN Thor` (it was `RG DS`).

### UX-04: the top screen is two-thirds empty in Settings, the setup and every list page (major, proposal)

The 1920x1080 top screen carries a crumb, a title, two to four lines of help and, in Settings, a small preview list,
then black down to the bottom (`ux12-wifi-help-*`, `ux12-setup-slides-*`, `ux12-pc-games.png`). Meanwhile the bottom
screen shows six rows at a time of a 24-row list. This is UX-MAP P-11, still true in Peel.

**Proposal** (Settings' own layout, `settings_v3.cpp`, no theme format change):
- **On the Thor's top screen, the whole page's list** (labels and values) where the preview box is now, with the
  selected row marked. The bottom screen stays the control.
- **The setup's top screen shows its 8 steps** with ticks (the "All set" slide already draws that list).
- **A PC game's top screen shows its box art and play time** when it has them.

### UX-05: Display & sound and System are 24 rows each (major, proposal)

Both pages scroll through 24 rows six at a time (`n / 24` in the header). Display & sound mixes the daily rows
(Volume, brightness) with set-once rows (Theme, Accent colour, Shown systems, Menu sounds, Motion, Text on accent,
Confirm button, Bottom screen in games). System holds Updates beside Reset system settings.

**Proposal:** split each in two, keeping every row (`ORDER` in `settings.cpp` already sorts by use):
- **Display & sound** keeps Volume, Speaker EQ, both brightnesses, Top screen refresh and Screensaver. A **Look** page
  takes Theme, Accent colour, Shown systems, Menu sounds, Text size, Motion, Menu look and Text on accent.
- **System** keeps Updates, Language, Time zone, Controls, Box art and About. **System > More** takes Hotkeys, Make a
  report, Backup, First-time setup and the two resets.

This changes UX-MAP's tree and the help's "Settings > System > ..." paths, so it is the owner's call.

### UX-06: four of the five translations cover about 60 % (major, open)

`ui/assets/lang/`: es.tsv 2600 lines, fi, it, ru and zh-cn 1550-1620 (UX-MAP P-4). A Finnish or Italian Thor shows
English sentences beside translated words. The two new texts of UX-01 are English until translated
(`tools/lang-extract.py` lists them). This needs the translators, not code.

### UX-07: Wi-Fi's help says "Wi-Fi: Off" beside a switch that is on (minor, fixed)

With Wi-Fi switched on and no `wlan0` seen (radio not up yet, or not found), the help read "Wi-Fi: Off." over the
value line "Wi-Fi on. A on Networks joins one." Switched off with the radio's interface still there (the usual case),
it said "Not connected". The help now follows the switch's own value: "Off" when it is off; "Not connected" or
"Connected: <address>" when it is on.

| Before | After |
|---|---|
| ![](screens/ux12-wifi-help-before.png) | ![](screens/ux12-wifi-help-after.png) |

**Test:** thor-ux UX-07 reads the selected row's help (script verb `rowhelp`). Switched on: not `Wi-Fi: Off.` (it
was). Switched off: `Wi-Fi: Off.`

Left as is: the sentence "Network, below, joins one" and the value line's "A on Networks" (the row is "Network").
Changing their wording drops every translation of them, so it is better done together with P-15's rename of Network >
Network (proposal: "Wi-Fi networks").

### UX-08: the crumb says "Home › Settings" over pages that aren't Settings (minor, proposal)

The game page (X on a game), PC games, the search keyboard and the first-time setup all draw Peel's status bar crumb
"Home › Settings" (`peel.json`, `"settings": { "top": [ { "use": "statusbar", "with": { "where": "Settings" } } ] }`).
It is a fixed string for every Settings-drawn page.

**Proposal:** a `settings.where` value from the page (the game's name, "PC games", "Search", "Setup") for the theme
to use in place of the literal. It touches the layout engine (`layout.cpp`), so Theme Studio's wasm engine must be
rebuilt with it (review 28, cross-agent failure 2). That is why it isn't in this branch.

### UX-09: the home's shortcut buttons and the library's L / R have no label (minor, proposal)

Peel's bottom bar on the home has icon-only buttons (gear, folder, Bshare, PC) with no button glyph. A pad-only owner
can't tell that the gear is START. In the library, the L and R keycaps have no word (they change system).
`ux12-peel-home.png`.

**Proposal:** the gear's pill gets the START glyph (as SELECT has on Search). L and R get "◂ GBA" / "SNES ▸" (the
neighbour systems), as Dark's library header has. Both are Peel JSON only.

### UX-10: Sleep asks "Cancel / Sleep" first (minor, proposal)

Settings > Power > Sleep opens the same confirm dialog as Restart and Shut down (`ux12-power.png`), with Cancel
picked. Sleep loses nothing and the power button undoes it. **Proposal:** Sleep acts at once; the dialog stays for
Restart and Shut down.

### UX-11: PC games' terminals say "Press B or wait..."; B does nothing (minor, for guide 05 / 08)

`run-pc`'s Set up PC games and Steam download terminals end with `echo 'Press B or wait...'; sleep 8`. Nothing reads
B, so the owner waits 8-10 s whatever they press. **Proposal:** "Back to the menu in 8 s...", or read a key with a
timeout. run-pc and pc-games are guide 05's and 08's, so it's left to them. When run-pc stops with an error at once,
UX-01's notice now says so.

### UX-12: every PC games row has the same ⚡ icon (polish, proposal)

The PC games list and a game's sheet put one lightning icon on every row (`ux12-pc-games.png`), so the icons say
nothing. **Proposal:** none on the game list (its value column says Ready / App), and the sheet's own glyphs (play,
gauge, layers, keys, memory).

### UX-13: tile labels in three styles (polish, for guide 06)

The home's tiles read DS, GBA, **BSHARE**, **FILES**, **DISCORD** (an id in capitals: no `short` in thor-oled.json's
`systems`), **Artemis** (mixed case), **★ Fav** over a heart (UX-MAP P-21), Recent. Discord and Artemis show the
generic pad icon. System icon cards and their table belong to guide 06 (`thor/icons-snesmini-style`). The fix is
`short` names there ("Bshare", "Files", "Discord", and "♥ Fav" or a star icon).

## Not looked at here (other agents' areas)

- **Touch alignment** on the bottom screen: guide 07 (PR #11).
- **PC game performance** (Box64): guide 08. **run-wow / arm64 PC mode:** guide 05. **WoW sign-in:** guide 02.
- **System icon cards:** guide 06. **Menu speed and RAM:** guide 10.
- **The Store and Activity:** separate programs; nothing rendered.

## Accessibility notes

- **Contrast:** Peel's ink on its panels reads well in the renders. The muted value text (`ink2` #aaa398 on #141311)
  is about 7:1. The inactive tile labels take the system's colour lightened (`lighten(item.color, 0.45)`), and a dark
  system colour can come out near 3:1; worth a check per system with Theme Studio's contrast view.
- **Pad alone:** every screen rendered here can be used with the pad. The exceptions are labels, not reach (UX-09).
- **Touch alone:** not checked here (guide 07).
- **Text size:** Settings has a Text size row (Display & sound). THOR-STATUS lists it as "not yet seen on the Thor":
  on the checklist.

## Device checklist (owner's session on the Thor)

Before and after: `dmesg | grep -cE "frame done timeout|tx failed"` stays 0 (THOR-STATUS's rule). The menu's log on
ROCKNIX is `/storage/.config/banana-data/banana/logs/banana-ui.log`. In a game, a tap on Home brings up the quick menu
(Quit game is its first tile); held 2 s it shows the whole menu over the frozen game.

| Fix | What to do | What you should see |
|---|---|---|
| UX-01 | Put a script `/storage/roms/ports/Fail.sh` with the two lines `#!/bin/bash` and `exit 1`, rescan, start it from the Ports shelf | Back in the menu, a red banner on the top screen: "Fail didn't start / Its emulator stopped at once..." for about 10 s; any button hides it. `banana-ui.log` has `game ended after 0 s (status 256)` and the notice. If the log says status 0, ROCKNIX's runemu.sh doesn't pass the exit status on: note it (run-rocknix would then need the emulator's own status). Remove the file after |
| UX-01 (quiet) | Start a real game, play over 10 s, quit with the quick menu's Quit game | No banner |
| UX-01 (quiet) | Start a game and quit it within 10 s (tap Home, Quit game) | No banner (a signal or 143, not a failure). If one shows, note the game and send `banana-ui.log`'s "game ended" line |
| UX-03 | With no Thor name set (Settings > Nintendo DS > Thor name: Not set), open Bshare from the home | "Seen as AYN Thor", and a phone's LocalSend lists "AYN Thor". With a name set, that name on both |
| UX-07 | Settings > Network, Wi-Fi row, switch on, not connected | Help: "Wi-Fi: Not connected." (not "Off"). Switched off: "Wi-Fi: Off." Connected: "Wi-Fi: Connected: <address>" |
| UX-02 | Settings > Nintendo DS | No Emulator row; the BananaDS row says "In use". Start a DS game: BananaDS. Menu start time no slower than before (the DS list is read once at start, about 30 ms on a PC) |
| UX-02 (old choice) | If a DS game was set to DraStic on its page (X) before: open its page | Emulator: "As the system's (BananaDS)", no "(not installed)"; the game starts in BananaDS |

## Tests

- `ui/tests/thor-ux.sh` (sourced by `run.sh`; alone: `sh ui/tests/thor-run.sh ux`).
- Red: three FAILs, run on a build with the test verbs but the old behaviour. Green: all pass. The runs are in the PR.
- New script verbs, for tests only:
  - `gameended <s> <status> <game>`;
  - `bsharename`;
  - `rowhelp`.
