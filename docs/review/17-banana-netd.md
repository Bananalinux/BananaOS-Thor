# 17: banana-netd, an event-driven Wi-Fi daemon for the Buildroot images

banana-netd replaces the polling parts of `usr/libexec/banana/wifi` on the Buildroot images. Today only
`banana_thor_defconfig` selects it (line 83; `buildroot/Config.in` line 5 sources the package). The RG DS defconfigs
don't: they keep the script until the daemon has been tested on that hardware (its 10-wifi `sleep unload` path is
covered by the host tests). The ROCKNIX image (`HW_SERVICES=systemd`, `wifi-nm`) is not touched. banana-ui needs no
change: it keeps calling the `wifi` script, which forwards to the daemon when the daemon is installed.

Files:
- `system/banana-netd/banana-netd.c`: the daemon and its client, about 1,550 lines of C. It uses libc only, with no
  D-Bus and no libwpa_client.
- `system/banana-netd/Makefile`: `make`, `make install`, `make check`.
- `system/banana-netd/tests/`: `run.sh`, `fake-wpa.py`, `nlsend.py`, `fake-udhcpc.sh`.
- `buildroot/package/banana-netd/{Config.in,banana-netd.mk}`: a local-site generic package, like bananad. It selects
  wpa_supplicant with its control interface (`_CTRL_IFACE`) and `_AUTOSCAN`.
- `system/rootfs/usr/libexec/banana/wifi`: forwarding when the daemon runs, plus an `online` hook.
- `system/rootfs/etc/banana/sleep.d/10-wifi`: forwarding when the daemon runs.

## Design

The daemon is one process that sleeps in `poll()`. It owns two children: wpa_supplicant (run in the foreground, so
it is supervised and not daemonised) and udhcpc. It wakes for six things:

| Source | What it carries |
|---|---|
| rtnetlink (`RTMGRP_LINK`, `RTMGRP_IPV4_IFADDR`) | wlan0 appearing or going (`RTM_NEWLINK`/`DELLINK`, also a rename), wlan0's IPv4 address coming or going |
| wpa_supplicant's control socket, ATTACHed | `CTRL-EVENT-CONNECTED`, `-DISCONNECTED`, `-SSID-TEMP-DISABLED` (reason `WRONG_KEY` and others), `-SCAN-RESULTS`, `-SCAN-FAILED` |
| signalfd | SIGCHLD (wpa_supplicant, udhcpc or a hook leaving), SIGTERM/SIGINT (clean stop), SIGHUP (reload wifi.conf) |
| its own socket, `/run/banana/netd.sock` | commands from `banana-netd ctl …` |
| inotify on wpa_supplicant's socket directory, while it runs | its control socket created again under the same name (see "The control socket" below) |
| a timer, only while one is pending | backoffs, DHCP grace, scan wait, start-up probe, a "." to a client kept waiting |

When nothing is pending, the poll timeout is infinite.

**Waiting for the interface (SYS-05).** The netlink socket is opened before `/sys/class/net/wlan0` is checked, so an
interface that appears between the two is not missed. `up` with no wlan0 answers `OK (waiting for wlan0)` and keeps
"desired on". wpa_supplicant starts when `RTM_NEWLINK` for wlan0 arrives, however late that is. A late ath12k on the
Thor therefore still connects, with no fixed sleep and no retry loop. Only messages from the kernel (sender port 0)
are taken, and each is length-checked.

**Lost netlink messages (ENOBUFS).** When a burst overflows the socket's buffer, the kernel drops messages and the
next read says ENOBUFS. The daemon reads what is still queued (older messages), then asks the kernel for the whole
picture on a socket of its own: an `RTM_GETLINK` dump and an IPv4 `RTM_GETADDR` dump (asked again up to 3 times on
`NLM_F_DUMP_INTR`). From them it sets wlan0's presence, its **index** (a module reloaded during the overflow gives a
new one) and whether it has an address. An address counts only while the daemon's udhcpc runs, since one a stopped
udhcpc left behind is not ours (see DHCP). A change is acted on as if its message had come: wlan0 appearing starts
wpa_supplicant, and an address appearing while connected runs the online hook. A line in the log says what was read
again.

