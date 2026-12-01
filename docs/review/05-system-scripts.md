# Review 05: system scripts (AREA SYS)

Scope: `system/rootfs/usr/libexec/banana/*`, `system/rootfs/etc/init.d/{rcS,rcK}`, `etc/banana/sleep.d/*`,
`etc/banana/hw/*.conf`, `system/tests/`. The update path was traced end to end against `buildroot/board/thor/*`.

What was run (host, no hardware):

- `system/tests/*.sh`: all pass (data-link, launchers 88/88, pc-games once `zstd` was installed, post-build,
  ra-standalone, run-wayland skipped (no sway), steam, sysstat, tune 32/32, usb-debug).
- `bash ui/tests/update-apply.sh`: `update-apply: all passed (dash)`.
- `shellcheck -s sh -S warning` (excluding SC1090/1091/3043/2034) on every script: 44 files with warnings, none of
  them a bug on its own. Most are SC2046 on `$(cat pidfile)` and SC2155/SC2164. `bt-pair-bredr`, `ra-netcmd` and
  `rocknix-options` are Python, so shellcheck's parse errors there are noise. The findings below come from reading
  the code, not from shellcheck.

---

### SYS-01: An update that doesn't boot cannot roll back by itself
- Severity: high
- Location: system/rootfs/usr/libexec/banana/update:284 (`set_default $TO`), system/rootfs/etc/init.d/rcS:72-82,
  buildroot/board/thor/extlinux.conf.in:1-3 (`TIMEOUT 0`, `PROMPT 0`), buildroot/board/rgds/extlinux.conf.in:2-3
- Problem: `apply` hashes what it wrote and then makes the new slot the `DEFAULT` for good. Nothing records that
  the new slot is on trial, and nothing confirms it booted. The only way back is Settings > Previous version
  (`update switch`), and that needs the new system's menu to come up. A new system that panics, can't mount its
  root, or crash-loops the menu (inittab respawns `banana-ui-session` forever) boots again on every power-on. No
  bootloader menu appears (TIMEOUT 0). On the Thor, recovering means taking the card to a computer and editing both
  `extlinux/extlinux.conf` and `loader/entries/banana.conf` by hand. During the Thor's bring-up this is the most
  likely update failure: new kernel, new DT, new modules.
- Evidence: in `update`, the comment "the running system is never touched, and a failure leaves everything as it
  was" covers write failures only. `grep -rn "bootcount\|boot_ok\|trial" system buildroot/board` finds nothing.
- Fix (userspace half, covers "kernel boots but the system is broken"; the bootloader half needs hardware):
  1. In `update` apply, just before `set_default $TO` (line 284), record the trial on the boot partition:
     ```sh
     boot_rw; echo "$TO $SLOT 0" > /boot/banana-trial.new && mv -f /boot/banana-trial.new /boot/banana-trial; boot_ro
     ```
     In `switch`, do the same (`echo "$to $SLOT 0"`) so that Previous version is also on trial.
  2. In `rcS`, right after `/boot` is mounted (line 104), add:
     ```sh
     # an update on trial (update apply): the third boot of it that never reached the menu goes back to the old slot
     if read -r tt tf tn < /boot/banana-trial 2>/dev/null && [ "$tt" = "$SLOT" ]; then
         tn=$((tn + 1))
         if [ "$tn" -ge 3 ]; then
             /usr/libexec/banana/update switch "$tf" >/dev/null 2>&1
             mount -o remount,rw /boot && rm -f /boot/banana-trial; mount -o remount,ro /boot
             echo "$(date '+%F %T') slot $tt didn't reach the menu 3 times: back to $tf" >> /data/banana/logs/updates.log
             sync; reboot -f
         fi
         mount -o remount,rw /boot && echo "$tt $tf $tn" > /boot/banana-trial; sync; mount -o remount,ro /boot
     fi
     ```
  3. When the menu has drawn its first frame (`banana-ui-session`, or banana-ui's "ready" point; whichever already
     writes a ready marker), remove the trial: `mount -o remount,rw /boot && rm -f /boot/banana-trial; mount -o remount,ro /boot`.
     The current slot is stored, so a later boot of the old slot never removes the wrong trial.
  4. Kernel-level failures (a panic before rcS) need bootloader support. For the RG DS: U-Boot `CONFIG_BOOTCOUNT_LIMIT`
     plus `altbootcmd` in `board/rgds/uboot-banana.fragment`. For the Thor: find out whether OpenABL has any
     one-shot/fallback entry. Until then, add `panic=10` to APPEND so that a panic at least reboots instead of
     hanging, and write the manual recovery (edit DEFAULT and the BLS entry) into `openabl-README.txt` / FIRST-BOOT.md.
