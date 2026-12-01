# Verification of review 11 (AUX-01 .. AUX-07)

This pass checks `docs/review/11-python-bluetooth-steam.md` against the tree at `9560dd7`. Each finding was re-read in
the cited code, its callers and guards were checked, and it was reproduced on the host where that was cheap.

The two Thor images:
- **Buildroot**: `buildroot/configs/banana_thor_defconfig`, BusyBox init, `etc/banana/hw/thor.conf`
  (`HW_SOUND=pipewire`, `HW_SERVICES` empty). It uses the whole `system/rootfs` overlay, and its share is ksmbd.
- **ROCKNIX**: `rocknix/`, systemd. `hw.conf` sets `HW_SERVICES=systemd` and `HW_SOUND=pipewire`. It ships only the
  libexec scripts listed in `tools/rocknix-banana.sh:37-40` and `tools/rocknix-sideload.sh` (same list). `/data` is
  `/storage/.config/banana-data`, and the share is ROCKNIX's own Samba.

The `steam` tool runs on both Thor images: `steamTool` is set for any board that isn't an RG DS (`ui/src/settings.cpp:285`),
and `steam` is on the ROCKNIX ship list. The RG DS gets it only when asked.

---

## AUX-01: CONFIRMED-WITH-CORRECTED-FIX (medium, ROCKNIX image only)

**Reproduced.** I used stand-in `systemctl` and `bluetoothctl` (pair and connect succeed, `show` reports a
controller), with `HW_SERVICES=systemd` and `HW_SOUND=pipewire`. A controller (`Icon: input-gaming`) gave
`ERROR Failed to pair: no key was kept ...`, `rc=1`. `$RUN/bluetooth` is never created in SD mode.

**What the review missed.** `bt-pair-bredr` is not shipped on ROCKNIX at all: it is in neither `tools/rocknix-banana.sh`'s
`for f in ...` list nor `tools/rocknix-sideload.sh`'s. On ROCKNIX, every headphones pair therefore runs a missing
`/usr/libexec/banana/bt-pair-bredr`, retries for 40 s and fails. That happens even before the key-store problem.

**On the fix.** The `KEYS` and adapter changes are correct, and the Buildroot and RG DS paths are unchanged, because
`KEYS=$RUN/bluetooth` when `SD` is empty. I applied the patch to a copy and ran it on the host:
- With `BANANA_BT_KEYS/<ad>/<mac>/info` holding `[LinkKey]`, the result is `OK`, rc=0.
- Without that file, the result is the error, after the 2 s wait.