**wpa_supplicant.** The daemon writes `/run/banana/wpa.conf` with the globals only: `ctrl_interface`,
`update_config=0`, `autoscan=exponential:3:300`, and wifi.conf's own global lines such as `country=`. It then sends
each network block over the control socket: `ADD_NETWORK`, then `SET_NETWORK <id> <key> <value>` for each key, then
`ENABLE_NETWORK` for each block not marked `disabled=1`.

The **SSID is always sent as hex**. The daemon decodes wifi.conf's value the way wpa_supplicant 2.11's
`wpa_config_parse_string` does: `"…"` is raw bytes up to the last quote, `P"…"` goes through the same rules as
`printf_decode` (`\\ \" \n \r \t \e`, `\x` with two hex digits or one, `\ooo` up to three octal digits wrapping at 256;
any other escape, and `\x` with no digit, lose the backslash; a backslash at the very end is dropped), and anything
else is hex. In both quoted forms the closing quote must end the value (`"abc"x` is refused, as wpa_supplicant
refuses it). The result is re-encoded as hex, which is correct for any bytes, including NUL, quotes, `#`, newline,
0xff and UTF-8. Comment stripping also follows wpa_supplicant: a `#` after the last quote starts a comment. A line
longer than 1022 bytes is skipped whole and logged; its tail is not read as a line of its own. Other keys pass
through verbatim, so `psk`, `key_mgmt=SAE`, `ieee80211w`, `scan_ssid`, `bssid` and anything else a hand-written
block holds still work. When wpa_supplicant rejects a key, only that key is lost, never the whole file; the old
script's concatenated wpa.conf made wpa_supplicant refuse to start. Passwords are never logged.

**Priorities.** wpa_supplicant reads `priority=` with `strtol(v, &end, 0)` into an `int`: decimal, `0x` hex or `0`
octal, nothing after the number, and a value that doesn't fit wraps. The daemon parses it the same way and then
clamps it: anything beyond ±1,000,000 counts as 1,000,000, at both ends. A hand-written `2147483647` means "first",
and SETX-10's overflow in Settings (`top + 1` wrapping to `-2147483648`) also meant "first". Among equal priorities
the block earlier in the file wins, and Settings puts the network it joins or prefers there. The daemon sends the
clamped number to wpa_supplicant, so wpa_supplicant's own ordering agrees with the daemon's choice. A value that is
not a number is not sent (priority 0) and is logged. The 1,000,000 matches the clamp the SETX-10 fix applies in
`ui/src/wifi.cpp`, so a block Settings writes as `top + 1` above a clamped hand-written top also comes first.

**The control socket.** The daemon uses two datagram sockets, as wpa_ctrl does: one for requests and one ATTACHed
for events. Replies and events therefore never mix. If a request times out, its late reply is drained before the next
request is sent. wpa_supplicant 2.11 re-creates its control socket at the same path when a send to any monitor fails
with ENOBUFS or EAGAIN (`wpas_ctrl_iface_reinit`), and it detaches a monitor after more than 10 failed sends. Neither
is signalled to the daemon, whose sockets stay connected to the old socket. The daemon recovers in four ways:
- inotify on the socket directory sees the socket created again while wpa_supplicant runs;
- a request whose send fails (the old socket is gone) gets the same treatment, and is then sent once more;
- `wake` re-ATTACHes (ATTACH on an attached monitor only updates it);
- `status` (Settings polls it every 1.5 s) compares wpa_supplicant's `wpa_state` with what the events said, after
  reading any event already queued. If they disagree (COMPLETED or another SSID while "disconnected", or
  DISCONNECTED, INACTIVE, SCANNING or INTERFACE_DISABLED while "connected"), it re-ATTACHes. A roam's in-between
  states don't count.

In each case both sockets are opened again (or the monitor is ATTACHed again) and the state is read back from
`STATUS`. COMPLETED runs what a CONNECTED event would run: DHCP, the online hook, a new network's address asked
again. Not connected runs what a DISCONNECTED event would run: the DHCP grace and the reconnect backoff. Only a
wpa_supplicant that can't be reached this way counts as hung (ND-02) and is restarted.

**`restart` (what Settings calls after it joins or prefers a network).** The daemon answers at once, then reloads the
networks in place, without killing wpa_supplicant. It then runs `SELECT_NETWORK` on the highest-priority block, which
is the one Settings just put first. When that network connects, fails (`SSID-TEMP-DISABLED`) or 25 s pass, the daemon
runs `ENABLE_NETWORK` on the rest. A wrong password therefore falls back to the previous network, as the old full
restart did through priorities. The daemon also sends `AUTOSCAN exponential:3:300` to reset the autoscan backoff. A
`restart` while wpa_supplicant is still starting is remembered: once it answers, the networks are loaded with the
same `SELECT_NETWORK`.

