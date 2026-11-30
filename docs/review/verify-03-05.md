# Verification of reviews 03 (LIB) and 05 (SYS)

This is an adversarial check of `docs/review/03-ui-library-network.md` and `docs/review/05-system-scripts.md`
against the code at `2a2832d`. For each finding, the cited code was re-read, its callers and the build configuration
were checked, and the proposed fix was examined. Where it was cheap, the finding and the fix were reproduced on the
host: every patch was applied to a scratch copy only, never to the tree.

What was run on the host:

- **Build dependencies.** Installed the packages from `.github/workflows/ci.yml` (libcurl4-openssl-dev, libssh2-1-dev,
  libssl-dev and the others). The libsmb2 tarball download from codeload returned 403, so libsmb2 was built from a git
  clone of tag `libsmb2-6.2` (commit d67e213), the version `buildroot/package/libsmb2` pins. It was built with CI's
  cmake flags. `make -C ui banana-bshare banana-fetch banana-sync` then built.
- **`ui/tests/bshare-test.sh`.** All pass, on the original code and with the LIB-01 fix.
- **`ui/tests/fetch-test.sh`.** 91 passed, 0 failed, on the original code and with the LIB-03, LIB-08 and LIB-12 fixes
  applied together. (Before 7zz was on PATH, 55 passed and the 7z/RAR checks were skipped.) The Samba/SFTP container
  servers (`fetch-servers.sh`) were not run: this host has no docker daemon.
- **`ui/tests/run.sh`.** Exit 1, with 15 FAIL lines. None of them is in LIB's area or caused by a LIB finding: a stale
  `systems.history`, the thor-saver, the setup-flow and recorder checks, `ota: nodns`, and two `sync: a bare address`
  checks that fail because this sandbox has no `ip` or `unshare` network namespace. `pokemon-test` reports
  1140 checks, 0 failed.
- **`ui/tests/update-apply.sh`.** Run under dash against a scratch copy of `update` that carries the corrected SYS-01
  (update half), SYS-04 and SYS-10 fixes, plus new cases for each. All pass.

---

## LIB-01: CONFIRMED (high)

Reproduced against the real `ui/banana-bshare serve`, not an extracted copy. One raw POST to
`/api/localsend/v2/register` with `Content-Length: -1` kills the server, and so does one with chunk size `-1`:
`terminate called after throwing an instance of 'std::length_error'`, exit 134. With the proposed `readBody` diff,
both requests get an answer, the server stays up and `/info` still answers. `bshare-test.sh` still passes.

Two corrections to the report:

- `serveOne` is at bshare.cpp:734, not :836.
- `/register` answers **200** even after the fix: `bodyText` returns "" and the handler answers anyway. The new test
  should check that the server is still alive and answers `/info` afterwards, not that it gets a 400.

Notes for the `try/catch` in `serveOne`: an exception inside `upload()` leaks its `FILE*`. That is acceptable, but
put the catch around the dispatch only, so that `close(fd)` still runs.

## LIB-02: DOWNGRADE (low). The UAF and the 30 s stall do not happen with libsmb2 6.2; the keepalive is a no-op

`smb2_echo` in libsmb2 6.2 (`lib/sync.c:857`) starts with an inverted check:
`if (SMB2_VALID_SOCKET(smb2->fd)) { smb2_set_error(smb2, "Not Connected to Server"); return -ENOMEM; }`.
On a connected context it therefore returns at once and sends nothing. A host test against the built library
confirmed it: `smb2_echo rc=-12 err='Not Connected to Server' after 0s`. Its failure path also does not free
`cb_data`: it marks it CANCELLED and `echo_cb` frees it later, so there is no use-after-free either.

The real effect is that `keepalive()` keeps nothing alive. That is harmless, because `Session::listing()`
(fetch/main.cpp:230) reconnects on a transient error.

The proposed fix (`smb2_echo_async` through `call()`) is correct code, but it adds the stall the report complains
about: `wait()` can block for up to 35 s when Wi-Fi is silently gone. Simplest choice: delete the SMB `keepalive()`
override (the `Backend` default is a no-op). Or keep the async version and accept the stall. Either way, priority is
low.

## LIB-03: CONFIRMED (medium)