- Verify: `bash ui/tests/update-apply.sh` still passes. Add a host test that runs the rcS snippet three times
  against a fake `/boot/banana-trial` and checks that `update switch` was called. On hardware: apply an update,
  replace `/boot/b/Image` with a copy whose rootfs can't mount (or `chmod -x /usr/bin/banana-ui` in a test build),
  and check that the third boot comes back on the old slot.
- Needs hardware: yes (for the end-to-end check and the bootloader half)

### SYS-02: Every Thor image ships passwordless root over USB, on unless the owner turns it off
- Severity: high
- Location: system/rootfs/etc/banana/hw/thor.conf:82, system/rootfs/etc/init.d/rcS:138,
  system/rootfs/usr/libexec/banana/usb-debug:72-73,117,120
- Problem: `HW_USB_DEBUG=yes` is in the board profile, so `rcS` brings the gadget up on every boot. Then anyone
  who plugs a cable into a Thor gets root with no authentication, three ways: dropbear `-B` (blank passwords) on
  10.55.0.1, a getty on ttyGS0 running `-l /bin/sh`, and adb. The only opt-out is `usb_debug = off` in
  settings.conf, and the default `settings.conf` has no such line. The profile's own comment says to "take this
  line out of an image meant for others", but nothing enforces that, and a release built from this tree inherits
  it. A lost or borrowed handheld exposes the card's Wi-Fi passwords, Steam tokens (`pc/steam/home`) and the
  RetroAchievements account.
- Evidence: `usb-debug:72-73`: `[ "$HW_USB_DEBUG" = yes ] || ...; [ "$(setting usb_debug)" = off ] && ...exit 0`.
  `etc/banana/settings.conf` has no `usb_debug` key.
- Fix: make it opt-in on the card, not opt-out:
  ```sh
  # usb-debug, both the systemd branch (line 50) and the native one (line 73)
  [ "$(setting usb_debug)" = on ] || { echo "USB debugging is off (settings.conf: usb_debug = on to turn it on)"; exit 0; }
  ```
  For bring-up builds, keep `HW_USB_DEBUG=yes` as "the board can". Ship `usb_debug = on` only in a bring-up
  defconfig's overlay, or have post-build append it to `etc/banana/settings.conf` when `BANANA_BRINGUP=1`. Update
  `system/tests/usb-debug-test.sh` so it sets `usb_debug = on` where it expects the gadget to come up.
- Verify: `sh system/tests/usb-debug-test.sh`. On the Thor, a fresh card shows no new USB device on a computer
  until `usb_debug = on` is set.
- Needs hardware: no (the test covers it)

### SYS-03: Quitting a PC game from the menu leaves pc.ext4 loop-mounted, so the card can't be unmounted at power-off
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/run-pc:15-28,50-52, system/rootfs/usr/libexec/banana/pc-games:349-355,
  system/rootfs/etc/init.d/rcK:19-24,57
- Problem: banana-ui's Quit (and rcK) sends `kill(-pid, SIGTERM)` to the launcher's process group
  (ui/src/main.cpp:3369). Every other launcher traps TERM and waits for its child. `run-pc` has no trap, so the
  shell dies at once and never reaches `"$L/pc-games" umount` (line 51). `pc-games run` also dies before its
  `wineserver -k`. wineserver detaches from the group, so it keeps running with its cwd and files inside
  `/run/banana/pc`. The result is that `/data/pc/pc.ext4` stays loop-mounted read-write. At power-off, rcK never
  unmounts it, so `umount /data` fails with EBUSY. The fallback `mount -o remount,ro /data` also fails, because the
  loop device holds a file open for writing. The exFAT data partition is then cut off dirty, and the ext4 image
  inside it isn't unmounted either. The bind mounts made by `data-link` under `/data`, if a launcher was killed, hit
  the same rcK gap.
