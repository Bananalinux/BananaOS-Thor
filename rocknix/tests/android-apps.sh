#!/bin/sh
# usr/libexec/banana/android-apps and run-android against a stand-in for banana-android (the Android runtime, the
# android-compat side): the Android tab's tiles from Android's app list (made, kept, removed, odd labels), no tab without
# Android, Aurora Store's first start (the pinned SHA-256, device owner), an app launched and waited for, the menu's Quit,
# APK files and bundles installed, and the apps' data backed up and restored (refused while Android runs, foreign
# archives refused, data given to the app's current user id). Run under busybox sh when $BUSYBOX is set (the device's
# shell), else sh.
HERE=$(cd "$(dirname "$0")/../.." && pwd)
X=$HERE/system/rootfs/usr/libexec/banana/android-apps
RA=$HERE/system/rootfs/usr/libexec/banana/run-android
SH=${BUSYBOX:+$BUSYBOX }sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL android-apps: $*"; fail=1; }
S=$T/state; AD=$T/adata; TL=$T/tiles; KIT=$T/kit; LIB=$T/lib
mkdir -p "$S" "$AD/icons" "$AD/system" "$TL" "$KIT" "$LIB" "$T/run" "$T/card"
cp "$X" "$LIB/android-apps"
# the stand-in, as android-compat's banana-android answers (its contract in agents-1130/android-compat.md): state in
# $S (up = running, list = its app list, running.<pkg> = an app alive: "shell pidof" prints a pid), every call in $S/log
cat > "$T/banana-android" <<EOF
#!/bin/sh
echo "\$*" >> "$S/log"
case \$1 in
status) if [ -e "$S/up" ]; then echo state=running; else echo state=stopped; fi; echo binder=loaded ;;
start) [ -e "$S/nostart" ] && exit 1; : > "$S/up"; echo running ;;
stop) rm -f "$S/up"; echo stopped ;;
list) [ -e "$S/up" ] || exit 1; cat "$S/list" 2>/dev/null ;;
launch) [ -e "$S/up" ] || exit 1; [ "\$3" = top ] || exit 2; [ -e "$S/stay.\$2" ] || : > "$S/running.\$2"; echo launched ;;
close) rm -f "$S/running.\$2"; echo closed ;;
install) shift; [ -e "$S/up" ] || exit 1; [ \$# = 1 ] && [ -f "\$1" ] || exit 1; basename "\$1" >> "$S/installed"
    case "\$1" in *Aurora*) printf 'com.aurora.store\tAurora Store\n' >> "$S/list" ;; esac; echo installed ;;
shell) shift; echo "\$*" >> "$S/shell"
    if [ "\$1" = pidof ]; then
        [ -e "$S/running.\$2" ] || exit 1
        # (the app runs for RUNS checks, then is closed)
        n=\$(cat "$S/runs.\$2" 2>/dev/null || echo 0); n=\$((n + 1)); echo \$n > "$S/runs.\$2"
        [ \$n -ge \${RUNS:-2} ] && rm -f "$S/running.\$2" "$S/runs.\$2"; echo 4242
    fi ;;
*) exit 2 ;;
esac
EOF
chmod +x "$T/banana-android"
aa() { env BANANA_ANDROID="$T/banana-android" BANANA_ANDROID_DATA="$AD" BANANA_ANDROID_TILES="$TL" BANANA_ANDROID_KIT="$KIT" \
    BANANA_LIBEXEC="$LIB" BANANA_RUN="$T/run" BANANA_CARD="$T/card" BANANA_NOW=${BANANA_NOW:-1767225600} ANDROID_CHOWN="$T/chown" \
    ANDROID_WAIT_START=3 $SH "$X" "$@"; }
printf '#!/bin/sh\necho "$*" >> "%s/chowns"\n' "$T" > "$T/chown"; chmod +x "$T/chown"
tiles() { ls "$TL" | grep '\.android$' | LC_ALL=C sort | tr '\n' '|'; }

