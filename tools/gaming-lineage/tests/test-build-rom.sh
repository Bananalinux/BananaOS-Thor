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

# --- defaults: lite, hypnos launcher, core emulators --------------------------------------------------------------
CASE=defaults
dry
status 0
has "repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 --git-lfs --no-clone-bundle"
has "local_manifests/hypnos.xml"
has "if p.get('path') == 'vendor/hypnos':"          # vendor/hypnos filtered out: it is this checkout
has "ln -sfn $(cd "$HERE/../../.." && pwd) $TREE/vendor/hypnos"
has "BoardConfigExtra.mk"
hasnt "android/manifest/hypnos-gapps.xml"   # not copied for lite
has "repo sync -c -j4"
has "git lfs ls-files"
has "sh vendor/hypnos/android/system/emulators/fetch.sh retroarch"
hasnt "aurorastore"
hasnt "cocoon/fetch.sh"
has "lineage/scripts/lineage-priv-template"
has "./keys.sh"
has "export HYPNOS_EDITION=lite"
has "export HYPNOS_LAUNCHER=hypnos"
has "export HYPNOS_EMULATORS=core"
hasnt "HYPNOS_STRIP_AGGRESSIVE"
has "source build/envsetup.sh"
has "breakfast hypnos_thor userdebug"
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
    --set HYPNOS_PERF_MGLRU=true --set HYPNOS_NAVBAR=false
status 0
has "android/manifest/hypnos-gapps.xml"
has "export HYPNOS_EDITION=full"
has "export HYPNOS_LAUNCHER=cocoon"
has "export HYPNOS_EMULATORS=all"
has "export HYPNOS_AURORA_STORE=true"
has "export HYPNOS_STRIP_AGGRESSIVE=true"
has "export HYPNOS_STRIP_EXTRAS=true"
has "export HYPNOS_OTA_URI=https://ota.example.org/thor.json"
has "export HYPNOS_PERF_MGLRU=true"
has "export HYPNOS_NAVBAR=false"
has "breakfast hypnos_thor user"
has "aurorastore"
has "dolphin"
has "sh vendor/hypnos/android/cocoon/fetch.sh --apk $WORK/Cocoon.apk"

CASE=cocoon-pinned
dry --launcher cocoon
status 0
has "sh vendor/hypnos/android/cocoon/fetch.sh"
hasnt "--apk"

CASE=emulators-none
dry --emulators none
status 0
hasnt "emulators/fetch.sh"

CASE=hypnos-from-github
dry --hypnos-from github
status 0
hasnt "if p.get('path') == 'vendor/hypnos':"
hasnt "$TREE/vendor/hypnos"

# --- bad options: exit 2 ------------------------------------------------------------------------------------------
for args in "--edition gold" "--launcher trebuchet" "--emulators some" "--variant eng" "--jobs 0" "--jobs x" \
            "--ota-uri http://x/y.json" "--set FOO=1" "--set HYPNOS_X" "--hypnos-from gitlab" "--cocoon-apk /x.apk" \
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
mkdir -p "$TREE/.repo/manifests" "$TREE/.hypnos-build"
printf '%s' "https://github.com/LineageOS/android.git lineage-24.0 lfs" > "$TREE/.hypnos-build/init"
dry
status 0
has "done before; skipped"
hasnt "repo init -u"
CASE=stamps-force
dry --force
status 0
has "repo init -u"
CASE=stamps-other-key
printf '%s' "something else" > "$TREE/.hypnos-build/init"
dry
has "repo init -u"

printf 'test-build-rom: %d passed, %d failed\n' "$PASS" "$FAILS"
[ "$FAILS" = 0 ]
