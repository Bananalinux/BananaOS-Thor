# The AYN Thor against Android, stream D: system, storage, network, notices, access, safety (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh d. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Td); the PNGs and logs are $OUT/thor-d-*.
Td=$OUT/thor-d-fx
rm -rf "$Td"; "$HERE/tests/fixture.sh" "$Td" >/dev/null
mkdir -p "$Td/run" "$Td/ds" "$Td/libexec"
[ ! -f "$Td/data/settings.conf" ] || sed -i '/^theme *=/d' "$Td/data/settings.conf"
touch "$Td/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Td/handheld"; chmod +x "$Td/handheld"
# td_run <name> <script> [VAR=value ...]: the log in $OUT/thor-d-<name>.log (stand-in tools go in $Td/libexec,
# which BANANA_LIBEXEC names)
td_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Td/data/wifi.conf" BANANA_RUN="$Td/run" BANANA_DS_ROOT="$Td/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Td/handheld" BANANA_LIBEXEC="$Td/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-d-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Td/roms" --data "$Td/data" --script "$scr" 2> "$OUT/thor-d-$n.log" || { echo "FAIL thor-d: banana-ui ($n) exited $?"; fail=1; }
}
td_check() { grep -q -- "$2" "$OUT/thor-d-$1.log" || { echo "FAIL thor-d ($1): no '$2'"; fail=1; }; }
td_not() { if grep -q -- "$2" "$OUT/thor-d-$1.log"; then echo "FAIL thor-d ($1): '$2'"; fail=1; fi; }

# (the stream's checks go below)

# ---- D1 notices: notify's files taken by the menu, shown one at a time, kept on the card; Do not disturb; the page ----
N=$HERE/../system/rootfs/usr/libexec/banana/notify
rm -rf "$Td/run/notices"; rm -f "$Td/data/notices.log"
BANANA_RUN="$Td/run" BANANA_NOW=1767225000 sh "$N" --icon save "Saved" "In banana/saves" || { echo "FAIL thor-d: notify failed"; fail=1; }
BANANA_RUN="$Td/run" BANANA_NOW=1767225060 sh "$N" --game "Bluetooth	pad" "connected
now" || { echo "FAIL thor-d: notify (--game) failed"; fail=1; }
BANANA_RUN="$Td/run" sh "$N" 2>/dev/null && { echo "FAIL thor-d: notify with no title said yes"; fail=1; }
[ "$(ls "$Td/run/notices" | grep -c '\.n$')" = 2 ] || { echo "FAIL thor-d: notify didn't post two notices: $(ls "$Td/run/notices")"; fail=1; }
grep -qx 'title=Bluetooth pad' "$Td/run/notices/"*.n && grep -qx 'text=connected now' "$Td/run/notices/"*.n && grep -qx 'game=1' "$Td/run/notices/"*.n ||
    { echo "FAIL thor-d: notify's file: $(cat "$Td/run/notices/"*.n | tr '\n' '|')"; fail=1; }
td_run notices "notices; shot nt; noticeshide; notices"
td_check notices "notice came: Saved: In banana/saves"
td_check notices "notice came: Bluetooth pad: connected now"
td_check notices "notices: showing Saved, 1 waiting"
td_check notices "notices: none showing, 0 waiting"
[ -z "$(ls "$Td/run/notices")" ] || { echo "FAIL thor-d: the menu left the posted files: $(ls "$Td/run/notices")"; fail=1; }
[ "$(wc -l < "$Td/data/notices.log")" = 2 ] && grep -q "^1767225000	save	0	Saved	In banana/saves$" "$Td/data/notices.log" ||
    { echo "FAIL thor-d: notices.log: $(tr '\n' '|' < "$Td/data/notices.log")"; fail=1; }
