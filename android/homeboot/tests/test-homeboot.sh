#!/bin/sh
# HypnOS home/boot: host checks that need no Android tree. Run from anywhere:
#   android/homeboot/tests/test-homeboot.sh
# 1. boot-markers.sh on a fixture capture (synthetic logs in the formats frameworks/base writes; not from a Thor).
# 2. the committed boot animation: desc.txt grammar, frame files, and a stored (uncompressed) zip like the build's.
# 3. every overlay XML parses and every overlaid name is one the target defines (needs the upstream files: pass
#    UPSTREAM=<dir with fwb/ lineage-sdk/ clones> to run it; skipped otherwise).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/.." && pwd)
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=1; }

# 1 ---------------------------------------------------------------------------------------------------------------
out=$("$top/tools/boot-markers.sh" --from "$here/fixture-boot" --home com.cocoon.shell)
echo "$out"
echo "$out" | grep -q '^ *15012  wm_boot_animation_done' && ok "animation done marker" || bad "animation done marker"
echo "$out" | grep -q '^ *14874  home first frame (com.cocoon.shell/.MainActivity)' && ok "home first frame" \
    || bad "home first frame"
echo "$out" | grep -q 'FallbackHome' && bad "FallbackHome must not count as home" || ok "FallbackHome ignored"
echo "$out" | grep -q '^ *16000  sys.boot_completed' && ok "boot_completed from bootstat" || bad "boot_completed"
echo "$out" | grep -q "^ *13400  ThemeHomeDelay released" && ok "ThemeHomeDelay released" || bad "ThemeHomeDelay released"
td=$(mktemp -d); : > "$td/events.log"
printf '%s\n' \
  '   12.000  1290  1316 D ActivityManager: ThemeHomeDelay: Home launch is not delayable, skipping timeout creation' \
  '   27.500  1290  1316 D ActivityManager: ThemeHomeDelay: ThemeOverlayController not responding, launching Home after 15000ms with user 0' \
  > "$td/main.log"
tout=$("$top/tools/boot-markers.sh" --from "$td")
echo "$tout" | grep -q '^ *12000  ThemeHomeDelay off' && ok "ThemeHomeDelay off" || bad "ThemeHomeDelay off"
echo "$tout" | grep -q '^ *27500  ThemeHomeDelay TIMEOUT' && ok "ThemeHomeDelay timeout" || bad "ThemeHomeDelay timeout"
rm -rf "$td"
first=$(echo "$out" | sed -n 2p)
echo "$first" | grep -q 'boot_progress_start' && ok "sorted by time" || bad "sorted by time: $first"
anyout=$("$top/tools/boot-markers.sh" --from "$here/fixture-boot")
echo "$anyout" | grep -q 'first Displayed (com.android.settings/.FallbackHome)' && ok "no --home: first Displayed" \
    || bad "no --home"
empty=$(mktemp -d); : > "$empty/events.log"; : > "$empty/main.log"
if "$top/tools/boot-markers.sh" --from "$empty" >/dev/null 2>&1; then bad "empty capture must fail"; \
    else [ $? -eq 2 ] && ok "empty capture exits 2" || bad "empty capture exit code"; fi
rm -rf "$empty"
help=$("$top/tools/boot-markers.sh" --help)
echo "$help" | head -1 | grep -q '^# HypnOS home/boot' && echo "$help" | tail -1 | grep -q 'Exit status 2' \
    && ! echo "$help" | grep -qv '^#' && ok "--help: the header comment only" || bad "--help output"
if "$top/tools/boot-markers.sh" --from 2>/dev/null; then bad "--from without a value must fail"; \
    else [ $? -eq 1 ] && ok "--from without a value: usage error" || bad "--from without a value: exit code"; fi