# A1: no banana-android: the tiles this tool made go, the owner's own stay
printf '# x (made by android-apps sync)\npackage = com.old\n' > "$TL/Old.android"
printf 'package = com.mine\n' > "$TL/Mine.android"
: > "$TL/Old.png"; mkdir -p "$TL/media/box"; : > "$TL/media/box/Old.png"
env BANANA_ANDROID="$T/none" BANANA_ANDROID_TILES="$TL" BANANA_LIBEXEC="$LIB" $SH "$X" sync >/dev/null || bad "sync without Android failed"
[ "$(tiles)" = "Mine.android|" ] || bad "without Android the made tiles should go, the owner's stay: $(tiles)"
[ -e "$TL/media/box/Old.png" ] && bad "a removed tile's icon stayed"
rm -f "$TL/Mine.android"

# A2: Android installed, stopped: the Aurora Store tile is made, nothing else
out=$(aa sync) || bad "sync (stopped) failed"
[ "$(tiles)" = "Aurora Store.android|" ] || bad "stopped: only Aurora Store's tile expected: $(tiles)"
grep -qx 'package = com.aurora.store' "$TL/Aurora Store.android" || bad "Aurora's tile has no package"
grep -q '^list' "$S/log" 2>/dev/null && bad "stopped: Android was asked for its list (it would have to start)"

# A3: running: one tile per app with its icon; odd labels; a second sync changes nothing; a removed app goes
: > "$S/up"
printf 'com.limelight\tMoonlight\ncom.aurora.store\tAurora Store\ncom.a.b\tAC/DC: Live\ncom.c.d\tTwin\ncom.e.f\tTwin\nnot a package\tX\ncom.g.h\t..\n' > "$S/list"
echo png1 > "$AD/icons/com.limelight.png"
out=$(aa sync) || bad "sync (running) failed"
want='AC-DC: Live.android|Aurora Store.android|Moonlight.android|Twin (com.e.f).android|Twin.android|com.g.h.android|'
[ "$(tiles)" = "$want" ] || bad "tiles: $(tiles), want $want"
grep -qx 'package = com.limelight' "$TL/Moonlight.android" || bad "Moonlight's tile has no package"
grep -q 'made by android-apps sync' "$TL/Moonlight.android" || bad "a tile without the marker"
[ "$(cat "$TL/media/box/Moonlight.png" 2>/dev/null)" = png1 ] || bad "Moonlight's icon isn't its box art"
out=$(aa sync); case $out in *", 0 change(s)") ;; *) bad "a second sync changed something: $out" ;; esac
echo png2 > "$AD/icons/com.limelight.png"
out=$(aa sync); case $out in *", 1 change(s)") ;; *) bad "a new icon should be one change: $out" ;; esac
printf 'com.aurora.store\tAurora Store\n' > "$S/list"
aa sync >/dev/null
[ "$(tiles)" = "Aurora Store.android|" ] || bad "uninstalled apps' tiles stayed: $(tiles)"
[ -e "$TL/media/box/Moonlight.png" ] && bad "an uninstalled app's icon stayed"

# A6: Aurora Store's first start: a wrong kit file is refused (nothing installed), the right one installed + device owner
rm -f "$S/up" "$S/log" "$S/installed" "$S/shell"; : > "$S/list"
echo not-aurora > "$KIT/AuroraStore-4.8.5.apk"
aa launch "$TL/Aurora Store.android" 2>/dev/null && bad "a kit APK with the wrong SHA-256 was accepted"
[ -e "$S/installed" ] && bad "a wrong Aurora file was installed"
SUM=$(sed -n 's/^AURORA_SHA256=//p' "$X")
[ "$SUM" = 8de3fee45516ceff15564606adc63e1032c9460c49521aa0c2fee9065d0424a1 ] || bad "the pinned SHA-256 changed: $SUM"
REAL=/data2/thor-android/aurora/dl/AuroraStore-4.8.5.apk
if [ -f "$REAL" ]; then
    cp "$REAL" "$KIT/AuroraStore-4.8.5.apk"
    rm -f "$S/up"
    RUNS=2 aa launch "$TL/Aurora Store.android" || bad "Aurora's first launch failed"
    grep -qx 'AuroraStore-4.8.5.apk' "$S/installed" 2>/dev/null || bad "Aurora wasn't installed from the kit"
    grep -qx 'dpm set-device-owner com.aurora.store/.data.receiver.DeviceOwnerReceiver' "$S/shell" 2>/dev/null || bad "Aurora wasn't made device owner"
    grep -qx 'launch com.aurora.store top' "$S/log" || bad "Aurora wasn't launched after the setup"
    # A4: waited for, then synced and stopped
    tail -n 2 "$S/log" | tr '\n' '|' | grep -q 'list|stop|$' || bad "after the app: not synced then stopped: $(tail -n 3 "$S/log" | tr '\n' '|')"
    [ -e "$S/up" ] && bad "Android left running after the app"
    # a second launch: no second install
    : > "$S/installed"
    RUNS=1 aa launch "$TL/Aurora Store.android" || bad "Aurora's second launch failed"
    [ -s "$S/installed" ] && bad "Aurora installed again"
