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
hasnt "export WITH_GMS"
has "set +e +u +o pipefail"   # envsetup.sh is not set -eu safe
has "breakfast hypnos_thor userdebug || exit 1"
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
has "fastboot getvar unlocked"
has "fastboot reboot bootloader"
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
has "export WITH_GMS=true"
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

CASE=hypnos-from-github-after-local   # the link to this checkout must go before repo sync clones through it
mkdir -p "$TREE/vendor"
ln -sfn "$WORK/not-this-checkout" "$TREE/vendor/hypnos"
dry --hypnos-from github
status 0
has "+ rm -f $TREE/vendor/hypnos"
[ -L "$TREE/vendor/hypnos" ] && ok || bad "$CASE: a dry run removed the link"
rm -f "$TREE/vendor/hypnos"
dry --hypnos-from github
hasnt "rm -f $TREE/vendor/hypnos"
rm -rf "$TREE"

CASE=stray-switch-in-the-environment   # only the options reach the build, not what this shell exports
HYPNOS_STRIP_AGGRESSIVE=true HYPNOS_FROM=github dry
status 0
has "not passed to the build (set in your environment; use the options or --set): HYPNOS_FROM "
has " HYPNOS_STRIP_AGGRESSIVE "   # (CI's own HYPNOS_SDK_DIR may sit between the two)
has 'for v in $(compgen -e); do case $v in HYPNOS_*|WITH_GMS) unset $v ;; esac; done'
hasnt "export HYPNOS_STRIP_AGGRESSIVE"
has "if p.get('path') == 'vendor/hypnos':"   # HYPNOS_FROM in the environment is not --hypnos-from

CASE=set-unknown-switch-from-github   # the fetched tree may read a switch this checkout does not know yet
dry --hypnos-from github --set HYPNOS_NEWER_SWITCH=1
status 0
has "warning: nothing under android/ in this checkout reads HYPNOS_NEWER_SWITCH"
has "export HYPNOS_NEWER_SWITCH=1"

# --- bad options: exit 2 ------------------------------------------------------------------------------------------
for args in "--edition gold" "--launcher trebuchet" "--emulators some" "--variant eng" "--jobs 0" "--jobs x" \
            "--ota-uri http://x/y.json" "--set FOO=1" "--set HYPNOS_X" "--hypnos-from gitlab" "--cocoon-apk /x.apk" \
            "--launcher" "--bogus" "positional" "--set HYPNOS_EDITION=full" "--set HYPNOS_OTA_URI=https://x/y" \
            "--set HYPNOS_PREF_MGLRU=true" "--set HYPNOS_PERF=true"; do
    CASE="bad: $args"
    # shellcheck disable=SC2086
    dry $args
    status 2
done
CASE="bad: dist inside the checkout"
dry --dist "$HERE/hypnos-dist"
status 2
has "inside this git checkout"
CASE="bad: keys inside the dist folder"
dry --dist "$WORK/dist" --keys "$WORK/dist/keys"
status 2
has "the dist folder is what you publish"
CASE="bad: keys inside the checkout by way of .."
dry --keys "/tmp/..$HERE/k"   # reads as outside the checkout, resolves to inside it
status 2
has "inside this git checkout"
CASE="bad: keys inside the checkout by way of a symlink"
ln -sfn "$HERE" "$WORK/link-to-tools"
dry --keys "$WORK/link-to-tools/k"
status 2
has "inside this git checkout"
CASE="bad: keys inside the default dist folder"
dry --keys "$TREE/hypnos-dist/k"
status 2
CASE="bad: --cocoon-apk missing file"
"$SCRIPT" --dir "$TREE" --keys "$KEYS" --launcher cocoon --cocoon-apk "$WORK/none.apk" > "$WORK/out" 2>&1
RC=$?
status 2
has "no such file"

CASE="tree path with a space"
"$SCRIPT" --dry-run --dir "$WORK/my tree" --keys "$KEYS" > "$WORK/out" 2>&1
RC=$?
status 0
has "WOULD STOP: the tree's path has a space in it"

CASE="too many jobs for the RAM"
dry --jobs 1000
status 0
if [ "$(awk '/MemTotal/ {print int($2/1024/1024 + 0.5)}' /proc/meminfo)" -ge 16 ]; then
    has "--jobs 1000 wants about 2000 GB"   # (below 16 GB preflight already says the RAM is too small)
fi

CASE=help
"$SCRIPT" --help > "$WORK/out" 2>&1
RC=$?
status 0
has "--dry-run"
# every option the script parses is in --help
for opt in $(grep -oE '^ +--[a-z-]+\)' "$SCRIPT" | tr -d ' )'); do
    has "$opt "
done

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