**`reload` and SIGHUP** answer at once and compare wifi.conf's bytes with what was last loaded. If the file is
unchanged, nothing is sent ("wifi.conf unchanged: networks kept"), so the connection is not dropped by
`REMOVE_NETWORK all`. A changed file is loaded as above, without the `SELECT_NETWORK`.

**DHCP.** The daemon keeps the image's BusyBox `udhcpc` with `/usr/share/udhcpc/default.script`, run as
`udhcpc -f -t 5 -A 10 -i wlan0 -p /run/banana/udhcpc.pid -s …` as a supervised child. It does not use a DHCP client
of its own, because it does not need one:
- udhcpc already handles lease, renew and rebind timers.
- default.script already sets routes and resolv.conf.
- Neither would get better by being rewritten.

The gain comes from how the daemon drives udhcpc:
- After `CTRL-EVENT-DISCONNECTED`, udhcpc keeps running for a grace period of 10 s. If the network comes back within
  it, the daemon sends udhcpc `SIGUSR1`. That is a renew: one REQUEST/ACK, with the same address kept, instead of
  killing it and doing a full DISCOVER as the script did.
- After the grace period, udhcpc is stopped. BusyBox udhcpc runs no `deconfig` on SIGTERM (only with `-R`), so the
  address and its routes stay on wlan0 until the next udhcpc's `deconfig`. The daemon no longer counts that address
  as its own (`address=no`), so the online hook waits for the next lease's `RTM_NEWADDR` (ND-03). `ip addr` still
  shows the stale address while disconnected. Releasing it (SIGUSR2 before SIGTERM at the end of the grace) is
  left open, because it changes behaviour on the network.
- When the connection comes back on **another** network (Settings joined a new one within the grace, or a drop and a
  switch), the old lease is not renewed: udhcpc is restarted for a new DISCOVER (ND-04).
- If udhcpc dies, it is restarted with a backoff of 1, 2, 4 … 60 s.
- Once wlan0 has an IPv4 address (`RTM_NEWADDR`) while connected, the daemon runs the online hook once per connection:
  `/usr/libexec/banana/wifi online`. That hook does the same ntpd, `update check --daily` and `banana-sync --auto wifi`
  calls the script's CONNECTED branch did.

**Reconnect and backoff.** Scanning while nothing known is in reach is still wpa_supplicant's
`autoscan=exponential:3:300`, as before. Its timers live inside wpa_supplicant and cost the daemon nothing. On top of
that:
- wpa_supplicant dying (or never opening its socket within 10 s) restarts it after 1, 2, 4 … 60 s. The backoff resets
  on connect or on an explicit `up`.
- After a disconnect, at 5, 10, 20 … 300 s, the daemon reads `STATUS`. Only if wpa_supplicant has stopped trying by
  itself (`DISCONNECTED`/`INACTIVE`, for example after a deauth it took as final) does the daemon send `RECONNECT`. In
  the normal case this is one cheap request per backoff step, and the steps stop as soon as the network connects.

**Sleep and wake** (called by `sleep.d/10-wifi`). Both are **answered at once** and their work is done after the
answer, so the hook never waits on wpa_supplicant. bananad runs `pre` hooks synchronously, so a hung wpa_supplicant
used to hold the suspend up for 40 s per call.
- `sleep`: `DISCONNECT`, a clean deauthentication, so the access point does not keep a stale association, and no
  reconnect is attempted while asleep. udhcpc is kept, with no grace timer. A wpa_supplicant restarted while asleep
  (after a hang) is sent `DISCONNECT` as soon as it answers, so it doesn't connect before the wake.
- `sleep unload` (a profile with `HW_WIFI_MODULE`, the RG DS): the same, plus udhcpc stopped and wpa_supplicant
  terminated (SIGKILL after 2 s). The hook then waits up to 5 s for `supplicant=stopped` in `/run/banana/wifi-state`
  before `modprobe -r`. It reads the file, not the socket, so a daemon that doesn't answer costs those 5 s at most.
