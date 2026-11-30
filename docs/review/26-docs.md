# 26: the project's documentation brought up to date with the new systems

Scope: `README.md` (factual sections only), `docs/*.md` and `.claude/skills/*/SKILL.md`, checked against the tree on
2026-11-30 after banana-wl, banana-thermald, banana-slot, banana-netd, the Mesa 26.2.8 GPU stack and the PC game memory
mode landed. `docs/review/*`, `docs/design/*`, `docs/ux/*` and all code were left alone. Nothing was committed.

How it was checked: every claim near the new systems was read against the code it names (`etc/init.d/rcS`, `rcK`,
`usr/libexec/banana/{slot,update,wifi,run-wayland,handheld,pc-memory,pc-games}`, `usr/bin/banana-perf`,
`etc/banana/sleep.d/10-wifi`, `system/banana-{thermald,netd,wl}`, `etc/banana/hw/*.conf`,
`buildroot/configs/banana_thor_defconfig`, `buildroot/buildroot-patches/`, `ui/src/main.cpp`, `ui/src/settings.cpp`).
Two scripted passes covered the rest: every backticked repository path in the in-scope docs exists (the only misses are
files in other repositories: Banana Pocket's `docs/RPC-PORT.md`, thor-features' `docs/ayn-button-panel.md`, and the
not yet created `docs/thor/`), and every `HW_*` key the docs name is read somewhere in the tree.

Note: banana-slot changed while this was written (an early and a late half in rcS, `slot shutdown` in rcK,
`banana-trial.bak`, `fsck.fat` on the boot partition, `dtbs/` only with `HW_SLOT_DTBS=yes`). The docs follow the tree
as of the last read; if banana-slot moves again, re-check ARCHITECTURE "Updates" and "Boot", FIRST-BOOT "Updating
later" and THOR-OS "System daemons".

## Changes