`extractArchive` → `moveInto` → `runner.cpp unpacked()`: `record("unpacked")`, then `unlink` of every volume. The
only `sync()` comes when the runner's queue is empty. The proposed `syncfs` after `moveInto` is right and passes
fetch-test. Both callers (runner.cpp:379, main.cpp:515 `unpack`) are fine with it.

Small correction: capture `errno` before `close()`, so that the error message is not clobbered:

```cpp
else
{
    int dfd = open(dst.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    int e = dfd < 0 || syncfs(dfd) != 0 ? errno : 0;
    if (dfd >= 0) close(dfd);
    if (e) r = localError(e, "Writing " + dst + " to the card");
    else if (o.progress) o.progress(1);
}
```

A cheaper alternative: call `syncfs` only in `runner.cpp unpacked()`, before `record` and only when
`j.deleteArchive` is set. That is the one case where data can be lost for good.

## LIB-04: CONFIRMED (medium; the fix is safe)

Nothing in the Thor tree provides `/serial-number`. No DTS under `board/thor/dts` sets it, and OpenABL is not known
to. `CONFIG_QCOM_SOCINFO=y` is in `board/thor/linux-rocknix.config`, and the ROCKNIX patch 0501 already uses socinfo's
`serial_number`, so `/sys/devices/soc0/serial_number` will exist. The fallback only runs when the DT read is empty, so
the RG DS (U-Boot fills the node) is unchanged. `BANANA_FETCH_TEST_SERIAL` overrides `from`, so the tests skip the
fallback.

Fine as proposed. Optionally glob `/sys/bus/soc/devices/soc*/serial_number` instead of hard-coding `soc0`. No Thor
user has sealed passwords yet (bring-up), so the "asked again" side effect does not matter.

## LIB-05: CONFIRMED-WITH-CORRECTED-FIX (medium)

Confirmed from sync.cpp:1338-1446. A skipped game's files are in neither `want` nor `keep`, so they land in `gone`
and are unlinked. The proposal has two problems:

- **The PSX box path is wrong.** For a multi-disc set the entry is `fsName + ".m3u"`, so the cover stem is `fsName`
  itself. `stemOf(fsName)` truncates names with a dot ("Dr. Mario").
- **The Romhost `held.insert(sys.folder + "/")` is too coarse.** It disables every removal in that system for as
  long as one bad game exists.

Corrected:

```cpp
// Romhost (sync.cpp ~821): collect every safe path of the game; mark them held when the game is skipped
std::vector<std::string> paths;
... for each file f: { std::string p = f->str("path"); if (safeRel(p)) paths.push_back(p); ... }
if (ok) sys.games.push_back(game); else { m.skipped++; for (auto& p : paths) m.held.insert(p); }

// RomM: at :1028 and :1066 (not :1073: a multi-file cartridge game was never synced, so there is nothing to keep)
auto hold = [&](const std::string& entry) {
    m.held.insert(folder + "/" + entry);
    std::string st = stemOf(entry);
    m.held.insert(folder + "/media/box/" + st + ".png"); m.held.insert(folder + "/media/box/" + st + ".jpg");
    if (folder == "gameandwatch") m.held.insert("gameandwatch/artwork/" + st + ".zip");
};
// :1028  if (... missing_from_fs) { m.skipped++; if (safeRel(folder + "/" + fsName)) hold(fsName); continue; }
// :1066  if (discs.empty()) { m.skipped++; hold(fsName + ".m3u"); m.held.insert("psx/.discs/" + fsName + "/"); continue; }
```

Keep the proposed `isHeld` filter in the `gone` loop and the `!m.skipped` etag condition (sync.cpp:1592). With that
condition, a library with a permanently skipped game re-fetches the full manifest on every sync. That costs one
request, which is acceptable.

## LIB-06: DOWNGRADE (low, performance, unmeasured)

The "6-8 stats per game" figure is overstated:

- `exists("")` on the empty `video`, `cart` and `boxback` fields (the common case) costs nothing.
- The second `exists` of thumb and image hits the dentry cache.
- In practice it is about 2 real lookups per scraped game, next to the `listRoms` readdir that the scan does anyway.

The rescan does run in the main loop under `uiLock` (main.cpp:4326), but only on HOME and after a debounce.
`MediaIndex::has()` is a valid optimisation. Caveats:

- It matches without regard to case, so on an ext4 second card a gamelist path with the wrong case would count as
  present but fail to open.
- Keep the `exists()` fallback for paths containing `/../`.