# (the banner drawn: the top screen with it isn't the top screen after it went)
td_run notices-none "shot nn"
cmp -s "$OUT/thor-d-nt-top.png" "$OUT/thor-d-nn-top.png" && { echo "FAIL thor-d: no notice drawn on the top screen"; fail=1; }
# Do not disturb: into the list, nothing shown
echo "notices_dnd = on" >> "$Td/data/settings.conf"
BANANA_RUN="$Td/run" BANANA_NOW=1767225300 sh "$N" "Quiet one"
td_run notices-dnd "notices"
td_check notices-dnd "notice came: Quiet one"
td_check notices-dnd "notices: none showing, 0 waiting"
sed -i '/^notices_dnd/d' "$Td/data/settings.conf"
grep -q "	Quiet one	" "$Td/data/notices.log" || { echo "FAIL thor-d: a notice under Do not disturb isn't in the list"; fail=1; }
# the page: newest first, X twice clears
td_run notices-page "noticespage; shot np; press x; press x"
td_check notices-page "notices open: 3"
td_check notices-page "notices cleared"
[ -e "$Td/data/notices.log" ] && { echo "FAIL thor-d: Clear all left notices.log"; fail=1; }

# ---- D2 date & time: the page sets the clock through datetime (a stand-in here) and turns the automatic time off ----
printf '#!/bin/sh\necho "$*" >> "%s/datetime.log"\n' "$Td" > "$Td/libexec/datetime"; chmod +x "$Td/libexec/datetime"
rm -f "$Td/datetime.log"; sed -i '/^time_auto/d' "$Td/data/settings.conf"
# (2026-01-01 00:00 UTC: the year up, then the minute (four to the right) down, wrapping to 59; A sets it)
td_run datetime "datetimepage; press up; press right; press right; press right; press right; press down; shot dt; press a; wait 300" TZ=UTC
td_check datetime "datetime open"
td_check datetime "datetime set 2027-01-01 00:59"
[ "$(cat "$Td/datetime.log" 2>/dev/null)" = "set 2027-01-01 00:59" ] || { echo "FAIL thor-d: datetime wasn't run with the date set: $(cat "$Td/datetime.log" 2>/dev/null)"; fail=1; }
grep -q '^time_auto = off' "$Td/data/settings.conf" || { echo "FAIL thor-d: setting the time by hand left the automatic time on"; fail=1; }
sed -i '/^time_auto/d' "$Td/data/settings.conf"

# ---- D3 storage: the page reads the tool's count (a stand-in here), largest games first; X twice clears a cache ----
cat > "$Td/libexec/storage" <<SH
#!/bin/sh
echo "\$*" >> "$Td/storage.log"
[ "\$1" = usage ] && printf 'roms.gba=1000\nroms.nds=2048000\nsaves=500\ncache.menu=300\nbig=1900000 nds/Banana Kart.nds\nbig=900 gba/a.gba\ntotal=62000000\nfree=31000000\nstate=counting\n'
exit 0
SH
chmod +x "$Td/libexec/storage"; rm -f "$Td/storage.log"
td_run storage "storagepage; shot st; press down; press down; press down; press x; press x"
td_check storage "storage open: 7 kinds, counting"
td_check storage "storage cleared menu"
# (the games on a file system of their own, ROCKNIX's sideload: the tool's sys. lines, said on the top screen)
sed -i 's/total=62000000\\n/total=62000000\\nsys.total=80000000\\nsys.free=64000000\\n/' "$Td/libexec/storage"
td_run storage-sys "storagepage"
td_check storage-sys "storage open: 7 kinds, counting, the system's storage 61.0 GB free of 76.3 GB"
sed -i 's/sys.total=80000000\\nsys.free=64000000\\n//' "$Td/libexec/storage"
grep -qx "clear-cache menu" "$Td/storage.log" || { echo "FAIL thor-d: Storage's X twice didn't clear the menu's cache: $(tr '\n' '|' < "$Td/storage.log")"; fail=1; }

