# Review 11: Python helpers, Bluetooth, Steam (AREA: AUX)

Scope: the Python that runs on the device (`bt-pair-bredr`, `ra-netcmd`, `rocknix-options`,
`rocknix/sideload/steam-thorbtn.py`, `rocknix/.../es-systems-to-banana.py`, and the inline Python in `steam`), the
`bluetooth` script and `ui/src/bluetooth.cpp` / the Bluetooth page in `ui/src/settings.cpp`, the `steam` script with
its UI side (`ui/src/settings.cpp` 7782-7990, `ui/src/settings_pc.cpp`), and `usr/share/banana/companions/`.
This review does not repeat the findings in `05-system-scripts.md`.

General result: no `shell=True`, `os.system` or `os.popen` in any shipped Python. The MAC addresses, app ids and
Steam account names that reach a shell are checked or quoted: `mac_ok`, `shellQuote` and `pcQuote` in the UI, and
argv lists in Python. The Steam password goes to the downloader through a FIFO, so it never appears in argv or a
file. Every companion is a `.json` file or `index.tsv`. None of them holds executable code.

---

### AUX-01: On ROCKNIX (`HW_SERVICES=systemd`), every Bluetooth pairing reports "Couldn't pair", and keys for headphones that ask for no bonding are never stored
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/bluetooth:280, :293
- Problem: in systemd mode, the system's `bluetoothd` keeps its pairings in `/var/lib/bluetooth`. The script never
  creates `$RUN/bluetooth` in that mode, because `up()` returns from its SD branch before reaching the unpack at
  line 143. But `pair` hardcodes `$RUN/bluetooth` in two places:
  1. It passes that path to `bt-pair-bredr` as the key store. `store_key` then finds no adapter folder, prints
     "key not stored: adapter folder unknown", and drops the key. This affects headphones that ask for "no bonding"
     (the AirPods case the helper was written for): they pair, then are refused after the next bluetoothd start.
  2. The "a key was kept" check `grep ... $RUN/bluetooth/*/$mac/info` can never match. So every pair, for
     controllers and headphones alike, ends with `ERROR Failed to pair: no key was kept`, even though
     bluetoothd stored the key and line 290 already connected the device. The UI then says "Couldn't pair with X ...
     Put it in pairing mode again", while the device actually works.
  This is the path the Thor's ROCKNIX sideload uses (`rocknix/.../hw.conf`: `HW_SERVICES=systemd`).
- Evidence: a host run with stand-in `systemctl` and `bluetoothctl` (pair and connect succeed):
  ```
  printf 'HW_SERVICES=systemd\nHW_SOUND=pipewire\n' > hw.conf
  PATH=$S/bin:$PATH BANANA_RUN=$S/run BANANA_DATA=$S/data BANANA_HW_CONF=$S/hw.conf sh .../bluetooth pair AA:BB:CC:DD:EE:FF
  ERROR Failed to pair: no key was kept (put it in pairing mode again, then A)
  rc=1
  ```
- Fix: name the key store once, use the same name in both places, and pass the adapter address so the helper
  doesn't have to guess (it refuses when it finds more than one adapter folder):
  ```diff
   STORE=${BANANA_DATA:-/data/banana}/bluetooth.tar
  +# where bluetoothd keeps the pairings: ours in /run (unpacked from the card), or the system's own (ROCKNIX)
  +KEYS=$RUN/bluetooth; [ -n "$SD" ] && KEYS=${BANANA_BT_KEYS:-/var/lib/bluetooth}
  @@ pair)
  +            ad=$(ctl show | sed -n 's/^Controller \([0-9A-F:]*\).*/\1/p' | head -n 1)
               while :; do
  -                last=$(/usr/libexec/banana/bt-pair-bredr $mac 25 $RUN/bluetooth 2>&1 | tail -n 1)
  +                last=$(/usr/libexec/banana/bt-pair-bredr $mac 25 $KEYS $ad 2>&1 | tail -n 1)
  @@
  -        grep -q '^\[LinkKey\]\|^\[LongTermKey\]' $RUN/bluetooth/*/$mac/info 2>/dev/null ||
  +        grep -q '^\[LinkKey\]\|^\[LongTermKey\]' $KEYS/*/$mac/info 2>/dev/null ||
  ```
  (`BANANA_BT_KEYS` exists only so the host test can point it at a temp directory.) bluetoothd writes `info` from an
  idle callback just after the New Link Key event, so before the grep add a short wait, for example
  `for i in 1 2 3 4 5 6 7 8 9 10; do grep -q ... && break; sleep 0.2; done`.
