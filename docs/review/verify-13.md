# Verification of review 13 (AREA NET: the network surface of both Thor images)

Method. I read every cited file at `28ee150`. For NET-01 I rebuilt the attack with network namespaces and the real
binaries: a "handheld" namespace with `wlan0` 192.168.50.10 (a veth) and `usb0` 10.55.0.1 (a veth whose peer sits down
in a third "computer" namespace, so `usb0` shows `NO-CARRIER ... LOWERLAYERDOWN`), and an "attacker" namespace at
192.168.50.66. The handheld ran dropbear with `usb-debug`'s exact command line and a bind-mounted `root::` shadow. For
the fix I used BusyBox 1.37.0 (the Buildroot 2026.02.3 version) built with `CONFIG_TCPSVD=y`. For NET-02/03/04 I
partially cloned `ROCKNIX/distribution` at the pin `4fc79d7c6fec` (GitHub was reachable) and fetched RetroArch at
ROCKNIX's pin `f726f0955afe`. I could check every ROCKNIX claim in NET-02..04. Not checked: anything on a running
ROCKNIX image, and ROCKNIX `userconfig`'s first-boot copy of `smb.conf` (assumed from `/usr/config`). NET-07..10 were
spot-checked (citations and key lines), not re-derived in depth.

---

## NET-01: CONFIRMED-WITH-CORRECTED-FIX (critical; latent today, see below)