# ---- D4/F10 USB connection: the row runs usb-mode apply with the choice written (a stand-in here) ----
printf '#!/bin/sh\necho "$* $(grep "^usb_mode" "%s/data/settings.conf")" >> "%s/usb-mode.log"\n' "$Td" "$Td" > "$Td/libexec/usb-mode"; chmod +x "$Td/libexec/usb-mode"
rm -f "$Td/usb-mode.log"
td_run usb "section System; rowkey usb_mode; rowstate; press right; wait 300; rowstate"
td_check usb "System|USB connection|usb_mode|.*|As the image says|choice"
td_check usb "System|USB connection|usb_mode|.*|Charge only|choice"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/usb-mode.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/usb-mode.log" 2>/dev/null)" = "apply usb_mode = charge" ] || { echo "FAIL thor-d: USB connection didn't apply its choice: $(cat "$Td/usb-mode.log" 2>/dev/null)"; fail=1; }
sed -i '/^usb_mode/d' "$Td/data/settings.conf"

# ---- D9 report: the row runs report make (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/report.log"\n' "$Td" > "$Td/libexec/report"; chmod +x "$Td/libexec/report"
rm -f "$Td/report.log"
td_run report "section System; rowkey report; rowstate; press a; wait 300"
td_check report "System|Make a report|report|"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/report.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/report.log" 2>/dev/null)" = make ] || { echo "FAIL thor-d: Make a report didn't run report make: $(cat "$Td/report.log" 2>/dev/null)"; fail=1; }

# ---- D6 backup: the row runs backup make (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/backup.log"\n' "$Td" > "$Td/libexec/backup"; chmod +x "$Td/libexec/backup"
rm -f "$Td/backup.log"
td_run backup "section System; rowkey backup; rowstate; press a; wait 300"
td_check backup "System|Back up now|backup|"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/backup.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/backup.log" 2>/dev/null)" = make ] || { echo "FAIL thor-d: Back up now didn't run backup make: $(cat "$Td/backup.log" 2>/dev/null)"; fail=1; }

# ---- D7 mono sound: the row runs sound-server mono with the choice (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/sound.log"\n' "$Td" > "$Td/libexec/sound-server"; chmod +x "$Td/libexec/sound-server"
rm -f "$Td/sound.log"
td_run mono "section Display & sound; rowkey sound_mono; rowstate; press right; wait 300; rowstate"
td_check mono "Display & sound|Mono sound|sound_mono|.*|On|choice"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/sound.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/sound.log" 2>/dev/null)" = "mono on" ] || { echo "FAIL thor-d: Mono sound didn't run sound-server mono on: $(cat "$Td/sound.log" 2>/dev/null)"; fail=1; }
sed -i '/^sound_mono/d' "$Td/data/settings.conf"

# ---- D5 flight mode: the row runs flight with the choice (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/flight.log"\n' "$Td" > "$Td/libexec/flight"; chmod +x "$Td/libexec/flight"
rm -f "$Td/flight.log"
td_run flight "section Network; rowkey flight; rowstate; press right; wait 300; rowstate"
td_check flight "Network|Flight mode|flight|.*|On|choice"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/flight.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/flight.log" 2>/dev/null)" = "on" ] || { echo "FAIL thor-d: Flight mode didn't run flight on: $(cat "$Td/flight.log" 2>/dev/null)"; fail=1; }
sed -i '/^flight/d' "$Td/data/settings.conf"

