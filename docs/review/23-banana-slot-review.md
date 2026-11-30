# 23: review of banana-slot (AREA SL)

Reviewed: `system/rootfs/usr/libexec/banana/slot`, its changes to `update`, `panel-tune`, `etc/init.d/rcS`,
`buildroot/board/thor/{extlinux.conf.in,banana.conf.in,post-image.sh}`, `buildroot/board/rgds/{extlinux.conf.in,post-image.sh}`,
`system/tests/slot-test.sh`, `ui/tests/update-apply.sh` and `docs/FIRST-BOOT.md`, against `16-banana-slot.md`,
`05-system-scripts.md`, `verify-03-05.md`, `06-buildroot-thor.md` and `verify-06.md`.

Unlike the brief's general rule, this task allowed fixing clear, contained bugs. Four are fixed (SL-01 to SL-04), with
tests. Everything else is a finding for the local agent.

**Note on commits.** I did not commit anything. Other sessions' "builders (work in progress): snapshot" commits on this
branch (`9cf79f6`, `d37036b`) picked up my working-tree edits to `slot`, `update` and `slot-test.sh`. `9cf79f6~1` is
the tree before my changes: `git diff 9cf79f6~1 -- system/rootfs/usr/libexec/banana/{slot,update} system/tests/slot-test.sh`
shows them. `docs/FIRST-BOOT.md` is still uncommitted.

## Test runs (after the fixes)

| Run | Result |
|---|---|
| `sh system/tests/slot-test.sh` (dash), 5 runs | all 61 passed every time (53 before, plus 8 new) |
| `SLOT_SH="bash --posix" sh system/tests/slot-test.sh` | all 61 passed |
| BusyBox 1.36.1 `sh` (see the note below) | all 61 passed |
| `bash ui/tests/update-apply.sh` (`update` and `slot` under dash), and `UPDATE_SH="bash --posix"` | all passed |
| the other 12 `system/tests/*.sh` | all pass (banana-wl skipped: no wlroots) |
| the new tests against the pre-fix `slot` and `update` (`9cf79f6~1`) | 4 FAIL: cut6, ord (2), lk. So the tests catch each bug |
| `shellcheck -s sh -S warning` on `slot`, `update` | only SC1090 (hw.conf source) and the existing SC2125/SC2154 in `update` |

**BusyBox note.** `SLOT_SH="busybox sh"` fails 31 checks as shipped. This is the host's fault, not the scripts': Ubuntu's
BusyBox prefers its own applets (`FEATURE_PREFER_APPLETS`), so the test's fake `mount`, `dd` and `cp` on PATH are never
run, and the real `mount -o remount,rw <card>/boot` fails. With a copy of the scripts whose `mount`, `umount`, `dd` and
`cp` are renamed to stubs, all 61 pass under BusyBox ash. The scripts use nothing BusyBox ash lacks: `flock`,
`sha256sum`, `tr -d '\000'`, `sed -n`, `$(( ))` and `case` ranges all work.

## Findings

### SL-01: the flaky "cannot open .../crash/reboots": other runs empty slot-test's directory under it (FIXED)
- Severity: low (test only)
- Location: system/tests/slot-test.sh:12 (before the fix: `OUT=${OUT:-$R/ui/tests/out}/slot-test`)
- Problem: slot-test kept its cards in `ui/tests/out/slot-test`, a fixed path. Two things delete it while a run is going:
  - `ui/tests/run.sh:9` does `rm -rf "$OUT"` on `ui/tests/out` at its start;
  - a second slot-test run at the same time (16's "dash, then `bash --posix`" pair, or another agent on this shared
    machine) does `rm -rf "$OUT"` too.

  The crash case holds one card for the longest (a 5 s watcher against a 6 s writer, up to 12 s of waiting), so it is
  the one usually hit. `boot()`'s `wc -l < "$C/reboots"` then fails. Every later case passes, because `card` recreates
  the directory with `mkdir -p`. That is exactly the one-off failure 16 records.
- Evidence: reproduced by deleting the output directory 2 s into the crash case:
  ```
  system/tests/slot-test.sh: 69: cannot open .../flk/slot-test/crash/reboots: No such file
  FAIL slot: crash: a crash-looping menu was kept: '', restarts ''
  slot-test: 1 failed, 52 passed (dash)
  ```