Measure first (`logf` around `lib.scan()` with a 5,000-game fixture) before taking it on.

## LIB-07: CONFIRMED-WITH-CORRECTED-FIX (low)

Confirmed: a failed read is treated like a missing key. The proposed `link()`/`rename` creation does not work on
`/data`, which is exFAT: there is no `link()` (EPERM), and `rename` overwrites, so it is not exclusive. The
regeneration of a *damaged* key is also intentional (the comment says so). Keep that, but never destroy a key that
merely could not be read:

```cpp
int fd = ::open(keyPath.c_str(), O_RDONLY | O_CLOEXEC);
if (fd >= 0)
{
    ssize_t n = read(fd, file, sizeof file); char x; ssize_t more = n == 32 ? read(fd, &x, 1) : 0;
    close(fd);
    if (n < 0 || more < 0) return false;			// there but unreadable (EIO): left alone
    have = n == 32 && more == 0;
    if (!have) rename(keyPath.c_str(), (keyPath + ".bad").c_str());	// damaged: kept aside, a new one made
}
else if (errno != ENOENT) return false;
if (!have)
{
    if (RAND_bytes(file, sizeof file) != 1) return false;
    int w = ::open(keyPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (w < 0) return errno == EEXIST ? open(keyPath, serial) : false;	// another process made it first: use that one
    bool ok = write(w, file, sizeof file) == (ssize_t)sizeof file && fsync(w) == 0;
    if (close(w) != 0) ok = false;
    if (!ok) { unlink(keyPath.c_str()); return false; }
}
```

This also changes what the report's Verify step expects. A 31-byte key is now kept aside as `nas.key.bad` and
replaced, so `put` succeeds. The report's "could not seal" applies only to an unreadable key.

## LIB-08: CONFIRMED (low)

Reproduced with `banana-fetch unpack`: a zip whose central directory declares 1 KB for an 8 MB member. The original
code inflates all 8 MB into the temp folder before failing. With the fix it stops at the declared size. The error is
the same ("is damaged in the archive"), and fetch-test passes (91/91). The `method == 0` check
(`e.csize != e.size`) is correct. `zip.cpp`'s readers are unaffected, because an early `sink` false still returns
true.

## LIB-09: CONFIRMED (low)

pokemon.cpp:682 checks `ip` for `ns + 1` bytes, while the loop runs to `max(ns, 413)` and reads `rom[ip + i]`. The
`ic` reads are safe (`romPtr` checks each one). The fix is correct. `pokemon-test` passes (1140 checks) on the
current code.

## LIB-10: CONFIRMED (low)

sync.cpp:1090 builds an absolute cover URL, and :1497 sends `b.auth()` (Bearer) with every file. `c` is the `Conf&`
in scope in `syncRoms`, and the paired server has no trailing slash (sync.cpp:1602), so the prefix test is correct.

One regression risk: a RomM whose configured base URL differs from the paired address (a hostname versus an IP)
would now fetch its own covers without the token. If those covers need auth, the fetch fails and counts as a sync
error. If that matters, treat a cover failure as a warning, not an error.

## LIB-11: CONFIRMED-WITH-CORRECTED-FIX (low)

As written, `ok = fflush(out) == 0 && fsync(...) == 0 && fclose(out) == 0` short-circuits and leaks the `FILE*` when
`fflush` or `fsync` fails. Also, neither the new rename-failure branch nor the existing failure branch ends the
session when it was the last file: it then lingers until the 60 s timeout.

```cpp
bool flushed = fflush(out) == 0 && fsync(fileno(out)) == 0;
bool ok = fclose(out) == 0 && flushed && n >= 0 && (size < 0 || n == size);
...
std::string final = freeName(dest);
if (rename(tmp.c_str(), final.c_str()) != 0)
{
    unlink(tmp.c_str());
    session->failed++; session->got -= std::max(0LL, n);
    answer(r.fd, 500, "{\"message\":\"Can't write on the card\"}");
    if (session->done + session->failed >= (int)session->files.size()) endSession("partly");
    return;
}
```

Add the same `endSession` check to the existing failure branch. For the test: the suite runs as root, so a read-only
`received/` folder does not stop the write. Use a destination whose parent is a regular file instead.

## LIB-12: CONFIRMED-WITH-CORRECTED-FIX (low)