# ---- D8 lock: set from the page (a sequence twice), asked at the start, a wrong one refused, the right one lets in ----
cp "$HERE/../system/rootfs/usr/libexec/banana/lock" "$Td/libexec/lock"; rm -f "$Td/data/lock.conf"
td_run lock-set "lockpage; press up; press up; press a; press b; press start; press up; press up; press a; press b; press start"
td_check lock-set "lock open: new"
td_check lock-set "lock set"
grep -q '^hash=' "$Td/data/lock.conf" 2>/dev/null || { echo "FAIL thor-d: no lock.conf with a hash"; fail=1; }
grep -q 'up' "$Td/data/lock.conf" && { echo "FAIL thor-d: the sequence itself is in lock.conf"; fail=1; }
td_run lock-start "lockstart; shot lk; press up; press start; rowstate; press up; press up; press a; press b; press start; wait 300"
td_check lock-start "lock at start: asked"
td_check lock-start "lock: wrong"
td_check lock-start "lock: right"
# no way past it: the quick menu, a settings page and touches opened over it still give the keys to the lock
td_run lock-paths "lockstart; quick; press start; lockstate; section System; press start; press b; touch 0 300 300; lockstate; shot lkp; press select; press up; press up; press a; press b; press start; lockstate"
[ "$(grep -c 'lock: wrong' "$OUT/thor-d-lock-paths.log")" = 2 ] || { echo "FAIL thor-d: a page opened over the lock took a key: $(grep 'lock' "$OUT/thor-d-lock-paths.log" | tr '\n' '|')"; fail=1; }
td_check lock-paths "lockstate: held=1 open=1"
td_check lock-paths "lockstate: held=0"
# asked again after a sleep (a jump of the boot clock over the monotonic one; BANANA_SLEPT fakes it)
td_run lock-wake "lookwake; lookwake; lockstate" BANANA_SLEPT=60
td_check lock-wake "lookwake: no lock asked"
td_check lock-wake "lookwake: locked"
td_check lock-wake "lockstate: held=1"
td_run lock-nowake "lookwake; lookwake; lockstate"
td_not lock-nowake "lookwake: locked"
# removed from the page: the current one, then Start alone
td_run lock-off "lockpage; press up; press up; press a; press b; press start; press start"
td_check lock-off "lock open: current"
td_check lock-off "lock removed"
[ -e "$Td/data/lock.conf" ] && { echo "FAIL thor-d: the lock wasn't removed"; fail=1; }

# ---- D5 VPN: the row only with banana/wireguard.conf on the card; it runs vpn up (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/vpn.log"\n' "$Td" > "$Td/libexec/vpn"; chmod +x "$Td/libexec/vpn"
rm -f "$Td/vpn.log" "$Td/data/wireguard.conf"
td_run vpn-none "section Network; rowkey vpn"
td_check vpn-none "rowkey vpn: no such row"
printf '[Interface]\nPrivateKey = x\n' > "$Td/data/wireguard.conf"
td_run vpn "section Network; rowkey vpn; rowstate; press right; wait 300"
td_check vpn "Network|VPN|vpn|"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/vpn.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/vpn.log" 2>/dev/null)" = up ] || { echo "FAIL thor-d: VPN on didn't run vpn up: $(cat "$Td/vpn.log" 2>/dev/null)"; fail=1; }
rm -f "$Td/data/wireguard.conf"; sed -i '/^vpn/d' "$Td/data/settings.conf"

# ---- D9 safe start: Restart in safe mode writes the session's one-shot flag (A twice); a safe start draws the built-in
# theme, not the Thor's (banana-ui-session itself: system/tests/safe-start-test.sh) ----
rm -f "$Td/data/safe-next"
td_run safe-row "section System; rowkey safe_restart; rowstate; press a; press right; press a" BANANA_SAFE_NORESTART=1
td_check safe-row "System|Restart in safe mode|safe_restart|"
td_check safe-row "safe-next written"
[ -f "$Td/data/safe-next" ] || { echo "FAIL thor-d: Restart in safe mode left no flag"; fail=1; }
rm -f "$Td/data/safe-next"
td_run safe-normal "home 0; wait 300; shot sfn"
td_run safe-on "home 0; wait 300; shot sfs" BANANA_SAFE=1
cmp -s "$OUT/thor-d-sfn-top.png" "$OUT/thor-d-sfs-top.png" && { echo "FAIL thor-d: a safe start drew the Thor's own theme"; fail=1; }

# ---- D1 the notice's glyph in the banner's square (--icon save), the "!" without one ----
rm -rf "$Td/run/notices"
BANANA_RUN="$Td/run" BANANA_NOW=1767225000 sh "$N" --icon save "Saved" "In banana/saves"
td_run notice-icon "notices; shot ni"
BANANA_RUN="$Td/run" BANANA_NOW=1767225000 sh "$N" "Saved" "In banana/saves"
td_run notice-plain "notices; shot np0"
convert "$OUT/thor-d-ni-top.png" -crop 140x140+270+20 "$OUT/thor-d-ni-sq.png" 2>/dev/null
convert "$OUT/thor-d-np0-top.png" -crop 140x140+270+20 "$OUT/thor-d-np0-sq.png" 2>/dev/null
cmp -s "$OUT/thor-d-ni-sq.png" "$OUT/thor-d-np0-sq.png" && { echo "FAIL thor-d: the notice's glyph isn't in its square"; fail=1; }
rm -f "$Td/data/notices.log"