- Fix (applied): with no `OUT`, the cards go in a private `mktemp -d "${TMPDIR:-/tmp}/slot-test.XXXXXX"`, deleted when the
  run passes and named in the summary line when it fails. With `OUT=<dir>`, they go in `<dir>/slot-test` as before.
- Verify: `sh system/tests/slot-test.sh` several times, and run it beside `ui/tests/run.sh`.
- Needs hardware: no

### SL-02: an apply cut off after the kernel copy left a slot that looks whole, with the new kernel and the old device tree (FIXED)
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/update:259-279 (the apply's /boot copy)
- Problem: apply removes `/boot/<to>/Image` before writing the root, so a cut-off write leaves an empty slot. That part
  is right. But it then copied `Image` first and the `.dtb` files after it. Every user of a slot treats "has an `Image`"
  as "holds a system": `slot`'s `has_system`, `update switch` (Previous version) and `slot rollback`. A power cut, a
  write error or a full partition between the kernel and the device tree therefore left:
  - slot `<to>` with the new `Image`;
  - the previous release's `.dtb` (apply never removes it);
  - no `VERSION`.

  Previous version or `slot rollback` would then make it the default. On the RG DS, a kernel that dies before rcS on a
  mismatched DT is not rolled back (16's kernel-level gap), so the card needs a computer to recover.

  Two more problems in the same block:
  - there was no `sync` between `cp` and the rename. On FAT the rename can reach the card before the file's data, so a
    cut in the `uncache` that follows could leave a full-length `Image` of garbage;
  - a kernel that failed its read-back stayed in place, which also looks whole.
- Evidence: the new slot-test case `ord`, run against the old `update`:
  ```
  FAIL slot: ord: slot b kept a kernel (kernel-0.5.3) beside device tree dtb-b
  FAIL slot: ord: Previous version went to the half-written slot
  ```
- Fix (applied), in this order:
  1. `VERSION`, then each `.dtb`. The stale `.dtb` removal runs before the kernel. `Image` is copied last, so it is the
     commit marker.
  2. Each file is `cp` to `.new`, then `sync`, then `mv`.
  3. A `.new` that failed is removed, and so is a file that reads back wrong.
- Verify: `sh system/tests/slot-test.sh` (case 9b `ord`: a failing `.dtb` copy leaves no `Image`, `update switch b` is
  refused, a failing `Image` copy leaves neither `Image` nor `Image.new`, and the next apply is complete);
  `bash ui/tests/update-apply.sh`.
- Needs hardware: no

### SL-03: update's own /boot writes ignored the boot lock, and its `fail` remounted /boot read-only under anyone (FIXED)
- Severity: low
- Location: system/rootfs/usr/libexec/banana/update:60-72
- Problem: `slot` and `panel-tune` serialize `remount,rw` ... `remount,ro` with `/run/banana/boot-rw.lock`; `update`
  did not (16's risk 9). An apply's kernel copy could have `/boot` turned read-only under it:
  - by `slot watch`'s confirm on a trial boot;
  - by panel-tune on an update's first boot (it runs then because apply deletes `panel-tune.txt`).

  It could also do the same to them. Worse, `fail()` ran `mount -o remount,ro /boot` on every failure, including ones
  that never had `/boot` writable (a bad package, a `slot` refusal). So a refused apply could break panel-tune's DTB
  write in progress.
- Evidence: the new slot-test case `lk` holds the lock for 2 s while an apply runs. The old `update` logged
  `-o remount,rw /boot|-o remount,rw /boot|` while another process held the lock.
- Fix (applied):
  - `boot_rw` opens the lock on fd 7, runs `flock -w 60` and sets `BRW=1` (fail-open after 60 s, like `slot`);
  - `boot_ro` does nothing unless `BRW` is set; otherwise it syncs, remounts read-only and closes fd 7;
  - `fail()` calls `boot_ro`;
  - `update` never calls `slot` while it holds the lock, so the two can't deadlock.

  Stale locks can't happen: it is `flock` on tmpfs, released when the process dies.
- Verify: slot-test case 9c `lk`; `bash ui/tests/update-apply.sh`.
- Needs hardware: no

### SL-04: a trial count longer than the shell's integers stopped `slot boot` before its watcher (FIXED)
- Severity: low
- Location: system/rootfs/usr/libexec/banana/slot:67-69
- Problem: `trial_read` accepted any string of digits. With `banana_tries=99999999999999999999` (a damaged card, or a
  hand edit):
  - `[ "$T_TRIES" -ge "$TRIES" ]` errors and counts as false;
  - dash then dies on `$((T_TRIES + 1))`, before `slot watch` starts;
  - bash wraps the number to a negative value.

  The trial is then never counted, kept or rolled back, which defeats the "a damaged count starts again" rule. rcS
  itself carries on, because `slot` is its own process.
- Evidence: `dash: [: Illegal number: 99999999999999999999` / `Illegal number`; slot-test case `cut6` failed on the
  old script.
- Fix (applied): `case $T_TRIES in ''|*[!0-9]*|?????*) T_TRIES=0 ;; esac`.
- Verify: slot-test case `cut6`.
- Needs hardware: no

### SL-05: a good update can still be rolled back: two shutdowns within 10 s of the menu, or a menu slower than 180 s (FIXED)
- **Fixed (follow-up):** rcK runs `slot shutdown`, which confirms a trial whose menu came up (at most 2 starts, banana-ui
  alive, not the watcher's own restart: `slot-timeout`); the watcher's deadline moves once to WAIT s after
  `banana-ui: panels open`; a boot that reached the menu, or was shut down cleanly before it, isn't counted, once per
  trial (`banana_spared=1`), so a broken system its user always switches off still goes back (one boot later). Tests:
  slot-test 11 `rk1`..`rk5`, 12 `slow`.
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/slot:236-252 (`watch`); system/rootfs/etc/init.d/rcK (no confirm);
  ui/src/main.cpp:2723-2816 (`lib.scan()` and the setup before `bootMark("banana-ui: the menu")`)
- Problem: Two paths roll back an update that works.
  1. **A user who switches off right after the menu appears.** The trial only ends after the menu line has been in
     `boot-times` for `GRACE` (10 s). A user who powers off (or restarts from the menu) within 10 s of seeing it leaves
     the trial open. rcK kills banana-ui and never confirms. Do that on two boots, and the third boot goes back
     without even trying the new slot. The same happens if the battery dies or the user gives up on a slow first boot
     twice.
  2. **A slow menu.** The 180 s run from `slot boot` until the menu line. That covers:
     - the rest of rcS;
     - banana-ui's display open (up to 5 s of retries);
     - the boot animation;
     - `lib.scan()` and building the menu, which run before the mark (main.cpp:2727).

     A large library on a slow card, or a first boot that rebuilds caches, can take longer. Then the menu is restarted
     on every attempt and the update is rolled back.

  What is fine:
  - The first-time setup is not a problem: the mark is written once the setup page is shown (main.cpp:2810-2816).
  - `firstboot`, the exFAT `fsck` and `data-layout` all run before `slot boot`, so they are not counted.
- Evidence: rcS:84-107 (the order); slot `watch` (no progress test); rcK (kills banana-ui, no `slot` call).
- Fix (proposed, not applied):
  1. rcK, before `killall -TERM banana-ui`: if the menu came up on this boot and this is not the watcher's own timeout
     restart, confirm.
     ```sh
     # a trial slot whose menu came up and is being shut down from (or switched off) worked: kept
     [ -e /run/banana/slot-timeout ] || ! grep -q 'banana-ui: the menu' /run/banana/boot-times 2>/dev/null ||
         ! pidof banana-ui >/dev/null || /usr/libexec/banana/slot confirm >/dev/null 2>&1
     ```
     Also make `slot watch` run `: > $RUN/slot-timeout` before `reboot_now timeout`, so a crash-looping menu that
     happens to be alive at the watcher's restart is not confirmed.
  2. In `watch`, count WAIT from `banana-ui: panels open` once that line is there and `pidof banana-ui` succeeds:
     give a menu that is visibly starting a second WAIT, instead of one deadline from rcS. Alternatively, raise the
     default WAIT to 300 s. A false rollback costs more than 2 extra minutes on a broken update.
  3. Test both in slot-test: an rcK-style confirm with the menu line present, and a slow menu (`panels open` at 2 s,
     `the menu` at WAIT+1 s) that is kept.
- Verify: slot-test new cases; on hardware, apply an update and power off 5 s after the menu shows, twice, and check
  that `slot status` says `trial: none` and the third boot is not rolled back.
- Needs hardware: no for the logic; yes to measure a big library's `lib.scan()` on the Thor and the RG DS.

### SL-06: the trial is counted only after /data is mounted and laid out: a new system that hangs earlier in rcS is never rolled back (FIXED)
- **Fixed (follow-up):** rcS finds the card, mounts `/boot` and runs `slot boot` right after banana-thermald, before
  udev, firstboot, the exFAT fsck/mount and data-layout; it counts and rolls back from there (`/data` not mounted, a
  `/boot/banana-rolled-back` note for the next boot). `slot boot-late` after data-layout writes the early half's log
  lines (kept in `/run/banana/slot-log`) and the note to `updates.log`/`.rolled-back`, and starts the watcher. Tests:
  slot-test 13 `hang`, `hlog`; 2 `badu` (the note).
- Severity: medium
- Location: system/rootfs/etc/init.d/rcS:83-107
- Problem: `slot boot` runs at rcS:107, after several earlier steps:
  - `hw-env`, `tune boot`;
  - udev (on the Thor);
  - firstboot, the exFAT mount and `fsck.exfat -y`;
  - `data-layout`.

  A new release whose rcS (or kernel driver) hangs in any of those never counts a boot. That includes a `mount` stuck
  in D state on a new exFAT driver, a `data-layout` loop, or a `udevadm trigger` that blocks. The watcher never
  starts, so `panic=10` doesn't help (it's a hang, not a panic). Every power-on hangs the same way, with no rollback.
  This is the same as 16's "kernel-level gap", but the gap is wider than the doc says ("covers every failure after
  the root mounts and rcS runs").
- Evidence: rcS line order, as above.
- Fix (proposed; a design change): split `slot boot` in two.
  1. `slot boot` right after `/run/banana/slot` is written (rcS:82). It mounts `/boot` read-only there (DISK is known),
     counts, and decides on a rollback. A rollback at this point needs no `/data` unmount at all, which also removes
     SL-09.
  2. `slot boot-late` after `data-layout`. It writes `updates.log` and `.rolled-back` from a note in `/boot`
     (`banana-rolled-back`, written by the early half before `reboot -f`, removed here) and starts the watcher.

  Keep fsck and the data mount out of the count by starting the watcher's WAIT only at `boot-late`. Extend slot-test
  with a boot whose "rcS" stops before `boot-late`.
- Verify: slot-test; on hardware, a package whose `data-layout` does `sleep 99999` should roll back on the third
  power-on, after you power off twice.
- Needs hardware: no for the logic

### SL-07: FAT rename-over is not atomic, and a stale `.new` beside its target can corrupt it (FIXED, fsck.fat still to add to the defconfigs)
- **Fixed (follow-up):** `banana-trial` is no longer renamed over: written in place twice (`banana-trial.bak`, then
  `banana-trial`), each with a first line `banana_sum=` (16 hex of sha256 of the rest); a torn `banana-trial` reads the
  backup, a missing one means no trial, a file with no sum (older banana-slot, U-Boot, by hand) still reads. rcS runs
  `fsck.fat -a -w` on p1 before mounting it when the image has it, and notes its answer in `/run/banana/boot-fsck`;
  until it has run, `slot` leaves a `X.new` identical to `X` alone and writes through `X.tmp`; `update apply` removes
  the slot's leftover `.new` files with its `Image`/`VERSION` before writing and re-hashes every file at the end. The
  defconfig lines (`BR2_PACKAGE_DOSFSTOOLS=y`, `BR2_PACKAGE_DOSFSTOOLS_FSCK_FAT=y`) are not added here. Tests:
  slot-test 14 `tf`, `tfo`, `tfb`, `xl`.
- Severity: medium (power loss at a specific moment; the risk was already there with the old `set_default`)
- Location: system/rootfs/usr/libexec/banana/slot:71-73, 107-133 (every `X.new` then `mv -f X.new X`);
  system/rootfs/usr/libexec/banana/update:269-276
- Problem: there is no fsync-the-directory on vfat. `sync` is the only barrier, and the script uses it in the right
  places. The order "data synced, then rename" holds, and the trial-file-first order holds, because each later step's
  `sync` flushes the earlier rename. But this is how vfat renames over an existing file (upstream
  `fs/fat/namei_vfat.c` `vfat_rename`, read, not reproduced here):
  1. the target's existing directory entry is rewritten in place to point at the new file's clusters;
  2. the source's entries are deleted;
  3. the old clusters are freed in the FAT.

  The kernel writes these back in no fixed order. A cut between steps 1 and 2 leaves `X` and `X.new` pointing at the
  same clusters (cross-linked). The bootloader still reads a whole `X`. But the next writer does `> X.new` (`sed`,
  `printf`, `cp`), which truncates `X.new` and frees the clusters `X` still uses. `extlinux.conf`, `banana.conf` or a
  kernel can then read back as garbage. There is no `fsck.fat` in the image (`BR2_PACKAGE_HOST_DOSFSTOOLS` only), so
  nothing repairs this.

  16's U-Boot proposal adds `fatwrite` of `banana-trial` on every trial boot. U-Boot's FAT writer is less careful than
  Linux's. Test it hard (16 already says `fsck.vfat -n` afterwards) before shipping it.

  In the same proposal, `setexpr` does hex arithmetic. That doesn't matter for counts up to 9.
- Evidence: the code paths above; nothing runs `fsck` on p1.
- Fix (proposed):
  1. Add `BR2_PACKAGE_DOSFSTOOLS=y` and `BR2_PACKAGE_DOSFSTOOLS_FSCK_FAT=y` to the four defconfigs.
  2. In rcS, before `mount -t vfat -o ro,noatime ${DISK}p1 /boot`:
     ```sh
     # the boot partition's FAT put right after a power cut (a rename cut off leaves two names on the same clusters,
     # and the next write beside one would free the other's): only when it is marked dirty, ~50 ms otherwise
     command -v fsck.fat >/dev/null && fsck.fat -a -w ${DISK}p1 >/dev/null 2>&1
     ```
  3. In `slot`, before writing any `X.new`, check that no `X.new` is left over. If one is, `cmp X X.new` should say
     identical (a cut rename); remove it only after `fsck` has run.
- Verify: on the host, a loop-mounted vfat with a hand-made cross-link (`fsck.fat -n` reports it, `-a` fixes it). On
  hardware, `fsck.fat -n /dev/mmcblk?p1` after the power-loss tests in 16 sections 5.9 and 6.6.
- Needs hardware: partly (the power-cut test)

### SL-08: Thor: the `dtbs/` copies and BLS `version` line are dead weight per BR-01, and add a failure point after the trial file is written (FIXED)
- **Fixed (follow-up):** `entries` copies to `dtbs/` only with hw.conf's `HW_SLOT_DTBS=yes`, and a failure there is
  logged, never fatal. New images still carry `dtbs/qcom/` (post-image unchanged but for its comment) until M0 confirms
  BR-01; the `version` line is kept. Tests: slot-test `thor`, `thdt`, `cut5`; update-apply 8.
- Severity: low
- Location: system/rootfs/usr/libexec/banana/slot:103-127 (`entries`); buildroot/board/thor/post-image.sh:18,23;
  buildroot/board/thor/banana.conf.in:2
- Problem: `verify-06.md` BR-01 (16 says "There is no verify-06.md"; there is) settles it from OpenABL v1.2's README:
  - OpenABL boots the BLS entry first;
  - "a boot entry's own devicetree takes precedence" over `dtbs/`.

  So rewriting `dtbs/<dtb>` and `dtbs/*/<dtb>` on every switch is never read. It is harmless when it works. But it is
  the first write in `entries`, after `trial_write`. A FAT error on it (`die "can't write $d"` or `reads back wrong`)
  then has these effects:
  - apply fails with the slot fully written and the trial file naming it;
  - the next boot of the old slot ends the trial;
  - the user sees "failed" for an update that would have worked.

  The `version` line is optional BLS metadata that only sorts entries, and there is one entry. BR-01's merged fix drops
  both. Keeping the line is harmless.
- Evidence: verify-06.md lines 13-26; slot:103-113.
- Fix (proposed, BR-01's merged fix):
  - drop the `dtbs` loop from `entries`;
  - drop `dtbs/qcom/$DTB.dtb` from Thor `post-image.sh`'s FILES;
  - optionally drop `version @VERSION@`;
  - update slot-test cases cut5 and thor, and update-apply case 8;
  - change FIRST-BOOT's "if `dtbs/` holds a device tree" step into "no longer needed".

  At least, make a `dtbs/` write failure non-fatal: log it and go on to BLS and extlinux. Keep the THOR-PORT M0 step 2
  check (16 section 5.2) before deleting, as BR-01 says.
- Verify: slot-test and update-apply; on the Thor, 16 section 5.2.
- Needs hardware: to confirm BR-01 on the device (optional)

### SL-09: the rollback's `reboot -f` can leave /data mounted read-write when something holds it (FIXED)
- **Fixed (follow-up):** the rollback now runs before `/data` is mounted (SL-06). Where it is mounted, `data_off` logs
  who holds it, retries once after `sync; sleep 1`, then remounts read-only, and logs when it stays read-write. Test:
  slot-test 15 `bz`.
- Severity: low
- Location: system/rootfs/usr/libexec/banana/slot:139-148
- Problem: at rcS:107, `banana-ui --panels-on` (rcS:13) and udevd (Thor) are already running. If any of them has a file
  open on `/data`, `umount /data` fails with EBUSY. If the file is open for writing, `remount,ro` fails too.
  `reboot -f` then runs with exFAT mounted read-write. Data was synced, so the cost is the volume's dirty flag and a
  kernel warning on the next mount (rcS only runs `fsck.exfat` when the mount itself fails). Nothing records that the
  unmount failed.
- Fix (proposed): log a failed unmount, and retry once after `sync; sleep 1`. Better, SL-06's early `slot boot` makes
  the rollback before `/data` is mounted at all.
- Verify: read the code; on hardware, check `dmesg` after a rollback for "Volume was not properly unmounted".
- Needs hardware: no

### SL-10: pre-slot systems leave a stale `/boot/<slot>/VERSION`, and a downgrade's trial is never ended (FIXED for the running slot; the downgrade's trial is documented)
- **Fixed (follow-up):** the early `slot boot` rewrites `/boot/<running slot>/VERSION` from `/etc/banana/version` when it
  differs (only when the kernel's `root=` names that slot; `BANANA_VERSION_FILE` for tests). The other slot's stale
  file and a pre-slot downgrade's lingering trial can't be fixed from here; both are put right at the next slot-era
  boot of that slot. Test: slot-test 16 `vf`.
- Severity: low
- Location: system/rootfs/usr/libexec/banana/slot:57 (`version_of`), 115-118 (the BLS version); the old `update`
  (`git show b889db7~1:system/rootfs/usr/libexec/banana/update`, apply: `rm -f /boot/$TO/Image` only)
- Problem: the old (field) `update` applies a package carrying banana-slot safely:
  - the package layout is unchanged;
  - its `set_default` writes extlinux and the BLS entry;
  - no trial is written, and the new system's `slot boot` finds none.

  So protection starts with the next update, as 16 risk 1 says. But the old `update` neither writes nor removes
  `/boot/<to>/VERSION`. Suppose a slot-era system goes to a pre-slot one (Previous version, or a downgrade package),
  and that one's old `update` writes the other slot. That slot's `VERSION` is left from the release before. `slot
  status`, `.rolled-back`, `updates.log` and the Thor's BLS `version` line then name the wrong version.

  Separately, a trial of a pre-slot system (a downgrade applied by the new `update`) is never counted or confirmed:
  its rcS has no `slot boot`. `banana-trial` then stays until a slot-era boot of the other slot ends it. That is
  harmless, but `slot status` reports a trial in the meantime.
- Fix (proposed): in `slot boot`, once per boot, when `/etc/banana/version` differs from `$BOOT/$SLOT/VERSION`, rewrite
  the latter (under the lock; only when different, so normally no write). This also gives slot `a` of pre-0.6 cards a
  version.
- Verify: slot-test case with `b/VERSION` stale and `/etc/banana/version` pointed at a test file (needs a
  `BANANA_VERSION_FILE` override).
- Needs hardware: no

### SL-11: Thor: `default_slot` and `status` read only extlinux.conf, which OpenABL doesn't boot (FIXED)
- **Fixed (follow-up):** `default_slot` reads the BLS entry's `root=` when it exists; `status` also says when
  extlinux.conf disagrees. The early `slot boot` makes the entries whole when they don't all name the slot that booted
  (no trial, or the trial of this slot; only when `/proc/cmdline` names it). `update apply` treats a slot either entry
  names as the default. Tests: slot-test `cut7`, `cut8`, `cut9`; update-apply 9.
- Severity: low
- Location: system/rootfs/usr/libexec/banana/slot:58, 150, 215
- Problem: per BR-01, the Thor boots `loader/entries/banana.conf`. A cut between the BLS rename and the extlinux rename
  (a trial switch) boots the new slot through BLS. Its trial is counted and confirmed normally, but `extlinux.conf`
  keeps `DEFAULT <old>`, and `slot status` says `default: <old>` while running the new slot. Nothing breaks: the next
  apply's `[ default_slot = TO ] && set_default $SLOT` rewrites every entry. But the status a user or the local agent
  reads is wrong.
- Fix (proposed): `default_slot` reads the BLS `root=PARTLABEL=banana-root-<s>` when `$L` exists. In `slot boot`'s
  no-trial and trial-of-this-slot paths, call `entries $SLOT` when extlinux or BLS doesn't name `$SLOT` (a rare write,
  only on a mismatch).
- Verify: slot-test cut5 variant with BLS on b and extlinux on a, booting b: after confirm, both name b.
- Needs hardware: no

### SL-12: FIRST-BOOT's manual recovery didn't say which slot is the old one, and put the Thor's real entry last (FIXED in the doc)
- Severity: low
- Location: docs/FIRST-BOOT.md:46-58
- Problem: "change `DEFAULT b` back to `DEFAULT a` (or the reverse)" leaves the user to guess which slot holds the
  working version. After alternating updates it can be either. The Thor's BLS entry, the one OpenABL boots (BR-01), was
  an afterthought. The text also said "on the third boot that never reaches the menu"; in fact two failed boots are
  allowed, and the third goes back without trying.
- Fix (applied): numbered steps.
  1. Read `banana_from=` in `banana-trial` (with no trial file, the slot `DEFAULT` doesn't name).
  2. extlinux `DEFAULT`.
  3. On the Thor, the BLS `linux`, `devicetree` and `options` lines, and `dtbs/`.
  4. Delete `banana-trial` and `fallback.conf`, and eject properly.

  The wording now says "after two boots that don't reach the menu, the third goes straight back".
- Verify: read docs/FIRST-BOOT.md "Updating later".
- Needs hardware: no

## Checked and fine

- **Counter.** Only boots that reach rcS:107 count (tries 0 to 1 to 2, rollback at 2). The running slot is never put
  on trial (`trial` becomes `set`). A trial naming the other slot is always ended at boot, with the entries made whole.
  A damaged file is removed; a damaged count starts again. The watcher counts loop passes, not wall-clock time, so a
  clock set by `hwclock -s` or NTP can't fire it early.
- **Rollback target.** Rollback only goes to `banana_from`, the slot that was running when the trial started, and only
  if it has an `Image`; otherwise the trial ends and the slot is kept. On a fresh card, b has no `Image` (genimage
  writes only `a/`), so trial and rollback to b are refused. SL-02 closes the half-written-slot hole.
- **Lock.** `flock` on tmpfs: no stale lock after a crash. Each holder releases the lock before calling the next
  (`slot boot` closes fd 7 before starting the watcher), so there is no deadlock. A holder that hangs costs others
  60 s, after which they go ahead without the lock.
- **Panel-tune.** Takes the same lock. Its `banana-panel-tune` writes the DTB to `.new`, runs `fsync`, then renames it
  in.
- **The 180 s restart against first-boot work.** `firstboot`, `fsck`, `data-layout` and the `/data` mount run before
  `slot boot`. zram, `tune` and panel-tune run in the background after it. The timeout restart is init's `reboot`
  (rcK, clean unmount), not `-f`.
- **`slot watch` across apply.** apply's `slot confirm` and switch's `slot trial` make `watch` exit on its next pass.
- **SYS-10 and SYS-11** in `update`: the checks run before anything is touched. The cancel trap covers the SUMS fetch
  (slot-test case 10).
- **`panic=10` and the rest.**
  - `panic=10` on both boards' entries, added once to old cards' APPEND and options lines.
  - The universal image's `FDTDIR` and its `${banana_board}` suffix survive `extlinux_for`, and `extlinux_ok` counts
    LABEL and APPEND lines.
  - BLS edits are sanitized (`tr -cd 'A-Za-z0-9._+~-'` on the version).

## Summary

| ID | Severity | Title | State |
|---|---|---|---|
| SL-02 | medium | apply cut after the kernel left a "whole" slot with the old device tree; no sync before rename | fixed, tested |
| SL-05 | medium | good update rolled back: shutdown within 10 s of the menu twice, or a menu slower than 180 s | fixed, tested |
| SL-06 | medium | the trial counts only after /data; a hang earlier in rcS is never rolled back | fixed, tested |
| SL-07 | medium | FAT rename-over is not atomic; stale `.new` cross-links; no `fsck.fat` on /boot | fixed, tested (defconfig lines open) |
| SL-01 | low | slot-test flake: `ui/tests/run.sh` or a parallel run empties its output dir | fixed |
| SL-03 | low | update's /boot writes ignored the boot lock; `fail` remounted /boot ro under others | fixed, tested |
| SL-04 | low | an over-long trial count killed `slot boot` before the watcher | fixed, tested |
| SL-08 | low | Thor `dtbs/` copies and version line dead per BR-01, and a fatal failure point | fixed, tested |
| SL-09 | low | rollback `reboot -f` may leave /data rw if busy; not logged | fixed, tested |
| SL-10 | low | pre-slot systems leave a stale `<slot>/VERSION`; a downgrade's trial lingers | fixed (running slot), tested |
| SL-11 | low | Thor: `default_slot` and `status` read extlinux, not the BLS entry OpenABL boots | fixed, tested |
| SL-12 | low | FIRST-BOOT recovery didn't say which slot is old; Thor BLS step last | fixed (doc) |

Files changed:
- `system/rootfs/usr/libexec/banana/slot` (SL-04);
- `system/rootfs/usr/libexec/banana/update` (SL-02, SL-03);
- `system/tests/slot-test.sh` (SL-01; new cases `cut6`, 9b `ord`, 9c `lk`; an `appcard` helper and a failing `cp`
  stub);
- `docs/FIRST-BOOT.md` (SL-12).

## Follow-up: SL-05 to SL-11 fixed

Files: `system/rootfs/usr/libexec/banana/slot` (new `boot-late`, `shutdown`; `boot` is the early half),
`system/rootfs/etc/init.d/rcS` (the card found, `fsck.fat`, `/boot` mounted and `slot boot` before udev; `slot
boot-late` after data-layout), `system/rootfs/etc/init.d/rcK` (`slot shutdown` first),
`system/rootfs/usr/libexec/banana/update` (SL-07's leftovers and final re-hash, SL-11's default check),
`buildroot/board/thor/post-image.sh` (comment only), `system/tests/slot-test.sh` (97 checks, was 61),
`ui/tests/update-apply.sh` (case 8 for SL-08, new case 9 for SL-11), `docs/FIRST-BOOT.md`, `16-banana-slot.md`.

| Run | Result |
|---|---|
| `sh system/tests/slot-test.sh` (dash), 5 runs in a row | all 97 passed every time |
| `SLOT_SH="bash --posix" sh system/tests/slot-test.sh` | all 97 passed |
| BusyBox 1.36.1 `sh`, with copies whose `mount`, `umount`, `cp`, `dd`, `pidof` are `bb_*` (`SLOT_SCRIPT`, `UPDATE_SCRIPT`; every stub has a `bb_` twin) | all 97 passed |
| the new checks against the pre-follow-up `slot` | 31 fail (`cancel`'s 4 only because the copy wasn't named `update`) |
| `bash ui/tests/update-apply.sh`, and `UPDATE_SH="bash --posix"` | all passed |

Decisions to know about:
- **"Not counted" is once per trial.** Not counting every clean shutdown before the menu would let a broken system
  whose user always powers off (bananad still answering the key) never go back. So the first such boot, or the first
  boot that reached the menu and then lost power, is spared (`banana_spared=1` in the file); later ones count. A bad
  update therefore goes back on the fourth power-on at worst instead of the third.
- **The rcK confirm** needs the menu line at most twice (a crash loop writes it over and over) and `pidof banana-ui`.
  A crash-looping menu at shutdown is counted again (the watcher's spare undone).
- **fsck.fat** runs on every boot where the image has it (it checks a clean FAT too; ~0.1 s for the 192 MB p1). In a
  cross-link, dosfstools' `-a` keeps the first file in directory order and truncates the second (from the source as
  remembered, not reproduced); `X` normally precedes the `X.new` written after it.
- **The U-Boot proposal** in 16 still works with the file format (it imports `banana_sum` and exports without it, and
  a file with no sum reads), but it writes `banana-trial` only; the backup is then older, which is harmless because
  `banana-trial` is read first when its own check passes.

## Not checked

- Anything on hardware: OpenABL's real behaviour, how long `lib.scan()` takes on a full card, and actual power-cut
  behaviour on the SD cards.
- The vfat rename internals were read from upstream source from memory, not reproduced with dm-log-writes.
- The U-Boot proposal in 16 (not applied) was only read, not built.
- `ui/tests/ota.sh` was not run (16 records an environmental `nodns` failure). `ui/tests/run.sh` was not run: it
  empties `ui/tests/out`, which other agents on this machine use.
- The UI side of `.rolled-back` (16 risk 10).