else
    echo "android-apps: $REAL not here, Aurora's install path not run (SHA refusal still checked)"
fi

# A4 + A5: an app through run-android, quit by the menu (TERM): force-stopped, synced, Android stopped, exit 143
printf 'com.limelight\tMoonlight\n' >> "$S/list"
printf '# (made by android-apps sync)\npackage = com.limelight\n' > "$TL/Moonlight.android"
rm -f "$S/up" "$S/shell"; : > "$S/stay.com.limelight"; : > "$S/running.com.limelight"
env BANANA_ANDROID="$T/banana-android" BANANA_ANDROID_DATA="$AD" BANANA_ANDROID_TILES="$TL" BANANA_LIBEXEC="$LIB" \
    BANANA_RUN="$T/run" RUNS=1000 $SH "$RA" "$TL/Moonlight.android" & rp=$!
i=0; while ! grep -qx 'launch com.limelight top' "$S/log" && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
grep -qx 'launch com.limelight top' "$S/log" || bad "run-android didn't launch the app on the top screen"
grep -qx 'start' "$S/log" || bad "run-android didn't start Android"
kill -TERM $rp; wait $rp; rc=$?
[ $rc = 143 ] || bad "Quit: exit $rc, want 143"
grep -qx 'close com.limelight' "$S/log" 2>/dev/null || bad "Quit didn't close the app"
[ -e "$S/up" ] && bad "Quit left Android running"
rm -f "$S/stay.com.limelight" "$S/running.com.limelight"
# a tile without a package, or one with a bad one: refused before Android is touched
printf 'package = ; rm -rf /\n' > "$T/bad.android"; : > "$S/log"
aa launch "$T/bad.android" 2>/dev/null; [ $? = 2 ] || bad "a bad package wasn't refused with 2"
[ -s "$S/log" ] && bad "a bad tile reached banana-android: $(cat "$S/log")"
# Android doesn't start: exit 1, no launch
: > "$S/nostart"; : > "$S/log"
aa launch "$TL/Moonlight.android" 2>/dev/null && bad "launch succeeded with Android not starting"
grep -q '^launch' "$S/log" && bad "launched with Android down"
rm -f "$S/nostart"

# A7: files: an APK and a bundle (each one banana-android install: it unpacks bundles itself), a non-APK refused
# before banana-android sees it; Android stopped again after (it was stopped before)
rm -f "$S/up" "$S/installed"; : > "$S/log"
echo a > "$T/one.apk"; echo b > "$T/Two.XAPK"; echo x > "$T/three.txt"
aa install "$T/one.apk" "$T/Two.XAPK" 2>/dev/null || bad "installing an APK and a bundle failed"
[ "$(grep '^install ' "$S/log" | tr '\n' '|')" = "install $T/one.apk|install $T/Two.XAPK|" ] || bad "installs: $(grep install "$S/log" | tr '\n' '|')"
[ -e "$S/up" ] && bad "Android left running after installing (it was stopped before)"
: > "$S/log"
aa install "$T/three.txt" 2>/dev/null && bad "a text file was accepted"
grep -q '^install' "$S/log" && bad "a text file reached banana-android"

# A8 + A9: backups: refused while running, then the user apps' data (no caches, no system apps) while stopped
mkdir -p "$AD/app/~~r1==/com.limelight-x1==" "$AD/data/com.limelight/files" "$AD/data/com.limelight/cache" \
    "$AD/data/com.limelight/code_cache" "$AD/data/com.android.settings/files" "$AD/media/0/Android/data/com.limelight/files" \
    "$AD/media/0/Android/data/com.limelight/cache"