# ---- D6 restore from Settings (A twice) and the weekly backup at the start (a stand-in backup tool) ----
cat > "$Td/libexec/backup" <<SH
#!/bin/sh
echo "\$*" >> "$Td/backup.log"
[ "\$1" = list ] && cat "$Td/backups.list" 2>/dev/null
exit 0
SH
chmod +x "$Td/libexec/backup"; rm -f "$Td/backup.log"; : > "$Td/backups.list"
printf 'backup-20251231-120000.tar\t1200\n' > "$Td/backups.list"
td_run restore "section System; rowkey backup_restore; rowstate; press a; press right; press a" BANANA_SAFE_NORESTART=1
td_check restore "System|Restore the last backup|backup_restore|"
td_check restore "backup restore backup-20251231-120000.tar: done"
grep -qx "restore backup-20251231-120000.tar" "$Td/backup.log" || { echo "FAIL thor-d: the newest backup wasn't restored: $(tr '\n' '|' < "$Td/backup.log")"; fail=1; }
# a backup's name is the card's to choose: one with a quote in it reaches the tool as one word, never the shell
rm -f "$Td/backup.log" "$Td/pwned"
printf "backup-x'; touch %s/pwned; '.tar\t1\n" "$Td" > "$Td/backups.list"
td_run restore-quote "section System; rowkey backup_restore; press a; press right; press a; backupoffer" BANANA_SAFE_NORESTART=1
[ -e "$Td/pwned" ] && { echo "FAIL thor-d: a backup's name ran as a command"; fail=1; }
grep -qxF "restore backup-x'; touch $Td/pwned; '.tar" "$Td/backup.log" || { echo "FAIL thor-d: the quoted name: $(tr '\n' '|' < "$Td/backup.log")"; fail=1; }
printf 'backup-20251231-120000.tar\t1200\n' > "$Td/backups.list"
# weekly: off, nothing; on with one a day old, nothing; on with one 12 days old, or none, a new one
rm -f "$Td/backup.log"
td_run weekly-off "backupdue" TZ=UTC
td_check weekly-off "backupdue: not due"
echo "backup_weekly = on" >> "$Td/data/settings.conf"
td_run weekly-fresh "backupdue" TZ=UTC
td_check weekly-fresh "backupdue: not due"
printf 'backup-20251220-120000.tar\t1200\n' > "$Td/backups.list"
td_run weekly-old "backupdue" TZ=UTC
td_check weekly-old "backupdue: started"
: > "$Td/backups.list"
td_run weekly-none "backupdue" TZ=UTC
td_check weekly-none "backupdue: started"
for i in 1 2 3 4 5 6 7 8 9 10; do [ "$(grep -c '^make$' "$Td/backup.log" 2>/dev/null)" = 2 ] && break; sleep 0.2; done
[ "$(grep -c '^make$' "$Td/backup.log")" = 2 ] || { echo "FAIL thor-d: the weekly backups made: $(tr '\n' '|' < "$Td/backup.log")"; fail=1; }
sed -i '/^backup_weekly/d' "$Td/data/settings.conf"

# ---- D7 balance: the row runs sound-server balance with the step chosen (a stand-in here) ----
rm -f "$Td/sound.log"
td_run balance "section Display & sound; rowkey sound_balance; rowstate; press right; wait 300; rowstate"
td_check balance "Display & sound|Balance|sound_balance|.*|Right 25%|choice"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/sound.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/sound.log" 2>/dev/null)" = "balance 25" ] || { echo "FAIL thor-d: Balance didn't run sound-server balance 25: $(cat "$Td/sound.log" 2>/dev/null)"; fail=1; }
sed -i '/^sound_balance/d' "$Td/data/settings.conf"