The attack works. With the image's dropbear line and a host key present, the attacker namespace ran
`ip route add 10.55.0.1 via 192.168.50.10; ssh root@10.55.0.1` with an empty password and got `uid=0`. `usb0` had no
carrier. It still worked with `rp_filter` 0, 1 and 2 and with `arp_ignore=2 arp_filter=1`. The image has nothing that
would stop it. The Thor's kernel gets `# CONFIG_NETFILTER is not set` from `board/rgds/linux-banana.fragment:49`, and
`linux-thor.fragment` doesn't turn it back on. The defconfig has no iptables or nftables. `etc/sysctl.d/banana.conf`
sets no `rp_filter` or `arp_*` values. dropbear binds 10.55.0.1 only, which (as the review says) doesn't help. Root's
password is empty (`root::::::::` in Buildroot 2026.02.3's skeleton, and there is no `BR2_TARGET_GENERIC_ROOT_PASSWD`).

**Why it is latent today.** `usb-debug:117` runs `dropbear -R ... -r $RUN/usb-debug-ssh/host_key`, and nothing creates
that file. With `-R`, dropbear (2022.83 here; the same code in 2026.9x) starts anyway. At the first connection it
generates a key at `/etc/dropbear/dropbear_ed25519_host_key`. On the image that path is a symlink to `/var/run/dropbear`
(Buildroot's dropbear.mk), and nothing creates that directory: post-build deletes `S50dropbear`, which used to. Every
connection then ends with "Couldn't read or generate hostkey", over the cable too. I reproduced this. Any repair of
cable SSH during bring-up, including the review's own `dropbearkey` line, turns on the Wi-Fi root shell. **The key fix
and the gate must land in the same commit.**

**Problems in the proposed fix:**
1. **Part 1 (opt-in) contradicts verify-03-05 on SYS-02.** That review found that opt-in locks the bring-up agent out
   (a fresh card has no `/data`, and an OTA'd card has no `usb_debug` line). Keep SYS-02's corrected plan: default on
   during bring-up, and handle release builds separately. The gate below is what makes default-on safe on Wi-Fi.
2. **The gate as written refuses everyone, the cable included.** BusyBox `tcpsvd` doesn't set `TCPREMOTEIP`. It sets
   `TCPREMOTEADDR='ip:port'` (`networking/tcpudp.c`; `TCPREMOTEIP` is ucspi-tcp's name). In my test,
   `TCPREMOTEIP` was empty for every connection, so the cable's computer was refused too.
3. **`10.55.0.[2-6]` is too narrow.** The image has no DHCP server. Buildroot's `busybox.config` has
   `# CONFIG_UDHCPD is not set`, `busybox.fragment` doesn't add it, and there is no dnsmasq. So `udhcpd` at
   `usb-debug:113` fails, and the computer gets no address (a separate bug, the same kind as the host key).
   The user then picks a static address, which may be anything in 10.55.0.0/24. Gate on the whole /24: a spoofed source
   from Wi-Fi can't complete the handshake whatever the host part is.
4. The `rp_filter=1` sysctl isn't needed. Spoofed 10.55.0.x SYNs from wlan0 were refused with `rp_filter=0` too: the
   SYN-ACK goes out of `usb0`. It does no harm, so keeping it as defence in depth is fine. Do **not** set
   `ignore_routes_with_linkdown`. With that set, a no-carrier `usb0`'s route is ignored, the reply goes out of wlan0,
   and spoofing works.

Tested in the namespaces with the corrected gate:
- From the computer on the cable at 10.55.0.2 and at a static 10.55.0.50: root shell.
- From the attacker's real Wi-Fi address via the route, cable in or out: closed at once.
- From the attacker spoofing 10.55.0.2, cable in or out: the TCP connect times out.

Corrected diff:
```diff
--- a/buildroot/board/rgds/busybox.fragment
+# usb-debug: SSH on the cable's network for the cable's computers only (tcpsvd's TCPREMOTEADDR), and the address
+# it hands the computer (udhcpd: Buildroot's busybox.config has neither)
+CONFIG_TCPSVD=y
+CONFIG_UDHCPD=y
--- a/system/rootfs/usr/libexec/banana/usb-debug
-    if command -v dropbear >/dev/null 2>&1; then
-        mkdir -p "$RUN/usb-debug-ssh"
-        # (its own host key, made on the spot; root with no password, on this cable's address only)
-        dropbear -R -B -p $IP:22 -P "$RUN/usb-debug.dropbear.pid" -r "$RUN/usb-debug-ssh/host_key" 2>> "$LOG" || dropbear -R -B -p $IP:22 -P "$RUN/usb-debug.dropbear.pid" 2>> "$LOG"
-    fi
+    if command -v dropbear >/dev/null 2>&1 && command -v tcpsvd >/dev/null 2>&1; then
+        mkdir -p "$RUN/usb-debug-ssh"
+        # (its own host key, made on the spot: dropbear -R would write it under /etc/dropbear, a link to a /run
+        # folder nothing makes)
+        [ -s "$RUN/usb-debug-ssh/host_key" ] || dropbearkey -t ed25519 -f "$RUN/usb-debug-ssh/host_key" >/dev/null 2>> "$LOG"
+        # root with no password, for the cable's computers only: Linux takes a packet for 10.55.0.1 on any interface
+        # (the Wi-Fi too, with one route), so each connection is checked for where it came from. A forged 10.55.0.x
+        # from the Wi-Fi can't finish the handshake: the answer goes out of usb0
+        tcpsvd $IP 22 "$0" ssh-session 2>> "$LOG" &
+        echo $! > "$RUN/usb-debug.tcpsvd.pid"
+    fi
@@ the case list, before *)
+ssh-session)
+    # (tcpsvd: TCPREMOTEADDR is "ip:port")
+    case ${TCPREMOTEADDR%:*} in 10.55.0.*) exec dropbear -i -B -r "$RUN/usb-debug-ssh/host_key" ;; esac
+    exit 1 ;;
```
`$0` is absolute (rcS runs `/usr/libexec/banana/usb-debug up`). `down()` already kills `usb-debug.*.pid`. dropbear's
`-i` needs `INETD_MODE`, which is on by default. `system/tests/usb-debug-test.sh` doesn't mention dropbear, so it
needs no change. Also correct the review's line numbers: `ifconfig` is at :111, dropbear at :117.

## NET-02: CONFIRMED-WITH-CORRECTED-FIX (critical, whenever File sharing is on)

Every claim holds at the pin. `network/samba/config/smb.conf` has `map to guest = Bad User`, `guest account = root`
and `public = yes, writeable = yes` on `[update]`, `[games-roms]`, `[logs]`, `[themes]` and `[config]`
(`/storage/.config`, wide links). `/etc/samba/smb.conf` links to `/storage/.config/smb.conf`. `sysutils/autostart`
runs `/storage/.config/autostart/*` as root at every boot. `share up` on ROCKNIX only sets `samba.enabled` and restarts
smbd. Unlike SSH, smbd starts at once: `/run/samba/smb.conf` is made at every boot by `002-samba`. The menu's
"Name banana, password linux" and `\\<address>\banana` are false there.

Corrections to the fix:
1. **Don't fall back to the public `linux`.** Use the per-handheld password from NET-06, so both images share one
   helper (below). Otherwise NET-06's problem reappears on ROCKNIX.
2. **Keep the username map on `/storage`, not in `/run/samba`.** On a sideloaded install, `099-banana` runs after
   ROCKNIX's common `099-networkservices` has started smbd. With the map in `/run`, the map is missing at boot until
   `share restart` runs, so the login "banana" fails. Use `username map = /storage/.cache/samba/banana.map`.
3. The ordering caveat is right. `setrootpass` (007-rootpw) hashes `smbpasswd` into
   `/storage/.cache/rootpass.applied`, sees Banana's change at the next boot, and writes `rocknix` back for root. A
   separate passdb file doesn't avoid this: `setrootpass`'s `smbpasswd -sa root` follows `smb.conf`'s
   `smb passwd file`. So keep `share restart` at boot after 007. In the image build, `099-banana-frontend` runs
   **before** `099-networkservices` (`b` < `n` in `common/`), which is fine because it rewrites the file before smbd
   starts. In the sideload kit, `099-banana` runs after both, which is also fine.

```diff
--- a/system/rootfs/usr/libexec/banana/share   (in the review's write_conf)
-          p=$(acct smb_password); [ -n "$p" ] || p=linux
+          p=$(password)                         # NET-06's helper, defined above the systemd branch
-            printf '  smb passwd file = /storage/.cache/samba/smbpasswd\n  username map = /run/samba/banana.map\n'
+            printf '  smb passwd file = /storage/.cache/samba/smbpasswd\n  username map = /storage/.cache/samba/banana.map\n'
-          mkdir -p /run/samba /storage/.cache/samba; echo "root = $u" > /run/samba/banana.map
+          mkdir -p /storage/.cache/samba; echo "root = $u" > /storage/.cache/samba/banana.map
```
The rest of the review's `write_conf` is correct as written: the share list, the veto line, guest mode and
`map to guest = Never`.

## NET-03: CONFIRMED-WITH-CORRECTED-FIX (high, whenever SSH is on)

Confirmed at the pin. `openssh/package.mk` (OpenSSH 9.8p1, `--without-pam`) sets `PermitRootLogin yes` and leaves
`PasswordAuthentication` at its default "yes". `system.cfg:153` has `root.password=rocknix`, which `007-rootpw` applies at
every boot. `sshd.socket` and `sshd.service` both have `ConditionPathExists=|/storage/.cache/services/sshd.conf`, which
only `099-networkservices` creates, so `ssh up` has no effect until the next boot. ROCKNIX's systemd patch moves
`/etc/systemd/system` to `/storage/.config/system.d`, so the sideload drop-in path the review gives is right. Passing
`SSH_ARGS` through `sshd@.service`'s `EnvironmentFile` is not an alternative: `099-networkservices` deletes and
re-touches that file at every boot.

Correction: **keys-only also breaks ROCKNIX USB debugging**, which is documented as `ssh root@169.254.170.2` with the
root password (`docs/THOR-ROCKNIX.md:117,233`). Keep the password for the cable alone, with a match on both
addresses. A spoofed link-local source from the Wi-Fi then fails as in NET-01, and a 169.254.170.x attacker who
connects to the Wi-Fi address doesn't match `LocalAddress`. I checked the effective settings with `sshd -T` (OpenSSH
9.6): cable → `passwordauthentication yes`; 169.254.170.5 → Wi-Fi address: `no`; Wi-Fi source → 169.254.170.2: `no`.
Also, `usb-debug:56`'s `systemctl start sshd` has no effect for the same `sshd.conf` reason (the same bug).
```diff
+# rocknix/packages/ui/banana-frontend/sources/sshd_config   (-> /usr/share/banana/rocknix/sshd_config)
+# root over SSH with the keys in banana/ssh/authorized_keys; a password only on ROCKNIX's USB network (usb-debug)
+PasswordAuthentication no
+KbdInteractiveAuthentication no
+Include /etc/ssh/sshd_config
+Match LocalAddress 169.254.170.2 Address 169.254.170.0/24
+	PasswordAuthentication yes
+# sshd@.service.d/banana.conf  (image: /usr/lib/systemd/system/; sideload: /storage/.config/system.d/, then daemon-reload)
+[Service]
+ExecStart=
+ExecStart=-/usr/sbin/sshd -i -f /usr/share/banana/rocknix/sshd_config $SSH_ARGS
--- a/system/rootfs/usr/libexec/banana/ssh  (systemd branch; same two lines in usb-debug's up/down)
-        setting ssh.enabled 1; systemctl start sshd ;;
-    down) systemctl stop sshd; setting ssh.enabled 0 ;;
+        setting ssh.enabled 1; mkdir -p /storage/.cache/services; touch /storage/.cache/services/sshd.conf; systemctl start sshd ;;
+    down) systemctl stop sshd; rm -f /storage/.cache/services/sshd.conf; setting ssh.enabled 0 ;;
```
The first-obtained value wins in `sshd_config`, so the lines before `Include` override ROCKNIX's. In the sideload
kit, the `sshd_config` must sit outside the overlay, for example at `/storage/.config/banana/sshd_config`, because sshd
runs outside `banana-ns`. In `usb-debug`, only touch `sshd.conf` (don't set `ssh.enabled`), and if `usbgadget address`
reports a subnet other than 169.254.170.0/24, use that one. Never leave `rocknix` reachable from the Wi-Fi.

## NET-04: CONFIRMED (high)

`runemu.sh:305-307` appends `network_cmd_enable`/`network_cmd_port` on dual-screen devices. RetroArch at
`f726f0955afe` has `network_cmd_bind_address`, and an empty value binds every interface (`command.c:378-393`, the
quoted comment is genuine). `LOAD_CORE`, `SAVE_STATE_SLOT`, `GET_FRAME` and `QUIT` are in the command table
(`command.h:1246-1312`). RetroArch's main config is `/storage/.config/retroarch/retroarch.cfg`
(`RETROARCH_TEMP_CONFIG`, `runemu.sh:40`), and the append file doesn't set a bind address, so the fix in `run-rocknix`
works and survives RetroArch saving its config on exit. `ra-netcmd` sends to 127.0.0.1 only, so the panel keeps
working. ROCKNIX's `lowerdeck/ra_proxy.py` (4874) listens on 127.0.0.1 and is not a further exposure.

## NET-05: DOWNGRADE (medium), with a corrected fix

The mechanics are right (`update:433,455,466,91`). But verify-03-05 on SYS-09 already found that share write access
is root-equivalent (`roms/ports/*.sh`, `.pc`, local update packages). NET-05 needs the same access, and its result
still needs the owner to tap Download and Update. It is one more path under NET-06, and NET-06's fix closes the
network side. Keep it as hardening. Two corrections:
1. **The fix breaks `ui/tests/ota.sh`.** It serves feeds and packages from `http://127.0.0.1:<port>/<dir>/`, so a
   hard-coded GitHub prefix plus `--proto =https` fails every download case.
2. **`host_of` doesn't exist.** SYS-08's `auth_for` was not applied, and verify-03-05 kept it optional.
```diff
--- a/system/rootfs/usr/libexec/banana/update
+# where a .check (a card file the share can write) may send a download: BananaOS's releases, the beta folder,
+# and, for a test's own feed (BANANA_UPDATE_FEED), that feed's folder
+allowed() {
+    case $1 in https://github.com/JorreFog/BananaLinux/releases/download/*) return 0 ;; esac
+    [ $CHANNEL = beta ] && case $1 in "${BETA_FEED%/*}/"*) return 0 ;; esac
+    [ -n "$BANANA_UPDATE_FEED" ] && case $1 in "${FEED%/*}/"*) return 0 ;; esac
+    return 1
+}
 # download), after F/URL/SUMS are read:
+    allowed "$URL" && allowed "$SUMS" || dfail "the check's download address isn't BananaOS's: Check for updates again"
```
Leave `--proto` out of `CURL`. Add `--proto-redir =https` only when `BANANA_UPDATE_FEED` is empty, if you want it at
all. The review's `beta_auth` is correct as written (it matches the line `beta-login` writes, `update:502`). Put it
after line 54, before `AUTH` is set at :91. Add the `/*.beta/` and `/*.check/` vetoes. Add the review's test cases (a)
to (c) to `ota.sh` and check that the existing cases still pass.

## NET-06: CONFIRMED-WITH-CORRECTED-FIX (high, with sharing on and the default login)

Confirmed: `share:75-77`, `settings.cpp:6664-6667`, and `run-port:32` (`setsid bash "$1"`). The password should be
made by the share script and kept in `banana/accounts.conf` on the card. That keeps it across OTA updates (they write
the other slot, never `/data`). The share already vetoes the file, and the menu already reads it there. Corrections:
1. **Settings would pre-fill the placeholder as the password.** `startEntry(ENTRY_SMB_PASS, ..., sharePassword())`
   (`settings.cpp:6744`) would offer "(made when sharing starts)" for editing. Pre-fill `account("smb_password")`
   (empty) there, and use the placeholder only in help texts.
2. **Don't append onto a last line without a newline** (a file edited on a computer). Share one helper with NET-02's
   ROCKNIX branch.
3. **Drop the SMB3 encryption line.** In ksmbd-tools, `smb3 encryption = auto` is already the default (the man page),
   so the line changes nothing. `mandatory` would refuse clients that don't encrypt. `desired` isn't a value.
```diff
--- a/system/rootfs/usr/libexec/banana/share  (above the systemd branch)
+# the share's password: the one chosen in Settings, else one made for this card once and kept in accounts.conf
+# (the share never shows that file; Settings shows the password)
+password() {
+    _p=$(acct smb_password)
+    if [ -z "$_p" ]; then
+        _p=$(tr -dc 'a-km-z2-9' < /dev/urandom | head -c 10)
+        _f=${BANANA_DATA:-/data/banana}/accounts.conf
+        [ -s "$_f" ] && [ -n "$(tail -c 1 "$_f")" ] && echo >> "$_f"
+        printf 'smb_password = %s\n' "$_p" >> "$_f"
+    fi
+    echo "$_p"
+}
-        p=$(acct smb_password); [ -n "$p" ] || p=linux
+        p=$(password)
--- a/ui/src/settings.cpp
-		return p.empty() ? "linux" : p;
+		return p.empty() ? "(made when sharing starts)" : p;
-			startEntry(ENTRY_SMB_PASS, "File sharing password for", pw, entryBack, sharePassword());
+			startEntry(ENTRY_SMB_PASS, "File sharing password for", pw, entryBack, account("smb_password"));
```
Also update the share line in `system/rootfs/etc/banana/README.txt`. A card upgraded without `smb_password` gets a new
password at its next `share up`. That is intended, but say so in the release notes. The review's warning line on the
share row is fine.

## NET-07: CONFIRMED (medium)

Spot-checked. `[ports] ext = sh` is the first extension (in both `systems.conf` and `board/thor/systems.conf`).
`gameFolders()` skips only zip/7z/rar/app, so `x.sh` lands in `roms/<ports>`. The PIN is `%04u` of `rd() % 10000`, and
`bshare.cpp:575-576` compares it with no rate limit. The fix list is sound. The skip list must also contain anything
else a launcher runs directly (`sh` and `pc` are the ones present now).

## NET-08: CONFIRMED (medium)

Spot-checked. `sync.cpp:643` sends the Bearer token. `:1639` builds `http://<ip>:<port>` for Romhost. `doSync`'s auto
path (`:1779-1783`) checks only the setting. The gateway-MAC check is a reasonable heuristic. It is not
authentication, so keep step 2 (the server's ID) as the real check.

## NET-09: CONFIRMED (low)

Spot-checked. The last announcement wins, and the certificate isn't compared with the fingerprint. The fix is sound.

## NET-10: CONFIRMED (low)

Spot-checked. `BR2_PACKAGE_WPEWEBKIT=y` with no sandbox option, and `run-browser:16` runs `cog` under the root menu.
Before relying on the sandbox, check that the Thor kernel config has the namespaces bubblewrap needs.

## Further issues found (not in the review)

- **Buildroot `usb-debug` cable SSH doesn't work** (no host key, see NET-01). **The computer gets no address**
  (`udhcpd` isn't in BusyBox). Both are fixed by NET-01's corrected diff. The Thor's cable SSH needs both before M0's
  "ssh over USB" step.
- **ROCKNIX `usb-debug`'s `systemctl start sshd` has no effect** unless SSH is already on (`sshd.conf` condition). This
  is fixed by NET-03's corrected diff.

## Summary

| ID | Review severity | Verdict | Final severity |
|---|---|---|---|
| NET-01 | critical | CONFIRMED-WITH-CORRECTED-FIX (`TCPREMOTEADDR`, not `TCPREMOTEIP`; gate the /24; add UDHCPD; no opt-in during bring-up; latent until the host key is fixed, so land both together) | critical |
| NET-02 | critical | CONFIRMED-WITH-CORRECTED-FIX (per-handheld password, not `linux`; username map on /storage) | critical |
| NET-03 | high | CONFIRMED-WITH-CORRECTED-FIX (keep the password on the USB network via `Match LocalAddress ... Address ...`; same `sshd.conf` fix in usb-debug) | high |
| NET-04 | high | CONFIRMED | high |
| NET-05 | high | DOWNGRADE (subsumed by NET-06; the fix must keep `ota.sh` working; `host_of` doesn't exist) | medium |
| NET-06 | high | CONFIRMED-WITH-CORRECTED-FIX (entry pre-fill; newline guard; drop the no-op SMB3 line) | high |
| NET-07 | medium | CONFIRMED (spot-checked) | medium |
| NET-08 | medium | CONFIRMED (spot-checked) | medium |
| NET-09 | low | CONFIRMED (spot-checked) | low |
| NET-10 | low | CONFIRMED (spot-checked) | low |