- Verify: add a `pair` case to `rocknix/tests/services.sh`. The stand-in `bluetoothctl` answers "Pairing
  successful" and "Connection successful", and a `$BANANA_BT_KEYS/<adapter>/<mac>/info` with `[LinkKey]` is
  created. Expect the last line `OK`. On a ROCKNIX Thor: pair a controller, and the menu must say "Paired with ...".
- Needs hardware: no (the hardware check is optional)

### AUX-02: On the Thor (PipeWire sound), Bluetooth headphones are never called back after a sleep or a boot
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/bluetooth:111-122, :162, :184, :207-214
- Problem: `callback()` reconnects only the device in `$LAST` (`/data/banana/bluetooth-audio`). The only line that
  ever writes `$LAST` is `route()` (line 213), and `route` learns the headphones' address from
  `bluealsa-cli list-pcms`. On a `HW_SOUND=pipewire` board (the Thor), `up` returns at line 162 before starting
  bluez-alsa, so `route` never finds a PCM and `$LAST` is never written. `down sleep` then unloads the modules and
  kills bluetoothd. The headphones don't reconnect by themselves ("they don't call a handheld that left them",
  line 102), and WirePlumber doesn't start connections either. Result: after every sleep, and after every boot,
  the owner must open Settings > Bluetooth and connect the headphones again. The same logic makes
  `[ -f $RUN/bt/audio ]` always false on the Thor, so `down` always records "speakers". That part is harmless.
  `call_back` also polls a `bluealsa-cli` that the Thor doesn't have, for 3 s, on every wake.
- Evidence: `grep -rn 'bluetooth-audio\|\$LAST' system ui/src` shows `$LAST` written only at bluetooth:213, inside
  `route`, which needs `bluealsa-cli`. `up`: `[ -n "$PW" ] && { callback; return 0; }` before `bluealsa_start`.
- Fix: on PipeWire boards, record the connected audio device from BlueZ itself:
  ```sh
  # (a sound-server board: no bluez-alsa to say which headphones play) the audio device connected now, if any
  audio_connected() {
      for m in $(ctl devices Connected | sed -n 's/^Device \([0-9A-F:]*\) .*/\1/p'); do
          ctl info $m | grep -q 'Icon: audio-\|Audio Sink' && { echo $m; return; }
      done
  }
  remember() { [ "$(cat $LAST 2>/dev/null)" = "$1" ] || echo "$1" > $LAST; }
  ```
  - In `down()` (non-SD branch), right after `killall bluealsa-cli`, while bluetoothd still runs:
    `[ -n "$PW" ] && { a=$(audio_connected); [ -n "$a" ] && remember $a; }`. Leave `playing` and `$HOLD` alone:
    PipeWire routes by itself, and `quiet` stays 0, so the call back plays on the speakers meanwhile.
  - In `pair` and `connect`, after "Connection successful", when `ctl info $mac` shows `Icon: audio-` or
    `Audio Sink`: `remember $mac`. This also covers a power cut, where no `down` runs.
  - In `call_back`: `[ -z "$PW" ] && for i in ...bluealsa-cli...; done`, which skips the 3 s of useless polling.
- Verify: on the Thor, connect headphones, then sleep and wake. The headphones must reconnect within about 15 s
  without opening Settings. Reboot and check the same. Then `cat /data/banana/bluetooth-audio` must show their
  address. `bluetooth disconnect <mac>` must remove the file, so the headphones are no longer called back.
- Needs hardware: yes (to confirm the reconnect; the script change can be host-tested with stand-ins)

### AUX-03: The Steam login token, and the downloader the login runs, are reachable through the SMB file share
- Severity: medium
- Location: system/rootfs/usr/libexec/banana/steam:6, :54, :73-84, :89-124; system/rootfs/usr/libexec/banana/share:63
- Problem: DepotDownloader's `-remember-password` stores a long-lived Steam refresh token in
  `/data/pc/steam/home/.local/share/IsolatedStorage/.../account.config` (`tokens()` reads it from there). The share
  exports all of `/data`, read-write, with `force user = root`, under the default login `banana`/`linux` or as
  guest. Its veto list hides `accounts.conf`, `ra.token`, `wifi.conf` and similar files, but not `account.config`.
  Anyone on the LAN can therefore copy the token and sign in to the owner's Steam account without the password or
  Steam Guard. This is a different file from SYS-09 (the beta password).
  A related problem: `need()` checks the downloader's sha256 only when it fetches it. Later, `[ -x "$DD" ]` trusts
  whatever sits at `/data/pc/steam/DepotDownloader`, and an SMB user can replace that file. The next
  `steam login` then runs the replacement as root and writes the Steam password to its stdin.