- Evidence: `run-pc` has no `trap` at all (`grep -n trap run-pc` is empty). rcK unmounts only `/data` (line 57). By
  contrast, `run-ppsspp:40-46` runs the program in the background, sets `trap 'kill -TERM $PID'`, waits, and then
  runs `unlink_dirs`.
- Fix:
  1. In `run-pc`'s `wl()`, use the non-systemd branch from the other launchers:
     ```sh
     else
         "$L/run-wayland" "$@" &
         W=$!
         trap 'kill -TERM $W 2>/dev/null' TERM INT HUP
         wait $W; r=$?
         while kill -0 $W 2>/dev/null; do wait $W; r=$?; done
         trap - TERM INT HUP
         return $r
     fi
     ```
     Line 51 (`pc-games umount`) then runs after a Quit too.
  2. In `pc-games umount` (line 354), don't give up silently:
     ```sh
     mounted && { umount "$MNT" 2>/dev/null || { sleep 1; umount "$MNT" 2>/dev/null; } || umount -l "$MNT"; }
     ```
  3. In `rcK`, before `umount /data` (line 57):
     ```sh
     [ -x /usr/libexec/banana/pc-games ] && grep -q ' /run/banana/pc ' /proc/mounts && /usr/libexec/banana/pc-games umount 2>/dev/null
     # anything else still mounted on the card (data-link's binds from a launcher that was killed), deepest first
     awk '$2 ~ "^/data/" { print $2 }' /proc/mounts | sort -r | while read -r m; do umount "$m" 2>/dev/null || umount -l "$m"; done
     ```
- Verify: on the Thor, start a PC game, use the menu's Quit, and check `grep pc /proc/mounts` (should be empty) and
  `pidof wineserver` (should be empty). Then start a game, power off from the menu, and on the next boot check that
  `dmesg | grep -i exfat` shows no "volume was not properly unmounted". `sh system/tests/pc-games-test.sh` must
  still pass.
- Needs hardware: yes (the end-to-end check). The code change itself can be checked on the host.

### SYS-04: On the Thor, `update apply` never refreshes `dtbs/qcom/<dtb>` or the BLS entry's version
- Severity: medium
- Location: buildroot/board/thor/post-image.sh:19 (`file dtbs/qcom/$DTB.dtb`),
  system/rootfs/usr/libexec/banana/update:276-282 and 93-98
- Problem: the Thor card carries a second copy of the device tree in `/boot/dtbs/qcom/qcs8550-ayn-thor.dtb` for
  OpenABL's device-model menu (thor-bringup skill: "device tree from the entry or its device-model menu (`/dtbs`)").
  `apply` writes only `/boot/<slot>/*.dtb`. If OpenABL takes the DT from `/dtbs`, which docs/THOR-PORT.md M0 step 2
  leaves open, every updated kernel boots with the DT of the first installation. New nodes, fixed panels and changed
  regulators are silently missing after an OTA, and the result depends on the bootloader path. Also, the BLS entry's
  `version` line (post-image `@VERSION@`) is never changed by `set_default`, so OpenABL's menu keeps showing the
  first-installed version.
- Evidence: `update:276`: `for f in Image $(cd "$DIR" && ls *.dtb); do cp "$DIR/$f" "/boot/$TO/$f.new" ...`. No
  line touches `/boot/dtbs`. `set_default` edits only `linux`, `devicetree` and `root=` in `banana.conf`.
