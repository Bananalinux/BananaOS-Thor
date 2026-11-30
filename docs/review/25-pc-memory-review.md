# 25: review of the PC game memory mode (AREA PM)

Scope: `system/rootfs/usr/libexec/banana/pc-memory` (new), its hooks in `run-pc` and `pc-games`, the zram writeback in
`tune`, the `HW_PC_*` / `HW_ZRAM_WRITEBACK*` / `HW_ZRAM_BACKING_MB` keys in `etc/banana/hw/thor.conf`, and
`system/tests/{pc-memory,tune,pc-games}-test.sh`. Design notes: `docs/review/20-pc-memory.md` (read, not trusted).
Baseline: commit `ecaa493` and the earlier snapshots that carried the code.

This reviewer was allowed to fix clear, contained bugs. PM-01 to PM-08 are **fixed in the tree**, each with a test
that fails on the `ecaa493` code and passes now. PM-09 onwards were findings for the local agent; a follow-up pass
fixed PM-09 to PM-12, PM-14 and PM-15, each with a test that fails on the `4241b36` code (PM-14 is a doc line), and
wrote PM-13's exact check into doc 20 (it needs a Thor).

> Note: the shared tree's automatic "builders (work in progress): snapshot" commits have already picked up these edits
> (for example `d37036b`). This reviewer made no commit.

## What happens on each way a game ends (after the fixes)

| End | Sysctls / zram1 / KSM / services / guard |
|---|---|
| Normal exit | `run-pc` → `pc-memory off <rc>`: all restored. Services and zram1 are restored in the background |
| Quit game (SIGTERM to the group) | the trap runs `off 143`. It now also runs `pc-games umount` (PM-04) and is set **before** `on` (PM-08). The guard is in a session of its own, so only `off` stops it and its record has `exit 143` (PM-12, fixed) |
| Game crashes / OOM-killed | `run-pc` survives; same as a normal exit. `oom` comes from `/proc/vmstat oom_kill` |
| `run-pc` SIGKILLed | **before**: everything stayed on (swappiness 150, zram1, KSM run=1, SMB/SSH stopped, the guard looping forever) until the next PC game. **Now**: the guard sees its owner gone within one tick and runs `off` (PM-01) |
| Power loss mid-game | clean: `/run` is tmpfs. Boot resets the sysctls (tune sets swappiness 100), zram1 and KSM (run=0) do not exist, and rcS starts SMB/SSH from `settings.conf`, which `pc-memory` never writes on BananaOS. `pc.ext4` gets `e2fsck -p` at its next mount. The TSV is replaced with `mv` |

What was checked and found right: the RAM maths (8 GB: 7500 MB seen → 2048/1280 MB, shared 1792; 11.5 GB → 3328;
15 GB → 4352; never under 1024 MB); the port hex values (445 = `01BD`, 22 = `0016`, ESTABLISHED = `01`, tcp and tcp6);
USB debugging's own dropbear (`usb-debug.dropbear.pid`, `kill -0`) and any established port-22 session both keep SSH
running. `PR_SET_MEMORY_MERGE` = 67, and the Thor's kernel is 7.2, so the flag survives exec (≥ 6.7). The Python
process `exec`s the game, so nothing lingers, and its cost is one interpreter start. The PSI avg10 parsing handles
`0.05`, `25.05` and `100.00`. Warnings are rate-limited to one a minute. zram writeback is off by default: it needs
`zram_writeback = on` **and** the file, `tune recompress` writes back only when `backing_dev` is set, and
`writeback_limit` counts 4 KB pages (`MB*256`). The backing file is written in full by `dd`, so card-full cannot happen
later. No step touches the host when `BANANA_SYS` is set: `mkswap`, `swapon`, `swapoff` and `losetup` are all guarded,
and services, `/proc` and `/sys` go through the stand-ins. BusyBox: the image's busybox has `find -exec +`, fractional
`sleep`, `flock` and `timeout`. It lacks `swapon -p` (`FEATURE_SWAPON_PRI` off), but util-linux's
`BR2_PACKAGE_UTIL_LINUX_BINARIES=y` provides `swapon`, `swapoff`, `mkswap` and `losetup` on the Thor.

---