| File | What was wrong or missing | What it says now |
|---|---|---|
| `docs/ARCHITECTURE.md`, "The card" | firstboot "adds partition 3"; the boot partition's trial files and the Thor's BLS entry not listed | partition 4; `a/VERSION`, `banana-trial`, `banana-trial.bak`, `extlinux/fallback.conf`, the Thor's `loader/entries/banana.conf` (tried first by OpenABL) and the spare `dtbs/` |
| `docs/ARCHITECTURE.md`, "Updates" | `update apply` "rewrites extlinux.conf's DEFAULT"; Previous version "switches DEFAULT back"; no trial or rollback | apply ends with `slot trial`; banana-slot owns the entries; the two halves in rcS (`slot boot` before udev and `/data`, `slot boot-late` after), the menu watched for (180 s, 10 s grace), the third boot going back, `slot shutdown` in rcK, `.rolled-back`, `slot status/set/rollback`, `panic=10`, `HW_SLOT_TRIAL=no`, the bootloader gap; links to reviews 16 and 23 |
| `docs/ARCHITECTURE.md`, "Over the air" | "the Wi-Fi script runs `update check --daily` when it connects" | the script's `online` hook, called by wpa_cli's action or by banana-netd |
| `docs/ARCHITECTURE.md`, "Boot" | rcS step listed only "proc, sys, run, tmp, the data partition; bananad; clocks" | the current order: hw-env, panels on, tune boot, syslogd, banana-thermald, disk and slot, `fsck.fat` and `/boot`, `slot boot`, udev, data partition, `slot boot-late`, D-Bus and the sound server, bananad; then the background jobs. Kernel line shows `panic=10` |
| `docs/ARCHITECTURE.md`, new "The system's programs" | no component list | a table of banana-ui, bananad, update, banana-slot, banana-thermald, banana-netd, banana-wl, pc-memory (where, which boards, what), the fallbacks, `HW_THERMALD=no`, `BANANA_NETD=0`, and that the RG DS defconfigs select none of the three daemons |
| `docs/ARCHITECTURE.md`, Wi-Fi | only the wpa_cli action-script path | adds banana-netd: what the script forwards, what the daemon does, `ctl state`, `/run/banana/wifi-state` |
| `docs/ARCHITECTURE.md`, Sleep step 2 | no banana-netd or Thor hook | `ctl sleep [unload]` / `ctl wake`; `30-handheld` through banana-thermald's `ctl sleep` / `ctl resume` |
| `docs/ARCHITECTURE.md`, "Clocks" | banana-perf only | per-cluster profiles; where banana-thermald is installed, its table is the only one (`ctl perf`, `HW_PERF_<NAME>`), errors leave the clocks alone |
| `docs/FIRST-BOOT.md` (banana-slot's section checked) | "Settings > File sharing"; "Settings > System > Previous version"; `updates.log` missing from the log table; the SSH address "in Settings > Wi-Fi's description" (it is in the SSH row's); manual recovery didn't mention `banana-trial.bak` | Settings > Network > File sharing; Settings > System > Updates > Previous version; `updates.log` row; a case "After an update, the version before is back"; the SSH row's description; delete `banana-trial` and `banana-trial.bak`. banana-slot's trial text (3 minutes, two failed boots, third goes back) matches the code |
| `docs/THOR-OS.md`, "How it is put together" | rcS without syslogd, banana-thermald, slot boot, banana-netd; compositor line said sway-lite is "the fallback" | those added; banana-wl described (no config, no idle wakeups), sway only where an image still has it |
| `docs/THOR-OS.md`, "Memory" | no rows for the new daemons; "sway exists only around a program" | banana-thermald (estimate) and banana-netd (2 MB, measured on a PC in review 24) rows; banana-wl; a PC memory mode bullet |
| `docs/THOR-OS.md`, "What is in it" | **Home button backwards** (press: menu, held: quick menu); Wi-Fi "wpa_supplicant"; fan "handheld, natively"; performance "banana-perf's caps"; no GPU row; updates without trial | tap: quick menu, held 2 s: menu (`ui/src/main.cpp` `HomeTap`); banana-netd; banana-thermald with `handheld` as the interface; banana-perf applied by banana-thermald; GPU row (Mesa 26.2.8, freedreno, Turnip); updates on trial |
| `docs/THOR-OS.md`, "PC games" | nothing on memory | a "Memory" paragraph: `pc-memory on/off` from `run-pc`, DXVK's video memory (30%, `HW_PC_VRAM`; wined3d's `VideoMemorySize`), swappiness, compaction, the second zram, stopped services, the PSI guard and `pc-memory.tsv`, the `.pc` keys `mem` and `ksm`, writeback opt-in; link to review 20 |
| `docs/THOR-OS.md`, "The Home button" | **backwards**: "A press stops the game ... Held for three seconds, the quick menu" | a tap: the quick menu (Quit game first); held 2 s: the menu over the frozen game, a tap goes back |
| `docs/THOR-OS.md`, new "System daemons" | missing | banana-thermald (start order, supervisor, fail-safe 153, curves, `ctl status`, keys, `HW_THERMALD=no`), banana-netd (forwarding, late `wlan0`, logs in `/run/banana/messages`, `BANANA_NETD=0`), banana-wl (`run-wayland.log`), banana-slot on the Thor (BLS entry, `dtbs/` only with `HW_SLOT_DTBS=yes`, the kernel-level gap) |
| `docs/THOR-OS.md`, "What was checked" | sway-lite "since replaced"; nothing on the new systems' host tests; "rotation under sway"; "sway opening the lease"; fan tested only via `handheld` | Mesa 26.2.6 built, 26.2.8 checked; banana-wl, banana-thermald, banana-netd, banana-slot and pc-memory host tests named; banana-wl for rotation and the lease; OpenABL/slot listed as unchecked |
| `docs/THOR-PORT.md`, hardware table | boot entries "switched by update"; Wi-Fi "scripts"; fan "new for Banana" | banana-slot switches the BLS entry (tried first) and extlinux.conf, spare `dtbs/`; `wifi` forwarding to banana-netd; banana-thermald |
| `docs/THOR-PORT.md`, "Done in this branch" | no new systems | a list of the six systems with their design and review docs |
| `docs/THOR-PORT.md`, M0 | step 2 expected OpenABL to read extlinux.conf (stale: OpenABL v1.2's README, per verify-06 BR-01, tries BLS first and prefers the entry's DTB) | that, with the slot checklist steps to confirm it; new steps for banana-thermald's first check and banana-slot's OpenABL questions |
| `docs/THOR-PORT.md`, M3 | Wi-Fi without banana-netd; fan "handheld's loop by the mean" | banana-netd's hardware checklist; banana-thermald by the hottest zone, its checklist |
| `docs/THOR-PORT.md`, M4 | Mesa 26.2.6; "banana-perf has per-cluster profiles" | patches 0001-0005 with Mesa 26.2.8; review 19's G1-G3 then the rest; banana-wl's checklist; profiles applied by banana-thermald (A510 change to measure); a PC memory step |
| `docs/THOR-PORT.md`, M5 | "Settings › System › Update" | Settings › System › Updates › Update, plus banana-slot's good and bad update on the Thor |
| `docs/THOR-PORT.md`, "From Banana Pocket" | Mesa 26.2.6 as current | notes 0004 moved it to 26.2.8 |
| `docs/THOR-TUNING.md` | "Where it lives" had only `thor.conf` and `tune`; boot order without banana-thermald; KSM "off"; clusters "banana-perf's"; **fan "handheld's curve by the mean"**; sleep's fan via `handheld sleep`; "sway" in "left out"; no GPU rows | banana-thermald, pc-memory and the GPU files added; banana-thermald in the boot order; KSM opt-in per PC game; profiles from banana-thermald's table with the `performance`/`steady` changes; fan by the hottest zone with its timings, hysteresis, fail-safe and supervisor; `ctl sleep` and the sleep guard; the compositor named as banana-wl; new rows for the shader cache cap and database files, the drirc file and PC-game Turnip option, and the Vulkan overlay layer |
| `docs/BUILD-THOR-IMAGE.md` | buildroot-patches 0001-0003 only; "Mesa 26.2.6" built as if current; sway-lite as a package to fix; no banana-thermald/netd | 0004 and 0005 named; 26.2.8 not built by Buildroot yet; sway-lite not selected; rows for banana-wl and banana-thermald/netd; first-boot checks with `ctl status`, `ctl state`, `slot status`, `/run/banana/messages` |
| `docs/THOR-EMULATORS.md` | one row mixing 26.2.6 "built" and "now 26.2.8"; run-wayland's compositor unnamed | separate rows for 26.2.6 (built) and 26.2.8 (patched, built outside Buildroot); banana-wl named |
| `docs/THOR-ROCKNIX.md` | **Home button backwards** in the hooks row and in 8.3 (tap: menu; hold 3 s: quick menu); no word on which new systems apply there | the code's mapping; a paragraph: the three daemons and banana-slot not used on ROCKNIX, pc-games' memory caps do apply, banana-wl there is a plan (review 14) |
| `docs/THOR-LINEAGE-PARITY.md` | Linux behaviour described backwards | the Linux mapping, and a note that the Android route's `banana-hwd` events still use the old one |
| `docs/MAKE-A-THEME.md` | "a new card has ... ocean, sakura, terminal, sunset and canvas" (the menu copies every shipped theme) | every shipped theme, with those as examples |
| `docs/ROADMAP.md` | nothing on the new work | items for banana-slot on the units (and a U-Boot counter), banana-netd on the RG DS, and the Thor's milestones |
| `README.md`, "AYN Thor (in bring-up)" | no mention of the new pieces | one paragraph: banana-wl, banana-thermald, banana-netd, and updates on trial with rollback (on the RG DS too), linking ARCHITECTURE |
| `.claude/skills/thor-bringup/SKILL.md` | description stopped at sleep and M4; no word on the new daemons; first shell only over SSH; OpenABL "reads BLS or extlinux" | description covers the new pieces and M5; a table of each piece: who starts it, what to check on a Thor, its fallback, its doc; `/run/banana/messages` (no `logread`); the Home mapping; USB debugging as the first way in; profile keys for the fan, LEDs, GPU devfreq and the compositor; OpenABL's BLS-first order |
| `.claude/skills/banana-board-port/SKILL.md` | no boot-entry or board-daemon rows; the profile's hooks not listed | rows for boot entries (`panic=10`, only `slot` writes them) and the three daemon packages; a "profile's hooks" table (panels, modules, udev/PipeWire/systemd, handheld and thermald keys, Home, compositor, tune, PC memory, `HW_SLOT_TRIAL`/`HW_SLOT_DTBS`, USB debugging); slot-test and the daemons' `make check` in the checklist |