echo apk > "$AD/app/~~r1==/com.limelight-x1==/base.apk"; echo pref > "$AD/data/com.limelight/files/prefs.xml"
echo junk > "$AD/data/com.limelight/cache/c"; echo junk > "$AD/data/com.limelight/code_cache/c"
echo sys > "$AD/data/com.android.settings/files/s"; echo ext > "$AD/media/0/Android/data/com.limelight/files/e"
echo junk > "$AD/media/0/Android/data/com.limelight/cache/c"
printf 'com.limelight 10123 0 /data/user/0/com.limelight default:targetSdkVersion=36 3003 0 1 1 com.aurora.store\n' > "$AD/system/packages.list"
: > "$S/up"
aa backup "$T/bk" >/dev/null 2>&1; [ $? = 3 ] || bad "a backup while Android runs wasn't refused with 3"
[ -n "$(ls "$T/bk" 2>/dev/null | grep tar)" ] && bad "a backup was written while Android ran"
rm -f "$S/up"
f=$(aa backup "$T/bk" 2>/dev/null) || bad "backup failed"
l=$(tar -tf "$f" 2>/dev/null | sort | tr '\n' ' ')
for w in "app/~~r1==/com.limelight-x1==/base.apk" data/com.limelight/files/prefs.xml media/0/Android/data/com.limelight/files/e packages.tsv; do
    case " $l" in *" $w "*) ;; *) bad "$w isn't in the backup: $l" ;; esac
done
case $l in *cache*|*com.android.settings*) bad "caches or a system app went in: $l" ;; esac
tar -xOf "$f" packages.tsv | grep -q "^com.limelight	10123	Moonlight$" || bad "packages.tsv: $(tar -xOf "$f" packages.tsv)"
[ -e "$AD/packages.tsv" ] && bad "packages.tsv left in Android's data"
# (the two newest kept)
BANANA_NOW=1767225601 aa backup "$T/bk" >/dev/null 2>&1; BANANA_NOW=1767225602 aa backup "$T/bk" >/dev/null 2>&1
[ "$(ls "$T/bk" | grep -c '^android-.*\.tar$')" = 2 ] || bad "not the two newest kept: $(ls "$T/bk")"
f=$T/bk/$(ls "$T/bk" | grep '^android-.*\.tar$' | sort | tail -n 1)

# A10: restore: the data back, re-owned to the app's uid now (10200 after a reinstall); refused while running and for
# archives that hold other paths, '..' or links
echo changed > "$AD/data/com.limelight/files/prefs.xml"
sed -i 's/10123/10200/' "$AD/system/packages.list"
: > "$S/up"; aa restore "$f" >/dev/null 2>&1; [ $? = 3 ] || bad "a restore while Android runs wasn't refused with 3"
rm -f "$S/up"
aa restore "$f" >/dev/null 2>&1 || bad "restore failed"
[ "$(cat "$AD/data/com.limelight/files/prefs.xml")" = pref ] || bad "the app's data didn't come back"
grep -qx -- "-R 10200:10200 $AD/data/com.limelight" "$T/chowns" 2>/dev/null || bad "data not re-owned to the new uid: $(cat "$T/chowns" 2>/dev/null)"
grep -qx -- "-R 10200:1078 $AD/media/0/Android/data/com.limelight" "$T/chowns" || bad "external data not re-owned"
mkdir -p "$T/evil/etc"; echo x > "$T/evil/etc/passwd"; tar -C "$T/evil" -cf "$T/evil.tar" etc/passwd
aa restore "$T/evil.tar" >/dev/null 2>&1; [ $? = 2 ] || bad "an archive with other paths wasn't refused"
mkdir -p "$T/evil2/data/com.x"; ln -s /etc "$T/evil2/data/com.x/l"; tar -C "$T/evil2" -cf "$T/evil2.tar" data/com.x/l
aa restore "$T/evil2.tar" >/dev/null 2>&1; [ $? = 2 ] || bad "an archive with a link wasn't refused"

[ $fail = 0 ] && echo "android-apps: ok"
exit $fail