# 2 ---------------------------------------------------------------------------------------------------------------
z="$top/bootanimation/zip"
head -1 "$z/desc.txt" | grep -Eq '^[0-9]+ [0-9]+ [0-9]+$' && ok "desc.txt header" || bad "desc.txt header"
# every part line: TYPE COUNT PAUSE PATH. No "c" part (it would play to completion after boot): every part is "p" or
# "f", which BootAnimation stops at the next frame once exit is requested, whatever its count. The last part loops.
last=$(tail -n 1 "$z/desc.txt")
tail -n +2 "$z/desc.txt" | while read -r t c p d rest; do
    case "$t" in p|f) ;; *) echo "FAIL part type $t"; exit 1 ;; esac
    case "$c" in ''|*[!0-9]*) echo "FAIL part $d count $c"; exit 1 ;; esac
    ls "$z/$d"/*.png >/dev/null 2>&1 || { echo "FAIL no frames in $d"; exit 1; }
done && ok "parts stop at once, no play-to-completion part" || fail=1
set -- $last
[ "$2" = 0 ] && ok "the last part loops" || bad "the last part loops (count 0)"
parts=$(tail -n +2 "$z/desc.txt" | awk '{print $4}')
n=$(cat $(for d in $parts; do echo "$z/$d"/*.png; done) 2>/dev/null | wc -c)
[ "$n" -gt 0 ] && ok "$(ls $(for d in $parts; do echo "$z/$d"/*.png; done) | wc -l) frames" || bad "frames"
for d in $parts; do
    [ -f "$z/$d/trim.txt" ] || continue
    [ "$(grep -c . "$z/$d/trim.txt")" = "$(ls "$z/$d"/*.png | wc -l)" ] && ok "$d: a trim.txt line per frame" \
        || bad "$d: a trim.txt line per frame"
    grep -vqE '^[0-9]+x[0-9]+\+[0-9]+\+[0-9]+$' "$z/$d/trim.txt" && bad "$d: trim.txt lines are WxH+X+Y" \
        || ok "$d: trim.txt lines are WxH+X+Y"
done
if command -v zip >/dev/null && command -v unzip >/dev/null; then
    tmp=$(mktemp -d)
    (cd "$z" && zip -0 -q -r "$tmp/b.zip" desc.txt $parts)
    unzip -v "$tmp/b.zip" | awk 'NR>3 && $2 ~ /^(Stored|Defl)/ {print $2}' | sort -u | grep -qx Stored \
        && ok "zip entries stored" || bad "zip entries stored"
    unzip -l "$tmp/b.zip" | grep -q ' desc.txt$' && ok "desc.txt at zip root" || bad "desc.txt at zip root"
    rm -rf "$tmp"
fi

# 3 ---------------------------------------------------------------------------------------------------------------
for x in $(find "$top/overlay" "$top/firstrun" -name '*.xml'); do
    python3 -I -c 'import sys, xml.dom.minidom; xml.dom.minidom.parse(sys.argv[1])' "$x" && ok "parses $x" \
        || bad "parses $x"
done
if [ -n "${UPSTREAM:-}" ]; then
    check() { # overlay-file upstream-file...
        f=$1; shift
        for name in $(grep -o 'name="[A-Za-z0-9_]*"' "$f" | sed 's/name="//; s/"//'); do
            found=""
            for u in "$@"; do grep -q "name=\"$name\"" "$u" && found=1; done
            [ -n "$found" ] && ok "$name defined upstream" || bad "$name not defined in $*"
        done
    }
    check "$top/overlay/Frameworks/res/values/config.xml" "$UPSTREAM/fwb/core/res/res/values/config.xml"
    check "$top/overlay/SettingsProvider/res/values/defaults.xml" \
        "$UPSTREAM/fwb/packages/SettingsProvider/res/values/defaults.xml"
    check "$top/overlay/LineageSDK/res/values/config.xml" "$UPSTREAM/lineage-sdk/lineage/res/res/values/config.xml"
    check "$top/overlay/LineageSettingsProvider/res/values/defaults.xml" \
        "$UPSTREAM/lineage-sdk/packages/LineageSettingsProvider/res/values/defaults.xml"
else
    echo "skip upstream name check (set UPSTREAM)"
fi

[ $fail -eq 0 ] && echo "all passed" || { echo "FAILED"; exit 1; }