# --- options that would put the tree or the keys somewhere dangerous: exit 2 ---------------------------------------
REPO_DIR=$(cd "$HERE/../../.." && pwd)
for args in "--dir $REPO_DIR/tree" "--dir $REPO_DIR" "--dir $(dirname "$REPO_DIR")" "--keys $REPO_DIR/keys" \
            "--keys $TREE/vendor/lineage-priv/keys"; do
    CASE="unsafe: $args"
    # shellcheck disable=SC2086
    "$SCRIPT" --dry-run --dir "$TREE" --keys "$KEYS" $args > "$WORK/out" 2>&1
    RC=$?
    status 2
done

# --- the real (not dry) key and collect steps, run one by one from the sourced script ------------------------------
# step OPTIONS... -- FUNCTION...: source build-rom.sh with OPTIONS in a subshell and call the functions; output in
# $WORK/out, status in $RC.
step() {
    local opts=()
    while [ "$1" != -- ]; do opts+=("$1"); shift; done
    shift
    (
        cd "$WORK" || exit 9
        # shellcheck disable=SC1090
        . "$SCRIPT" --dir "$TREE" --keys "$KEYS" "${opts[@]}"
        for f in "$@"; do "$f"; done
    ) > "$WORK/out" 2>&1
    RC=$?
}
# --- the build's key follows every uncommitted change of the checkout -----------------------------------------------
CASE="source key"
fr="$WORK/fake-repo"
git init -q "$fr" && printf 'a\n' > "$fr/f" && git -C "$fr" add f &&
    git -C "$fr" -c user.name=t -c user.email=t@t commit -q -m t || bad "$CASE: could not make a git repository"
key_of() { REPO=$fr; source_key; }
keys=()
for edit in "b" "c" "untracked:x" "untracked:y"; do
    case "$edit" in
        untracked:*) printf '%s\n' "${edit#untracked:}" > "$fr/new" ;;
        *) printf '%s\n' "$edit" > "$fr/f" ;;
    esac
    step -- key_of
    keys+=("$(tail -n 1 "$WORK/out")")
done
[ "${#keys[@]}" = 4 ] && [ "$(printf '%s\n' "${keys[@]}" | sort -u | wc -l)" = 4 ] && ok ||
    bad "$CASE: two different uncommitted states gave one key: ${keys[*]}"
rm -rf "$fr"

# --- ... and every uncommitted change of a synced LineageOS project (repo forall, stood in for here) ------------------
CASE="source key: synced projects"
proj="$TREE/device/ayn/odin2thor"
mkdir -p "$proj" "$WORK/bin-forall"
git init -q "$proj" && printf 'a\n' > "$proj/f" && git -C "$proj" add f &&
    git -C "$proj" -c user.name=t -c user.email=t@t commit -q -m t || bad "$CASE: could not make a git repository"
# a "repo" that knows one project: forall runs -c's command in it with REPO_PATH set, as repo does
cat > "$WORK/bin-forall/repo" <<SH
#!/bin/sh
[ "\$1" = forall ] || exit 1
while [ "\$1" != -c ]; do shift; done
cd "$proj" && REPO_PATH=device/ayn/odin2thor sh -c "\$2"
SH
chmod +x "$WORK/bin-forall/repo"
pkey_of() { REPO=$WORK/no-such-checkout; PATH="$WORK/bin-forall:$PATH" source_key; }
keys=()
for edit in "clean" "b" "c" "untracked:x" "untracked:y" "pycache"; do
    case "$edit" in
        clean) ;;
        untracked:*) printf '%s\n' "${edit#untracked:}" > "$proj/new" ;;
        pycache) mkdir -p "$proj/__pycache__" && echo z > "$proj/__pycache__/m.pyc" && echo z > "$proj/m.pyc" ;;
        *) printf '%s\n' "$edit" > "$proj/f" ;;
    esac
    step -- pkey_of
    keys+=("$(tail -n 1 "$WORK/out")")
done
[ "$(printf '%s\n' "${keys[@]:0:5}" | sort -u | wc -l)" = 5 ] && ok ||
    bad "$CASE: an uncommitted change in a synced project did not change the key: ${keys[*]}"
[ "${keys[4]}" = "${keys[5]}" ] && ok || bad "$CASE: Python's caches changed the key"
rm -rf "$TREE/device"