# ---- D12 Moonlight's PC from Settings: the address typed, run-moonlight pair run with it (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/moonlight.log"\n' "$Td" > "$Td/libexec/run-moonlight"; chmod +x "$Td/libexec/run-moonlight"
rm -f "$Td/moonlight.log"
td_run moonlight "section Network; rowkey moonlight; rowstate; press a; type 192.168.1.9; shot ml; press start; wait 300" BANANA_MOONLIGHT="$Td/ml"
td_check moonlight "Network|Moonlight|moonlight|"
td_check moonlight "moonlight pair 192.168.1.9"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/moonlight.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/moonlight.log" 2>/dev/null)" = "pair 192.168.1.9" ] || { echo "FAIL thor-d: Moonlight didn't pair with the address typed: $(cat "$Td/moonlight.log" 2>/dev/null)"; fail=1; }

# ---- D8 a child's handheld: Settings ask for the lock first; Select goes back, the right sequence opens them ----
cp "$HERE/../system/rootfs/usr/libexec/banana/lock" "$Td/libexec/lock"
echo "up down a b" | BANANA_DATA="$Td/data" sh "$Td/libexec/lock" set >/dev/null
echo "child = on" >> "$Td/data/settings.conf"
td_run child "section System; lockstate; press select; lockstate; section System; press up; press down; press a; press b; press start; rowkey child; rowstate"
td_check child "lock: Settings asked for on a child's handheld"
td_check child "lockstate: held=0 open=0"
td_check child "lock: right"
td_check child "System|A child's handheld|child|"
# a page opened another way than Settings' list (here Notices, by name, as a tile or the launch file opens Files)
# asks too, once per opening, then shows that page; the quick menu doesn't ask
td_run child-files "noticespage; lockstate; press select; lockstate; noticespage; press up; press down; press a; press b; press start; lockstate; shot chf"
[ "$(grep -c "lock: Settings asked for on a child's handheld" "$OUT/thor-d-child-files.log")" = 2 ] || { echo "FAIL thor-d: a page opened on a child's handheld without the lock"; fail=1; }
td_check child-files "lockstate: held=0 open=0"
td_check child-files "lock: right"
td_run child-quick "quick; lockstate"
td_not child-quick "Settings asked for"
sed -i '/^child/d' "$Td/data/settings.conf"; rm -f "$Td/data/lock.conf"
td_run child-off "section System; rowkey child; rowstate"
td_not child-off "Settings asked for"

# ---- D5 hotspot: the row runs hotspot up (a stand-in here) ----
printf '#!/bin/sh\necho "$*" >> "%s/hotspot.log"\n' "$Td" > "$Td/libexec/hotspot"; chmod +x "$Td/libexec/hotspot"
rm -f "$Td/hotspot.log"
td_run hotspot "section Network; rowkey hotspot; rowstate; press right; wait 300"
td_check hotspot "Network|Hotspot|hotspot|"
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$Td/hotspot.log" ] && break; sleep 0.2; done
[ "$(cat "$Td/hotspot.log" 2>/dev/null)" = up ] || { echo "FAIL thor-d: Hotspot on didn't run hotspot up: $(cat "$Td/hotspot.log" 2>/dev/null)"; fail=1; }
sed -i '/^hotspot/d' "$Td/data/settings.conf"

# ---- D1 a --game notice on the game panel while a game plays (Notices in games on); the others wait for the menu ----
rm -rf "$Td/run/notices"; rm -f "$Td/data/notices.log"
BANANA_RUN="$Td/run" sh "$N" --game --icon clock "Play time is up" "The game ends in a minute."
BANANA_RUN="$Td/run" sh "$N" "Backup saved" "Not for over a game"
td_run game-notice-off "gamepanel 1 $Td/roms/gba/x.gba; wait 1200; panelupdate; gshot gn0"
td_not game-notice-off "game notice:"
echo "notices_game = on" >> "$Td/data/settings.conf"
td_run game-notice "gamepanel 1 $Td/roms/gba/x.gba; wait 1200; panelupdate; gshot gn1"
td_check game-notice "game notice: Play time is up"
grep -q "^title=Backup saved" "$Td/run/notices/"*.n 2>/dev/null || { echo "FAIL thor-d: the panel took a notice that wasn't for over a game"; fail=1; }
cmp -s "$OUT/thor-d-gn0-bot.png" "$OUT/thor-d-gn1-bot.png" && { echo "FAIL thor-d: no notice drawn on the game panel"; fail=1; }
sed -i '/^notices_game/d' "$Td/data/settings.conf"; rm -rf "$Td/run/notices"
# a backup on the card at the first boot: a notice says where to restore it (none without one)
cp "$HERE/../system/rootfs/usr/libexec/banana/notify" "$Td/libexec/notify"; rm -rf "$Td/run/notices"
printf 'backup-20251231-120000.tar\t1200\n' > "$Td/backups.list"
td_run offer "backupoffer"
td_check offer "backupoffer: said"
grep -qx "title=A backup is on the card" "$Td/run/notices/"*.n 2>/dev/null || { echo "FAIL thor-d: no notice about the backup found"; fail=1; }
: > "$Td/backups.list"; rm -rf "$Td/run/notices"
td_run offer-none "backupoffer"
td_check offer-none "backupoffer: none"
rm -f "$Td/libexec/notify"

# ---- the lock slows guessing: after three wrong sequences the right one is refused until the wait is over ----
cp "$HERE/../system/rootfs/usr/libexec/banana/lock" "$Td/libexec/lock"
echo "up down a b" | BANANA_DATA="$Td/data" sh "$Td/libexec/lock" set >/dev/null
td_run lock-slow "lockstart; press a; press start; press a; press start; press a; press start; press up; press down; press a; press b; press start; lockstate"
[ "$(grep -c 'lock: wrong' "$OUT/thor-d-lock-slow.log")" = 3 ] || { echo "FAIL thor-d: three wrong sequences: $(grep -c 'lock: wrong' "$OUT/thor-d-lock-slow.log")"; fail=1; }
td_check lock-slow "lock: too soon"
td_check lock-slow "lockstate: held=1"
td_not lock-slow "lock: right"
rm -f "$Td/data/lock.conf"

# ---- the lock after a sleep during a game: the game-wait loops' look (gameLockDue) asks, and they hold the game ----
cp "$HERE/../system/rootfs/usr/libexec/banana/lock" "$Td/libexec/lock"
echo "up down a b" | BANANA_DATA="$Td/data" sh "$Td/libexec/lock" set >/dev/null
td_run game-lock "gamelockdue; gamelockdue; lockstate" BANANA_SLEPT=60
td_check game-lock "gamelockdue: no"
td_check game-lock "gamelockdue: held"
td_check game-lock "lock: asked after a sleep during a game"
td_check game-lock "lockstate: held=1"
td_run game-nolock "gamelockdue; gamelockdue; lockstate"
td_not game-nolock "gamelockdue: held"
rm -f "$Td/data/lock.conf"
td_run game-lock-none "gamelockdue; gamelockdue" BANANA_SLEPT=60
td_not game-lock-none "gamelockdue: held"

# ---- a sleep during a game on a VT of its own (BananaDS): the game is ended, not left playable; the lock is asked ----
cp "$HERE/../system/rootfs/usr/libexec/banana/lock" "$Td/libexec/lock"
echo "up down a b" | BANANA_DATA="$Td/data" sh "$Td/libexec/lock" set >/dev/null
td_run sleep-vt "gamesleep 1; gamesleep 1; lockstate" BANANA_SLEPT=60
td_check sleep-vt "gamesleep: end"
td_check sleep-vt "lockstate: held=1"
td_run sleep-samevt "gamesleep 0; gamesleep 0" BANANA_SLEPT=60
td_check sleep-samevt "gamesleep: hold"
td_run sleep-none "gamesleep 1; gamesleep 1"
td_not sleep-none "gamesleep: end"
rm -f "$Td/data/lock.conf"