transfer.cpp:107 drops a stale `.part` only when `it.size >= 0`. Change that line to `if (it.size < 0 || have >
it.size)`: tested, fetch-test 91/91.

Drop the report's "do the same in `attempt()` for the first try". `download()` already deletes the part before the
retry loop, and anything in `attempt()` would break resuming within one call. Trade-off: an unknown-size download
stopped across a reboot now starts over.

## LIB-13: CONFIRMED (low)

ra_browse.cpp:162 uses `BadgeName` from the API unchecked in a path. The fix is fine; RA badge names are digits.

## LIB-14: CONFIRMED-WITH-CORRECTED-FIX (low)

On the Thor, `/etc/banana/board` is `thor` (rgds/post-build.sh with `POST_SCRIPT_ARGS="thor"`):

- bshare.cpp gives "RG DS Plus".
- settings_bshare.cpp gives "RG DS". The two pages disagree.
- `deviceName()` falls back to the hostname, because the DT model is "AYN Thor".

Correction: `bshare-test.sh` checks that the alias is "RG DS Plus" with no board file on the host. The shared helper
must keep `""` → "RG DS Plus", or the test must change. Map `thor` → "AYN Thor", `rgds` → "RG DS", anything else →
"RG DS Plus".

For the icon size, `romIconCover` takes the first DSI connector, which on the Thor is the bottom panel's 1080
(portrait) width. The renderer's top-screen size is the right source. This is cosmetic only.

---

## SYS-01: CONFIRMED-WITH-CORRECTED-FIX (high)

Nothing in the tree counts boots or falls back:

- `grep -rni "bootcount|trial|fallback|altboot"` over `buildroot/board/{thor,rgds}` and `docs/THOR-*.md` finds nothing
  relevant.
- Both boards have `TIMEOUT 0`.
- The RG DS's U-Boot fragment has no `CONFIG_BOOTCOUNT_LIMIT`.
- OpenABL's README and THOR-PORT M0 mention no one-shot entry.
- The Thor kernel has `CONFIG_PANIC_TIMEOUT=0` (it hangs on a panic); the RG DS has 1.

Problems in the proposed fix:

1. **A corrupt counter aborts rcS.** `$((tn + 1))` on a non-numeric `tn` is an arithmetic error that aborts
   rcS under ash.
2. **`reboot -f` leaves `/data` dirty.** It runs with exFAT `/data` mounted read-write.
3. **There is no "ready" marker to hook.** None exists; banana-ui only appends `banana-ui: the menu` to
   `/run/banana/boot-times`, at main.cpp:2816.
4. **`switch` to the running slot would record a self-trial.**

inittab runs rcS as `sysinit` before the menu, so the snippet runs in time. Corrected version, tested on the host
(`update-apply.sh` plus the snippet run three times under dash):

```sh
# update, at the end of set_default(), before boot_ro: a slot other than the running one is on trial
    if [ "$1" = "$SLOT" ]; then rm -f /boot/banana-trial; else echo "$1 $SLOT 0" > /boot/banana-trial; fi
```

```sh
# rcS, right after "mount -t vfat -o ro,noatime ${DISK}p1 /boot" (line 104)
if [ -f /boot/banana-trial ] && read -r tt tf tn < /boot/banana-trial && [ "$tt" = "$SLOT" ]; then
    case $tn in ''|*[!0-9]*) tn=0 ;; esac
    case $tf in a|b) [ "$tf" != "$tt" ] || tf= ;; *) tf= ;; esac
    tn=$((tn + 1))
    if [ "$tn" -ge 3 ] && [ -n "$tf" ] && [ -f /boot/$tf/Image ]; then
        mkdir -p /data/banana/logs
        echo "$(date '+%F %T') slot $tt didn't reach the menu in $((tn - 1)) boots: back to $tf" >> /data/banana/logs/updates.log
        /usr/libexec/banana/update switch "$tf" >/dev/null 2>&1
        mount -o remount,rw /boot && rm -f /boot/banana-trial; mount -o remount,ro /boot
        sync; umount /data 2>/dev/null || mount -o remount,ro /data
        reboot -f
    fi
    mount -o remount,rw /boot && echo "$tt $tf $tn" > /boot/banana-trial; sync; mount -o remount,ro /boot
    # the trial ends once the menu is up (banana-ui's boot mark)
    ( i=0; while [ $i -lt 300 ] && ! grep -q 'banana-ui: the menu' /run/banana/boot-times 2>/dev/null; do sleep 1; i=$((i + 1)); done
      grep -q 'banana-ui: the menu' /run/banana/boot-times 2>/dev/null &&
          { mount -o remount,rw /boot && rm -f /boot/banana-trial; mount -o remount,ro /boot; } ) &
fi
```