- Fix: once the M0 boot test settles how OpenABL reads the DT, either drop `dtbs/` from genimage (if OpenABL uses the
  entry's `devicetree`) or make apply keep it in step. In the second case, after the per-slot loop (line 280):
  ```sh
  for f in $(cd "$DIR" && ls *.dtb); do
      for d in /boot/dtbs/*/"$f"; do
          [ -f "$d" ] || continue
          cp "$DIR/$f" "$d.new" && mv -f "$d.new" "$d" || fail "can't write $d"
      done
  done
  ```
  `set_default` must then copy `/boot/<slot>/<dtb>` over `/boot/dtbs/*/<dtb>` too, so that Previous version doesn't
  boot an old kernel with the new DT. In `set_default`, also update the version: add
  `-e "s|^version .*|version $(cat /boot/$1/VERSION 2>/dev/null || echo "$1")|"` and have apply copy
  `$DIR/VERSION` to `/boot/$TO/VERSION`.
- Verify: on the Thor, after an update, `cmp /boot/b/qcs8550-ayn-thor.dtb /sys/firmware/fdt` (or
  `dtc -I fs /proc/device-tree` against the new DTB) shows that the booted DT is the slot's one.
- Needs hardware: yes

### SYS-05: Thor Wi-Fi can stay off for the whole boot: `wifi up` waits only 5 s for wlan0
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/wifi:31-32, system/rootfs/etc/init.d/rcS:141-143
- Problem: on the RG DS, rcS loads `rtw88_8821cs` itself, just before `wifi up`, so a 5 s wait is plenty. On the Thor
  (`HW_DEVMGR=udev`, `HW_MODULES=`), wlan0 appears only after udev's coldplug has loaded ath12k on PCIe and its
  firmware (WCN7850 board-2.bin/amss.bin, several MB from the card) has been read and the device brought up. That
  can easily take more than 5 s after the background block reaches `wifi up`. `up()` then returns 1, and nothing
  starts Wi-Fi later: there is no udev or net hotplug hook, and the menu shows Wi-Fi off. Not confirmed on hardware.
  The timing is the risk.
- Evidence: `for i in 1 2 3 4 5 6 7 8 9 10; do [ -d /sys/class/net/wlan0 ] && break; sleep 0.5; done; [ -d /sys/class/net/wlan0 ] || return 1`
- Fix: wait longer on a udev board, and start Wi-Fi when the interface appears:
  ```sh
  # wifi, up(): (hw.conf is already sourced at the top)
  n=10; [ "$HW_DEVMGR" = udev ] && n=60      # 30 s: ath12k and its firmware come through udev
  i=0; while [ $i -lt $n ] && [ ! -d /sys/class/net/wlan0 ]; do sleep 0.5; i=$((i + 1)); done
  ```
  Optionally, also add `etc/udev/rules.d/81-banana-wifi.rules`:
  `ACTION=="add", SUBSYSTEM=="net", KERNEL=="wlan0", RUN+="/bin/sh -c '[ -f /data/banana/wifi.conf ] && ! grep -q \"^ *wifi *= *off\" /data/banana/settings.conf && /usr/libexec/banana/wifi up >/dev/null 2>&1 &'"`.
  The wifi.lock already serialises the two paths.
- Verify: on the Thor, `grep -n 'wlan0' /run/banana/messages` and `/run/banana/boot-times` for when wlan0 appears.
  Reboot 10 times with a saved network and check that `wifi status` is COMPLETED each time.
- Needs hardware: yes

### SYS-06: `20-sound` and `30-handheld` sleep hooks race a quick re-sleep (the race 10-wifi and 20-bluetooth fixed)
- Severity: medium
- Location: system/rootfs/etc/banana/sleep.d/20-sound:7-11, system/rootfs/etc/banana/sleep.d/30-handheld:6-10,
  compare system/rootfs/etc/banana/sleep.d/10-wifi:9-14
- Problem: bananad runs "post" hooks in the background. If the lid shuts again within a second or two of a wake,
  "pre" runs while the previous "post" is still working:
  - `30-handheld post` runs `handheld boot`, which starts `fan_loop` and the LED colour. `handheld sleep` (pre) reads
    `fan.pid` before the new loop has written it, and turns the rings off before `boot` paints them. The handheld
    then sleeps with the stick LEDs lit, which the script's own comment says keeps the SM8550 from sleeping and
    drains the battery all night, and with a fan loop that resumes later.
  - `20-sound post` runs `sound-server up &`. If pre's `sound-server down` comes first, PipeWire and WirePlumber start
    after it and stay up through the sleep (the 8-13 mA the hook exists to save).
  Also, in `sound-server up`, line 41 sets `oom_score_adj` with `pidof wireplumber` right after `setsid wireplumber &`.
  The child may not have exec'd yet, so WirePlumber is sometimes left unprotected.
- Evidence: 10-wifi documents exactly this race and fixes it with `exec 8>/run/banana/wifi-hook.lock; flock -w 10 8`.
  The two other hooks have no lock.
- Fix: the same pattern in both hooks:
  ```sh
  # 30-handheld, after the HW_HANDHELD check
  exec 8>/run/banana/handheld-hook.lock
  flock -w 10 8 || :
  case $1 in
  pre) /usr/libexec/banana/handheld sleep 8>&- ;;
  post) /usr/libexec/banana/handheld boot 8>&- >/dev/null 2>&1 ;;   # (handheld's loops must not inherit fd 8)
  esac
  ```
  In `handheld`, close the lock in the background loops too: `( ... ) </dev/null >/dev/null 2>&1 8>&- &` in
  `fan_loop`, `battery_loop` and `leds-effect`.
  ```sh
  # 20-sound
  exec 8>/run/banana/sound-hook.lock
  flock -w 10 8 || :
  case $1 in
  pre) /usr/libexec/banana/sound-server down 8>&- ;;
  post) ( /usr/libexec/banana/sound-server up 8>&- >/dev/null 2>&1; exit 0 ) ;;   # held until up returns; the daemons don't keep fd 8
  esac
  ```
  In `sound-server up` (and its `setsid` lines), add `8>&-`. Move the oom loop after a short wait:
  `i=0; while ! pidof wireplumber >/dev/null && [ $i -lt 20 ]; do sleep 0.1; i=$((i+1)); done`.
- Verify: on the Thor, wake and shut the lid again within 1 s, 10 times. After each, check `cat /run/banana/fan.pid`
  against `ps`, check that the rings are dark (`cat /sys/devices/platform/multi-ledl1/leds/rgb:l1/brightness` = 0),
  and check `pidof pipewire` while asleep (via `sleep_debug`). The `pm_print_times` log shouldn't show the LEDs
  blocking suspend.
- Needs hardware: yes

### SYS-07: The fan loop fails unsafe: no thermal zone found means the fan stays at 0
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/handheld:82-117
- Problem: `fan_loop` sets `pwm1_enable=1` (manual) and then drives the fan only from zones whose type matches
  `[Cc][Pp][Uu]*|gpuss*`. If none matches, `n=0`, so `t=0` and `v=0`, and the fan never spins, even at full load.
  That can happen with a kernel that names the SM8550 zones differently (`cpu0-top`, `gpuss-0`... depends on the DT
  version and kernel), or if `thermal_zone*` appears after the loop scanned at boot (thermal drivers as modules
  under udev). Nothing else drives the fan ("the device tree maps no thermal zone to it"). The loop is also a plain
  sh subshell. If it dies (OOM killer: it has the default score), the fan stays at whatever it last wrote,
  possibly 0. The SoC's passive trips protect the chip, but games throttle hard and the shell gets hot.
- Evidence: `t=0; [ "$n" -gt 0 ] && t=$((s / n / 1000))` and then `else v=0`. `zones` is computed once, before the loop.
- Fix:
  ```sh
  # inside the loop, after computing s/n:
  if [ "$n" -eq 0 ]; then
      # (no temperature to go by: rescan once a minute, and keep the fan at a safe middle speed meanwhile)
      v=153
  else
      t=$((s / n / 1000))
      ...existing curve...
  fi
  ```
  Recompute `zones` inside the loop when `n` is 0 (move the `for z in ...thermal_zone*` block into a function). After
  starting the loop, protect it: `echo -900 > /proc/$!/oom_score_adj 2>/dev/null`. Log the zones found once to
  `logs/handheld.log` so hw-probe can confirm them.
- Verify: host. Run `BANANA_SYS=<tmp tree with hwmon0/pwm1 and no thermal zones> BANANA_FAN_INTERVAL=0.1 handheld fan
  moderate`, then check that pwm1 becomes 153. On the Thor, `cat /sys/class/thermal/thermal_zone*/type` should
  include the matched names, and under load `pwm1` should rise.
- Needs hardware: no for the fail-safe, yes to confirm the zone names

### SYS-08: The beta channel's password is sent to whatever host the feed's asset URLs name
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/update:119, 468, 475
- Problem: `AUTH="-K $BETA"` puts `user = "beta:<password>"` into curl's config, and `download` passes it with the
  SHA256SUMS URL and the package URL, both taken from the feed JSON (`browser_download_url`). The comment says curl
  doesn't forward the password on a redirect, which is true, but these URLs are the first request, not a redirect.
  The beta feed has "the shape of GitHub's release list". If its assets point at github.com or a CDN (a natural
  setup), every beta download sends the password in Basic auth to that third party. Over HTTPS, but to the wrong
  party.
- Evidence: `sum=$(net $CURL -fL $AUTH $BANANA_UPDATE_CURL "$SUMS")` and `$CURL -fL $AUTH $BANANA_UPDATE_CURL -C - -o "$T" "$URL"`.
- Fix: only authenticate to the beta feed's own host:
  ```sh
  host_of() { printf '%s' "$1" | sed -n 's|^[a-zA-Z]*://\([^/:?#]*\).*|\1|p'; }
  auth_for() { [ $CHANNEL = beta ] && [ "$(host_of "$1")" = "$(host_of "$BETA_FEED")" ] && echo "-K $BETA"; }
  # line 468:
  sum=$(net $CURL -fL $(auth_for "$SUMS") $BANANA_UPDATE_CURL "$SUMS") || ...
  # line 475:
  $CURL -fL $(auth_for "$URL") $BANANA_UPDATE_CURL -C - -o "$T" "$URL" 2>/dev/null &
  ```
- Verify: add a case to `ui/tests/update-apply.sh` (or the OTA test) with a beta feed whose assets are
  `file://`/another host and `BANANA_UPDATE_CURL="--trace-ascii <file>"`. Check that no `Authorization:` header goes
  to the other host.
- Needs hardware: no

### SYS-09: File sharing exposes the beta password and lets an SMB user add an SSH root key
- Severity: low
- Location: system/rootfs/usr/libexec/banana/share:63, system/rootfs/usr/libexec/banana/ssh:29-31
- Problem: the share's veto list hides the card's secrets (`host_key_ed25519`, `accounts.conf`, `wifi.conf`, ...),
  but not `banana/updates/.beta`, the beta password in clear text. `hide dot files` only hides it from listings,
  and an open by name still works. Also, `banana/ssh/authorized_keys` is writable over the share. With the default
  login (`banana`/`linux`) or Guest, anyone on the LAN can add a key, and the next time SSH is on they are root.
- Evidence: `veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/`
- Fix: add `/*.beta/` to the veto list. For the keys, have `ssh up` accept them only from a file the share can't
  write: veto `/*authorized_keys/` in the share, and tell users in the README to add keys with the card in a
  computer or through Settings.
- Verify: `share up`, then on a computer `smbclient //handheld/banana -U banana%linux -c 'get banana/updates/.beta -'`
  must fail with NT_STATUS_OBJECT_NAME_NOT_FOUND.
- Needs hardware: no (any board, or QEMU)

### SYS-10: `apply` wipes the other slot before checking that sha256sums covers what it is about to verify
- Severity: low
- Location: system/rootfs/usr/libexec/banana/update:231-260, 272
- Problem: the hash loop checks only the files `sha256sums` lists. A hand-made or truncated package whose
  `sha256sums` lacks the `rootfs.squashfs` line (or the Image or a .dtb line) passes the check. `ROOT_HASH` is then
  empty. Apply makes the running slot the default, deletes `/boot/$TO/Image`, writes the whole slot, and only then
  fails with "slot b reads back wrong". By that point, the previous version that Settings > Previous version could
  boot has been destroyed for nothing.
- Evidence: `ROOT_HASH=$(sed -n 's/ \+rootfs.squashfs$//p' "$DIR/sha256sums")` is never checked for emptiness.
- Fix: after line 249:
  ```sh
  [ ${#ROOT_HASH} = 64 ] || fail "the package's sha256sums doesn't list rootfs.squashfs"
  for f in Image $(cd "$DIR" && ls *.dtb); do
      grep -q "  $f\$" "$DIR/sha256sums" || fail "the package's sha256sums doesn't list $f"
  done
  ```
- Verify: extend `ui/tests/update-apply.sh` with a package whose sha256sums drops the rootfs line. Check that apply
  fails with "doesn't list" and that slot b's Image is still there.
- Needs hardware: no

### SYS-11: A cancel during the SHA256SUMS fetch leaves a stale "downloading" state and pid file
- Severity: low
- Location: system/rootfs/usr/libexec/banana/update:447-471, 538-541
- Problem: `download` writes `update-download.pid` (line 447) and "downloading 0 N" (line 465). It installs its
  TERM trap only at line 471, after the SHA256SUMS fetch, which can take up to 2 x 20 s on a bad network. If
  `update cancel` comes during that window, the shell dies with no cleanup. `/run/banana/update-download` says
  "downloading 0 N" forever, and the stale pid stays in `update-download.pid`. A later `update cancel` then kills
  whatever process got that pid if its cmdline contains "update", for example a running `update check`.
- Fix: move the trap to just after `echo $$ > $DL.pid` (line 447), with `cpid` empty and `T` set later. The trap
  already handles an empty `cpid`. Use `${T:-}` in its message. In `cancel`, also check the pid with
  `grep -q 'update.*download' /proc/$p/cmdline`. Better still, `flock -n` on `update-download.lock` succeeding means
  that nothing is running, so remove the stale pid file and say "no download running".
- Verify: host. Point `BANANA_UPDATE_FEED` at a check whose `sums` URL is a slow `nc -l` endpoint, start `download`,
  run `update cancel`, and check that `/run/banana/update-download` says `cancelled`.
- Needs hardware: no

### SYS-12: run-wayland leaves the program running when the compositor dies first
- Severity: low
- Location: system/rootfs/usr/libexec/banana/run-wayland:157-164
- Problem: the program is started with `setsid`, a session of its own, from sway's `exec`. If sway crashes or exits,
  `wait $SP` returns, the script logs "the compositor ended before the program did" and exits 1. The program
  (Wine/Box64, an emulator stuck in a reconnect loop) keeps running outside the launcher's process group. The menu
  thinks the game is over and takes back the panels and input, while the orphan still holds the audio device, the
  pad (`EVIOCGRAB`) and memory. The next Quit can't reach it, because it isn't in the game's group.
- Fix: after the wait loop (line 160):
  ```sh
  p=$(cat "$RUN/wl/pid" 2>/dev/null)
  if [ -z "$(cat "$ST" 2>/dev/null)" ] && [ -n "$p" ] && kill -0 "$p" 2>/dev/null; then
      say "the compositor is gone: ending the program"
      kill -TERM -"$p" 2>/dev/null
      i=0; while kill -0 "$p" 2>/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
      kill -KILL -"$p" 2>/dev/null
  fi
  ```
- Verify: `sh system/tests/run-wayland-test.sh` (needs sway on the host). On the Thor, start the browser,
  `killall -9 sway`, and check that `pidof cog` is empty within 5 s.
- Needs hardware: no (with sway on the host), else yes

### SYS-13: `pc-games run` exports a `.pc` file's `env` line unquoted (glob expansion, unchecked names)
- Severity: low
- Location: system/rootfs/usr/libexec/banana/pc-games:299
- Problem: `e=$(val env "$f"); [ -n "$e" ] && export $e`. The `.pc` file is on the card, writable over the share.
  Its words are glob-expanded against the game's cwd, so `DXVK_HUD=*` turns into file names. Any word without `=`
  exports an existing variable, and a word that isn't a valid name makes `export` fail, which aborts the run under
  ash (a special built-in error in a non-interactive shell). Words like `PATH=...` or `LD_PRELOAD=...` are accepted
  as they are. The project already has a safe reader for this (`kv-env`), which refuses `*_CMD`.
- Fix:
  ```sh
  e=$(val env "$f")
  set -f
  for kv in $e; do
      k=${kv%%=*}
      case $kv in *=*) ;; *) continue ;; esac
      case $k in ''|[0-9]*|*[!A-Za-z0-9_]*|PATH|LD_*|WINEPREFIX|BOX64_LD_LIBRARY_PATH) continue ;; esac
      export "$kv"
  done
  set +f
  ```
- Verify: add a case to `system/tests/pc-games-test.sh` with `env = DXVK_HUD=* BAD-NAME=1 FOO=bar`, and check that
  the run still starts and `DXVK_HUD` is the literal `*`.
- Needs hardware: no

---

## Thor-vs-RG-DS hardcoding: remaining literals (none blocking)

`grep -rn "DSI-2\|fe5e0000\|backlight[01]\|rtw88\|rk817\|aw88166\|panfrost\|mmcblk0\|dclk_vop"` over the scripts.
Every hit is a fallback behind `BANANA_TOP` / `BANANA_TOUCH` / `BANANA_BACKLIGHT_*` / `HW_*`, which hw-env exports
from thor.conf, or is RG-DS-only by its guard (`panel-tune` exits for non-rgds boards; `volume`'s aw88166 table
applies only when the card id says so; `run-drastic`'s `dclk_vop*` falls back to the mode's clock). The two places
that act on the Thor without the profile are `update:39` and `rcS:78` (`/dev/mmcblk0` when no `banana-root-a`
partition is found). The Thor's SD card should be mmcblk0 (THOR-PORT M0), so they are fine, but they are worth
confirming with hw-probe. `thor.conf`'s `HW_TOP=DSI-2`, `HW_TOUCH`, `HW_BACKLIGHT_*` and `HW_WL_TOUCH_*` are still
marked (check).

## Summary

| ID | Severity | Title |
|---|---|---|
| SYS-01 | high | An update that doesn't boot cannot roll back by itself |
| SYS-02 | high | Passwordless root over USB on every Thor image (opt-out, not opt-in) |
| SYS-03 | medium | Quit of a PC game leaves pc.ext4 mounted; rcK can't unmount /data |
| SYS-04 | medium | Thor: `dtbs/qcom/*.dtb` and the BLS `version` never updated by `update apply` |
| SYS-05 | medium | Thor Wi-Fi may never come up: 5 s wait for wlan0, no hotplug retry |
| SYS-06 | medium | 20-sound / 30-handheld sleep hooks race a quick re-sleep (LEDs lit asleep) |
| SYS-07 | medium | Fan loop fails unsafe (no zone found means fan off; loop not OOM-protected) |
| SYS-08 | medium | Beta password sent to whatever host the feed's asset URLs name |
| SYS-09 | low | Share exposes `updates/.beta`; `ssh/authorized_keys` writable over SMB |
| SYS-10 | low | `apply` wipes the other slot before checking sha256sums coverage |
| SYS-11 | low | Cancel during the SUMS fetch leaves a stale download state and pid |
| SYS-12 | low | run-wayland orphans the program when sway dies first |
| SYS-13 | low | `pc-games run` exports the `.pc` `env` line unquoted and unchecked |

## Not checked

- `bluetooth`, `bt-pair-bredr` (Python), `rocknix-options` (Python), `ra-netcmd` (Python), `gw-meta`,
  `systems-merge`, `saves-flat`, `nds-*`, `ra-*`, `run-retroarch` beyond its signal/cleanup tail, `run-bananads`,
  `run-bananafront`, `run-rocknix` and the ROCKNIX (`HW_SERVICES=systemd`) branches: read only for signal
  handling, sourcing and quoting.
- `steam`: the login/QR state machine and DepotDownloader handling were skimmed only (no injection found; the
  SteamGridDB key goes on curl's command line, visible in `ps`).
- `hw-probe`, `boot-log`, `sysstat`, `timezone`: read, nothing found. Not run on hardware.
- BusyBox applet behaviour assumed, not tested on the target busybox: for example whether `tar` refuses `../`
  members. Packages are hash-checked, so this matters only for hand-made ones.
- Whether OpenABL reads `extlinux.conf`, the BLS entry or `/dtbs` (decides SYS-04), and how long ath12k takes to
  make wlan0 (SYS-05): needs a Thor.
- banana-ui's side of game teardown (SIGKILL escalation, cgroup freeze/thaw at quit): the UI area's review.
