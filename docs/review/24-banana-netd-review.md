# 24: banana-netd review (AREA ND)

Scope: `system/banana-netd/banana-netd.c`, its `Makefile` and `tests/*`, `buildroot/package/banana-netd/*`, and how it
is wired into `usr/libexec/banana/wifi` and `etc/banana/sleep.d/10-wifi`. The package is selected only in
`banana_thor_defconfig` (line 83). It is not in the RG DS defconfigs. Background read: 17-banana-netd.md (design
notes), SYS-05, SET-08/SETX-10, `ui/src/wifi.cpp`, NET-08, and BusyBox 1.37 `udhcpc` source (`networking/udhcp/dhcpc.c`).
For wpa_supplicant 2.11's control interface (`ctrl_iface_unix.c`), I worked from memory of the code, as noted where it
matters.

This review was allowed to fix clear, contained bugs. Eight changes were made (ND-01 to ND-04, ND-07 to ND-09 and part
of ND-10). Each is listed under its finding, and the test that now covers it is named there. Everything else is a
finding for the local agent.

How it was checked:
- Built in a scratch dir with `-O2 -Wall -Wextra` (gcc, no warnings), `aarch64-linux-gnu-gcc -Werror` (clean), clang
  (only the known `NLMSG_OK` sign-compare note) and `-fsanitize=address,undefined -fno-sanitize-recover=all`. Also built
  through the Makefile (`make`, `make install DESTDIR=…`).
- `tests/run.sh` passes as root (private `unshare -m` tmpfs on `/run/banana`; the new netlink case also uses a private
  `unshare -n`), as `nobody`, three runs in a row, and with the ASan/UBSan build. The host's real `/run/banana` was
  checked before and after: unchanged, and no test processes were left running.
- The same suite run against the **original** binary (commit 730f19b) fails the nine new checks, one or more for each
  of ND-01 to ND-04, ND-07 and ND-08. Output is quoted under each finding.
- All of `system/tests/*.sh` pass (14 scripts).
- A stress run of 40 rounds of restart + scan + status + sleep + wake, plus 4 network drops, showed fds 9 → 9, RSS
  1984 → 1984 kB and 0 zombies. Connected and idle, strace showed 1 syscall in 6 s (the resumed poll), so there are
  still no idle wakeups after the fixes.

Note: an automated "builders (work in progress): snapshot" job in this checkout committed the working tree while I was
working (commits 730d1a9 and later include some of my edits). I made no commits myself. The pre-review baseline is
`730f19b:system/banana-netd/banana-netd.c`.

---

### ND-01: `wake` while connected leaves a DHCP grace deadline set that nothing clears: the daemon spins at 100% CPU — FIXED
- Severity: medium (rare trigger, severe effect: a core pinned until the next connect or disconnect event, with battery and heat cost on a handheld)
- Location: system/banana-netd/banana-netd.c:997 (`wake`), :910 (`next_timeout`), reconcile's grace branch
- Problem: `wake` set `dhcp_grace = now + GRACE_MS + 5000` whenever udhcpc ran, connected or not. Only `on_connected`
  clears it, and reconcile acts on it only while `!connected`. But `next_timeout()` armed it with `AT(dhcp_pid &&
  dhcp_grace, …)`. Once the deadline passed while connected, `next_timeout` returned 0 on every pass, so `poll()`
  returned at once. The loop spins until a CONNECTED event happens to clear the deadline. `RECONNECT` while already
  connected is a no-op in wpa_supplicant, so no such event comes. Triggers:
  - a `wake` with no `sleep` before it reaching the daemon: two posts, a `pre` that timed out or took the script path
    (ND-05), or a manual `ctl wake`;
  - a `sleep` that landed while wpa_supplicant was still `starting`, so it connected while "asleep";
  - a `restart` from Settings while asleep.
- Evidence: original binary, connected, `ctl wake`, then 7 s of waiting gives `FAIL banana-netd: a wake while
  connected: busy loop, 99 ticks in 1 s`. A scratch repro measured 191 ticks in 2 s.
- Fix (applied): `wake` sets the grace only `if (dhcp_pid && !connected)`. `next_timeout` now uses reconcile's own
  condition, `AT(!connected && dhcp_pid && dhcp_grace, dhcp_grace)`.
- Verify: `sh system/banana-netd/tests/run.sh` should print "ok: a wake while connected: idle after (0 ticks in 1 s)". On
  the Thor: connected, run `banana-netd ctl wake` twice, wait 20 s, and `top` should show banana-netd at 0%.
- Needs hardware: no

