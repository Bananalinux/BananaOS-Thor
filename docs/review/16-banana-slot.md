# 16: banana-slot, A/B trial boots and automatic rollback

This change fixes SYS-01 (an update that doesn't boot never rolls back), SYS-04 / BR-01 (the Thor's `dtbs/` device
tree and the BLS `version` line are never refreshed), SYS-10 (apply wipes the other slot before checking that
`sha256sums` covers it) and SYS-11 (a cancel during the SHA256SUMS fetch leaves a stale state). It follows the
corrections in `verify-03-05.md`:

- a numeric guard on the counter;
- `/data` unmounted before `reboot -f`;
- "menu ready" means `banana-ui: the menu` in `/run/banana/boot-times`;
- the running slot is never put on trial;
- the device tree is copied in `set_default` too;
- a slot with no VERSION file never gets a made-up version.

`verify-06.md` (BR-01) settles the Thor's half from OpenABL v1.2's README: it boots the BLS entry first, and the
entry's own `devicetree` takes precedence over `dtbs/`. So `slot` no longer rewrites `dtbs/` unless hw.conf says
`HW_SLOT_DTBS=yes` (review 23, SL-08). Sections below that describe `dtbs/` copies describe the first version.

**Follow-up (review 23, SL-05 to SL-11).** `slot boot` is split into an early and a late half, rcK confirms a trial
whose menu came up, the trial file is written in place twice with a hash, and `status` reads the BLS entry on the
Thor. Section 2 describes the current design.

Nothing here has run on a handheld. Everything below was tested on the host only.

## The files

| File | Change |
|---|---|
| `system/rootfs/usr/libexec/banana/slot` | **new**, about 250 lines of POSIX sh. Owns every write to the boot entries. |
| `system/rootfs/usr/libexec/banana/update` | `set_default` and its extlinux helpers moved to `slot`. `apply` and `switch` now start a trial. Adds the SYS-10 checks, `/boot/<slot>/VERSION`, an implicit confirm, and SYS-11 (trap set early, SUMS fetched in the background, stricter `cancel`). `status` now execs `slot status`. |
| `system/rootfs/etc/init.d/rcS` | The card found and `/boot` mounted (after `fsck.fat` where the image has it) before udev, then `slot boot`; `slot boot-late` after data-layout. rcK runs `slot shutdown` first. |
| `system/rootfs/usr/libexec/banana/panel-tune` | Takes the same `/run/banana/boot-rw.lock` as `slot`. On an update's first boot, both write `/boot`, and one's `remount,ro` would break the other's write. |
| `buildroot/board/{thor,rgds}/extlinux.conf.in`, `thor/banana.conf.in` | `panic=10` on every kernel command line. |
| `buildroot/board/{thor,rgds}/post-image.sh` | `a/VERSION` on the boot partition, so slot a has a version as well. |
| `ui/tests/update-apply.sh` | Runs `update` with `slot`. New cases 6 to 8: trial, SYS-10, and the Thor's BLS entry, `dtbs/` and version. |
| `system/tests/slot-test.sh` | **new**: whole boot cycles, power loss, the Thor rollback, and cancel (53 checks). |
| `docs/FIRST-BOOT.md` | "Updating later": the trial, and how to recover by hand. |

`run-wayland`, `system/banana-wl`, `buildroot/Config.in`, the defconfigs and `ui/src` were not touched.

## 1. How each board picks a slot today

### RG DS family: U-Boot v2026.01 on the card

U-Boot is built from `quartz64-a-rk3566` plus `uboot-banana.fragment` and reads `extlinux/extlinux.conf`.

**Confirmed from the repo:**

- `DEFAULT a|b` picks the slot.
- The entries have `TIMEOUT 0` and `PROMPT 0`, so there is no menu.
- `CONFIG_ENV_IS_NOWHERE=y`: U-Boot keeps no environment across boots, so its `bootcount` / `altbootcmd` in the env
  cannot count.
- No `CONFIG_BOOTCOUNT_*`.
- The kernel has `CONFIG_PANIC_TIMEOUT=1`, so it already restarts on a panic.
- **Update packages never rewrite U-Boot.** It sits at sector 64 of the card and only a reflash changes it. Any
  U-Boot change therefore reaches newly flashed cards only.

