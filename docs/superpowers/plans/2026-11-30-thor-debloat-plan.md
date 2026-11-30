# Thor debloat: implementation plan (owner-approved items)

Spec: `docs/superpowers/specs/2026-11-30-thor-debloat-survey.md`. Owner answers (via the coordinator, 2026-11-30):
A1 touchkeyboard off, A2 rpcbind off, A3 ROCKNIX install statistics off, B1 udev rule, B2 system.gamesdevice,
B3 BananaOS sway config, B4 no 145-folder recreation; avahi stays; SSH unchanged; test leftovers deleted (list first);
menu fps at rest = a later task. Every change: only while the BananaOS overlay is mounted and `banana.frontend` isn't 0,
EmulationStation's fallback left as ROCKNIX ships it, each reversible.

## Design

One new tool, `rocknix/sideload/banana-debloat` (POSIX sh, runs in ROCKNIX's own view from `/storage/.banana/bin`), and
one unit, `banana-debloat.service` (After `banana-root.service`, Before `rocknix-autostart.service`, so before
automount and sway).

| Command | When | Does |
|---|---|---|
| `boot` | the unit, every boot | active (overlay mounted, frontend not 0): runtime masks + stop of touchkeyboard.service, rpcbind.service/.socket, rocknix-report-stats.timer/.service (`systemctl mask --runtime --now`: in /run, gone at the next boot); `/run/udev/rules.d/99-input.rules` (same name: overrides ROCKNIX's; skips `/devices/virtual/input/*`, keeps everything else) + `udevadm control --reload`; an empty file bind-mounted over `/usr/config/system-dirs.conf` (automount's create_game_dirs then has nothing to do). Not active: undoes the one persistent change (B2) |
| `learn` | 099-banana (overlay branch, after automount) | the device on `/storage/games-external` into ROCKNIX's `system.gamesdevice` when it differs; a marker records that BananaOS set it |
| `sway` | 099-banana (overlay branch, after 111-sway-init wrote ROCKNIX's config, before sway starts) | rewrites `/storage/.config/sway/config`: ROCKNIX's bottom-panel "power on; sleep 1; transform 90; sleep 1; power off" exec and the bare `output <bottom> power off` become one `output <bottom> transform 90`. start_banana.sh's wait for that exec is skipped by itself (its grep no longer matches). ES's boot gets ROCKNIX's file back (111-sway-init rewrites it at every boot) |
| `undo` | uninstall | all of the above taken back now |
| `status` | checks | what is applied |

Runtime-only parts vanish at a reboot by themselves; the only persistent one (system.gamesdevice) is removed by `boot`
when the overlay isn't active and by `undo`, only when the marker says BananaOS set it and the value is still ours.

## Steps (tests first)

1. `rocknix/tests/debloat.sh` (stand-ins for systemctl, udevadm, mount, umount on PATH; a made-up mounts file and
   system.cfg): active/inactive/frontend=0 boot, learn, sway on ROCKNIX's real Thor config text, undo, idempotence,
   kit-apply installs the unit + wants link, stage copies the files, uninstall text removes them. Run: red.
2. Implement `banana-debloat`, `banana-debloat.service`, 099-banana calls, kit-apply, stage, uninstall. Run: green.
3. `udevadm verify` on the rule (PC), `sh -n`/`dash -n`.
4. Full `rocknix/tests/run.sh`, then the final gate.
5. Device (under `/run/thor-panels.lock`, DSI count before/after): deploy the kit files; run `boot` live (masks, udev
   rule; no panel effect); verify. Delete the listed test leftovers. The boot-time parts (B2 learn, B3 sway, B4 bind
   mount) and a game start/quit without input.service restarts are verified after a reboot the coordinator batches.