### ND-02: A wpa_supplicant that stops answering makes the daemon deaf for minutes and is never replaced — FIXED
- Severity: medium
- Location: banana-netd.c:277 `wpa()`, :427 `load_networks`, :857 (new hang handling), the "never answered" branch in `timers()`
- Problem: every request waited up to 3 s, and nothing stopped after a timeout. `load_networks` sends
  `REMOVE_NETWORK`, then per block `ADD_NETWORK` and 3 to 6 `SET_NETWORK`s, then `ENABLE`/`SELECT` (up to 64 blocks).
  With wpa_supplicant wedged (a driver or firmware call blocking its single thread, a SIGSTOP, an ath12k firmware
  crash), one `restart`, `reload`, SIGHUP or start-up blocked the whole daemon for 3 s × requests. Two networks gave
  21 s. A full wifi.conf would take many minutes. Meanwhile:
  - no client was answered (`wifi status`, `wifi up` and the sleep hook's `ping` waited their 40 s);
  - no netlink or child event was handled;
  - afterwards the hung wpa_supplicant was kept, and the state still said `connected`.
  Related: a wpa_supplicant that never opened its socket was killed after 10 s and, because `wpa_exited` gives no
  backoff to one in `W_STOPPING`, started again at once, every 10 s for good.
- Evidence: original binary, `kill -STOP <wpa pid>`, then `ctl restart` gives `restart against a hung wpa_supplicant
  took 21018 ms` and `a hung wpa_supplicant not replaced: … supplicant=running connection=connected …`.
- Fix (applied):
  - `wpa()` sets `wpa_hung` on the first failed request while a socket is open. A timeout or a failed send both count
    (a failed send means the socket is gone, see ND-06). Later calls return NULL at once.
  - `timers()` sees `wpa_hung && wst == W_RUNNING`. It logs "stopped answering", stops udhcpc, SIGTERMs wpa_supplicant
    and closes the sockets. It moves to `W_STOPPING`, where the existing SIGKILL comes after 2 s, and sets a backoff of
    1, 2, 4 … 60 s through a new `wpa_backoff()` helper, which `wpa_exited` now uses too.
  - `wpa_close()` clears the flag.
  - `wpa_stop` also SIGTERMs when `TERMINATE` gets no `OK`.
  - The "never answered" branch also uses `wpa_backoff()`.
  The worst-case block of the main loop is now one request (3 s) instead of minutes.
- Verify: tests/run.sh "wpa_supplicant hangs" should show "restart answered in ~3000 ms, replaced and connected". On the
  Thor: `kill -STOP $(cat /run/banana/wpa.pid)`, then `banana-netd ctl restart` returns in about 3 s, and
  `/run/banana/messages` shows "stopped answering: restarted in 1 s", then "connected".
- Needs hardware: no
- Note for the developer: restarting after a single 3 s timeout is a policy choice. If ath12k turns out to block
  wpa_supplicant for more than 3 s during normal operation (watch for spurious "stopped answering" lines in step 2 of
  17's checklist), raise the per-request timeout. Do not drop the fail-fast.

### ND-03: After a long drop, or after `down` then `up`, the online hook runs before DHCP, because BusyBox udhcpc leaves its address on SIGTERM — FIXED (state); address cleanup still open
- Severity: medium
- Location: banana-netd.c:497 `dhcp_stop`, :560 `on_connected`; 17-banana-netd.md ("After the grace period, udhcpc is stopped, and the deconfig drops the address")
- Problem: BusyBox udhcpc runs `deconfig` on SIGTERM only with `-R` (`dhcpc.c` 1833: `ret0: if (opt & OPT_R)
  perform_release(…)`). The daemon does not pass `-R`. So when it stops udhcpc (grace over, `down`, `sleep unload`,
  wpa_supplicant restarting), no RTM_DELADDR comes, and `have_ip` stays 1. On the next connect, `on_connected` has
  `have_ip && !online_done` and runs `/usr/libexec/banana/wifi online` **before the new udhcpc even starts**. The hook's
  `ntpd -q` fails (no lease yet), so `time-synced` is not written this connection. `wifi-state` also showed
  `address=yes` while disconnected. The test fake hid this: it sent DELADDR on SIGTERM, which the real one doesn't.
- Evidence: original binary with a BusyBox-faithful fake (dhcp.log in order): `start bound online stop online start
  wlan0 bound`, then `FAIL … address kept after a long drop` and `FAIL … a long drop: the online hook ran before the new
  lease`.
- Fix (applied): `dhcp_stop()` sets `have_ip = 0`: the address left on wlan0 is no longer ours. The online hook then
  waits for the new lease's RTM_NEWADDR. The new udhcpc runs `deconfig` first (DELADDR) and `bound` (NEWADDR), which the
  daemon follows. `tests/fake-udhcpc.sh` now behaves like BusyBox: `deconfig` at start, nothing on SIGTERM, and it logs
  `bound` before its NEWADDR, so the ordering check means something.
- Still open (not changed: it changes network behaviour): the stale address and its routes really do stay on wlan0
  until the next udhcpc starts. While disconnected that is harmless, but `ip addr` lies. Two options:
  - (a) Add `-R` to the udhcpc argv (banana-netd.c `dhcp_start`). That gives a DHCPRELEASE plus `deconfig` on every
    stop. Over the air, a release only goes out while still associated, as in `down`. The server then frees the lease,
    so the next `up` may get a different address.
  - (b) Only for the grace expiry: send `SIGUSR2` (release, which runs `deconfig`), then `SIGTERM`. Disconnected at that
    point, the release goes nowhere.
  I'd take (b): in reconcile's "address given up" branch, call `kill(dhcp_pid, SIGUSR2)` before `dhcp_stop()`. Also
  correct the sentence in 17-banana-netd.md.
- Verify: tests/run.sh, "network lost and back" section. On the Thor: switch the AP off for 1 min, then on. In
  `/run/banana/messages` and the ntpd log, the online hook (ntpd) runs after the "bound" line, and `time-synced` is
  refreshed.
- Needs hardware: no (the fix). The option for the address left behind: yes, to confirm it on the router.

### ND-04: After switching to another network within the grace (every Settings join), the old lease is "renewed" on the new network: about 12 s with a wrong address — FIXED
- Severity: medium
- Location: banana-netd.c:560 `on_connected` (`if (dhcp_pid > 0) kill(dhcp_pid, SIGUSR1)`)
- Problem: Settings' join calls `wifi restart`. That does `REMOVE_NETWORK all` (DISCONNECTED, grace starts), then
  `SELECT_NETWORK` the new one, which connects within the 10 s grace. `on_connected` then SIGUSR1s the udhcpc holding
  the **previous network's** lease. In BusyBox 1.37 (dhcpc.c 1494-1545, 1577-1580), SIGUSR1 caps the lease at 30 s and
  sends a unicast renew to the old server. After 3 s it moves to rebinding (3 broadcast REQUESTs for the old address,
  3 s apart) and only then deconfigs and DISCOVERs. A non-authoritative server (most home routers) sends no NAK. So a
  newly joined network shows the old subnet's address and default route for about 12 s. Settings' `wifi test` ("link
  ok <old ip>", then "internet fail") can fail on a successful join. The same happens on a drop from one network and a
  reconnect to another known one within the grace.
- Evidence: original binary, wrong-password test, Banana Home, then `restart` to "Cafe 2": `FAIL banana-netd: another
  network: the old lease renewed instead of a new udhcpc`.
- Fix (applied): `on_connected` keeps the previous `cur_ssid`. It is kept across a disconnect and a sleep, which is the
  network the lease came from. If udhcpc is running and the SSID differs, it logs "another network: address asked
  again", stops udhcpc and starts a new one. The renew stays for the same SSID (short drop, sleep with the module kept).
- Verify: tests/run.sh "wrong password, then the right one" (new check). On the Thor: on network A, join network B in
  Settings. `ip -4 addr show wlan0` shows B's subnet within about 2 s, and `messages` has "another network".
- Needs hardware: no

### ND-05: A wedged or unreachable daemon makes `wifi` and the sleep hook block 40 s per call; a failed `ping` in 10-wifi falls back to the script while the daemon still owns Wi-Fi — FIXED
- **Fixed (after the review):** every client call is bounded to 2 s to connect and 2 s for each part of the answer,
  with the daemon sending "." every second to a client it keeps waiting on the radio. sleep, wake, restart and reload
  are answered before their work. `wifi` and `10-wifi` choose the daemon path by its lock (`banana-netd alive`), never
  by an answer, so the script's own path can't run beside a live daemon. Tests: "a stopped daemon", "sleep and wake
  answered at once", "restart while wpa_supplicant starts", and (root) "10-wifi pre with the daemon stopped": 7 s,
  no `killall` or `wpa_cli`. The original binary fails these (40 s per call).
- Severity: medium
- Location: banana-netd.c:1161 (`client()`: one 40 s timeout for every command, `ping` included);
  system/rootfs/etc/banana/sleep.d/10-wifi:10-23; system/rootfs/usr/libexec/banana/wifi:24-26; system/bananad/bananad.c:229-252 (pre hooks run synchronously, with no timeout)
- Problem:
  1. `banana-netd ping` waits up to 40 s for an answer. In `10-wifi pre`, that is `ping` (40 s) plus `ctl sleep
     [unload]` (40 s): bananad runs `pre` hooks synchronously, so suspend is delayed up to 80 s. In `wifi up` it is
     ping + ping + `-d` + `ctl up`, up to about 2 min. Settings runs that in the background, but its `statusJob` won't
     start again while one is running. ND-02's fix bounds the daemon's own blocking to about 3 s, but a SIGSTOPped or
     swapped-out daemon still gives the full 40 s.
  2. Worse, when `ping` fails while the daemon is alive (16 client slots full before ND-07's fix, or busy longer than
     the client waits), `10-wifi` takes the **old** path: `wifi down`, whose own `ping` fails again, so the script
     `killall`s wpa_supplicant and kills udhcpc by pid file, then `modprobe -r`. The daemon (still `desired`, not
     asleep) sees its children die and restarts wpa_supplicant with a backoff, while the module is going away and the
     handheld is suspending. On `post`, the old path runs `wifi up` only if `wifi-was-up` was written.
  3. If the daemon dies (crash, OOM kill), `10-wifi` again uses the old path. That is correct, but on the Thor
     (`HW_WIFI_MODULE=`) the old path exits at once, so no clean DISCONNECT is sent before sleep.
- Evidence: `long long end = now_ms() + 40000;` is used for all commands. 10-wifi: `if [ -x "$N" ] && "$N" ping; then …
  exit 0; fi` and then the script path.
- Fix as proposed by the review (the applied fix differs, see the FIXED note above: one 2 s bound for every call,
  with dots for the commands that wait, instead of per-command timeouts; and `10-wifi` waits for `supplicant=stopped`
  in wifi-state, up to 5 s, instead of `timeout 10`):
  - In `client()`, take the timeout from the command: 3 s for `ping`, 15 s for `sleep`, `wake`, `status` and `state`,
    40 s only for `up`, `restart` and `scan`. For example:
    ```c
    int tmo = !strcmp(argv[0], "ping") ? 3000 : (!strcmp(argv[0], "up") || !strcmp(argv[0], "restart") || !strcmp(argv[0], "scan")) ? 40000 : 15000;
    long long end = now_ms() + tmo;
    ```
  - Decide "a daemon owns Wi-Fi" by its lock, not by an answer. Add `banana-netd alive`, which exits 0 when
    `flock(P_lock, LOCK_EX|LOCK_NB)` fails with EWOULDBLOCK. Use it in 10-wifi (`if [ -x "$N" ] && "$N" alive; then`)
    and in the wifi script's `down|status|wlan0` cases. A daemon that is alive but slow then gets a timed-out `ctl`
    rather than a second owner.
  - In 10-wifi, wrap the calls as `timeout 10 "$N" ctl sleep unload` and `timeout 10 "$N" ctl wake` (BusyBox has
    `timeout`). Then `modprobe -r` runs after at most 10 s either way.
- Verify: extend tests/run.sh's root section. `kill -STOP` the daemon, run `10-wifi pre` under `time`: it should take
  about 10 s, not 80 s, and must not run the script's `down` (stub.log has no `wpa_cli`/`killall`). Then `kill -CONT`.
- Needs hardware: no

### ND-06: The event socket can be lost silently: wpa_supplicant re-creates its control socket or detaches the monitor, and the daemon never re-ATTACHes — FIXED
- **Fixed (after the review):** inotify on the socket directory and a failed request send both reopen both sockets,
  re-ATTACH and resync from `STATUS`. `wake` re-ATTACHes, and `status` re-ATTACHes when `wpa_state` disagrees with the
  events. The 2.11 behaviour (`wpas_ctrl_iface_reinit`, detach after more than 10 failures, ATTACH updating an
  existing monitor) was checked in the 2.11 source. Test: "wpa_supplicant re-creates its control socket, or drops the
  monitor" (fake `REINIT`, `DETACHALL`).
- Severity: low (needs another monitor that stops reading, or about 200 unread events; the effect is a stale state)
- Location: banana-netd.c:300 `wpa_open`, :603 `ev_read`; wpa_supplicant `ctrl_iface_unix.c` `wpa_supplicant_ctrl_iface_send` (from memory of 2.10/2.11, not re-read here)
- Problem: when sending an event to **any** attached monitor fails with EAGAIN or ENOBUFS, wpa_supplicant closes and
  re-binds its control socket at the same path (`wpas_ctrl_iface_reinit`). The daemon's two sockets stay `connect()`ed
  to the old, closed socket. Events from the new one are refused (EPERM, since the daemon's sockets are connected
  elsewhere), so wpa_supplicant detaches the monitor. More than 10 consecutive failures detach it too. Nothing tells
  the daemon: no error and no hangup on a connected unix datagram socket. From then on it misses
  CONNECTED/DISCONNECTED. There is no DHCP grace, stop or renew, no reconnect check and no online hook, and
  `wifi-state` is stale. With ND-02's fix, the next request (Settings' 1.5 s status poll) fails to send, so
  wpa_supplicant is restarted: it recovers, but drops the connection.
  The daemon's own queue is generous: a receiver connected back to the sender is exempt from `max_dgram_qlen`, so only
  wpa_supplicant's send buffer (about 200 events) limits it. Bursts of BSS-ADDED events therefore don't trigger this on
  their own. A stale `wpa_cli -a` or a debugging `wpa_cli` left attached can.
- Fix (not applied): in `wpa()`, tell a failed **send** (ECONNREFUSED, ENOTCONN, ENOENT) apart from a timeout. Have
  `xfer` set a `xfer_sendfail` flag. On a send failure, call `wpa_close(); wpa_open()` once and retry the request. After
  a successful reopen, resync: read `STATUS`, and set `connected`, `cur_ssid` and the DHCP state from `wpa_state=` (on
  `COMPLETED` call the `on_connected` path, otherwise the DISCONNECTED path). Only when the reopen fails, set
  `wpa_hung`. Also send `DETACH` + `ATTACH` on `ev_fd` at `wake`: it costs one round trip, and a monitor detached while
  asleep is picked up again.
- Verify: add a fake-wpa command such as `REINIT`: it re-binds its socket and from then on sends events only through
  the new socket. Then check that the daemon still sees a later DISCONNECTED (state goes `disconnected` without a
  wpa_supplicant restart).
- Needs hardware: no

### ND-07: Control-socket connections that never send a line hold a slot forever; 16 of them lock out every client, the sleep hook's `ping` included — FIXED
- Severity: low (the socket is 0660 root; a local, accidental or hostile client is needed)
- Location: banana-netd.c:1131 (accept), `timers()` client loop, `next_timeout`
- Problem: a client in `C_NONE` had no deadline. When all `MAXC` (16) slots were taken, new connections were accepted
  and closed at once, so `ping` failed. That made `10-wifi` take the script path (ND-05 item 2).
- Evidence: original binary: `FAIL banana-netd: 16 idle connections lock the daemon out`.
- Fix (applied): a slot gets `deadline = now + 5000` on accept. `timers()` closes a `C_NONE` client past it, and
  `next_timeout` arms it. That is one wakeup per connection at most, and none once it is answered.
- Verify: tests/run.sh "clients that never send a command".
- Needs hardware: no

### ND-08: Netlink messages from any local process were trusted (a forged RTM_DELLINK stops Wi-Fi); no length check before `ifinfomsg`/`ifaddrmsg` — FIXED
- Severity: low (on the image almost everything runs as root anyway; this matters if apps or games get their own UIDs)
- Location: banana-netd.c:764 `nl_read`
- Problem: any process can unicast a netlink message to the daemon's port (its pid). The daemon acted on RTM_NEWLINK,
  DELLINK, NEWADDR and DELADDR from anyone. A message shorter than `NLMSG_LENGTH(sizeof(struct ifinfomsg))` was still
  read as one: up to 16 bytes past the message. The 8 KB stack buffer was also unaligned for `nlmsghdr` (UBSan
  alignment), and small for link dumps on some drivers.
- Evidence: original binary, a new root-only test in a private network namespace: `FAIL … a forged RTM_NEWLINK (not
  from the kernel) taken: forged=present`.
- Fix (applied):
  - `recvfrom` with a `sockaddr_nl`; anything with `nl_pid != 0` is dropped (real netlink only; the fake unix socket
    is unchanged).
  - Both message kinds need `nlmsg_len >= NLMSG_LENGTH(sizeof …)`.
  - The buffer is now `static char buf[32768] __attribute__((aligned(4)))`.
  - The new test also covers what 17 listed as "not tested": the kernel's own multicast subscription. A veth named
    `ndtest0` is added and deleted, and the state goes `present`, then `absent`.
- Verify: tests/run.sh as root: "ok: the kernel's RTM_NEWLINK/DELLINK heard, a forged one dropped".
- Needs hardware: no

### ND-09: The package didn't select wpa_supplicant's control interface — FIXED
- Severity: low (latent: today the Thor defconfig's `BR2_PACKAGE_WPA_SUPPLICANT_CLI=y` selects it)
- Location: buildroot/package/banana-netd/Config.in
- Problem: buildroot builds wpa_supplicant with `CONFIG_CTRL_IFACE` only when
  `BR2_PACKAGE_WPA_SUPPLICANT_CTRL_IFACE=y` (`wpa_supplicant.mk:161`). Only `_CLI` selects it. A defconfig that drops
  `wpa_cli` (17 says it is "still used by wifi test") would build a wpa_supplicant with no socket. The daemon would then
  restart it forever (every 10 s before ND-02's backoff), with no Wi-Fi.
- Fix (applied): `select BR2_PACKAGE_WPA_SUPPLICANT_CTRL_IFACE`.
- Verify: `make banana_thor_defconfig && grep CTRL_IFACE .config` still shows `=y` with `_CLI` removed.
- Needs hardware: no

### ND-10: Daemon lifetime: it kept the caller's cwd; its death leaves orphans that the next start tears down; pid-file handling for udhcpc
- Severity: low
- Location: banana-netd.c:1201 (`-d`), :632 `wpa_start`, `dhcp_start`, `dhcp_stop`
- Problem and status:
  1. **Fixed:** the `-d` child kept the cwd of whoever ran `wifi up`. Its children (wpa_supplicant, udhcpc, the online
     hook) inherited it, so a directory on an SD card stayed busy for good. It now does `chdir("/")`.
  2. When the daemon dies, wpa_supplicant and udhcpc keep running (setsid'd), so Wi-Fi keeps working, but nothing
     supervises them and `wifi-state` goes stale. The next `wifi up` starts a new daemon, whose `wpa_start` sends
     `TERMINATE` to the working wpa_supplicant and kills udhcpc by pid file: a needless reconnect plus a full DHCP.
     Suggestion (not applied): when `wpa_start` finds one answering `PING` whose pid matches `wpa.pid`, adopt it. Run
     `wpa_open()`, `wpa_ready()`-style resync via `STATUS` (as in ND-06), leave `wpa_pid` 0, and treat its exit as
     non-child: poll its socket, or `pidfd_open` + poll on kernels ≥ 5.3. Otherwise, document that a dead daemon is
     recovered only by the next `wifi up`, Settings toggle or sleep (the RG DS old path).
  3. `dhcp_start` does `kill(read_pid(udhcpc.pid), SIGTERM)` with no check that the pid is still a udhcpc (pid reuse
     after a crash). The old script checked `/proc/$p`. Suggestion: compare `/proc/<pid>/comm` with the basename of
     `DHCP` before killing.
  4. ND-04's stop+start and any quick stop+start: BusyBox udhcpc `remove_pidfile()`s on exit, so the old one can delete
     the new one's `udhcpc.pid`. Harmless for the daemon, which tracks `dhcp_pid`. Only the script's fallback `stop`
     and external readers lose it. Suggestion: rewrite the pid file in `reap()` when a non-current udhcpc exits while
     `dhcp_pid > 0`.
- Verify: (1) `ls -l /proc/$(cat /run/banana/netd.pid)/cwd` gives `/`. (2) `kill -9` the daemon, then `wifi up`: the
  wpa_supplicant pid is unchanged after adoption.
- Needs hardware: no

### ND-11: Netlink ENOBUFS resync only re-checks that wlan0 exists, not its ifindex or address — FIXED
- **Fixed (after the review):** after ENOBUFS, the queued messages are read, then an `RTM_GETLINK` and an
  `RTM_GETADDR` dump on a socket of its own set presence, index and address (counted only while our udhcpc runs).
  The online hook runs when the address appeared while connected. Test (root): a real overflow in a private netns
  (1-byte receive buffer, daemon SIGSTOPped, 40 veth pairs): a flushed address and a re-created interface with a new
  index are both picked up.
- Severity: low
- Location: banana-netd.c:772, `link_check`
- Problem: after lost messages, `link_check()` updates `link_present` from `/sys`. It does not refresh `ifindex` (only
  set when 0) or `have_ip`. A missed NEWADDR means the online hook never runs that connection, and `address=no`. A
  missed DELLINK+NEWLINK pair (module reloaded during the overflow) keeps the old ifindex. IPv4 messages still match by
  `IFA_LABEL`, so that half is mostly harmless.
- Fix: in the ENOBUFS branch, set `ifindex = if_nametoindex(IFACE)` (0 if gone). Read the address with `ioctl(s,
  SIOCGIFADDR)` on an `AF_INET` socket, and set `have_ip` from it. If it changed to 1 while `connected && !online_done`,
  call `run_online()`.
- Verify: a fake-netlink "overflow" is hard to produce. Unit-test the branch by making `nl_read` call the resync on a
  test-only datagram, or just review it.
- Needs hardware: no

### ND-12: Smaller protocol and config notes — FIXED
- **Fixed (after the review):** `priority` is parsed as wpa_supplicant does (`strtol` base 0) and clamped to ±1,000,000,
  where beyond counts as the top. Among equals the first block wins, so SETX-10's wrapped `-2147483648` (first in the
  file) is selected, and the clamped number is what wpa_supplicant gets. Lines over 1022 bytes are skipped whole.
  `P""` follows 2.11's `printf_decode` exactly, and a quoted value must end at its closing quote. `restart` while
  starting selects once ready. `reload` and SIGHUP skip an unchanged file. Paths over 107 bytes are refused. Tests:
  "wifi.conf: priorities, a long line, P"" escapes; reload", "restart while wpa_supplicant starts", "paths too long".
  (`P""` correction: 2.11's `printf_decode` drops the backslash of an unknown escape and keeps the character, which is
  what the daemon already did. It does take `\x` with one digit and `P"abc\"` as `abc`, and those are now matched.)
- Severity: low
- Location: banana-netd.c `xfer`, `load_networks`, `ssid_decode`, `config()`
- Items:
  - **Line injection: none found.** The SSID is always sent as hex. Other values come from one `fgets` line, so no
    newline is possible, and one datagram is one command. Quotes and backslashes in a PSK reach `SET_NETWORK psk "…"`,
    which wpa_supplicant parses with the same "up to the last quote" rule as its file parser. 64-hex PSKs, `key_mgmt=NONE`
    and `scan_ssid=1` pass through verbatim.
  - **Priority:** `atoi` gives no overflow in the daemon (`priority=2147483647` works; `topprio` starts at `INT_MIN`).
    But SETX-10's UI overflow writes `priority=-2147483648` for the network just joined, so `restart`'s `SELECT_NETWORK`
    picks the old top network instead. Fix SETX-10 in `ui/src/wifi.cpp`; nothing to do here.
  - A wifi.conf line over 1023 bytes is split by `fgets`, and its tail is parsed as another `key=value`.
    wpa_supplicant's own reader errors on lines over 256. Suggestion: on a line without `\n` (and not at EOF), skip to
    the newline and log "line too long".
  - `P"…"` decoding differs from `printf_decode` in corner cases: an unknown escape is kept, where wpa_supplicant drops
    it; `\x` with one hex digit is refused, where wpa_supplicant takes it; `P"abc\"` is refused, where wpa_supplicant
    takes `abc`. Only matters for hand-written files.
  - `restart` while wpa_supplicant is still `starting` becomes a plain `up`: no `SELECT_NETWORK` of the newest network.
    `reload` and SIGHUP do `REMOVE_NETWORK all` and drop the current connection even when nothing changed.
  - The `P_*` paths are `char[108]`, and `snprintf` truncates silently. Seen in this review with a long
    `BANANA_NETD_RUN`: the daemon bound a truncated `…/ru` path and every client said "not running". Only env overrides
    can hit this. Suggestion: refuse to start when any `snprintf` result is ≥ 108.
  - In `xfer`, a late reply is drained only before the next send. A reply arriving just after that send is taken as the
    next request's answer. ND-02's fix closes the sockets after a timeout, so this can no longer happen.
- Needs hardware: no

### ND-13: Design notes (17-banana-netd.md) out of date — FIXED
- **Fixed (after the review):** 17 now says only the Thor defconfig selects it, replaces "Lines to add" with where it
  is wired in, corrects the deconfig sentence (ND-03), and documents the client bounds, `alive`, the control-socket
  recovery, the netlink dump, priorities and reload. Its test table covers every case above, and the hardware
  checklist has the ND-03, ND-04, ND-05 and ND-06 steps.
- Severity: low (docs)
- Location: docs/review/17-banana-netd.md
- Problem:
  - It says the daemon serves the "RG DS family and the AYN Thor". Only `banana_thor_defconfig` selects it.
  - "Lines to add (not edited here)" is done already: `buildroot/Config.in:5`, thor defconfig:83.
  - "the deconfig drops the address" is wrong for BusyBox (ND-03).
  - The test table doesn't list the new cases.
- Fix: update those paragraphs. Add to the hardware checklist: "AP off 1 min, then on: the online hook's ntpd runs after
  the new lease (ND-03)" and "join a second network: new subnet within 2 s (ND-04)". If the RG DS is meant to get it,
  its 10-wifi `sleep unload` path is covered by the tests, but SYS-05 doesn't apply there. Decide per defconfig.
- Needs hardware: no

---

## Changes made in this review

| File | Change | For |
|---|---|---|
| system/banana-netd/banana-netd.c | `wake` sets the DHCP grace only when not connected; `next_timeout` arms the grace only `!connected` | ND-01 |
| system/banana-netd/banana-netd.c | `wpa_hung` fail-fast in `wpa()`, cleared in `wpa_close()`; `timers()` restarts a hung wpa_supplicant with a backoff; new `wpa_backoff()`, also for "never answered"; `wpa_stop` SIGTERMs when TERMINATE fails | ND-02 |
| system/banana-netd/banana-netd.c | `dhcp_stop()` clears `have_ip` | ND-03 |
| system/banana-netd/banana-netd.c | `on_connected` restarts udhcpc instead of SIGUSR1 when the SSID changed | ND-04 |
| system/banana-netd/banana-netd.c | 5 s deadline for clients that send no command | ND-07 |
| system/banana-netd/banana-netd.c | netlink: drop messages whose sender is not the kernel; length checks; 32 KB aligned static buffer | ND-08 |
| system/banana-netd/banana-netd.c | `-d`: `chdir("/")` | ND-10 |
| buildroot/package/banana-netd/Config.in | `select BR2_PACKAGE_WPA_SUPPLICANT_CTRL_IFACE` | ND-09 |
| system/banana-netd/tests/fake-udhcpc.sh | BusyBox behaviour: deconfig (DELADDR) at start, none on SIGTERM; `bound` logged before NEWADDR | ND-03 |
| system/banana-netd/tests/nlsend.py | `netlink:<port>` target: a forged netlink unicast | ND-08 |
| system/banana-netd/tests/run.sh | new checks: another network asks again (ND-04); the online hook comes after the new lease (ND-03); wake while connected stays idle (ND-01); wpa_supplicant hangs (ND-02); 16 idle clients (ND-07); root only: kernel netlink in a private netns plus a forged message (ND-08); the UTF-8 check now waits for the address before reading `status` | all |

The wifi script and `10-wifi` were unchanged by the review (ND-05 was a proposal).

## Fixes after the review (ND-05, ND-06, ND-11, ND-12, ND-13)

| File | Change | For |
|---|---|---|
| system/banana-netd/banana-netd.c | client: 2 s to connect (`SO_SNDTIMEO`) and per part of the answer, 20 s cap, dots skipped, retry while a starting daemon holds its lock; daemon: "." every second to a held client; sleep, wake, restart, reload answered first; `alive` (POSIX lock, `F_GETLK`); lock taken with `F_SETLK` instead of `flock`; reply sends bounded to 1 s | ND-05 |
| system/banana-netd/banana-netd.c | `xfer_sendfail`; `wpa_reopen` / `wpa_monitor` / `resync`; inotify on the control directory; wake re-ATTACHes; status compares `wpa_state`; `on_disconnected` factored out; a wpa_supplicant started while asleep is sent DISCONNECT | ND-06 |
| system/banana-netd/banana-netd.c | `nl_msg` (shared by events and dumps), `nl_dump`, `nl_resync` after ENOBUFS; `BANANA_NETD_NL_RCVBUF` for the test | ND-11 |
| system/banana-netd/banana-netd.c | `prio_parse` (clamp, base 0), `conf_line` (long lines), `ssid_decode` as `printf_decode`, `select_pending`, `reload()` with `conf_hash`, `config()` refuses truncated paths | ND-12, SETX-10 interplay |
| system/rootfs/usr/libexec/banana/wifi | `alive` instead of `ping` | ND-05 |
| system/rootfs/etc/banana/sleep.d/10-wifi | `alive` instead of `ping`; after `sleep unload`, wait up to 5 s for `supplicant=stopped` in wifi-state before `modprobe -r` | ND-05 |
| system/banana-netd/tests/fake-wpa.py | `REINIT`, `DETACHALL`, `FAKE_WPA_START_DELAY_FILE`; priority read with base 0 | ND-06, ND-12 |
| system/banana-netd/tests/run.sh | new sections for each finding; logging stubs for `wpa_cli`, `killall`, `ip`, `pidof` (the script's own path can never touch the host); cleanup resumes anything it stopped; waits where commands are now asynchronous | all |
| docs/review/17-banana-netd.md | brought up to date | ND-13 |

Checked: gcc `-Wall -Wextra` clean, an ASan+UBSan build, and `tests/run.sh` as root (private `/run/banana`, network
namespaces) and as `nobody`. The original binary fails the new checks. All of `system/tests/*.sh` pass.

## Summary

| ID | Severity | Title | Status |
|---|---|---|---|
| ND-01 | medium | `wake` while connected: 100% CPU busy loop | fixed |
| ND-02 | medium | Hung wpa_supplicant: daemon deaf for minutes, never replaced; no backoff for one that never answers | fixed |
| ND-03 | medium | BusyBox udhcpc keeps its address on SIGTERM: online hook before DHCP, stale `address=yes` | fixed (state); address cleanup open |
| ND-04 | medium | Old lease renewed on a newly joined network (about 12 s of wrong address) | fixed |
| ND-05 | medium | 40 s client timeouts (suspend delayed up to 80 s); failed `ping` in 10-wifi means two owners | fixed (after the review) |
| ND-06 | low | Event monitor lost on a wpa_supplicant socket re-init or detach; no re-ATTACH or resync | fixed (after the review) |
| ND-07 | low | Idle client connections exhaust the 16 slots | fixed |
| ND-08 | low | Forged netlink unicasts trusted; no message length check | fixed |
| ND-09 | low | Package didn't select wpa_supplicant's control interface | fixed |
| ND-10 | low | cwd kept (fixed); orphans torn down rather than adopted; udhcpc pid-file handling | partly fixed |
| ND-11 | low | ENOBUFS resync ignores ifindex and address | fixed (after the review) |
| ND-12 | low | Config and protocol corner cases (no injection found; SETX-10 interplay; long lines; P"" deltas; path truncation) | fixed (after the review) |
| ND-13 | low | 17-banana-netd.md out of date | fixed (after the review) |

## Not checked

- Real wpa_supplicant 2.11 and BusyBox udhcpc against the daemon. The udhcpc behaviour (ND-03, ND-04) was read in
  BusyBox 1.37 source. The wpa_supplicant control-socket re-init and detach behaviour (ND-06) is from memory of
  `ctrl_iface_unix.c`, not re-read.
- Thor hardware: ath12k timing, whether ath12k ever stalls wpa_supplicant for more than 3 s (see the note in ND-02),
  CFG80211 wext RTM_NEWLINK chatter, and suspend with the module kept.
- `ui/src/wifi.cpp` and the Settings pages beyond the parser round trip that run.sh already compiles (it passes
  unchanged), and `wifi test`. ROCKNIX `wifi-nm` is untouched.
- Hardware checklist items in 17 (reboots × 10, router-side renew logs, power measurement).
- 10-wifi races on the RG DS (the package isn't in its defconfigs).
