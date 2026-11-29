# BananaOS on the AYN Thor: status

The one page that says what the Thor build is and what works on it. Other Thor documents are plans and history; where
they disagree with this page, this page wins. Last updated 2026-11-29.

## The route

The Thor runs **ROCKNIX** (nightly 20261113, kernel 7.2.0, installed to the internal UFS; OpenABL 1.2 boots it) with
**BananaOS's menu sideloaded** over it: `tools/rocknix-sideload.sh install`, files in `/storage/.banana`, an overlay at
`/run/banana-root`, the menu in `banana-ns`'s chroot under ROCKNIX's sway (docs/THOR-ROCKNIX.md, rocknix/sideload/).

BananaOS's own Buildroot image for the Thor (docs/BUILD-THOR-IMAGE.md, THOR-OS.md, THOR-PORT.md) was built once
(2026-11-13) and has **never booted**. Everything those documents mark "own image only" is not on the Thor.

The LineageOS route (THOR-LINEAGE.md, THOR-LINEAGE-PARITY.md) is paused; nothing of it ran in a Lineage build.

## Seen working on the Thor

Checked on the owner's Thor, with screenshots of both panels, through 2026-11-23 (THOR-VS-ANDROID-2.md "checked"):
the tabs home, video backgrounds, the screensaver, RetroAchievements pages, box art and 3D boxes, the quick menu over a
game (15 tiles), game start and quit with the game.d hooks, the Battery list and history, the Fan curve page (ROCKNIX's
fancontrol takes it), Storage, the Notices banner, the pad test, Night light in the menu, the report archive, the
backup's contents, volume and brightness cards, the Hotkeys page, the DS emulator choice (BananaDS / DraStic), Other
systems rows, the library check at boot (banana-libcheck, 58 ms), the Friends window, the app switcher
(Discord through Legcord), the DS Pokémon companion, BananaDS (KMS route, 59.8 fps at 1x-4x on the stress ROM),
PokeDaisy two-screen, Artemis streaming (decode 3.2-6.3 ms 1080p).

## Not yet seen on the Thor

The USB mode row, lock / child's handheld, remapper, stick as mouse, vibration, Home+button shortcuts, the game profile page, per-game
refresh, the bottom-screen tile, battery saver, screen recording, wallpapers, text size, external display, the Sleep
row, Power off, the charge limit, Steam friends (blocked: see below), Steam nested in sway (2026-11-29, needs the
owner's account), PS1/N64/PSP stress ROMs, AzaharPlus (branch thor/azaharplus, built on the PC only).

## Rules for any work on the device

- **The top panel wedges.** DSI-2 (command-mode OLED) can stop with `frame done timeout` / `tx failed`; only a reboot
  clears it. Triggers seen: panels turned off and on (stopping sway, VT hand-overs), modesets, a backlight write while
  it takes frames, a grim grab of DSI-2 while a game is on it. Check `dmesg | grep -cE "frame done timeout|tx failed"`
  is 0 before and after anything that touches the display. Since 2026-11-29 the menu doesn't step the top's backlight
  for idle dim, panel-guard never grabs DSI-2 (a wedge on 2026-11-29 came with only the menu
  on it while the guard grabbed it every 15 s), refresh changes are skipped when not needed
  and refused after a fault, and Steam runs nested in sway instead of stopping it.
- **OLED burn-in:** no still picture on either panel for long; a refresh pass about every hour of panel time.
- **Steam:** the menu's own Steam sign-in is gone (the owner's account was flagged after it, 2026-11-23): not in the
  sideload, the image package or Previous version. Windows Steam under Wine only with `BANANA_PC_STEAM=1`. The Steam
  app (ROCKNIX's, the Steam tab and Apps > Steam) is the way.
- One agent on the Thor at a time; `/run/thor-panels.lock` for anything that takes the panels.

## Open problems

| Problem | State |
| --- | --- |
| Top-panel wedge (msm dpu, command mode) | kernel side; mitigated, not fixed; upstream report is the owner's call |
| RetroArch frame pacing uneven on every core (8-28 % of frames > 25 ms; DraStic 2.5 %) | not started |
| melondsds core segfaults at start; DraStic's window floats | not started |
| ROCKNIX's input.service restart loop (QA #12), START ignored once after idle | not reproduced |
| ROCKNIX nightlies since 2026-11-17: SM8550 suspend-to-RAM, kernel 7.3.5 | update planned after the device checks |

## Where things are

- Branches (private repo JorreFog/BananaOS-Thor): `thor/survey-fixes` (2026-11-29 fixes on `thor/integ-pr1`),
  `thor/integ-pr1` (installed 2026-11-23), `thor/azaharplus` (AzaharPlus build kit, WIP), `thor/artemis` (merged).
- PC tests: `make test` (ui/tests/thor-*.sh, rocknix/tests/run.sh), `system/tests/*-test.sh`.