- Evidence: `veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/`;
  `export HOME=$ST/home` with `ST=$PC/steam`, and `PC=/data/pc`. `need() { [ -x "$DD" ] && return 0; ...`.
- Fix:
  1. In `share`, extend the veto list. `IsolatedStorage` hides the whole token store, and `DepotDownloader` blocks
     replacing the binary:
     `veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/*account.config/*IsolatedStorage/*DepotDownloader/`
     (if SYS-09's `/*.beta/` and `/*authorized_keys/` land first, keep them).
  2. In `steam`'s `need()`, keep the checksum of the unpacked binary and check it on use. Hashing 86 MB takes
     about 0.3 s on the Thor:
     ```sh
     DD_BIN_SUM_FILE=$ST/DepotDownloader.sha256
     need() {
         if [ -x "$DD" ] && [ -f "$DD_BIN_SUM_FILE" ] && [ "$(sha256sum "$DD" | cut -d' ' -f1)" = "$(cat "$DD_BIN_SUM_FILE")" ]; then return 0; fi
         rm -f "$DD" "$DD_BIN_SUM_FILE"
         ...existing fetch, then after the mv:
         sha256sum "$DD" | cut -d' ' -f1 > "$DD_BIN_SUM_FILE"
     }
     ```
     This guards against a corrupted or half-replaced binary but not against an attacker who can rewrite both
     files. Item 1 is the real guard. Best of all, pin the hash of the binary itself in the script next to
     `DD_SUM`: `DD_BIN_SUM=<sha256 of DepotDownloader inside the 3.4.0 zip>`.
- Verify: `share up`, then from a computer run
  `smbclient //handheld/banana -U banana%linux -c 'ls pc/steam/home/.local/share/*'` and
  `-c 'put /etc/hostname pc/steam/DepotDownloader'`. Both must fail with NT_STATUS_OBJECT_NAME_NOT_FOUND or
  ACCESS_DENIED. Then `steam login` still works.
- Needs hardware: no

### AUX-04: A Steam download that fails before the downloader starts leaves the game stuck at "downloading 0%", and a Stop pressed during that time is ignored
- Severity: medium
- Location: ui/src/settings_pc.cpp:246-249; system/rootfs/usr/libexec/banana/steam:325-346
- Problem: the UI writes `<id> 0 downloading` to `/run/banana/steam.progress` itself, then runs `steam install` in
  the background. Every early exit in `install` calls `die` without updating the progress file: no `steam =` line,
  not logged in, `need` failing (no internet, which is the usual case on the first download), and `mkdir` failing.
  `pollPc` only notices an end when the state stops being `downloading`, so the game sheet shows "Stop the
  download" at 0% indefinitely and never shows the reason (it goes only to the log).
  A second issue: `need` can take minutes on a slow network (32 MB). If the owner presses Stop meanwhile,
  `steam stop` creates `steam.stop.<id>`, but `install` then runs `rm -f ... "$STOP"` at line 344 and downloads
  anyway, while the sheet already shows "stopped".
- Evidence: steam:328-334 (`die` before `prog` is defined at line 339); settings_pc.cpp:247 writes the progress
  line; settings_pc.cpp:118-119 only detects `state != "downloading"`.
- Fix: in `install`, define `PROG`, `prog()` and `STOP` first, clear the old flags before anything slow, and route
  every early exit through a failure that updates the progress:
  ```sh
  install)
      F=$2
      id=$(val steam "$F")
      case $id in ''|*[!0-9]*) die "not a Steam game's entry: $F" ;; esac   # (also keeps $id out of paths and pkill's regex)
      PROG=$RUN/steam.progress; mkdir -p "$RUN"
      prog() { echo "$id $*" > "$PROG.new" && mv "$PROG.new" "$PROG"; }
      fail() { prog 0 failed "$1"; die "$2"; }
      END=$RUN/steam.end.$id; STOP=$RUN/steam.stop.$id
      rm -f "$END.rc" "$END.all" "$STOP"
      prog 0 downloading
      U=$(acc steam_user); [ -n "$U" ] || fail "not logged in" "not logged in to Steam (Settings has the login)"
      need || fail "no internet" "the downloader couldn't be fetched (no internet?)"
      [ -e "$STOP" ] && { rm -f "$STOP"; prog 0 stopped; die "stopped before it began"; }
      ...
      mkdir -p "$dir" || fail "the card can't be written" "the card can't be written"
  ```
  Then remove the later `rm -f "$END.rc" "$END.all" "$STOP"` at the old line 344. The UI already shows
  `failed <why>` states.
- Verify: host test with `BANANA_STEAM_DD=/nonexistent`, `BANANA_RUN=$T`, an `accounts.conf` with `steam_user=x`,
  and no network (or `DD_URL` pointed at a closed port): `steam install game.pc`, then
  `cat $T/steam.progress` must print `<id> 0 failed no internet`. On the device, start a download in flight mode:
  the sheet must show the failure instead of a 0% download that never moves.
- Needs hardware: no

### AUX-05: Two Steam downloads can run at once and overwrite each other's progress, and the first can no longer be stopped
- Severity: low
- Location: ui/src/settings_pc.cpp:141-146, :244-249; system/rootfs/usr/libexec/banana/steam:338-355
- Problem: `pcSheet` offers "Stop" only for the game whose id is in `steam.progress`. Every other cloud game still
  offers "Download". Starting a second download runs a second DepotDownloader with the same account and token, and
  both write the same `steam.progress` (and the same `steam.progress.new` temp file, so one `mv` can fail). The
  sheet follows whichever wrote last. The first download's Stop row disappears, and the first download's end goes
  unnoticed (`ended` compares the latest line only). Both download at once with `-max-downloads 4`, competing for
  the card.
- Evidence: `const bool loading = !g.appid.empty() && g.appid == pcDlId && pcDlState == "downloading";` then
  `else if (g.state == "cloud") ... "get"`.
- Fix: one download at a time.
  - UI (`pcSheet`): when `pcDlState == "downloading"` and `pcDlId != g.appid`, show the cloud game's row as
    disabled with the message "Another game is downloading" instead of "get".
  - Script: at the top of `install`, after the id check: `exec 7>"$RUN/steam-install.lock"; flock -n 7 || { die
    "another download is under way"; }`, without touching `steam.progress`, so the running download's line stays.
    Start the downloader with `7>&-`.
- Verify: start a download, then open another cloud game. It must not offer Download. Running
  `steam install other.pc` by hand while one runs must exit at once with "another download is under way", and
  `steam.progress` must still show the first game.
- Needs hardware: no

### AUX-06: es-systems-to-banana.py leaves ROCKNIX's menu with no systems when the user's es_systems.cfg doesn't parse
- Severity: low
- Location: rocknix/packages/ui/banana-frontend/sources/es-systems-to-banana.py:174; rocknix/packages/ui/banana-frontend/sources/start_banana.sh:76-78
- Problem: `start_banana.sh` prefers `/storage/.config/emulationstation/es_systems.cfg` (a copy the user edits by
  hand) and writes `/run/banana/systems.conf` (tmpfs, empty at every boot) from it. `ET.parse(sys.argv[1])` has no
  error handling. If the user's copy is malformed (a hand edit, or a truncated write), the script dies with a
  traceback in the log and no `systems.conf` exists. banana-ui then starts with `--systems` pointing at a missing
  file, and every shelf is gone until the file is fixed over SSH. The custom files are already protected by a
  `try`; the main file is not.
- Evidence: `root = ET.parse(sys.argv[1]).getroot()` with no `try`; start_banana.sh:
  `[ -f "${ES}" ] || ES=/usr/config/...` only checks that the file exists.
- Fix: fall back to the image's list.
  ```python
  try:
      root = ET.parse(sys.argv[1]).getroot()
  except (OSError, ET.ParseError) as e:
      sys.stderr.write('es-systems-to-banana: %s: %s; the image\'s list instead\n' % (sys.argv[1], e))
      root = ET.parse('/usr/config/emulationstation/es_systems.cfg').getroot()
  ```
  `rocknix-options` already handles `ET.ParseError` (it returns no rows), so nothing else needs to change.
- Verify: `rocknix/tests/run.sh` plus a new case: run the converter on a file containing `<systemList><system>`
  (truncated) with the fallback path pointed at the sample. It must exit 0 and write the sample's systems.
- Needs hardware: no

### AUX-07: steam-thorbtn.py starts `pidof` about 5 times a second for the whole Steam session
- Severity: low
- Location: rocknix/sideload/steam-thorbtn.py:70-71, :85, :109-115
- Problem: the loop wakes every 0.2 s even when no key is pressed, and each pass runs `steam_running()`, which
  forks and execs `pidof gamescope` (twice per pass during the first 60 s). `pidof` scans every `/proc/*/stat`,
  and there are hundreds of processes while Steam and its runtime are up. This repeated wakeup of a big core costs
  battery for as long as Big Picture is open, only to find out when gamescope exits.
- Evidence: `select.select(srcs, [], [], 0.2)`, then `if now - started > 60 or steam_running(): if steam_running():`.
- Fix: look up gamescope's pid once and then only check whether it is still alive. Also check only once a second,
  since the 5 s grace period doesn't need more:
  ```python
  def gamescope_pid():
      r = subprocess.run(['pidof', '-s', 'gamescope'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
      return int(r.stdout.split()[0]) if r.returncode == 0 and r.stdout.split() else None
  # in main(): gs, checked = None, 0.0
  # each pass:
  if now - checked >= 1.0:
      checked = now
      alive = gs is not None and os.path.exists('/proc/%d' % gs)
      if not alive:
          gs = gamescope_pid(); alive = gs is not None
      if alive: gone = None
      elif now - started > 60:
          gone = gone or now
          if now - gone > 5: return 0
  ```
  Then raise the select timeout to `1.0 if not down else 0.05`, so the hold timing stays precise while the button
  is down.
- Verify: on the ROCKNIX Thor in Big Picture, `top -d 5` must show `pidof` gone and the script near 0%. A tap,
  0.6 s hold and 3 s hold must still give Quick Access, the Steam menu and quitting Steam.
- Needs hardware: yes (Steam on the Thor)

---

## Summary

| ID | Severity | Title |
|---|---|---|
| AUX-01 | medium | ROCKNIX: every Bluetooth pair reports failure; no-bonding keys not stored (`$RUN/bluetooth` hardcoded) |
| AUX-02 | medium | Thor (PipeWire): headphones never called back after sleep/boot (`$LAST` only written via bluez-alsa) |
| AUX-03 | medium | Steam refresh token and the DepotDownloader binary reachable/replaceable over the SMB share |
| AUX-04 | medium | `steam install` early failures leave "downloading 0%" forever; Stop during the fetch ignored |
| AUX-05 | low | Concurrent Steam downloads clobber `steam.progress`; the first can't be stopped |
| AUX-06 | low | Malformed user es_systems.cfg leaves ROCKNIX's menu with no systems |
| AUX-07 | low | steam-thorbtn.py polls `pidof` ~5x/s for the whole Steam session |

## Not checked

- The Bluetooth hardware itself: whether the WCN7851 on the Thor's `uart14` makes `hci0` within the 5 s that `up`
  waits for it, whether `modprobe -r hci_uart` cleanly turns off BT's power-sequencing supply while ath12k keeps
  Wi-Fi up, and whether controllers can page the Thor back after a wake. These need a Thor.
- `bt-pair-bredr` against a real kernel: the just-works auto-accept as initiator with NoInputNoOutput was read in
  the kernel source, not run. Whether a link key it writes into `info` while bluetoothd runs survives bluetoothd's
  own later rewrites of that file was inferred from how BlueZ loads and saves the key file.
- A device name containing a newline could add a fake extra row to `bluetooth devices`. That is cosmetic, so it
  was not reported.
- The stale `call_back` from an earlier wake running into the next sleep: I traced it and found no case where it
  takes away a hold that is still needed. I did not test it.
- DepotDownloader's own behaviour: path handling in depot file names, what it prints, and whether it logs
  tokens. It is upstream code, run as root on the card's folder. Also not checked: whether `install` with an
  expired token hangs on its password prompt with stdin on `/dev/null`.
- The `steam art` SteamGridDB path: the key on curl's command line was already noted by review 05. Image URLs
  are taken from the SGDB response without `--proto =https`. That host is trusted over HTTPS, so I did not report it.
- `rocknix-options`: if `system.cfg` exists but can't be read, `write()` replaces it with only the new key. This
  needs an I/O error, so I did not report it. The ROCKNIX lock file name (`/tmp/.system.cfg.lock`) was not checked
  against ROCKNIX's `set_setting`.
- `ra-netcmd`: an EOF on the command FIFO would make it spin. That doesn't happen today, because banana-ui holds
  the FIFO open `O_RDWR` for the whole game, and the bridge is killed with the game's process group.
- Host-side Python (`tools/rocknix-register.py`, `tools/companions/*.py`, the theme studio, the `store/` and
  `ui/tests/` helpers): these are not shipped on the device, so they are out of scope.
