#!/bin/sh
# Offline checks of the shipped-APK lists: fetch.sh, gen-android-bp.py (and the Android.bp it wrote) and
# android/product/gaming/gamemode.mk each name every APK and must agree; and fetch.sh's own handling of names and
# hashes, with a stand-in curl (nothing is downloaded).
#   sh android/system/emulators/tests/run.sh
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
MK=$HERE/../../product/gaming/gamemode.mk
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
fails=0 n=0
ok() { n=$((n + 1)); echo "ok   $1"; }
no() { n=$((n + 1)); fails=$((fails + 1)); echo "FAIL $1"; }

# name:file, in order, from each list
sed -n "/^LIST='/,/^'/p" "$HERE/fetch.sh" | awk -F'|' 'NF > 3 { print $1 ":" $2 }' >"$WORK/fetch"
python3 - "$HERE/gen-android-bp.py" >"$WORK/gen" <<'PY'
import ast, sys
# (read, not run: running it writes its argv[1])
for node in ast.parse(open(sys.argv[1]).read()).body:
    if isinstance(node, ast.Assign) and node.targets[0].id == "APPS":
        for a in ast.literal_eval(node.value):
            print(a[0] + ":" + a[1])
PY
sed -n '/^HYPNOS_GAMING_APKS :=/,/^$/p' "$MK" | grep -o '[a-z0-9]*:[^ ]*\.apk' >"$WORK/mk"
[ "$(wc -l <"$WORK/fetch")" -ge 1 ] && ok "fetch.sh lists apps" || no "fetch.sh lists apps"
if cmp -s "$WORK/fetch" "$WORK/gen"; then ok "gen-android-bp.py matches fetch.sh"; else
    no "gen-android-bp.py matches fetch.sh"; diff "$WORK/fetch" "$WORK/gen" || true; fi
if cmp -s "$WORK/fetch" "$WORK/mk"; then ok "gamemode.mk matches fetch.sh"; else
    no "gamemode.mk matches fetch.sh"; diff "$WORK/fetch" "$WORK/mk" || true; fi
# every emulator shipped by default (gen-android-bp.py's hypnos_emulators) is one the launch table starts: its
# package (fetch.sh's last field, first word) is a "package =" of android/system/launch.conf
missing=
for pkg in $(sed -n "/^LIST='/,/^'/p" "$HERE/fetch.sh" | awk -F'|' 'NF > 3 && $1 != "winlator" && $1 != "aurorastore" { split($5, w, " "); print w[1] }'); do
    grep -Eq "^package *= *$pkg\$" "$HERE/../launch.conf" || missing="$missing $pkg"
done
[ -z "$missing" ] && ok "launch.conf starts every shipped emulator" || no "launch.conf lacks:$missing"
python3 "$HERE/gen-android-bp.py" "$WORK/Android.bp" >/dev/null
cmp -s "$WORK/Android.bp" "$HERE/Android.bp" && ok "Android.bp is what gen-android-bp.py writes" \
    || no "Android.bp is what gen-android-bp.py writes (run: python3 gen-android-bp.py Android.bp)"

# fetch.sh with a stand-in curl that writes junk to its -o file
mkdir -p "$WORK/bin" "$WORK/apks"
cat >"$WORK/bin/curl" <<'SH'
#!/bin/sh
while [ $# -gt 0 ]; do [ "$1" = -o ] && { echo junk >"$2"; exit 0; }; shift; done
exit 1
SH
chmod +x "$WORK/bin/curl"
f() { PATH=$WORK/bin:$PATH HYPNOS_APKS=$WORK/apks sh "$HERE/fetch.sh" "$@" >"$WORK/out" 2>&1; }
rc=0; f retroarh || rc=$?
[ $rc -eq 2 ] && grep -q 'no app named "retroarh"' "$WORK/out" && ok "unknown name fails" || no "unknown name fails"
rc=0; f 'retroarch|x' || rc=$?
[ $rc -eq 2 ] && ok "name with a separator fails" || no "name with a separator fails"
rc=0; f ppsspp || rc=$?
[ $rc -ne 0 ] && grep -q "WRONG ppsspp" "$WORK/out" && ok "wrong hash fails" || { no "wrong hash fails"; cat "$WORK/out"; }
[ -z "$(ls -A "$WORK/apks")" ] && ok "wrong download not kept" || no "wrong download not kept"
grep -q "fetch dolphin" "$WORK/out" && no "only the named app is fetched" || ok "only the named app is fetched"

[ $fails -eq 0 ] && echo "emulators: $n passed" || { echo "emulators: $fails of $n failed"; exit 1; }