### PM-01: `run-pc` killed outright leaves the whole mode on, and the guard runs forever
- Severity: high (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:145, :176-184, :247
- Problem: `off` runs only from `run-pc`. If `run-pc` dies without it (SIGKILL, a crash of the shell, or a TERM to
  run-pc alone before the trap), swappiness stays at 150, zram1 stays as swap, KSM keeps scanning (run=1, 1000
  pages/200 ms), and SMB/SSH stay stopped until the next PC game. The guard loops every 2 s for ever. It sits in the
  `banana-game` cgroup and gets frozen and thawed with every later game. It can also overwrite `pc-memory.state` with
  `pressure` lines that belong to no game.
- Evidence: the new test, run against `ecaa493`, gives `got '150 1 1', want '100 0 1'` and `'share down share down
  ssh down ssh down'`. Running the old code left four `pc-memory-old guard Killed Game` processes alive on the host
  (see "Leftovers" below).
- Fix (done): `on` passes `$PPID` (run-pc) to the guard. Each tick, the guard checks `kill -0 $owner`. When the owner
  is gone, the guard writes its record and, if `guard.pid` is still its own (no new game's `on` has taken over), runs
  `off` itself and logs it. Limitation: this needs the guard, so it does not work with `HW_PC_GUARD=off` or without
  `/proc/pressure/memory`.
- Verify: `sh system/tests/pc-memory-test.sh`, section "every way a game can end" ("run-pc killed: ..."). On the Thor:
  start a game, `kill -9 $(pidof run-pc)` or the shell's pid, wait 3 s, then
  `cat /proc/sys/vm/swappiness /sys/kernel/mm/ksm/run; ls /sys/block | grep zram; tail -n 2 /data/banana/logs/pc-memory.log`.
- Needs hardware: no

### PM-02: Quit right after start: SSH (or file sharing) left stopped
- Severity: medium (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:233-234, :277-283
- Problem: `on` stops the services in a background job: `share down`, which takes about 2 s (`ksmbd.control`, a 2 s
  poll, `modprobe -r`), then `ssh down`. `off` starts them again in its own background job, with no ordering between
  the two. If the game ends within a few seconds (a crash at start, or Quit), `ssh up` sees dropbear still running and
  returns. Then `on`'s job kills dropbear, and SSH stays off until a reboot or the next game. `share` is serialised by
  `flock`, but its order is not guaranteed either.
- Evidence: with a stand-in `share down` that takes 4 s, the old code gives `got 'share up ', want 'share down share up '`.
- Fix (done): `on` writes the stopping job's pid to `$ST/stopping.pid`. `off`'s background job first waits for it, at
  most 15 s, then starts the services. The wait is in the background, so the menu does not wait for it.
- Verify: the test "a quick game: share's up after its down". On the Thor: SSH on and nobody connected, start a game
  and Quit within 2 s, then `pidof dropbear`.
- Needs hardware: no

### PM-03: a service the owner switched off in Settings during the game is switched on again
- Severity: medium (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:283
- Problem: holding Home opens the whole menu over the game, Settings included. If the owner turns SSH or file sharing
  off there, Settings runs `ssh down` (a no-op: it is already down) and writes `ssh = off`. Then `off` ran `ssh up`
  and exposed root SSH or the SMB share against the setting.
- Fix (done): `off` starts a service again unless `settings.conf` now says `<name> = off`. An unset key (a service
  started by hand) is still restarted.
- Verify: the test "a service switched off meanwhile stays off".
- Needs hardware: no

### PM-04: Quit game left `pc.ext4` mounted (and so `/data` busy at power-off)
- Severity: medium (fixed)
- Location: system/rootfs/usr/libexec/banana/run-pc:50
- Problem: the new TERM trap did `mem_off 143; exit 143` and skipped `"$L/pc-games" umount`, which the normal path
  runs. Before the trap, SIGTERM killed run-pc outright, so this was already the case; the new trap made it a one-line
  fix. After a Quit, the image's loop device stays bound to `/data/pc/pc.ext4`. A `wineserver` may also be left. At
  power-off, `rcK`'s `umount /data` fails, and `mount -o remount,ro` also fails while a loop device holds a file open
  for writing. The exFAT volume is left dirty.
- Fix (done): `trap 'mem_off 143; "$L/pc-games" umount; exit 143' TERM`.
- Verify: the run-pc test "Quit game ... off and the image let go of all the same" (`got '1 0'` on the old code).
- Needs hardware: no

### PM-05: `pc-memory.tsv`: a game name used as a grep pattern
- Severity: low (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:176
- Problem: `grep -v "^$name<TAB>"` treats the `.pc` file's base name as a regex. `Game [v2]` is a bracket expression,
  so the old line never matched and every run added another one. The menu's per-game record (doc 20, UI change 3)
  would then read a stale line. A name with an unmatched `[` makes grep fail, which wrote a file with only the new
  line, losing every other game's record. `.` and `*` can delete the wrong game's line.
- Fix (done): `awk -F '\t' -v n="$name" '$1 != n'`.
- Verify: the test "a name with brackets: one record, the last" (`got '2'` on the old code).
- Needs hardware: no

### PM-06: `pc-memory env`: a `DXVK_CONFIG` containing `'` breaks pc-games' `eval`
- Severity: low (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:89-90
- Problem: the earlier `DXVK_CONFIG` was pasted inside `'...'`. A value with a quote, for example from `HW_ENV`,
  another agent's `wine_env` or the caller's environment, gave wrong words to `export`. A lone `'` causes a syntax
  error in `eval`, which in dash and ash ends `pc-games run`: the game does not start.
- Fix (done): the old value is escaped (`'` → `'\''`) before it is quoted.
- Verify: the test "a DXVK_CONFIG with quotes in it evals as it was".
- Needs hardware: no

### PM-07: wined3d's `VideoMemorySize` marked written even when Wine failed
- Severity: low (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-games:327-332
- Problem: `.banana-vram` was written whatever `w reg add` returned. A failed first Wine start (prefix busy, Box64
  error) was never retried, so the game kept Wine's own detected video memory.
- Fix (done): the marker is written only when `reg add` succeeds. `reg delete` of a missing value counts as done.
- Verify: `sh system/tests/pc-games-test.sh` ("a failed registry write was marked done" fails on the old pc-games).
- Needs hardware: no

### PM-08: sysctls restored blindly; a game started before the end of the boot leaves swappiness at 60
- Severity: low (fixed)
- Location: system/rootfs/usr/libexec/banana/pc-memory:186-188, :272-274; run-pc:47-51
- Problem: `off` wrote back the value `on` had seen. rcS runs `tune zram`, which sets swappiness to 100, only after the
  menu is up. A PC game started in that window saved the kernel's 60, and `off` restored 60 after `tune` had set 100.
  Any other change made during the game (a Settings action, the owner by hand) was also overwritten. Separately, the
  trap in run-pc was set only after `pc-memory on`. A Quit during `on` (compaction, hot_add, mkswap) killed both
  without an `off`.
- Fix (done): `$ST/sysctl` now holds `file game-value old-value`. `off` restores a value only while the game's value is
  still there. The run-pc trap is set before `on`.
- Verify: the test "a sysctl changed during the game is left as it was changed".
- Needs hardware: no

### PM-09: zram writeback's loop device keeps `/data` busy at power-off
- **FIXED**: `tune zram-off` (rcK, before `sync`: recompression loop stopped, `timeout 30 swapoff`, reset, `losetup -d`;
  rcK also runs `pc-games umount`); at boot `tune zram` removes a half-made `.img.new`, refuses a file under 1 MB and
  detaches a stale loop over the file. Tests: tune-test "tune zram-off ..." (7 checks).
- Severity: medium (opt-in feature)
- Location: system/rootfs/usr/libexec/banana/tune:73-85 (backing); system/rootfs/etc/init.d/rcK:56-57
- Problem: with `zram_writeback = on`, `/dev/loopN` holds `/data/pc/zram-backing.img` open for writing for the whole
  uptime, and zram0 holds the loop device. `rcK` does `umount /data || mount -o remount,ro /data`. Both fail (EBUSY:
  an open writable file), so every shutdown leaves the card's exFAT mounted read-write with its dirty flag set. The
  next mount warns "Volume was not properly unmounted". `sync` has run, so this is not data loss, but every power-off
  is unclean. (PM-04 fixed the same problem for `pc.ext4` after Quit.)
- Fix: in `rcK`, just before the first `sync`, add:
  ```sh
  # zram's overflow file and a PC game's image on the card: let go of, or /data can't be unmounted
  /usr/libexec/banana/pc-games umount 2>/dev/null
  if grep -q '^/dev/loop' /sys/block/zram0/backing_dev 2>/dev/null; then
      timeout 30 swapoff /dev/zram0 2>/dev/null && echo 1 > /sys/block/zram0/reset 2>/dev/null
  fi
  losetup -D 2>/dev/null
  ```
  This is bounded: swapoff is interrupted cleanly by `timeout`'s SIGTERM (`try_to_unuse` checks
  `signal_pending`), and the remount fallback is no worse than now.
- Verify: on the Thor with writeback on, `poweroff`, then at the next boot `dmesg | grep -i 'exfat.*not properly'`
  should print nothing.
- Needs hardware: yes

### PM-10: a game's own `dxvk.conf` memory keys are silently overridden by `mem = auto`
- **FIXED**: `pc-games run` passes the dxvk.conf DXVK will read (`DXVK_CONFIG_FILE` from the `.pc`'s env or the
  environment, else the exe's folder) to `pc-memory env`, which leaves out each key the file sets (only those; the
  other caps stay) and logs them. Precedence written in doc 20 §1. Tests: pc-games-test (3 checks).
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/pc-games:315; pc-memory:81-90
- Problem: DXVK reads `dxvk.conf` (`DXVK_CONFIG_FILE`, or `dxvk.conf` in the working directory, which `pc-games` sets
  to the game's folder) first, then `DXVK_CONFIG`, and the later value wins. An owner who set
  `dxgi.maxDeviceMemory = 4096` in the game's `dxvk.conf` (a common fix for games that refuse to start under 4 GB of
  VRAM) now gets 2048 with no hint why. Doc 20's claim that a `dxvk.conf` "combines with it untouched" holds only for
  keys other than these three.
- Fix: in `pc-games run`, compute `path`/`dir` before the `env` eval, and skip the cap when the user's file sets a
  memory key:
  ```sh
  usercap=$(grep -sE '^[[:space:]]*(dxgi\.maxDeviceMemory|dxgi\.maxSharedMemory|d3d9\.maxAvailableMemory)[[:space:]]*=' \
      "${DXVK_CONFIG_FILE:-$dir/dxvk.conf}" | head -n 1)
  [ -n "$usercap" ] && { say "the game's dxvk.conf sets its video memory: mem = off"; mem=off; }
  ```
  Then `eval "$("$PCMEM" env "${mem:-auto}")"` as now. Add a pc-games test with a `dxvk.conf` beside `big.exe`.
- Verify: `sh system/tests/pc-games-test.sh`
- Needs hardware: no

### PM-11: swapoff of the game's zram is unbounded and never retried
- **FIXED**: `off`'s background runs `pc-memory zram-drop`: swapoff only when `MemAvailable` > the device's
  `orig_data_size` + 10% of RAM (no OOM), `timeout 60`; a device left is `zram-left.<n>`, retried every 120 s (5 times)
  while no game runs; `on` adds no new zram while one is left. Tests: pc-memory-test "PM-11" (8 checks).
- Severity: low
- Location: system/rootfs/usr/libexec/banana/pc-memory:286
- Problem: `swapoff /dev/zram$n || exit 0`. After a game, zram1 normally holds only other processes' pages, so it is
  quick. But if the next game is already filling memory, `try_to_unuse` can run a long time, and it can call the OOM
  killer on the new game. If it fails (ENOMEM), the device stays as unrecorded swap. Every such failure leaves another
  zram device of 25% of the RAM, and its 12% `mem_limit`, until reboot.
- Fix: `timeout 120 swapoff "/dev/zram$n"` (busybox `timeout` is in the fragment). On failure, append `$n` to
  `$ST/zram-left`. At the start of `on`, retry and remove those devices, and do not `hot_add` a new device while one is
  left: reuse it, or skip zram1 for that game.
- Verify: on the Thor, two heavy games back to back; `cat /proc/swaps` after each should show only zram0 once the
  menu is back.
- Needs hardware: yes (real swapoff)

### PM-12: the guard is in run-pc's process group: Quit ends it early and its record has no exit status
- **FIXED**: the guard starts under `setsid`, writes its own pid, and exits at once if `off` already ran; `off` waits up
  to 1 s for the pid. Test: the real pc-memory under run-pc, SIGTERM to the group, record ends `exit 143`. (The old
  run-pc Quit test's `kill -TERM -- -pgid` failed under dash, so it signalled run-pc alone; fixed to `kill -TERM -pgid`.)
- Severity: low
- Location: system/rootfs/usr/libexec/banana/pc-memory:247; ui/src/main.cpp:3369 (`kill(-pid, SIGTERM)`)
- Problem: the guard is a background job of a non-interactive shell, so it shares run-pc's process group. The menu's
  Quit (and rcK) send SIGTERM to the group. The guard writes its record at once, before `off` has written `$ST/rc`.
  The log says `exit ?`, and the last seconds of the game (often the peak, during teardown) are not sampled. The
  verdict is still right, because `oom` comes from vmstat.
- Fix: start the guard in its own session and have it record its own pid. In `on`:
  `setsid "$0" guard "$name" "$PPID" </dev/null >/dev/null 2>&1 &`, and as the first line of `guard()`:
  `echo $$ > "$ST/guard.pid"`. Remove `echo $! > "$ST/guard.pid"`. Before killing, `off` should wait up to 1 s for
  `guard.pid` to appear, for a game that ends at once. It is not done here because `setsid` forks when its caller
  leads a group, and the pid handling has to change with it.
- Verify: Quit a game, then `grep 'exit 143' /data/banana/logs/pc-memory.log`.
- Needs hardware: no (host test: SIGTERM to the group, as the existing run-pc test does, with the real pc-memory)

### PM-13: zram writeback and recompression on kernel 7.2: unverified interplay
- **OPEN (needs a Thor)**: the exact check (both keyword forms, then recompress-then-writeback with `bd_stat` before and
  after, and what to change if it writes nothing) is in doc 20's test plan.
- Severity: low (needs a measurement)
- Location: system/rootfs/usr/libexec/banana/tune:54-66
- Problem: each pass first runs `recompress type=idle` (which also takes huge pages: zstd may compress a page LZ4
  could not, and the page is then no longer `huge`), then `writeback huge_idle`. Whether recompression clears
  `ZRAM_IDLE`, and whether the bare `huge_idle` keyword is still accepted next to the newer `type=` form in 7.2, was
  not checked against the 7.2 source here. Possible results: writeback never writes anything, or `put` fails silently
  (its error is discarded).
- Fix: check on the Thor. If `bd_stat`'s second field stays 0 after an hour with huge idle pages, swap the order
  (`writeback` before `recompress`) or use `type=huge_idle`.
- Verify: `cat /sys/block/zram0/mm_stat /sys/block/zram0/bd_stat` before and after `tune recompress` with writeback on.
- Needs hardware: yes

### PM-14: SSH stopped during a game also blocks new sessions; the doc's test plan relies on SSH
- **FIXED** (doc): doc 20's "What to record" now says to open the session (or start the loop under nohup) before the
  game, or set `HW_PC_STOP=share` for test runs.
- Severity: low (doc)
- Location: pc-memory:214-219; docs/review/20-pc-memory.md "What to record"
- Problem: the check happens once, at the start. A session opened before the game survives. After that, port 22 is
  closed for the whole game. The test plan's "every 5 s over SSH" loop must start before the game, or the measurement
  session cannot connect.
- Fix: a line in doc 20's test plan ("open the SSH session before starting the game, or set `HW_PC_STOP=share` for
  measuring").
- Needs hardware: no

### PM-15 (latent): `HW_PC_STOP` on a systemd profile would persist the stop
- **FIXED**: `on` clears `HW_PC_STOP` when `HW_SERVICES=systemd`. Test: "a systemd profile: no service stopped".
- Severity: low (latent: no such profile today)
- Location: pc-memory:213-221; share:20-27 and ssh:9-19 (systemd branches)
- Problem: on ROCKNIX, `share down` and `ssh down` write `samba.enabled 0` and `ssh.enabled 0`, which are persistent.
  Detection (`ksmbd.mountd`, `dropbear.pid`) never matches there today, so nothing happens. But a future ROCKNIX
  profile that sets `HW_PC_STOP` would switch the owner's sharing off permanently after a power loss mid-game.
- Fix: in `on`, `[ "$HW_SERVICES" = systemd ] && HW_PC_STOP=` (with a comment).
- Needs hardware: no

## Tests run

All from the repo root, host Linux 6.18, `/bin/sh` = dash:

| Test | dash (`sh`) | `busybox sh` driver | bash |
|---|---|---|---|
| pc-memory-test.sh (`TEST_SH=` default busybox ash, `dash`, `bash`, `busybox ash`) | 56 passed | 56 passed | 56 passed |
| tune-test.sh | 37 passed | 37 passed | - |
| pc-games-test.sh | all passed | fails (see below) | - |
| steam-test.sh | all passed | fails (see below) | - |
| launchers-test.sh | 88 passed | 88 passed | - |
| run-wayland-test.sh | all passed | all passed | - |
| usb-debug-test.sh | all passed | all passed | - |
| post-build-test.sh | all passed | fails (see below) | - |

The `busybox sh` failures of pc-games, steam and post-build come from the test harness, not from this area. Ubuntu's
busybox prefers its own applets, so the harness's `xz` (no compression), and the `sed`/`sha256sum` the harness relies
on, are BusyBox's. Setup then fails before the memory checks, and the rest cascades. `pc-games set ... mem tight` run
directly under `busybox ash` works. pc-memory itself runs under busybox ash in its test by default.

The new checks (pc-memory: 10, pc-games: 1) were also run against the `ecaa493` scripts: 10 pc-memory checks and the
pc-games check fail there, and all pass now.

Follow-up pass (PM-09 to PM-15), host Linux 6.18, `/bin/sh` = dash: pc-memory-test 67 passed (with `TEST_SH` dash,
busybox ash and bash, and under a `busybox sh` driver); tune-test 47 passed (scripts under busybox ash, and under dash);
pc-games-test all passed (also with `pc-games` itself under busybox ash). The new checks fail against `4241b36`'s
pc-memory (8), tune (7) and pc-games (3).

## Leftovers on the shared host

Each run of the new orphan test against the **old** code (from the scratchpad copy) left one guard loop of the old
script running, six in all. They demonstrate PM-01. Killing them was refused by the session's permission classifier:
`pgrep -af 'pm/pc-memory-old guard'` (pids 3334, 9891, 11244, 14811, 19091, 28326). They only read files under a deleted
temporary directory and sleep. Whoever owns the host can `kill` them.

## Summary

| ID | Severity | Title | State |
|---|---|---|---|
| PM-01 | high | run-pc killed: mode stays on, guard loops forever | fixed + test |
| PM-02 | medium | quick Quit: SSH/sharing left stopped (down after up) | fixed + test |
| PM-03 | medium | service switched off in Settings during the game restarted | fixed + test |
| PM-04 | medium | Quit left pc.ext4 mounted (`/data` busy at power-off) | fixed + test |
| PM-05 | low | game name used as grep pattern in pc-memory.tsv | fixed + test |
| PM-06 | low | `'` in DXVK_CONFIG breaks pc-games' eval | fixed + test |
| PM-07 | low | wined3d registry marker written on failure | fixed + test |
| PM-08 | low | sysctls restored blindly; trap set after `on` | fixed + test |
| PM-09 | medium | writeback loop device keeps /data busy at power-off | FIXED + test (tune zram-off in rcK; stale file at boot) |
| PM-10 | medium | game's own dxvk.conf memory keys overridden | FIXED + test (its keys left out; precedence in doc 20) |
| PM-11 | low | zram1 swapoff unbounded, failure leaks a device | FIXED + test (RAM check, timeout 60, retried) |
| PM-12 | low | guard in run-pc's group: Quit ends it early, no exit status | FIXED + test (setsid guard) |
| PM-13 | low | writeback vs recompress on 7.2 unverified | open: needs Thor (check in doc 20) |
| PM-14 | low | SSH closed for new sessions during a game (test plan) | FIXED (doc 20 note) |
| PM-15 | low | HW_PC_STOP on systemd would persist the stop | FIXED + test |

Files changed by this review: `system/rootfs/usr/libexec/banana/pc-memory`, `.../run-pc`, `.../pc-games`,
`system/tests/pc-memory-test.sh`, `system/tests/pc-games-test.sh`.

## Not checked

- Anything on a real Thor: swapon/swapoff of zram1, `losetup` plus `LOOP_SET_DIRECT_IO` on exFAT, ksmd's merging of
  Wine, PSI values in play, and whether Mesa 26.2.6 honours `heap_memory_percent` from the environment.
- The DXVK, Mesa and Box64 source claims in doc 20 (option names and units), taken as written.
- Kernel 7.2's zram writeback and recompress flag handling (PM-13).
- The menu side: `pc-memory.state` consumption and the PC sheet rows are proposed in doc 20 and do not exist yet.
- ROCKNIX's frontend packaging of `pc-memory`, and `rocknix/tests`.
- The `busybox sh` harness failures in pc-games, steam and post-build tests (outside this area).