This covers only "the kernel boots, the menu doesn't". A panic or a hang before rcS still needs the bootloader.
Add `panic=10` to the APPEND lines in both `board/thor/extlinux.conf.in` and the `options` line in
`board/thor/banana.conf.in`, so that a Thor panic at least reboots. The first update carrying this code is itself
unprotected, because the old `update` writes no trial.

## SYS-02: DOWNGRADE (medium). The proposed fix will lock the bring-up agent out; defer it to the release build

The facts are right. But USB debugging on every Thor image is the documented intent for the bring-up build
(docs/THOR-OS.md:176-190, thor.conf:79-82).

The proposed opt-in makes the gadget come up only with `usb_debug = on` in `/data/banana/settings.conf`. That breaks
two things:

- **A fresh card.** `/data` does not exist until firstboot formats it (data-layout:14 then copies
  `/etc/banana/settings.conf`), so the line cannot be put there before the first boot.
- **An existing card after an OTA.** Its settings.conf has no `usb_debug` line, so USB debugging silently turns off.
  The local agent working on the Thor over USB would lose its shell after the update.

Corrected plan: leave it as is until bring-up ends. Then either remove `HW_USB_DEBUG=yes` from thor.conf for release
builds (a post-build step keyed on a release flag), or make it opt-in *and* ship `usb_debug = on` in the image's
`etc/banana/settings.conf` for bring-up builds. Before such an update, the agent must add `usb_debug = on` to its own
card. `system/tests/usb-debug-test.sh` must change together with the script.

## SYS-03: CONFIRMED (medium)

`run-pc` has no trap, and banana-ui sends `kill(-pid, SIGTERM)` (main.cpp:3369). run-wayland traps TERM and waits.
The program runs in its own session under banana-wl. `pc-games run` (plain sh, no trap) dies without
`wineserver -k`. rcK unmounts only `/data`.

The `wl()` change copies the pattern from `run-ppsspp:40-46` and is correct. With it, line 51 (`pc-games umount`,
which also runs `wineserver -k`) runs after a Quit. In rcK, do the `pc-games umount` (it kills wineserver) *before*
any `umount -l`: a lazy unmount of the loop mount does not free `/data` while wine still holds the image open. Only
the Thor ships `run-pc`; the RG DS is not affected.

## SYS-04: CONFIRMED-WITH-CORRECTED-FIX (medium; real only if OpenABL reads `/dtbs`, which M0 settles)

`dtbs/qcom/<dtb>` is written by post-image.sh:19 and never touched by `update`. THOR-PORT M0 step 2 leaves open
whether OpenABL uses it. Problems in the proposed fix:

- **A slot without VERSION shows the wrong version.** `version $(cat /boot/$1/VERSION || echo "$1")` would show
  "version a" for the first-installed slot, which has no VERSION file on /boot.
- **`set_default` does not keep the copy in step.** Doing the copy only in apply leaves Previous version booting the
  new DT.

Corrected (both tested with new update-apply.sh cases: the copy follows apply and `switch a`, and the version line
stays as it was when the slot has no VERSION):

```sh
# set_default, replacing the BLS block's last line
            grep -q "root=PARTLABEL=banana-root-$1" $L.new || { rm -f $L.new; fail "can't write $L"; }
        V=$(cat /boot/$1/VERSION 2>/dev/null)
        [ -z "$V" ] || sed -i "s|^version .*|version $V|" $L.new || { rm -f $L.new; fail "can't write $L"; }
        mv -f $L.new $L || { rm -f $L.new; fail "can't write $L"; }
    fi
    # the device-model copies OpenABL may read (/boot/dtbs/<vendor>/<dtb>): the slot's own
    for f in /boot/$1/*.dtb; do
        [ -f "$f" ] || continue
        for d in /boot/dtbs/*/"${f##*/}"; do
            [ -f "$d" ] || continue
            cp "$f" "$d.new" && mv -f "$d.new" "$d" || fail "can't write $d"
        done
    done
# apply, before "device trees the package doesn't have would be old ones"
    cp "$DIR/VERSION" "/boot/$TO/VERSION.new" && mv -f "/boot/$TO/VERSION.new" "/boot/$TO/VERSION" || fail "can't write /boot/$TO/VERSION"
```