rm -rf "$TREE" "$KEYS"
tk="$TREE/vendor/lineage-priv/keys"
mkdir -p "$TREE/lineage/scripts/lineage-priv-template"
# stand-in for LineageOS's keys.sh: a new, different "key" on every run, for the keys build/make's security folder
# has (two here), the overrides keys.mk names (one) and avb. KEYSH_ONLY limits it to some keys (a make_key that
# failed half way); KEYSH_ASK makes it ask a question first, as an older or hand-edited keys.sh might.
mkdir -p "$TREE/build/make/target/product/security"
touch "$TREE/build/make/target/product/security/testkey.pk8" "$TREE/build/make/target/product/security/sdk_sandbox.pk8"
cat > "$TREE/lineage/scripts/lineage-priv-template/keys.sh" <<'SH'
#!/bin/bash
if [ -n "${KEYSH_ASK:-}" ]; then
    read -r -p "Enter password: " answer || answer="<eof>"
    echo "keys.sh read: $answer"
    [ "$answer" = "<eof>" ] || exit 3
fi
for k in ${KEYSH_ONLY:-releasekey platform testkey shared media networkstack sdk_sandbox com.example.app.certificate.override avb}; do
    od -An -N16 -tx1 /dev/urandom > "$k.pk8"
    cat "$k.pk8" > "$k.x509.pem"
done
exit "${KEYSH_EXIT:-0}"
SH
chmod +x "$TREE/lineage/scripts/lineage-priv-template/keys.sh"
printf '%s\n' '# keys.mk' 'AVB_CUSTOM_KEY_PATH := vendor/lineage-priv/keys/avb.pk8' 'PRODUCT_CERTIFICATE_OVERRIDES := \' \
    '    com.example.app:com.example.app.certificate.override' > "$TREE/lineage/scripts/lineage-priv-template/keys.mk"

CASE=keys-incomplete   # keys.sh exits 0 with holes in the set: stop now, keep nothing, back up nothing
KEYSH_ONLY="testkey platform" step -- step_keys
status 1
has "exited without making every key"
has "sdk_sandbox.pk8"
[ ! -e "$tk" ] && ls -d "$tk".unfinished-* >/dev/null 2>&1 && ok || bad "$CASE: the incomplete set was not moved aside"
[ ! -e "$KEYS" ] && ok || bad "$CASE: an incomplete set was backed up"
rm -rf "$tk".unfinished-*

CASE=keys-script-fails
KEYSH_EXIT=1 step -- step_keys
status 1
has "keys.sh failed"
[ ! -e "$tk" ] && ls -d "$tk".unfinished-* >/dev/null 2>&1 && ok || bad "$CASE: the failed set was not moved aside"
rm -rf "$tk".unfinished-*

CASE=keys-never-wait   # a question gets end-of-file, never what is on build-rom.sh's own stdin, and never hangs
KEYSH_ASK=1 step -- step_keys <<< "typed-by-someone"
status 0
has "keys.sh read: <eof>"
rm -rf "$tk" "$KEYS"

CASE=keys-generate
step -- step_keys
status 0
has "no keys yet"
[ -f "$tk/testkey.pk8" ] && ok || bad "$CASE: no testkey.pk8 in the tree"
cmp -s "$tk/testkey.pk8" "$KEYS/testkey.pk8" && ok || bad "$CASE: the backup is not a copy of the tree's keys"
[ "$(stat -c %a "$KEYS")" = 700 ] && ok || bad "$CASE: $KEYS is not mode 700"
[ "$(stat -c %a "$KEYS/testkey.pk8")" = 600 ] && ok || bad "$CASE: the backed-up private key is readable by others"
grep -qF -- "$(cat "$tk/testkey.pk8")" "$WORK/out" && bad "$CASE: a private key was printed" || ok

CASE=keys-present
first=$(cat "$tk/testkey.pk8")
step -- step_keys
status 0
has "keys present in the tree"
hasnt "WARNING"
[ "$(cat "$tk/testkey.pk8")" = "$first" ] && ok || bad "$CASE: the keys changed on a re-run"

CASE=keys-restore
rm -rf "$tk"
step -- step_keys
status 0
has "restoring your keys"
[ "$(cat "$tk/testkey.pk8")" = "$first" ] && ok || bad "$CASE: the restored key is not the backed-up one"

CASE=keys-conflict
echo other > "$KEYS/testkey.x509.pem"
step -- step_keys
status 1
has "holds different keys"
[ "$(cat "$KEYS/testkey.x509.pem")" = other ] && ok || bad "$CASE: the differing backup was overwritten"

CASE=keys-unfinished
rm -rf "$KEYS" "$tk"
mkdir -p "$tk"
echo half > "$tk/releasekey.pk8"
step -- step_keys
status 0
has "moved to"
ls -d "$tk".unfinished-* >/dev/null 2>&1 && ok || bad "$CASE: the unfinished key folder was not kept"
[ "$(cat "$tk".unfinished-*/releasekey.pk8 2>/dev/null)" = half ] && ok || bad "$CASE: the unfinished key was lost"