**Smallest robust scheme that needs no U-Boot change (shipped):** a userspace trial counter on the FAT boot partition.
It covers every failure after the root mounts and rcS runs:

- a crash-looping menu;
- a menu that never comes up;
- a broken `/usr`;
- a panic after init. With `panic=10` the kernel restarts and the next boot is counted.

**Kernel-level gap:** a kernel that dies before rcS (bad DT, can't mount root, early panic) restarts forever on the
new slot. Closing it needs a U-Boot that counts. The proposal below is ready but **not applied**: it is a bootloader
change that needs a serial console and a spare card to test.

Proposed `buildroot/board/rgds/uboot-banana.fragment` addition (untested; check `mmc list`, since `1:1` assumes the SD
card is mmc 1):

```
# banana-slot: an update on trial (/banana-trial, key=value lines) whose kernel never reached rcS 3 times running
# boots the slot it came from (extlinux/fallback.conf, which banana-slot writes when the trial starts)
CONFIG_FAT_WRITE=y
CONFIG_CMD_SETEXPR=y
CONFIG_CMD_IMPORTENV=y
CONFIG_CMD_EXPORTENV=y
CONFIG_BOOTCOMMAND="setenv banana_trial; setenv banana_uboot; if fatload mmc 1:1 ${scriptaddr} /banana-trial; then env import -t ${scriptaddr} ${filesize}; if test -n \"${banana_trial}\"; then if test -z \"${banana_uboot}\"; then setenv banana_uboot 0; fi; setexpr banana_uboot ${banana_uboot} + 1; env export -t ${scriptaddr} banana_trial banana_from banana_tries banana_uboot; fatwrite mmc 1:1 ${scriptaddr} /banana-trial ${filesize}; if test ${banana_uboot} -gt 2; then sysboot mmc 1:1 fat ${scriptaddr} /extlinux/fallback.conf; fi; fi; fi; bootflow scan -lb"
```

The userspace half of this is already in place:

- `slot trial` writes `extlinux/fallback.conf`, a copy of extlinux.conf with DEFAULT set to the slot the trial came
  from.
- `banana-trial` is in a format `env import -t` reads.
- `slot` tolerates the trailing NUL that `env export` leaves and an extra `banana_uboot` key (tested: slot-test case 4).
- Every boot that reaches rcS rewrites the file without `banana_uboot`. U-Boot's count is therefore "consecutive boots
  that died before rcS", and rcS's count is "boots that reached rcS but not the menu". The two never double-count.
- A fallback boot of slot a finds a trial naming b, so it ends the trial and makes a the default for good (tested:
  case 4).

### AYN Thor: OpenABL v1.2 on the Thor's own `abl_a`/`abl_b`

**Confirmed from the repo and ROCKNIX:**

- OpenABL reads the card's first FAT partition.
- Banana writes both `extlinux/extlinux.conf` and `loader/entries/banana.conf` (BLS), plus a device-tree copy in
  `dtbs/qcom/`.
- ROCKNIX's SM8550 image (`projects/ROCKNIX/packages/virtual/arm-efi/package.mk`) has a BLS entry **with no
  `devicetree` line**, and `devices/SM8550/bootloader/update.sh` copies device trees flat to `/flash/dtbs/` on every
  update. So under ROCKNIX, OpenABL takes the DT from its device-model menu out of `dtbs/`.
- Banana Pocket (SM4450) reportedly boots from extlinux (THOR-PORT M0 step 2).
- The Thor kernel has `CONFIG_PANIC_TIMEOUT=0`, so it hangs on a panic. It has `CONFIG_QCOM_WDT=y` and
  `CONFIG_KEXEC=y`. `SOFTLOCKUP_DETECTOR` and `DETECT_HUNG_TASK` are off.

**Not known (needs the device):**

- which file OpenABL actually boots;
- whether it lists several BLS entries in a menu;
- whether it honours `loader.conf` `default`, the BLS boot-counting file names (`entry+3-0.conf`), or a
  `LoaderEntryOneShot` variable;
- whether its device-model choice overrides the entry's `devicetree`.

OpenABL's ELF is compressed and has no readable strings (BR review).

**Shipped:**

- The same userspace counter.
- `panic=10` on both the extlinux APPEND lines and the BLS `options`, so a panic restarts instead of hanging.
- Every slot change (apply, Previous version, rollback, and the "slot a booted during b's trial" clean-up) rewrites:
  - the BLS entry's linux, devicetree and root;
  - its `version` (only when the slot has a VERSION file);
  - every `dtbs/<dtb>` and `dtbs/*/<dtb>` copy, from that slot's own `.dtb`.

  This covers ROCKNIX's flat layout and Banana's `qcom/` one, so it is right whichever way OpenABL reads the DT.

**Kernel-level gap:** the same as the RG DS, and there is no bootloader fix to propose until M0 shows what OpenABL
supports. Options, best first:

1. If OpenABL lists BLS entries in a menu, add a permanent `loader/entries/banana-previous.conf` pointing at the other
   slot, so the user can pick it with the volume keys. Check first that OpenABL still boots `banana.conf` by default:
   BLS sorts entries, so a second one could become the default.
2. If OpenABL honours BLS boot counting (`banana+3-0.conf` renamed by the loader), use it for a real bootloader trial.
3. kexec-based trial (the Thor kernel has KEXEC): DEFAULT stays the old slot, and the old system's rcS kexecs the new
   kernel once. A panic or hang then cold-boots back to the old slot. It needs kexec-tools in the image, and kexec on
   SM8550 (remoteprocs, display, Gunyah) is likely fragile. This is an idea only.

Proposed kernel config lines (`board/thor/linux-thor.fragment`; not applied, as the brief asks):

```
# a panic restarts the Thor even when the entry it booted lacks panic= (cmdline panic=10 overrides this)
CONFIG_PANIC_TIMEOUT=10
# a CPU stuck in the kernel (a driver spinning at boot) panics, then restarts, instead of hanging the boot forever
CONFIG_SOFTLOCKUP_DETECTOR=y
CONFIG_BOOTPARAM_SOFTLOCKUP_PANIC=y
```

`DETECT_HUNG_TASK` with panic is **not** recommended: a slow card can block for over 120 s. Arming the Qualcomm
watchdog from userspace would cover hard hangs too, but whether the APSS watchdog is usable under SM8550's hypervisor
needs checking on the device.

## 2. The design (both boards)

State file: `/boot/banana-trial` on the FAT boot partition:

```
banana_trial=b
banana_from=a
banana_tries=1
```

These are key=value lines, so U-Boot's `env import -t` can read them. Every write goes to `.new`, then sync, then
rename. All `/boot` writes run under `flock /run/banana/boot-rw.lock`, which panel-tune takes too.

| Command | What it does |
|---|---|
| `slot status` | Running and default slot, the trial (slot, boot number, way back), each slot's version and kernel size, and whether this board does trial boots. `update status` prints this. |
| `slot set <s>` | Makes `<s>` the default for good and ends any trial. Refuses a slot with no `Image`. |
| `slot trial <s>` | Refuses an empty slot. If `<s>` is the running slot, or the board has no trial support, it does `set` instead: that is the old behaviour, and it applies when the boot partition has no `extlinux.conf` or `hw.conf` says `HW_SLOT_TRIAL=no`. Otherwise it writes the trial file **first** (tries=0, from=running), then `extlinux/fallback.conf`, then the entries in the order `dtbs/`, BLS, extlinux.conf. |
| `slot confirm` | If the running slot is on trial, removes the trial file and `fallback.conf` and logs it. |
| `slot rollback` | By hand: back to the trial's `from` slot (with no trial, the other slot), for good. No restart. |
| `slot boot` | rcS's **early half**, right after `/boot` is mounted and before udev, firstboot, the data partition's fsck and mount, and data-layout. See below. |
| `slot boot-late` | rcS's **late half**, after data-layout: writes the early half's log lines (kept in `/run/banana/slot-log`) to `updates.log`, turns a rollback note (`/boot/banana-rolled-back`) into `.rolled-back` and a log line, removes the note, and starts `watch` when this slot is on trial. |
| `slot watch` | Started by `boot-late`, so the WAIT runs from there. Polls `boot-times` every second. The first time `banana-ui: the menu` appears, the boot is uncounted (once a trial). Once the line has been there with the same count for 10 s, it confirms; a menu that restarts doesn't count as up. The first `banana-ui: panels open` moves the deadline to WAIT s after it, once. If the deadline passes with the trial still open, it marks `slot-timeout`, counts the boot again if it was uncounted, logs and calls `reboot`, init's clean restart through rcK. |
| `slot shutdown` | rcK, first. Stops the watcher. Not on the watcher's own restart. A trial slot whose menu came up (the line at most twice, `pidof banana-ui`) is confirmed; a crash-looping one is counted again; one shut down before its menu is uncounted (once a trial). |

The trial file: `banana_sum=<16 hex of sha256 of the rest>` first, then the key=value lines (and `banana_spared=1` once
a boot has been uncounted). It is written in place, never renamed over: `banana-trial.bak` first, then
`banana-trial`. `banana-trial` is read first; if it fails its hash (a torn write), the backup is read; with no
`banana-trial` there is no trial. A file with no `banana_sum` line (an older banana-slot's, U-Boot's `env export`, one
written by hand) still reads.

`slot boot` (the early half; its log lines wait in `/run`) does the following:

1. No extlinux.conf (`/boot` not mounted): it does nothing.
2. The running slot's `VERSION` is rewritten from `/etc/banana/version` when it differs (review 23, SL-10).
3. A trial file that can't be read: removed and logged. With no trial, entries that don't all name the slot that
   booted (the Thor, a switch cut between the BLS entry and extlinux.conf) are made whole.
4. A trial for the other slot, meaning the switch or a rollback was cut short, or a bootloader fell back: it makes the
   running slot the default with whole entries, ends the trial and logs it.
5. A trial for this slot with `tries >= 2` (the third boot):
   - if the `from` slot holds a system: write the note `/boot/banana-rolled-back`, switch to `from`, end the trial,
     `reboot -f`. `/data` isn't mounted yet; if it ever is, it is unmounted first, and a busy one is logged;
   - otherwise, end the trial and keep this slot.
6. Otherwise: `tries + 1`, and the entries made whole if they don't all name this slot.

A boot that hangs anywhere after the early half (udev, the exFAT fsck or mount, data-layout) is therefore counted:
two such power-ons, and the third goes back from the early half.

`update` changes:

- `apply`:
  - SYS-10 checks before anything is touched;
  - `slot confirm`: the running slot applying an update works, so a trial of it ends before its way back is
    overwritten;
  - the old `rm Image` now also removes `VERSION`;
  - writes `/boot/<to>/VERSION`;
  - ends with `slot trial <to>`.
- `switch` (Previous version): `slot trial`; to the running slot it is `set`.
- Any `slot` failure goes through `fail`, so the menu still gets `failed: <why>`.

Timing for a bad update with the defaults: a menu that never comes up costs 2 x 180 s (2 x 360 s at most when the
menu's panels open late) before the third boot rolls back, about 6 to 7 minutes with no one touching it; a user who
switches off cleanly once before the menu adds one boot. A panic after init with `panic=10` costs 3 boots of about 30 s.

## 3. Host tests (all run; all pass)

| Run | Result |
|---|---|
| `sh system/tests/slot-test.sh` (dash) | all 53 passed, 5 runs in a row |
| `SLOT_SH="bash --posix" sh system/tests/slot-test.sh` | all 53 passed |
| `bash ui/tests/update-apply.sh` (dash) and `UPDATE_SH="bash --posix"` | all passed (cases 1 to 5 unchanged, 6 to 8 new) |
| `system/tests/*.sh` (the other 11) | all pass (banana-wl skipped: no wlroots on this host) |
| `sh ui/tests/ota.sh` | one FAIL, `ota: nodns`. This is `check`, which this change doesn't touch, and verify-03-05 records it as environmental on this sandbox. The download, cancel and resume cases pass with the SYS-11 change. |
| `shellcheck -s sh -S warning` on `slot`, `update` | `slot` is clean. `update` has the pre-existing SC2125 and a false SC2154 on the trap's own `_g`. |

What `slot-test.sh` covers:

1. **A good update:** trial, then boot 1 with the menu up: confirmed, b stays the default, no restart, logged. The
   boot after that does nothing.
2. **A bad update** (the menu never comes up): boot 1 restarts on timeout (tries 1), boot 2 the same (tries 2), and
   boot 3 rolls back to a with `reboot -f`, `.rolled-back` written and updates.log saying why. Slot a then boots
   normally.
3. **A crash-looping menu** (its line written again every 0.5 s): never confirmed; restarts on timeout.
4. **A bootloader fallback:** `fallback.conf` is whole and says DEFAULT a. Slot a booting during b's trial ends the
   trial. A U-Boot-written file (an extra key and a trailing NUL) still counts.
5. **Power loss:**
   - after the trial file was written but before the entries: the next boot ends the trial;
   - only `banana-trial.new` on the card: no trial;
   - a damaged file: removed;
   - a damaged count: restarts from 0, rcS is never aborted;
   - Thor, cut after the `dtbs/` and BLS writes but before extlinux.conf: the next boot of a rewrites `dtbs/` and
     BLS back to a.
6. **A Thor rollback at boot:** `dtbs/qcom/`, flat `dtbs/`, the BLS linux and devicetree lines all go back to a. The
   version line stays (slot a has no VERSION). `panic=10` appears once.
7. **Nowhere to go back** (`from` has no Image): the trial ends and the slot is kept, with no restart loop.
8. **By hand:**
   - trial of the running slot does `set`;
   - trial to an empty slot or `c`: refused;
   - status, rollback and confirm;
   - `HW_SLOT_TRIAL=no` makes it the default for good.
9. **End to end with `update apply`:**
   - an apply cut off at the second 16 MB piece: no trial, default a, the next boot is normal;
   - a good apply: b on trial;
   - an apply from b while b is still on trial: b is confirmed first, then a goes on trial from b.
10. **SYS-11 cancel** against `ui/tests/fake-http.py`, with a 3 MB SHA256SUMS served slowly:
    - cancelled about 1 s into the SUMS fetch, the download exits at once with `cancelled 0 1000`, no pid file and no
      temp file;
    - a second cancel says "no download running";
    - a stale pid naming another process is not killed, and the stale pid file is removed.

`update-apply.sh` adds:

- 6: the trial file after apply, `panic=10` added to an old card's APPEND lines, `VERSION`, `fallback.conf`, switch to
  the running slot ending the trial, Previous version on trial, `HW_SLOT_TRIAL=no`.
- 7: SYS-10. A package without the root's hash is refused and slot b's kernel survives.
- 8: the Thor card through `switch b` (no VERSION, so the version line stays), `apply` (`dtbs/qcom` and `dtbs/` both
  updated, version 0.5.3, `panic=10`, devicetree on b) and `switch a` (`dtbs/` back to a's).

One run out of eight failed the crash case with "cannot open .../crash/reboots". It did not happen again in seven
runs. It most likely came from a still-running process of an earlier run in the same output directory. If it comes
back, look at the `crash` case's timing (a 6 s writer against a 5 s WAIT).

## 4. Risks, and how a user recovers

This is the update path. Each risk is listed with what happens and how to get out of it.

1. **The update that installs banana-slot is not protected.** The old system's `update` applies it, writes no trial
   and adds no `panic=10`. Protection starts with the update after that one. Release notes should say so.
2. **A kernel that dies before rcS (on either board) is not rolled back.** The RG DS has `panic=1` today and the Thor
   now has `panic=10`, but both restart into the same slot. Recovery means a computer:
   - edit `extlinux/extlinux.conf` `DEFAULT`;
   - delete `banana-trial`;
   - on the Thor, also edit `loader/entries/banana.conf` (`/b/` to `/a/`, `banana-root-b` to `banana-root-a`) and copy
     `a/<dtb>` over `dtbs/...`.

   This is written in `docs/FIRST-BOOT.md`. Fixing it needs the U-Boot proposal (RG DS) or OpenABL facts (Thor).
3. **The 180 s timeout restarts a trial boot whose menu is slow or broken.** That is intended, but it also interrupts
   someone debugging a trial slot over SSH. `slot confirm` (or `slot set <s>`) over SSH stops the watcher. Setting
   `HW_SLOT_TRIAL=no` turns trials off for good, but hw.conf is on the squashfs, so it needs a rebuild.
4. **A menu that comes up, stays 10 s, then fails later** (for example only when starting a game) is kept. That is by
   design: the trial is about booting. Previous version still works.
5. **A fault in banana-slot itself:**
   - If it can't write `/boot` (a FAT error, or the remount fails), `boot_rw` exits 1. Nothing is counted, no watcher
     starts, and rcS carries on. This fails open: a normal boot without protection.
   - If the rollback's entry rewrite fails, it exits before restarting and the boot carries on. The next boot tries
     the rollback again.
   - A restart loop through banana-slot is bounded: the trial file is removed before any `reboot -f`, and timeout
     restarts stop at tries = 2.
   - The escape hatch is always the same: delete `banana-trial` on a computer, or set the DEFAULT by hand as in risk 2.
6. **Power loss during apply or a trial switch.** Every write is write-beside-then-rename. The trial file goes first,
   so any cut leaves either the old default (and the next boot cleans up) or a trial that counts. FAT rename is not
   strictly atomic, so a cut at exactly the wrong moment could leave a truncated `extlinux.conf`. The extlinux_ok
   check covers what we write, not what the FAT driver does. This risk was already there with the old `set_default`
   and is unchanged.
7. **Thor: the `dtbs/` copy and the entries can briefly disagree** during a switch (milliseconds). If OpenABL uses
   `dtbs/`, a cut in that window boots one slot's kernel with the other's DT. If that boot reaches rcS, `slot boot`
   puts everything back in step (tested).
8. **The RG DS's panic timeout changes from 1 s to 10 s** (cmdline `panic=10` on new cards, and added to an existing
   card's APPEND lines at its next slot change, as the 0.4.2 options were). This is harmless and gives time to read a
   panic on the UART.
9. **Concurrent `/boot` writers.** `slot` and panel-tune take the lock. `update apply`'s own `boot_rw` blocks (the
   kernel and DT copies) don't, because it runs from the menu long after boot. A confirm landing during an apply's
   kernel copy could remount `/boot` read-only underneath it. The window is "an apply started within about 10 s of
   the trial slot's menu appearing". The copy would fail with an error and nothing would be switched. Low risk;
   `update` could take the lock too.
10. **`.rolled-back` is written, but the menu doesn't show it** (ui/src is not this change's). Suggestion for the UI
    owner: on the Update page, if `banana/updates/.rolled-back` exists ("<new ver> <slot> <old ver> <slot>"), say
    "Banana <new> didn't start, so the handheld went back to <old>", then delete the file.

## 5. Checklist for the local agent: AYN Thor

Before you start, copy the card's `BANANA-BOOT` partition to a computer (`cp -a`), so any boot entry can be restored.

1. **Which entry OpenABL boots.** On the card, append `banana.entry=extlinux` to both extlinux APPEND lines and
   `banana.entry=bls` to the BLS `options` line. Boot, then `cat /proc/cmdline`. Record the result in THOR-PORT M0
   step 2. Remove both afterwards.
2. **Which device tree it loads.** Compare `cmp /sys/firmware/fdt /boot/a/qcs8550-ayn-thor.dtb` and the same against
   `/boot/dtbs/qcom/...`. Then put a marker property only in `dtbs/qcom/`'s copy (`fdtput`) and look for it in
   `/proc/device-tree`. Also try a flat `dtbs/qcs8550-ayn-thor.dtb`, ROCKNIX's layout. Whatever is unused can be
   dropped later (BR-01 option 1). `slot` refreshes both layouts either way.
3. `slot status` should show:
   - `running: a, default: a`
   - `trial: none`
   - `slot a: <version>` (a new image has `a/VERSION`)
   - `trial boots: yes`

   `grep -o 'panic=[0-9]*' /proc/cmdline` should show `panic=10`.
4. **Panic restarts.** `echo c > /proc/sysrq-trigger` (if `CONFIG_MAGIC_SYSRQ` is on) should restart the Thor within
   about 15 s. Record whether it does, and what OpenABL shows on the way.
5. **A good update.** Copy a newer `banana-thor-*.update.tar` to `banana/updates/` and apply it from Settings. Then:
   - `slot status` should say `trial: slot b, boot 0`;
   - check that `dtbs/` matches `b/`'s dtb and that the BLS `version` is the new one;
   - restart; the menu should come up;
   - after about 15 s, `slot status` should say `trial: none`;
   - `banana/logs/updates.log` should say `slot b (...) confirmed`.
6. **A bad update** (the menu never comes up).
   1. Build a package whose menu fails:
      ```sh
      unsquashfs -d r rootfs.squashfs
      printf '#!/bin/sh\nexit 1\n' > r/usr/bin/banana-ui
      mksquashfs r rootfs.squashfs -noappend -comp <same as the build>
      ```
      Redo `sha256sums`, then `tar` again (same layout as post-image).
   2. Apply it and restart. Each boot should restart by itself about 180 s in; updates.log says "didn't come up in
      180 s".
   3. On the third boot it should go straight back: the restart comes from rcS, and slot a's menu follows.
   4. Check `slot status` (`trial: none`, default a), the BLS entry and `dtbs/` (a's again), and
      `banana/updates/.rolled-back`.
7. **A kernel that doesn't boot** (expect manual recovery). After a good apply, replace `/boot/b/Image` with a
   truncated copy over SSH. Restart and record what OpenABL does: an error, its menu, or a loop. Recover by the
   FIRST-BOOT steps. This tells us whether a bootloader fallback exists at all.
8. **What OpenABL can do for a real fallback:**
   - Add `loader/entries/zz-test.conf` (title "test", slot a). Does a menu list both? Which one boots by default?
   - Does `loader/loader.conf` with `default banana.conf` change that?
   - Does a file named `banana+3-0.conf` get renamed after a boot (BLS boot counting)?

   Record the answers in THOR-PORT; they decide the Thor's kernel-level half (section 1).
9. **Power loss.** During "writing x%", hold Power until the Thor is off. The next boot should be slot a with no
   trial (`slot status`), and the package should apply again cleanly.
10. **Cancel.** Start a download over Wi-Fi and cancel it within the first second (during the SHA256SUMS fetch).
    Settings should say cancelled at once, and `/run/banana/update-download.pid` should be gone.

## 6. Checklist for the local agent: RG DS / RG DS Plus

1. Make a new card from this build. Then check `slot status` (`slot a: <version>`, `trial boots: yes`) and that
   `/proc/cmdline` has `panic=10`.
2. **A good update** (as Thor step 5). Panel-tune also runs on that boot, because the apply deleted
   `panel-tune.txt`. Check that `banana/panel-tune.txt` was written and has no "/boot can't be written", and that the
   trial was confirmed. The two share the boot lock.
3. **A bad update** (as Thor step 6; RG DS packages use `Image` LZ4-compressed). Watch on the UART (`ttyS2`, 1500000)
   with `banana.console=1`.
4. **A kernel that doesn't boot**: replace `/boot/b/Image` with garbage. With today's U-Boot, expect the boot to fail
   in U-Boot or the kernel and loop. Recover by hand.
5. **Optional, a spare card only: the U-Boot proposal** (section 1).
   1. Check `mmc list` on the U-Boot console to find the SD card's device number.
   2. Build U-Boot with the fragment lines and flash a card.
   3. Repeat step 4: the third power-on should boot slot a via `fallback.conf`, and slot a's rcS should log
      "slot b's trial ended: slot a booted instead".
   4. Also repeat steps 2 and 3, to check that U-Boot's `fatwrite` of `banana-trial` on every trial boot doesn't upset
      the FAT. Run `fsck.vfat -n` on the boot partition afterwards.
6. **Power loss**: pull the battery connector (or hold Power) during "writing". The next boot should be slot a with no
   trial.
7. `update cancel` during the SUMS fetch (as Thor step 10).

## Open, not done

- The U-Boot boot counter (section 1): written up, not applied.
- The Thor kernel config lines (section 1): proposed, not applied.
- The OpenABL facts that decide the Thor's bootloader half: checklist step 8.
- `update` taking the `/boot` lock (risk 9).
- The UI message for `.rolled-back` (risk 10).