On the RG DS there is no `/boot/dtbs` and no BLS entry, so nothing changes there. It is safe to apply now, whatever
M0 finds.

## SYS-05: CONFIRMED (medium, timing unverified)

On the Thor, `HW_MODULES=` and `HW_WIFI_MODULE=` are empty, and `CONFIG_ATH12K=m` (PCIe, loaded by udev coldplug with
firmware from the card). `wifi up` waits 5 s, and nothing retries.

The longer wait under udev is correct BusyBox sh and changes nothing on the RG DS. The udev rule is optional: eudev
runs it on coldplug as well, and the wifi lock serialises it with rcS's own `up`. The wait alone is the minimal fix.

## SYS-06: DOWNGRADE (low)

On the Thor, the background post chain is short:

- `10-wifi` exits at once (`HW_WIFI_MODULE=`).
- `20-bluetooth` backgrounds its `up`.
- `20-sound` backgrounds `sound-server up`.
- `30-handheld post` takes about 0.1-0.3 s.

A pre within that window needs a re-sleep in well under a second. For sound, a `down` that runs while `up` waits for
the socket kills pipewire, and the wireplumber started afterwards cannot connect. The "PipeWire up through the
sleep" case needs `down` to land between `pidof` and `setsid pipewire`.

A per-hook lock also does not *order* pre after a post that has not started yet. The simpler, complete fix is in
bananad.c: take a `flock` on `/run/banana/sleep-hooks.lock` in `hooks_run("post")`, and wait for it (bounded, 10 s)
before `hooks_run("pre")`. That orders every hook, and the per-hook locks in 10-wifi and 20-bluetooth become
redundant. The oom_score_adj race in `sound-server up` is real: use the proposed wait loop.

## SYS-07: CONFIRMED (medium)

Reproduced on the host: `BANANA_SYS` set to a tree with `hwmon0/pwm1` and no thermal zones, and `handheld fan
moderate`. The result is `pwm1 = 0`, `pwm1_enable = 1` (manual), and the fan is off for good. tsens and pwm-fan are
built in on the Thor (`CONFIG_QCOM_TSENS=y`, linux-thor.fragment `CONFIG_SENSORS_PWM_FAN=y`). Mainline SM8550 zone
types (`cpu*-top`, `gpuss-*`) match the patterns, so this is a fail-safe gap, not a likely failure. The proposed fix
is fine.

Also put `2>/dev/null` *before* the `<` in `read -r ty 2>/dev/null < "$z/type"`, or test `[ -r ]`. Otherwise a missing
glob prints a "cannot open" error to the console.

## SYS-08: DOWNGRADE (low)

The mechanics are right: `-K $BETA` goes with the first request to whatever host the feed's `browser_download_url`
names. But the feed is the project's own (bananaos-cfw.dev/beta), and the header says the builds live in that
site's password-protected folder, so the assets are normally on the same host. The proposed `auth_for` is correct
BusyBox sh (`$BETA` has no spaces) and harmless. Apply it as hardening.

## SYS-09: CONFIRMED-WITH-CORRECTED-FIX (low): only the `.beta` half

Add `/*.beta/` to the veto list.

Reject the `authorized_keys` veto:

- Anyone who can write the share is already root-equivalent: PortMaster scripts in `roms/ports` run as root, and so do
  `.pc` files (SYS-13).
- `thor-bringup` and THOR-PORT M0 tell users to add their key in `banana/ssh/authorized_keys` on the card, which is
  normally done over the share.

## SYS-10: CONFIRMED (low)

The proposed checks are correct. They match the two-space `sha256sum` format that both post-image scripts write.
Tested: a package without the rootfs line is refused with "doesn't list", slot b's Image is untouched, and the
existing update-apply cases pass.

## SYS-11: CONFIRMED-WITH-CORRECTED-FIX (low)