- `wake`: the event monitor re-ATTACHed and the state read again, `AUTOSCAN` reset to 3 s (not wherever it had backed
  off to), `RECONNECT`, and a renew of the kept lease once connected. After an unload, wpa_supplicant starts on the
  `RTM_NEWLINK` that the hook's `modprobe` causes, with no 0.5 s polling loop. The daemon remembers that Wi-Fi was on,
  so `wifi-was-up` is not needed on this path.

**The client** (`banana-netd ping`, `ctl …`). Every call is bounded. Connecting and sending the command get 2 s
together (`SO_SNDTIMEO`, which also bounds `connect()` on a full listen backlog). Then the answer gets 2 s for each
part, with 20 s at most in all. A command that waits on the radio (`up` until wpa_supplicant answers, at most 8 s;
`scan` until its results, at most 12 s; `down` until wpa_supplicant has gone, at most 6 s) is sent a `.` every second
by the daemon meanwhile, and the client skips the dots. A stopped, swapped-out or wedged daemon therefore costs a
caller 2 s, not 40. While a daemon is starting (it holds its lock, but its socket isn't listening yet), the client
retries within the same 2 s. `banana-netd alive` exits 0 when a daemon holds its lock (`/run/banana/netd.lock`, a
POSIX record lock tested with `F_GETLK`, so asking never takes it from a daemon that is starting), answering or not.
The daemon refuses to start, and the client to run, when a path doesn't fit a socket address (108 bytes), instead of
silently using a truncated one.

**Status the UI reads (no ui/src change).**
- `wifi status` gives wpa_supplicant's own `STATUS` reply, byte for byte as `wpa_cli status` printed it. That includes
  `ssid=` escaped by `wpa_ssid_txt`, which `wifi::unescape` reads, and `ip_address=`. It prints nothing while
  wpa_supplicant is not running, as before.
- `wifi scan` gives wpa_supplicant's `SCAN_RESULTS` after `CTRL-EVENT-SCAN-RESULTS`, or after 10 s. The script used a
  fixed 3 s sleep, plus up to 6 more seconds when cold.
- `wifi test` stays in the script, unchanged. It uses `wpa_cli` against the same control socket.
- `/run/banana/wpa.pid` and `/run/banana/udhcpc.pid` are written by the daemon, so `wifi test` and older hooks find
  them.
- `/run/banana/time-synced` is written by the online hook, as before.
- New: `/run/banana/wifi-state` (also `banana-netd ctl state`) holds `desired`, `interface`, `supplicant`,
  `connection`, `ssid`, `address`, `asleep`, `error` (for example `wrong_key`) and `error_ssid`. It is written only
  when something changes.

**Smallest optional UI change (not made).** Settings could read `error=wrong_key` and `error_ssid` from
`/run/banana/wifi-state` in its 1.5 s status poll. It could then say "Wrong password" within a few seconds, instead of
waiting out its 30 s join timeout (`settings.cpp`, the `!joining.empty() && now - joinStart > 30000` branch). Nothing
else in the UI would benefit.

**The `wifi` script and `10-wifi` as thin clients.** Both decide by `banana-netd alive` (the daemon's lock), not by
whether it answers. A daemon that is slow or stopped still owns Wi-Fi: it gets a `ctl` that gives up after 2 s, and
the script's own wpa_supplicant, udhcpc, `killall` and `modprobe -r` path never runs beside it. That path runs only
when no daemon holds the lock (not installed, `BANANA_NETD=0`, or crashed).
- When `/usr/bin/banana-netd` is executable (and `BANANA_NETD` is not `0`), `up`, `restart` and `scan` start the daemon
  if none is alive (`banana-netd -d`, under the existing `wifi.lock`, which returns once the socket listens) and
  then `exec banana-netd ctl "$@"`.
- `down` and `status` forward when a daemon is alive. Otherwise they keep the script's own behaviour.
- `wlan0 CONNECTED|DISCONNECTED` from a leftover `wpa_cli -a` exits at once while the daemon runs, so two DHCP clients
  never run.
- `10-wifi pre` costs the suspend about 2 s for the `ctl`, plus up to 5 s for wpa_supplicant to go where a module is
  unloaded. The old path cost up to 80 s (ND-05).
- When the daemon starts and finds a wpa_supplicant already answering on `/run/wpa_supplicant/wlan0`, it TERMINATEs
  that instance first.
- rcS, rcK and banana-ui are unchanged: rcS's `wifi up &` starts the daemon, and rcK's `wifi down` stops Wi-Fi.
- With `BANANA_NETD=0`, or with the package left out, everything behaves exactly as before.

## Tested on the host

Run `sh system/banana-netd/tests/run.sh` (or `make -C system/banana-netd check`). As root, the test re-executes
itself under `unshare -m` with a private tmpfs on `/run/banana`, and then also tests the script starting the daemon
and `sleep.d/10-wifi`. As non-root, those two parts are skipped and the rest runs.

The fakes:
- `fake-wpa.py` speaks the control protocol and sends the events. Its radio world is a file of
  `<ssid hex> <password>` lines.
- `nlsend.py` sends real `rtnetlink` messages (`nlmsghdr`, `ifinfomsg` or `ifaddrmsg`, rtattrs) to the daemon's
  `BANANA_NETD_FAKE_NETLINK` socket. The daemon parses them with the same code as the kernel's messages.
- `fake-udhcpc.sh` "binds" and sends `RTM_NEWADDR`.

All checks pass as root and as `nobody`. They also pass with an `-fsanitize=address,undefined
-fno-sanitize-recover=all` build. `system/tests/*.sh` all still pass. The daemon builds warning-free with gcc `-Wall
-Wextra` for x86-64 and aarch64 (`aarch64-linux-gnu-gcc`). Clang gives one `-Wsign-compare` note inside the
`NLMSG_OK` macro, which is the standard idiom. The fake wpa_supplicant also takes two test-only requests: `REINIT`
re-creates its control socket the way `wpas_ctrl_iface_reinit` does, and `DETACHALL` drops every monitor silently.
`FAKE_WPA_START_DELAY_FILE` slows its start for one run.

| Case | What is checked |
|---|---|
| Late interface | `up` with no wlan0 answers at once. No wpa_supplicant is started. `RTM_NEWLINK` leads to connected in about 0.35 to 0.5 s with the fake (whose start delay is 0.1 s and connect delay 0.2 to 0.3 s). wpa.pid and udhcpc.pid are written. The online hook runs exactly once. `status` has `wpa_state=COMPLETED`, `ssid=`, `ip_address=`. wpa.conf holds the globals (`country=GB`) and no network blocks. A `#` inside a quoted psk is kept, a trailing comment is dropped. |
| Connect and scan | The SSID arrives as its bytes. psk is set. `scan` returns `SCAN_RESULTS` after the event. |
| Wrong password | `restart` selects the new top network. `SSID-TEMP-DISABLED reason=WRONG_KEY` gives `error=wrong_key error_ssid=Cafe 2`, then the daemon falls back to the previous network. With the right password, `restart` connects and clears the error. |
| Network lost and back | Back within the grace: `SIGUSR1` renew, same udhcpc, no new start. Back after the grace: udhcpc stopped, address dropped, a new udhcpc on reconnect. |
| UTF-8 and odd bytes | The fake decodes what it received and compares the exact bytes for each SSID: `"🍌 Banana"`, `"Café "Corner""` (raw UTF-8 with quotes inside quotes, as Settings writes it), hex `00ff0a22235c` (NUL, 0xff, newline, quote, `#`, backslash), `P"tab\there\x01\\end\""`, `"hash#tag"`. Connected to the emoji network, `status` prints `ssid=\xf0\x9f\x8d\x8c Banana` as wpa_cli would. **banana-ui's own parser (`ui/src/wifi.cpp`, compiled into the test with g++) reads the daemon's `status` and `scan` back to the right UTF-8 names and the address.** |
| Sleep/wake, module kept (Thor) | `DISCONNECT` sent. wpa_supplicant stays. udhcpc is kept across a sleep longer than the grace. `wake` sends `RECONNECT` and the lease is renewed (not a new DISCOVER). Reconnected about 0.25 s after `wake`. The online hook runs again. |
| Sleep/wake, module unloaded (RG DS) | `sleep unload` returns after wpa_supplicant has exited. wpa.pid is removed. udhcpc is stopped. `wake` with no wlan0 starts nothing. `RTM_NEWLINK` leads to connected in about 0.35 to 0.5 s. |
| wpa_supplicant dies | `kill -9` is noticed. It is restarted after 1 s and reconnects. |
| wpa_supplicant stops trying | After a `DISCONNECT` injected from outside, the backoff reads `STATUS` and sends `RECONNECT`. |
| down | wpa_supplicant and udhcpc are gone, wpa.pid and the control socket are removed, `status` is empty. SIGTERM removes the daemon's socket. |
| `wifi` script | `up`, `status`, `scan` and `down` are forwarded. `status` output is identical to the daemon's. `wlan0 CONNECTED` runs no udhcpc beside the daemon. `BANANA_NETD=0` gives the script's own path. As root: `wifi up` with no daemon starts it (`-d`) and connects. |
| `sleep.d/10-wifi` (root) | `HW_WIFI_MODULE=` (Thor): `pre` leads to asleep with wpa_supplicant kept, `post` reconnects. With a module (`printk`, which is always in /sys/module, and a modprobe stub): `pre` runs `sleep unload`, waits for wpa_supplicant to stop, then runs `modprobe -r` and the `wifi-unloaded` marker. `post` runs `modprobe`, removes the marker, wakes and reconnects. **With the daemon SIGSTOPped**: `pre` takes about 7 s (2 s for the `ctl`, 5 s waiting for wpa_supplicant), runs no `killall`, `wpa_cli` or `ip link` (stubs), and still unloads the module. The resumed daemon then takes the queued `sleep unload`. |
| Other network within the grace (ND-04) | `restart` to another network: udhcpc is restarted, not SIGUSR1-renewed. |
| Online hook after the new lease (ND-03) | With a BusyBox-faithful fake udhcpc (no deconfig on SIGTERM), the hook runs after `bound`, never before. |
| Wake while connected (ND-01) | 0 CPU ticks in the second after the old grace would have passed. |
| wpa_supplicant hangs (ND-02) | SIGSTOP it: `restart` is answered in a few ms, the daemon answers again within the 3 s request timeout, and wpa_supplicant is replaced and reconnects. |
| Idle clients (ND-07) | 16 connections that never send a command are closed after 5 s, and `ping` works again. |
| Re-created control socket (ND-06) | `REINIT`: the daemon logs "re-created: opened again", the next DISCONNECTED and CONNECTED are heard, and wpa_supplicant keeps its pid. `DETACHALL`, then the network lost: `status` finds it and re-ATTACHes. `DETACHALL`, then `wake`: the next disconnect is heard. |
| wifi.conf corner cases (ND-12, SETX-10) | `priority=-2147483648` (first block) and `2147483647` both become 1,000,000, and `restart` selects the first one and connects to it. `0x10` becomes 16, `99999999999` becomes 1,000,000, `-5` stays, and `7x` is not sent. A 1023-byte comment whose tail is `priority=99` is skipped and logged. `P"a\qb\x4\777\"` reaches wpa_supplicant as `61 71 62 04 ff`. `"trailing"x` is refused. |
| reload (ND-12) | `reload` and SIGHUP with wifi.conf unchanged send no `REMOVE_NETWORK` and keep the connection. A changed file is loaded. |
| restart while starting (ND-12, ND-05) | With wpa_supplicant taking 3 s to open its socket, `ctl restart` answers `OK` after about 3 s (the client kept alive by the dots past its 2 s bound), and `SELECT_NETWORK` follows. |
| Bounded clients (ND-05) | Daemon SIGSTOPped: `ping` and `ctl state` give up after about 2 s (exit 3). With the listen backlog full as well, `ping` still gives up within 3 s. `alive` says it runs. `wifi status` and `wifi wlan0 CONNECTED` run none of the script's own commands. |
| sleep/wake answered at once (ND-05) | wpa_supplicant SIGSTOPped: `ctl sleep` answers in under 1 s. The hung wpa_supplicant is replaced while asleep, and the new one stays disconnected until `ctl wake`, which also answers in under 1 s and reconnects. |
| Paths too long (ND-12) | A 140-byte `BANANA_NETD_RUN`: `-f` and `ctl` exit 2 with a message, and nothing is created. |
| Kernel netlink (root, ND-08) | A private network namespace: a forged `RTM_NEWLINK` from a process is dropped, and a veth's real `RTM_NEWLINK`/`DELLINK` are heard. |
| Lost netlink messages (root, ND-11) | A private network and mount namespace with sysfs, a veth as the interface, a 1-byte receive buffer, and a udhcpc stub that adds a real address. The daemon is SIGSTOPped while 40 veth pairs are created (overflow) and the address is flushed: on resume the address is `no`. Stopped again, 40 more pairs, the interface deleted and created again (a new index) with its address: on resume the address is `yes`, the log has the new index, and the online hook has run exactly once. |

Not tested on the host:
- the real wpa_supplicant 2.11 and BusyBox udhcpc. The fake follows their behaviour as read in their source:
  hex/quoted/`P""` values, `ADD_NETWORK` numbering, FAIL-BUSY, event formats, and the control socket re-created at
  the same path;
- SIOCSIFFLAGS (skipped in fake mode, so a host's own wlan0 is never touched).

## Wakeups and connect time, compared with the script

Wakeups were measured with strace on the daemon against the fakes:

| | Script (wpa_cli -a) | banana-netd |
|---|---|---|
| Connected, nobody asking | wpa_cli's action loop PINGs wpa_supplicant every `ping_interval` (5 s), so about 0.2 wakeups/s in wpa_cli plus 0.2/s in wpa_supplicant | **0** (20 s strace: 0 poll returns, 1 syscall) |
| Disconnected, nothing in reach | the same 0.4/s, plus autoscan | autoscan's scan events (about 1 per scan, backing off to every 300 s), plus the reconnect check at 5, 10, 20 … 300 s (20 s strace: 7 returns, mostly the disconnect itself) |
| Settings' Network page (status every 1.5 s) | sh + hw.conf + wpa_cli process each time | sh + hw.conf + the `banana-netd ctl` client, with 3 poll returns in the daemon per request. About the same cost. banana-ui could call `banana-netd ctl status` directly to skip the sh, but that is not needed. |
| Wi-Fi off | nothing runs | the daemon idles in poll() (0 wakeups), or does not run at all if Wi-Fi was never switched on this boot |

Expected connect time:

| | Script | banana-netd |
|---|---|---|
| Thor boot, ath12k up more than 5 s after rcS's `wifi up` | **never** (SYS-05) | wpa_supplicant starts on `RTM_NEWLINK`, then about 1 to 3 s to associate, plus DHCP |
| RG DS boot | 0 to 0.5 s polling, wpa_supplicant -B, wpa_cli -a start, then on CONNECTED a sh, then udhcpc | the same steps with no polling and no extra sh. Tens of ms saved, not seconds. |
| RG DS wake (module unloaded) | `modprobe`, `wifi up` (0.5 s polling for wlan0), wpa_supplicant, full DHCP DISCOVER | `modprobe`, `RTM_NEWLINK`, wpa_supplicant (no polling loop), autoscan reset to 3 s, full DHCP (the lease cannot outlive the unload) |
| Thor wake (module kept) | nothing explicit. wpa_supplicant notices the disconnect itself. The `DISCONNECTED` action killed udhcpc, and `CONNECTED` started a new one (full DISCOVER). | `RECONNECT` at once, autoscan from 3 s, **renew** of the kept lease (one REQUEST/ACK, same address): typically 1 to 3 s less before the network is usable |
| Short drop (roam, AP reboot under 10 s) | udhcpc killed, then a full DISCOVER | renew, same address. Open TCP connections (a sync, a download) can survive. |
| Wrong password | silent. Settings times out at 30 s. | `error=wrong_key` in wifi-state within one attempt. Settings still times out at 30 s unless it reads the file (see above). |

## Test checklist on hardware

AYN Thor (Buildroot image, `HW_DEVMGR=udev`, `HW_WIFI_MODULE=`):
1. `ls -l /usr/bin/banana-netd`, then `banana-netd ping && banana-netd ctl state` after boot with a saved network.
   Expect `connection=connected` and `address=yes`.
2. `grep banana-netd /run/banana/messages`. Note the "wlan0 appeared" time against `/run/banana/boot-times` and the
   "connected to …, N ms after wlan0 came" line. This answers SYS-05's open question: how late ath12k is.
3. Reboot 10 times. `wifi status` should show `wpa_state=COMPLETED` every time (SYS-05's verify step).
4. Settings > Network: the list fills in about 1 to 4 s (scan-results event, not a fixed 3 s). Join a network with a
   wrong password, then check `cat /run/banana/wifi-state` for `error=wrong_key` and that the previous network comes
   back. Join with the right one.
5. Join an SSID with UTF-8 (rename a phone hotspot to `Café 🍌`). Check that it connects and that Settings shows the
   name correctly.
6. Sleep for 10 s and for 5 min, then wake. Time from wake to `connection=connected` (`banana-netd ctl state` in a
   loop over SSH). The address should be unchanged (`ip -4 addr show wlan0`), and the router's log should show a
   renew, not a new lease.
7. Switch the access point off for 5 s, then on. Wi-Fi should come back with the same address. Switch it off for
   1 min, then on: Wi-Fi comes back, with the address asked again.
8. `kill -9 $(cat /run/banana/wpa.pid)`: the daemon restarts it and reconnects within a few seconds.
9. Wi-Fi off in Settings: `pidof wpa_supplicant udhcpc` shows nothing, and `banana-netd ctl state` shows
   `desired=off`.
10. Power: with `powertop` or `perf stat -e 'syscalls:sys_enter_*' -p $(cat /run/banana/netd.pid) sleep 60`,
    connected and idle, expect 0. Compare with `BANANA_NETD=0` (the old path: wpa_cli's 5 s pings).

11. Switch the access point off for 1 min, then on. In `/run/banana/messages` and the ntpd log, the online hook (ntpd)
    runs after the new lease's "bound", and `/run/banana/time-synced` is refreshed (ND-03).
12. On network A, join network B in Settings: `ip -4 addr show wlan0` shows B's subnet within about 2 s, and
    `messages` has "another network" (ND-04).
13. Sleep with Wi-Fi on, then compare the suspend's start in bananad's log with the power press: `10-wifi pre` should
    add well under a second. With `kill -STOP $(cat /run/banana/netd.pid)` first, it should still add only about
    2 s (then `kill -CONT`) (ND-05).
14. Watch `messages` for "control socket re-created" or "events missed" lines over a day of use. Each one is a
    recovery that used to leave the state stale (ND-06). Many of them mean some other monitor (a `wpa_cli` left
    attached) is not reading.

RG DS / RG DS+ (`HW_WIFI_MODULE=rtw88_8821cs`, no udev):
1. Repeat steps 1, 3, 4, 5 and 9 above.
2. Sleep and wake 20 times, including closing the lid again within 1 s of opening it (the 10-wifi race). Wi-Fi
   should come back every time. `ls /run/banana/wifi-unloaded` should be absent once awake. `lsmod | grep rtw88`
   should show the module loaded.
3. In `/run/banana/messages`, the "connected … ms after wlan0 came" lines on wake show how long the rtw88 reload plus
   association takes.
4. Settings with Wi-Fi off, then on, then the Networks page at once (the overlap the wifi.lock comment describes): one
   wpa_supplicant (`pidof wpa_supplicant` shows one pid), and the list fills in.

## Where it is wired in

- `buildroot/Config.in` line 5: `source "$BR2_EXTERNAL_BANANA_PATH/package/banana-netd/Config.in"`.
- `buildroot/configs/banana_thor_defconfig` line 83: `BR2_PACKAGE_BANANA_NETD=y`. The RG DS defconfigs and
  `banana_universal_defconfig` don't select it yet. Adding the same line there is all it takes, after the RG DS
  checklist above has passed on hardware. Without it the wifi script keeps its own code.
- The defconfigs keep `BR2_PACKAGE_WPA_SUPPLICANT_CLI=y` (`wifi test` uses `wpa_cli`). The package itself selects
  wpa_supplicant, `_CTRL_IFACE` and `_AUTOSCAN`. udhcpc and ntpd come from BusyBox as before.

CI (optional), `.github/workflows/ci.yml`, beside the bananad sleep test:
```
      - name: banana-netd (fake wpa_supplicant and netlink)
        run: sudo sh system/banana-netd/tests/run.sh
```
The test needs python3, cc and, for the UI parser check, g++. As root it also needs `unshare`, `ip` and veth support
for the netlink parts (it says so and skips them otherwise). It runs without sudo too, but then skips the wifi
script starting the daemon, the 10-wifi part and the kernel netlink parts.

## Relation to other findings

- **SYS-05**: fixed on the Buildroot images when the package is enabled. No udev rule is needed.
- **SETX-10**: whatever priority Settings writes (wrapped or clamped), the daemon ranks networks so the one Settings
  put first is selected (see Priorities).
- **SET-08**: on the Buildroot images, a UTF-8 SSID saved as hex (today's `wifi.cpp`) or as `"…"` (the SET-08 fix)
  both reach wpa_supplicant correctly, because the daemon decodes each form and always sends hex. `wifi-nm` (ROCKNIX)
  is unchanged and still needs the SET-08 fix in `wifi.cpp`.