CASE=keys-linked-to-the-backup
rm -rf "$tk" "$tk".unfinished-*
ln -s "$KEYS" "$tk"
step -- step_keys
status 0
has "the keys already live in the backup folder"
[ -L "$tk" ] && [ -f "$KEYS/testkey.pk8" ] && ok || bad "$CASE: the link or the backup changed"
rm -f "$tk"

CASE=collect-no-zip
out="$TREE/out/target/product/odin2thor"
mkdir -p "$out"
step -- step_collect
status 1
has "no OTA zip in"

# a stand-in envsetup.sh written the way the real one is: unset variables, tests that fail on purpose
mkdir -p "$TREE/build"
cat > "$TREE/build/envsetup.sh" <<'SH'
if [ -n "$TOP" ] && [ -f "$TOP/x" ]; then :; fi
false
breakfast() { [ -z "$TARGET_PRODUCT" ] && echo "breakfast $*"; [ "$1" = hypnos_thor ]; }
m() {
    [ -n "$FAIL_M" ] && return 2
    echo "m $* HYPNOS_EDITION=$HYPNOS_EDITION"
    echo zip > out/target/product/odin2thor/lineage-24.0-20261206-UNOFFICIAL-hypnos_thor.zip
}
SH
CASE=build-envsetup-not-set-eu-safe
step -- step_build
status 0
has "breakfast hypnos_thor userdebug"
has "m -j4 bacon HYPNOS_EDITION=lite"
[ -f "$TREE/.hypnos-build/build" ] && ok || bad "$CASE: no build stamp"
CASE=build-skipped-when-unchanged
step -- step_build
status 0
has "done before with the same sources"
CASE=build-failure-stops
rm -f "$out"/*.zip
FAIL_M=1 step --force -- step_build
status 1
[ -e "$out/lineage-24.0-20261206-UNOFFICIAL-hypnos_thor.zip" ] && bad "$CASE: m ran past its failure" || ok

CASE=collect-no-zip-again
step -- step_collect
status 1
has "no OTA zip in"

CASE=collect-missing-image
echo zip > "$out/lineage-24.0-20261206-UNOFFICIAL-hypnos_thor.zip"
step -- step_collect
status 1
has "boot.img is missing"

CASE=collect-relative-dist
for img in boot dtbo vbmeta vendor_boot recovery; do echo "$img" > "$out/$img.img"; done
step --dist reldist -- step_collect print_flashing
status 0
d="$WORK/reldist/lineage-24.0-20261206-UNOFFICIAL-hypnos_thor"
[ -f "$d/SHA256SUMS" ] && (cd "$d" && sha256sum -c --quiet SHA256SUMS) && ok || bad "$CASE: no valid SHA256SUMS in $d"
[ "$(wc -l < "$d/SHA256SUMS" 2>/dev/null)" = 6 ] && ok || bad "$CASE: SHA256SUMS does not list the zip and 5 images"
has "adb sideload $d/lineage-24.0-20261206-UNOFFICIAL-hypnos_thor.zip"

CASE=sync-retry-keeps-build-jobs   # fewer fetch jobs after a failed sync; the build still gets --jobs
mkdir -p "$WORK/bin"
cat > "$WORK/bin/repo" <<'SH'
#!/bin/sh
n=$(cat "$WORK/repo-calls" 2>/dev/null || echo 0); n=$((n + 1)); echo "$n" > "$WORK/repo-calls"
echo "repo $*"
[ "$n" -ge 3 ]
SH
chmod +x "$WORK/bin/repo"
no_sleep() { sleep() { :; }; }
rm -f "$WORK/repo-calls"
WORK=$WORK PATH="$WORK/bin:$PATH" step --jobs 16 --force -- no_sleep step_sync step_build
status 0
has "repo sync -c -j16 "
has "repo sync -c -j8 "
has "repo sync -c -j4 "
has "m -j16 bacon"

CASE=lock
if command -v flock > /dev/null 2>&1; then
    step -- lock_tree
    status 0
    [ -f "$TREE/.hypnos-build.lock" ] && ok || bad "$CASE: no lock file in the tree"
    # another run holds the tree: this one must stop, not sync or build alongside it
    (exec 8> "$TREE/.hypnos-build.lock"; flock 8; exec sleep 30) & holder=$!   # $! ends up the sleep itself
    for _ in $(seq 50); do flock -n "$TREE/.hypnos-build.lock" true 2> /dev/null || break; sleep 0.1; done
    step -- lock_tree step_init
    status 1
    has "another build-rom.sh is already running in $TREE"
    hasnt "repo init"
    kill "$holder" 2> /dev/null; wait "$holder" 2> /dev/null
    step -- lock_tree     # released with the other process: no stale lock
    status 0
fi

printf 'test-build-rom: %d passed, %d failed\n' "$PASS" "$FAILS"
[ "$FAILS" = 0 ]