Moving the trap is right, with `${T:-}` in its message. However, sh runs a trap only after the foreground command
substitution `sum=$(net $CURL ...)` returns. A cancel during the SHA256SUMS fetch therefore still waits up to about
80 s (connect-timeout 20 s, or the 60 s speed limit, times two tries) before it says "cancelled". For a prompt cancel,
run the SUMS fetch in the background as the package fetch is (`... > $RUN/update-sums & cpid=$!; wait $cpid`). Keep
the stricter `cancel` check (`grep -q 'update.*download' /proc/$p/cmdline`).

## SYS-12: DOWNGRADE (low or informational): dead code in the shipped builds

The cited lines are run-wayland's **sway fallback**. `banana_thor_defconfig` has `BR2_PACKAGE_BANANA_WL=y` and no
sway, and the RG DS defconfigs have neither, so no shipped build runs this branch. banana-wl ends only when its child
has exited, or on a Quit before the child started (banana-wl.c:1253-1275). An orphan there needs banana-wl itself to
crash. The fix is fine for the fallback. If anything, the banana-wl branch of run-wayland would need the same
treatment, using a pid file the child script writes.

## SYS-13: CONFIRMED-WITH-CORRECTED-FIX (low)

Confirmed: `export $e` with a word that is not a valid name aborts the shell (dash: `export: BAD-NAME: bad variable
name`, exit 2).

The glob part is mostly wrong. `DXVK_HUD=*` only matches files whose names start with `DXVK_HUD=`, and the export
happens before the `cd`, so it stays literal.

Use the proposed loop. Drop the denylist, or keep only `PATH|LD_PRELOAD`:

- `BOX64_LD_LIBRARY_PATH`, `WINEPREFIX` and `LD_LIBRARY_PATH` are legitimate per-game knobs.
- A share writer is root-equivalent anyway.

Checked under dash: `DXVK_HUD=* BAD-NAME=1 FOO=bar` gives `DXVK_HUD=*`, `FOO=bar`, and the run continues.

---

## Summary

| ID | Report severity | Verdict |
|---|---|---|
| LIB-01 | high | CONFIRMED (reproduced on the real binary; fix verified) |
| LIB-02 | medium | DOWNGRADE → low (6.2's `smb2_echo` is a no-op: no UAF, no stall) |
| LIB-03 | medium | CONFIRMED (minor errno fix) |
| LIB-04 | medium | CONFIRMED |
| LIB-05 | medium | CONFIRMED-WITH-CORRECTED-FIX (PSX cover stem, per-file Romhost hold) |
| LIB-06 | medium | DOWNGRADE → low (overstated, unmeasured) |
| LIB-07 | low | CONFIRMED-WITH-CORRECTED-FIX (no `link()` on exFAT; `O_EXCL` on the final path) |
| LIB-08 | low | CONFIRMED (reproduced; fix verified) |
| LIB-09 | low | CONFIRMED |
| LIB-10 | low | CONFIRMED |
| LIB-11 | low | CONFIRMED-WITH-CORRECTED-FIX (`FILE*` leak, `endSession`) |
| LIB-12 | low | CONFIRMED-WITH-CORRECTED-FIX (no change in `attempt()`) |
| LIB-13 | low | CONFIRMED |
| LIB-14 | low | CONFIRMED-WITH-CORRECTED-FIX (keep the test's default name) |
| SYS-01 | high | CONFIRMED-WITH-CORRECTED-FIX (numeric guard, clean `/data`, boot-times marker, no self-trial) |
| SYS-02 | high | DOWNGRADE → medium (fix locks out bring-up; release-only change) |
| SYS-03 | medium | CONFIRMED |
| SYS-04 | medium | CONFIRMED-WITH-CORRECTED-FIX (version fallback, dtbs in `set_default`) |
| SYS-05 | medium | CONFIRMED |
| SYS-06 | medium | DOWNGRADE → low (lock in bananad instead) |
| SYS-07 | medium | CONFIRMED (reproduced) |
| SYS-08 | medium | DOWNGRADE → low |
| SYS-09 | low | CONFIRMED-WITH-CORRECTED-FIX (`.beta` only; reject the `authorized_keys` veto) |
| SYS-10 | low | CONFIRMED (fix tested) |
| SYS-11 | low | CONFIRMED-WITH-CORRECTED-FIX (trap is deferred during the SUMS fetch) |
| SYS-12 | low | DOWNGRADE → informational (sway fallback is not in any defconfig) |
| SYS-13 | low | CONFIRMED-WITH-CORRECTED-FIX (glob claim wrong; drop the denylist) |