Corrected diff (the review's diff, plus the wait as a function, plus shipping the helper):
```diff
--- a/system/rootfs/usr/libexec/banana/bluetooth
 STORE=${BANANA_DATA:-/data/banana}/bluetooth.tar
+# where bluetoothd keeps the pairings: ours in /run (unpacked from the card), or the system's own (ROCKNIX)
+KEYS=$RUN/bluetooth; [ -n "$SD" ] && KEYS=${BANANA_BT_KEYS:-/var/lib/bluetooth}
@@ pair)
             t0=$(cut -d. -f1 /proc/uptime); last=
+            ad=$(ctl show | sed -n 's/^Controller \([0-9A-F:]*\).*/\1/p' | head -n 1)
             while :; do
-                last=$(/usr/libexec/banana/bt-pair-bredr $mac 25 $RUN/bluetooth 2>&1 | tail -n 1)
+                last=$(/usr/libexec/banana/bt-pair-bredr $mac 25 $KEYS $ad 2>&1 | tail -n 1)
@@
-        grep -q '^\[LinkKey\]\|^\[LongTermKey\]' $RUN/bluetooth/*/$mac/info 2>/dev/null ||
+        kept() { grep -q '^\[LinkKey\]\|^\[LongTermKey\]' $KEYS/*/$mac/info 2>/dev/null; }
+        for i in 1 2 3 4 5 6 7 8 9 10; do kept && break; sleep 0.2; done
+        kept ||
--- a/tools/rocknix-banana.sh   (and the same list in tools/rocknix-sideload.sh)
-for f in wifi wifi-nm bluetooth volume ...
+for f in wifi wifi-nm bluetooth bt-pair-bredr volume ...
```
`sleep 0.2` is fine: the script already uses fractional sleeps. ROCKNIX has `python3`, because `start_banana.sh` runs one.

## AUX-02: CONFIRMED-WITH-CORRECTED-FIX (medium, Buildroot Thor image only)

**Confirmed.** `$LAST` is written only by `route()` (bluetooth:213), from `bluealsa-cli`. The Thor defconfig has no
bluez-alsa (only `BLUEZ5_UTILS*`, `PIPEWIRE`, `WIREPLUMBER`). `up` returns at :162 before `bluealsa_start`.

**Which image.** On ROCKNIX, `etc/banana/sleep.d/20-bluetooth` is not shipped: only `20-sound` is copied. The script's
`down` also returns early in SD mode. The finding is therefore the Buildroot Thor's.

**Corrections to the fix:**
1. Gate the new `remember` in `pair`/`connect` with `[ -n "$PW" ]`. On the RG DS, `route()` already does this job,
   and an extra write path there would change behaviour that has passed QA.
2. In `down()`, on the sleep path, cap the new `bluetoothctl` calls at about 3 s. `$CTL` is `timeout 45`, so a
   wedged bluetoothd would hold the sleep for up to 45 s per call. For example:
   `audio_connected() { for m in $(timeout 3 bluetoothctl devices Connected 2>/dev/null | ...); do timeout 3 bluetoothctl info $m 2>/dev/null | grep -q 'Icon: audio-\|Audio Sink' && { echo $m; return; }; done; }`

The rest is correct as written: record the device in `down()` before bluetoothd is killed, keep `quiet=0`, and skip
the 3 s `bluealsa-cli` poll in `call_back` when `$PW` is set. With the fix, `call_back` still runs `$SELF route`. On
PipeWire boards that only does `rm -f $RUN/bt/audio`, which is harmless. Whether WirePlumber or BlueZ reconnect by
themselves after the modules are reloaded must still be checked on hardware. BlueZ's policy plugin reconnects only
after a link loss, so I expect they don't.

## AUX-03: CONFIRMED-WITH-CORRECTED-FIX (medium; both Thor images, with a different fix on each)

**Confirmed for Buildroot (ksmbd).** The veto list at share:63 lacks `account.config`. `HOME=$ST/home` is under `/data`,
and `need()` trusts any `-x "$DD"`. I fetched the real `DepotDownloader-linux-arm64.zip`: its sha256 matches
`DD_SUM`, and it holds one 86 MB `DepotDownloader`.

**Also exposed on ROCKNIX, which the review missed.** The `share` script's SD branch only switches ROCKNIX's Samba
on. ROCKNIX's `smb.conf` (at pin `4fc79d7`, `projects/ROCKNIX/packages/network/samba/config/smb.conf`) exports
`[config] path = /storage/.config`, `public = yes`, `guest account = root`, unless the owner turns on secure mode.
That share holds `banana-data/pc/steam/home/...account.config` (and `banana-data/banana/accounts.conf`). The review's
veto line has no effect there.

**Corrected fix:**
1. **Buildroot, `share`.** ksmbd matches an open against the whole relative path, and `?` and `*` also match `/`
   (`match_pattern`). A plain `*IsolatedStorage` therefore vetoes the folder but not `IsolatedStorage/.../account.config`
   inside it. Veto the whole token store and the binary by path instead. This also covers .NET's other per-user files
   under `HOME` (`.dotnet/corefx/.../x509stores`, the bundle extract dir `.net`), which an SMB user could otherwise
   plant:
   ```diff
   -	veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/
   +	veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/*.beta/*authorized_keys/*account.config/*pc?steam?home*/*pc?steam?DepotDownloader*/
   ```
   (`*.beta` and `*authorized_keys` come from SYS-09; see the merge note below.) The review's smbclient check must
   pass: `get pc/steam/home/.local/share/IsolatedStorage/<...>/account.config -` and
   `put /etc/hostname pc/steam/DepotDownloader` both fail. If the device's ksmbd turns out to stop `*` at `/`, fall back
   to the review's per-name list.
2. **Both images, `steam`: pin the binary.** Don't use a sidecar checksum file, which an attacker can rewrite. Pin
   the binary's own hash, which I computed from the 3.4.0 zip:
   `DD_BIN_SUM=07190213d6eb59799a59fb2cc763f52f51a59bfe8ad0f72c36044fff0fce9a09`.
   ```sh
   need() {
       if [ -x "$DD" ]; then
           [ -n "$BANANA_STEAM_DD" ] && return 0	# (host tests: a stand-in downloader)
           [ "$(sha256sum "$DD" | cut -d' ' -f1)" = "$DD_BIN_SUM" ] && return 0
           say "the downloader on the card isn't the one fetched: fetching it again"; rm -f "$DD"
       fi
       ...unchanged fetch...
   }
   ```
   `system/tests/steam-test.sh`'s stand-in `sha256sum` (around line 226) prints `DD_SUM` for every file. It must
   print `DD_BIN_SUM` for `*/DepotDownloader`, or the fetch case fails. This step is the real guard against a
   replaced binary on both images.
3. **ROCKNIX: move the token store off the `[config]` share.** For example, in `steam`, source `hw.conf` as the other
   scripts do and set `[ "$HW_SERVICES" = systemd ] && SHOME=/storage/.cache/banana-steam || SHOME=$ST/home`. Then use
   `$SHOME` for `HOME` and `DOTNET_BUNDLE_EXTRACT_BASE_DIR`, and in `logout`. Move an existing `$ST/home` across
   once. `/storage/.cache` is not in ROCKNIX's default shares. On ROCKNIX, replacing the binary over SMB adds little
   beyond what the writable `[config]` share already allows as root. Step 2 still covers it.

## AUX-04: CONFIRMED-WITH-CORRECTED-FIX (medium, both Thor images)

**Reproduced.** I set `steam.progress` to `620 0 downloading`, `accounts.conf` to `steam_user=x`, and used a
stand-in `curl` that fails. `steam install "Portal 2.pc"` printed "the downloader couldn't be fetched", `rc=1`, and
`steam.progress` was still `620 0 downloading`. `pollPc` only reacts to a change of state.

**The script fix is right.** Define `PROG`/`prog`/`STOP` first, write `failed <why>` on every early exit, and check
`STOP` after `need`. Also remove the later duplicate `PROG=`/`prog()`/`END=`/`STOP=`/`rm -f`/`prog 0 downloading`
lines (old 338-345). The numeric `id` check is a good addition.

**Correction.** The review says "The UI already shows `failed <why>` states". It doesn't: `renderPc`/`pcSheet` never
read the text after `failed`, and the PC page doesn't render `message`. With the script fix alone, the game falls
back to "Download" with no reason given, so the review's device check ("the sheet must show the failure") would fail.
Add:
```diff
--- a/ui/src/settings_pc.cpp
-		else if (ended) { pcLoad(); libChanged = true; if (pcLevel == 1) pcSheet(); }
+		else if (ended)
+		{
+			if (state.compare(0, 7, "failed ") == 0) message = "The download failed: " + state.substr(7) + ".";
+			pcLoad(); libChanged = true; if (pcLevel == 1) pcSheet();
+		}
@@ renderPc, after status/help are chosen
+		if (!message.empty() && !(g && loading(*g))) help = message;
```
`openPcGames()` already clears `message`.

## AUX-05: CONFIRMED (low, both Thor images)

**Confirmed.** `pcSheet` offers "get" for every other cloud game while one is downloading. Each "get" overwrites
`steam.progress` from the UI (settings_pc.cpp:247) and starts a second DepotDownloader.

**The fix is right.** BusyBox `flock -n` exists, and the `bluetooth` script already uses `flock`. Two notes for the
implementer:
- Take the lock right after the id check, before AUX-04's `prog 0 downloading`. Otherwise the refused run writes its
  own id over the running one's line.
- The UI writes `<id2> 0 downloading` before the refused script runs. While the first download is in `need()` (no
  progress lines), that stale line can show for a moment. The UI-side gate is what prevents this, so do both parts.

`PcRow` has no "disabled" flag. Use a row such as `{ "busy", "Another game is downloading", "", false }`, which the A
handler ignores because the id is unknown. Start the downloader with `7>&-` inside the `{ ...; }` group.

## AUX-06: CONFIRMED-WITH-CORRECTED-FIX (low, ROCKNIX image only)

**Reproduced.** The converter run on `<systemList><system>` gives a `ParseError` traceback, `rc=1`, and no output
file. `banana-ui --systems <missing>` then loads only the built-in Files tile (`Library::loadDefs`).

**Correction.** The verify step needs to point the fallback at a test file, and `os` is imported only later, inside
`main()`. Use an override and import `os` at the top:
```python
import os, sys          # (and drop the later "import os" in main)
...
    try:
        root = ET.parse(sys.argv[1]).getroot()
    except (OSError, ET.ParseError) as e:
        fb = os.environ.get('BANANA_ES_FALLBACK', '/usr/config/emulationstation/es_systems.cfg')
        sys.stderr.write('es-systems-to-banana: %s: %s; %s instead\n' % (sys.argv[1], e, fb))
        root = ET.parse(fb).getroot()
```
I ran this on the host with `BANANA_ES_FALLBACK=rocknix/tests/es_systems.cfg`: `rc=0`, with 12 sections written.

## AUX-07: CONFIRMED (low, ROCKNIX image only: `rocknix/sideload/steam-thorbtn.py`)

**Confirmed.** `select(..., 0.2)` runs every pass, and `steam_running()` runs `pidof` once per pass, or twice per
pass while gamescope is up in the first 60 s.

**The fix is right.** It keeps the original semantics: no "gone" tracking in the first 60 s, and exit after 5 s gone.
`pidof -s` is in both BusyBox and procps. The 0.05 s timeout while the button is down keeps the 0.6 s and 3 s
thresholds exact. A press always wakes `select`, so a 1 s idle timeout doesn't delay taps. If the implementer wants
less change, a simpler alternative is to keep `pidof` and check only when `now - checked >= 1.0`, which still cuts
the forks from 5 to 1 per second. A hardware check is needed only for the button timings.

---

## SYS-09 / AUX-03 merge note

SYS-09 (05-system-scripts.md) and AUX-03 item 1 edit the same line: `share:63`, the ksmbd `veto files`. The `[sd2]`
section is copied from `[banana]`, so it inherits that line. The two fixes don't conflict: each only adds patterns.
**Make one commit with the combined line:**
```
veto files = /*host_key_ed25519/*accounts.conf/*ra.token/*wifi.conf/*nas.conf/*nas.key/*.beta/*authorized_keys/*account.config/*pc?steam?home*/*pc?steam?DepotDownloader*/
```
In the same commit, update the comment above it (share:59-62) to mention the beta password, SSH keys and the Steam
token and downloader.

Both fixes apply to the Buildroot images only. On ROCKNIX, `share` exits in its SD branch, and ROCKNIX's Samba
`[config]` share exposes `/storage/.config/banana-data` wholesale. On ROCKNIX, SYS-09's `updates/.beta` and
`ssh/authorized_keys` are therefore just as reachable. That needs a ROCKNIX-side decision: Samba secure mode by
default when the menu switches sharing on, or data kept outside `/storage/.config`. Neither veto line can cover it.

## Verdicts

| ID | Image | Verdict | Severity |
|---|---|---|---|
| AUX-01 | ROCKNIX | CONFIRMED-WITH-CORRECTED-FIX (also ship `bt-pair-bredr` on ROCKNIX) | medium |
| AUX-02 | Buildroot Thor | CONFIRMED-WITH-CORRECTED-FIX (gate with `$PW`, short timeouts in `down`) | medium |
| AUX-03 | both | CONFIRMED-WITH-CORRECTED-FIX (path vetoes, pinned binary hash, ROCKNIX token store moved) | medium |
| AUX-04 | both | CONFIRMED-WITH-CORRECTED-FIX (the UI doesn't show `failed <why>` yet) | medium |
| AUX-05 | both | CONFIRMED | low |
| AUX-06 | ROCKNIX | CONFIRMED-WITH-CORRECTED-FIX (`os` import, fallback override) | low |
| AUX-07 | ROCKNIX | CONFIRMED | low |
