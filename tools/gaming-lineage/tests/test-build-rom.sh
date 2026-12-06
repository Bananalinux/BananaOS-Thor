#!/usr/bin/env bash
# test-build-rom.sh: host tests for tools/gaming-lineage/build-rom.sh. They run only its option parsing and
# --dry-run (no repo, no sync, no build): what it would run for each set of options, that a dry run writes
# nothing, and that a finished step's stamp makes a re-run skip it.
#
#   tools/gaming-lineage/tests/test-build-rom.sh
set -u

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SCRIPT="$HERE/../build-rom.sh"
WORK=$(mktemp -d "${TMPDIR:-/tmp}/test-build-rom.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
TREE="$WORK/tree"
KEYS="$WORK/keys"
PASS=0
FAILS=0

ok() { PASS=$((PASS + 1)); }
bad() { FAILS=$((FAILS + 1)); printf 'FAIL: %s\n' "$*"; }

# dry OPTIONS...: a dry run into $WORK/out; its status in $RC
dry() {
    "$SCRIPT" --dry-run --dir "$TREE" --keys "$KEYS" --jobs 4 "$@" > "$WORK/out" 2>&1
    RC=$?
}
has() { grep -qF -- "$1" "$WORK/out" && ok || bad "$CASE: output lacks: $1"; }
hasnt() { grep -qF -- "$1" "$WORK/out" && bad "$CASE: output has: $1" || ok; }
status() { [ "$RC" = "$1" ] && ok || { bad "$CASE: exit $RC, want $1"; sed 's/^/    /' "$WORK/out" | tail -5; }; }

# --- defaults: lite, banana launcher, core emulators --------------------------------------------------------------
CASE=defaults
dry
status 0
has "repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 --git-lfs --no-clone-bundle"
has "local_manifests/banana.xml"
has "if p.get('path') == 'vendor/banana':"          # vendor/banana filtered out: it is this checkout
has "ln -sfn $(cd "$HERE/../../.." && pwd) $TREE/vendor/banana"
has "BoardConfigExtra.mk"
hasnt "android/manifest/banana-gapps.xml"   # not copied for lite
has "repo sync -c -j4"
has "git lfs ls-files"
has "sh vendor/banana/android/system/emulators/fetch.sh retroarch"
hasnt "aurorastore"
hasnt "cocoon/fetch.sh"
has "lineage/scripts/lineage-priv-template"
has "./keys.sh"
has "export BANANA_EDITION=lite"
has "export BANANA_LAUNCHER=banana"
has "export BANANA_EMULATORS=core"
hasnt "BANANA_STRIP_AGGRESSIVE"
has "source build/envsetup.sh"
has "breakfast banana_thor userdebug"
has "m -j4 bacon"
for img in boot dtbo vbmeta vendor_boot recovery; do
    has "out/target/product/odin2thor/$img.img"
    has "fastboot flash $img "
done
has "SHA256SUMS"
has "check_keys.py"
has "adb sideload"
has "Volume Down + Power"
[ -e "$TREE" ] && bad "defaults: a dry run created $TREE" || ok
[ -e "$KEYS" ] && bad "defaults: a dry run created $KEYS" || ok

# --- everything on ------------------------------------------------------------------------------------------------
CASE=full-cocoon
touch "$WORK/Cocoon.apk"
dry --edition full --launcher cocoon --cocoon-apk "$WORK/Cocoon.apk" --emulators all --aurora-store \
    --strip-aggressive --strip-extras --ota-uri https://ota.example.org/thor.json --variant user \
    --set BANANA_PERF_MGLRU=true --set BANANA_NAVBAR=false
status 0
has "android/manifest/banana-gapps.xml"
has "export BANANA_EDITION=full"
has "export BANANA_LAUNCHER=cocoon"
has "export BANANA_EMULATORS=all"
has "export BANANA_AURORA_STORE=true"
has "export BANANA_STRIP_AGGRESSIVE=true"
has "export BANANA_STRIP_EXTRAS=true"
has "export BANANA_OTA_URI=https://ota.example.org/thor.json"
has "export BANANA_PERF_MGLRU=true"
has "export BANANA_NAVBAR=false"
has "breakfast banana_thor user"
has "aurorastore"
has "dolphin"
has "sh vendor/banana/android/cocoon/fetch.sh --apk $WORK/Cocoon.apk"

CASE=cocoon-pinned
dry --launcher cocoon
status 0
has "sh vendor/banana/android/cocoon/fetch.sh"
hasnt "--apk"

CASE=emulators-none
dry --emulators none
status 0
hasnt "emulators/fetch.sh"

CASE=banana-from-github
dry --banana-from github
status 0
hasnt "if p.get('path') == 'vendor/banana':"
hasnt "$TREE/vendor/banana"

# --- bad options: exit 2 ------------------------------------------------------------------------------------------
for args in "--edition gold" "--launcher trebuchet" "--emulators some" "--variant eng" "--jobs 0" "--jobs x" \
            "--ota-uri http://x/y.json" "--set FOO=1" "--set BANANA_X" "--banana-from gitlab" "--cocoon-apk /x.apk" \
            "--launcher" "--bogus" "positional"; do
    CASE="bad: $args"
    # shellcheck disable=SC2086
    dry $args
    status 2
done
CASE="bad: --cocoon-apk missing file"
"$SCRIPT" --dir "$TREE" --keys "$KEYS" --launcher cocoon --cocoon-apk "$WORK/none.apk" > "$WORK/out" 2>&1
RC=$?
status 2
has "no such file"

CASE=help
"$SCRIPT" --help > "$WORK/out" 2>&1
RC=$?
status 0
has "--dry-run"

# --- stamps: a finished step is skipped on a re-run, and run again with --force -----------------------------------
CASE=stamps
mkdir -p "$TREE/.repo/manifests" "$TREE/.banana-build"
printf '%s' "https://github.com/LineageOS/android.git lineage-24.0 lfs" > "$TREE/.banana-build/init"
dry
status 0
has "done before; skipped"
hasnt "repo init -u"
CASE=stamps-force
dry --force
status 0
has "repo init -u"
CASE=stamps-other-key
printf '%s' "something else" > "$TREE/.banana-build/init"
dry
has "repo init -u"

printf 'test-build-rom: %d passed, %d failed\n' "$PASS" "$FAILS"
[ "$FAILS" = 0 ]