## Not verified, or left for someone else

- **Nothing about the new systems has run on a Thor or an RG DS**; the docs say so where they describe them. Sizes for
  banana-thermald in THOR-OS's memory table are an estimate (libc only); banana-netd's 2 MB is review 24's host RSS.
- **`rocknix/tests/home-sway.sh` still tests the old Home mapping** (a tap brings the menu, held 3 s the quick menu:
  its lines 11-13, 139-159), while `ui/src/main.cpp` maps a tap to the quick menu and 2 s to the menu. The test, or
  the code, needs updating (code: not in this task's scope). The Android route (`android/launcher/.../Hwd.java`:
  hold at 3 s) also has the old mapping.
- **`docs/review/15-banana-thermald.md`'s checklist uses `logread`**, but rcS runs `syslogd -O /run/banana/messages`
  without `-C`, so there is no ring buffer for `logread`. The docs here use `grep ... /run/banana/messages`.
- **`HW_GPU`** is set in every hardware profile but nothing in the tree reads it; the board-port skill no longer lists
  it as a hook.
- **`banana/updates/.rolled-back`** is written by `slot` but not read by `ui/src` yet, so the menu doesn't tell the user
  that an update was rolled back; only `updates.log` does. The docs describe the file, not a message.
- **The Thor's route priority** is stated two ways: `docs/THOR-PORT.md` says the Buildroot image is the one being
  brought up and ROCKNIX the alternative; the thor-bringup skill (and review 19) call ROCKNIX the primary route. Left
  as it was: that is the owner's call.
- **post-image still writes `dtbs/qcom/<dtb>`** although verify-06 BR-01 found it is never loaded; THOR-PORT calls it
  a spare.
- banana-wl's idle claim ("no wakeups while nothing changes") is review 18's host measurement.
- Claims in the RG DS sections of ARCHITECTURE, EMULATORS, THEMES, COMPANIONS and THEME-EDITOR that don't touch the new
  systems were checked only by the path and key scans above, not line by line.
