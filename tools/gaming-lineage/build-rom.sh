#!/usr/bin/env bash
# build-rom.sh: from an empty folder to a flashable, owner-signed HypnOS gaming LineageOS for the AYN Thor.
#
#   tools/gaming-lineage/build-rom.sh [options]          run from this repository's checkout, on the build PC
#
# What it does, in order (each step is skipped when it is already done; re-run after any failure to resume; one
# run per tree at a time):
#   preflight   Linux x86_64, free disk, RAM, the host tools (git, git-lfs, repo, python3, openssl, ...)
#   init        repo init LineageOS lineage-24.0 with Git LFS, in --dir
#   manifests   .repo/local_manifests/hypnos.xml (+ hypnos-gapps.xml for --edition full); by default vendor/hypnos
#               is THIS checkout (a symlink), not a second copy from GitHub (--hypnos-from github for that)
#   sync        repo sync, retried
#   lfs         the Thor's firmware images (Git LFS) are real files, not 130-byte pointers; pulled if they are
#   fetch       the APKs the image takes from outside git: emulators (android/system/emulators/fetch.sh) and,
#               for --launcher cocoon, Cocoon (android/cocoon/fetch.sh, --cocoon-apk passed through)
#   keys        the owner's release keys in vendor/lineage-priv/keys (LineageOS's lineage-priv template and its
#               keys.sh, "Signing Builds" on the LineageOS wiki); generated once, backed up to --keys
#   build       breakfast hypnos_thor + m bacon, with the HYPNOS_* switches from the options
#   collect     the signed OTA zip and the boot, dtbo, vbmeta, vendor_boot and recovery images the install needs,
#               with SHA256SUMS, into --dist
#   flash       prints the flashing steps (nothing is flashed by this script)
#
# Options:
#   --dir DIR               the LineageOS tree (default ~/android/hypnos-thor; ~300 GB)
#   --dist DIR              where the finished files go (default DIR/hypnos-dist; not inside this checkout)
#   --keys DIR              backup/source of the owner's signing keys (default ~/.hypnos-thor-keys). Keep it private
#                           and backed up: losing it means the next build can't update this one without a wipe.
#                           Never inside this checkout, the tree's vendor/lineage-priv or --dist.
#   --edition lite|full     lite (default, no Google) or full (Google apps, MindTheGapps)
#   --launcher hypnos|cocoon  HypnOS's launcher (default) or Cocoon (needs its APK: see --cocoon-apk)
#   --cocoon-apk FILE       use this Cocoon APK instead of downloading the pinned release (needs --launcher cocoon)
#   --emulators core|all|none  which emulator APKs go in the image (default core = RetroArch)
#   --aurora-store          add Aurora Store (sensible with --edition lite)
#   --strip-aggressive      also remove the telephony stack, print spooler, ... (HYPNOS_STRIP_AGGRESSIVE)
#   --strip-extras          also remove calculator, clock, gallery, image editor (HYPNOS_STRIP_EXTRAS)
#   --ota-uri URL           keep LineageOS's Updater, pointed at your own OTA feed (https only)
#   --set NAME=VALUE        any other HYPNOS_* switch (repeatable), e.g. --set HYPNOS_PERF_MGLRU=true
#   --variant userdebug|user  build variant (default userdebug, LineageOS's)
#   --jobs N                parallel jobs (default: number of CPUs)
#   --hypnos-from local|github  vendor/hypnos from this checkout (default) or from the manifest's GitHub repository
#   --force                 ignore the "already done" stamps and run every step again
#   --dry-run               print every command instead of running it; preflight problems are reported, not fatal
#   -h, --help              this text
#
# Exit status: 0 done, 1 a step failed (re-run to resume), 2 bad options.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
BRANCH=lineage-24.0
MANIFEST_URL=https://github.com/LineageOS/android.git
PRODUCT=hypnos_thor
DEVICE=odin2thor

TOP="$HOME/android/hypnos-thor"
DIST=""
KEYS="$HOME/.hypnos-thor-keys"
EDITION=lite
LAUNCHER=hypnos
COCOON_APK=""
EMULATORS=core
AURORA=false
STRIP_AGGRESSIVE=false
STRIP_EXTRAS=false
OTA_URI=""
VARIANT=userdebug
JOBS=$(nproc 2>/dev/null || echo 8)
HYPNOS_FROM=local
FORCE=false
DRY=false
declare -a EXTRA_SETS=()

die_usage() { echo "build-rom.sh: $*" >&2; echo "build-rom.sh: see --help" >&2; exit 2; }
need_arg() { [ $# -ge 2 ] && [ -n "$2" ] || die_usage "$1 needs a value"; }
one_of() { local v=$1; shift; local x; for x in "$@"; do [ "$v" = "$x" ] && return 0; done; return 1; }

while [ $# -gt 0 ]; do
    case "$1" in
        --dir) need_arg "$@"; TOP=$2; shift 2 ;;
        --dist) need_arg "$@"; DIST=$2; shift 2 ;;
        --keys) need_arg "$@"; KEYS=$2; shift 2 ;;
        --edition) need_arg "$@"; one_of "$2" lite full || die_usage "--edition must be lite or full"; EDITION=$2; shift 2 ;;
        --launcher) need_arg "$@"; one_of "$2" hypnos cocoon || die_usage "--launcher must be hypnos or cocoon"; LAUNCHER=$2; shift 2 ;;
        --cocoon-apk) need_arg "$@"; COCOON_APK=$2; shift 2 ;;
        --emulators) need_arg "$@"; one_of "$2" core all none || die_usage "--emulators must be core, all or none"; EMULATORS=$2; shift 2 ;;
        --aurora-store) AURORA=true; shift ;;
        --strip-aggressive) STRIP_AGGRESSIVE=true; shift ;;
        --strip-extras) STRIP_EXTRAS=true; shift ;;
        --ota-uri) need_arg "$@"; case "$2" in https://*) ;; *) die_usage "--ota-uri must start with https://" ;; esac; OTA_URI=$2; shift 2 ;;
        --set) need_arg "$@"
               [[ "$2" =~ ^HYPNOS_[A-Z0-9_]+=.*$ ]] || die_usage "--set takes HYPNOS_NAME=VALUE, not \"$2\""
               # a switch with its own option: the script's other steps follow the option (the gapps manifest,
               # WITH_GMS, the APK check), so --set would build one thing and prepare another
               case "${2%%=*}" in
                   HYPNOS_EDITION|HYPNOS_LAUNCHER|HYPNOS_EMULATORS|HYPNOS_AURORA_STORE|HYPNOS_STRIP_AGGRESSIVE|\
                   HYPNOS_STRIP_EXTRAS|HYPNOS_OTA_URI)
                       die_usage "${2%%=*} has its own option (--help): use that instead of --set" ;;
               esac
               EXTRA_SETS+=("$2"); shift 2 ;;
        --variant) need_arg "$@"; one_of "$2" userdebug user || die_usage "--variant must be userdebug or user"; VARIANT=$2; shift 2 ;;
        --jobs) need_arg "$@"; [[ "$2" =~ ^[1-9][0-9]*$ ]] || die_usage "--jobs must be a positive number"; JOBS=$2; shift 2 ;;
        --hypnos-from) need_arg "$@"; one_of "$2" local github || die_usage "--hypnos-from must be local or github"; HYPNOS_FROM=$2; shift 2 ;;
        --force) FORCE=true; shift ;;
        --dry-run) DRY=true; shift ;;
        -h|--help) sed -n '2,/^set -euo/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die_usage "unknown option $1" ;;
    esac
done
# a misspelt --set (HYPNOS_PREF_MGLRU) is exported, read by nothing, and the build quietly lacks the change: the
# name must appear somewhere under android/ (with --hypnos-from github the tree may be newer: a warning only)
for set_ in ${EXTRA_SETS[@]+"${EXTRA_SETS[@]}"}; do
    grep -rqwF -- "${set_%%=*}" "$REPO/android" 2>/dev/null && continue
    if [ "$HYPNOS_FROM" = github ]; then
        echo "build-rom.sh: warning: nothing under android/ in this checkout reads ${set_%%=*}" >&2
    else
        die_usage "--set ${set_%%=*}: nothing under android/ reads it (misspelt?)"
    fi
done
if [ -n "$COCOON_APK" ] && [ "$LAUNCHER" != cocoon ]; then
    die_usage "--cocoon-apk only makes sense with --launcher cocoon"
fi
if [ -n "$COCOON_APK" ] && ! $DRY && [ ! -f "$COCOON_APK" ]; then
    die_usage "--cocoon-apk $COCOON_APK: no such file"
fi
# Every path absolute: steps run from other directories (run_script cds into the tree or the dist folder).
abs() { case "$1" in /*) printf '%s' "${1%/}" ;; *) printf '%s' "$PWD/${1%/}" ;; esac; }
TOP=$(abs "$TOP")
[ -n "$DIST" ] || DIST="$TOP/hypnos-dist"
DIST=$(abs "$DIST")
KEYS=$(abs "$KEYS")
[ -z "$COCOON_APK" ] || COCOON_APK=$(abs "$COCOON_APK")
# under PATH DIR: PATH is DIR or inside it. Compared resolved ("a/../b", symlinks), so "--keys ../checkout/k" or a
# link into the checkout is caught too; the paths themselves stay as given (the tree's links and stamps use them).
canon() { realpath -m -- "$1" 2>/dev/null || printf '%s' "$1"; }
under() { local p d; p=$(canon "$1"); d=$(canon "$2"); case "$p/" in "$d"/*) return 0 ;; esac; return 1; }
# The tree must not be inside this checkout (vendor/hypnos links back to it: Soong would walk the tree twice), and
# the key backup must not be where git could pick it up.
if under "$TOP" "$REPO" || under "$REPO" "$TOP"; then
    die_usage "--dir $TOP and this checkout ($REPO) must not contain each other"
fi
if under "$KEYS" "$REPO"; then
    die_usage "--keys $KEYS is inside this git checkout; keep the signing keys outside any repository"
fi
if under "$KEYS" "$TOP/vendor/lineage-priv"; then
    die_usage "--keys $KEYS is inside the tree's own key folder; the backup must be somewhere else"
fi
# the dist folder holds GB-sized images: inside the checkout, one "git add -A" commits them
if under "$DIST" "$REPO"; then
    die_usage "--dist $DIST is inside this git checkout; put the build output outside any repository"
fi
# the dist folder is what gets copied around and published: private keys must never be in it (nor it in them)
if under "$KEYS" "$DIST" || under "$DIST" "$KEYS"; then
    die_usage "--keys $KEYS and --dist $DIST must not contain each other: the dist folder is what you publish"
fi
STAMPS="$TOP/.hypnos-build"
OUT_DIR="$TOP/out/target/product/$DEVICE"

# The HYPNOS_* switches, in the form the product reads them (android/product/lineage_hypnos_thor.mk lists them).
SWITCHES=(
    "HYPNOS_EDITION=$EDITION"
    "HYPNOS_LAUNCHER=$LAUNCHER"
    "HYPNOS_EMULATORS=$EMULATORS"
)
# LineageOS's own switch for a build with Google apps. lineage_hypnos_thor.mk sets it too for the full edition; the
# environment has it as well, for anything that reads it before the product makefile
[ "$EDITION" = full ] && SWITCHES+=("WITH_GMS=true")
$AURORA && SWITCHES+=("HYPNOS_AURORA_STORE=true")
$STRIP_AGGRESSIVE && SWITCHES+=("HYPNOS_STRIP_AGGRESSIVE=true")
$STRIP_EXTRAS && SWITCHES+=("HYPNOS_STRIP_EXTRAS=true")
[ -n "$OTA_URI" ] && SWITCHES+=("HYPNOS_OTA_URI=$OTA_URI")
[ ${#EXTRA_SETS[@]} -gt 0 ] && SWITCHES+=("${EXTRA_SETS[@]}")
CONFIG="variant=$VARIANT ${SWITCHES[*]}"

# --- helpers ------------------------------------------------------------------------------------------------------

say() { printf '\n== %s\n' "$*"; }
note() { printf '   %s\n' "$*"; }
fail() { printf '\nbuild-rom.sh: %s\n' "$*" >&2; exit 1; }

# run CMD...: print it, and run it unless --dry-run.
run() {
    printf '+ %s\n' "$(printf '%q ' "$@" | sed 's/ $//')"
    $DRY || "$@"
}
# run_script DIR SCRIPT: a shell script run with bash in DIR (printed verbatim).
run_script() {
    local dir=$1 script=$2
    printf '+ (cd %q && bash -euo pipefail -c ...)\n' "$dir"
    printf '%s\n' "$script" | sed 's/^/|   /'
    $DRY || (cd "$dir" && bash -euo pipefail -c "$script")
}
stamp_ok() {   # stamp_ok STEP KEY: the step finished before with the same key
    $FORCE && return 1
    [ -f "$STAMPS/$1" ] && [ "$(cat "$STAMPS/$1")" = "$2" ]
}
stamp_set() {
    $DRY && { printf '+ (stamp %s)\n' "$1"; return 0; }
    mkdir -p "$STAMPS"
    printf '%s' "$2" > "$STAMPS/$1"
}
sha() { sha256sum | cut -c1-16; }

# --- preflight ----------------------------------------------------------------------------------------------------

PROBLEMS=0
problem() {
    PROBLEMS=$((PROBLEMS + 1))
    if $DRY; then note "WOULD STOP: $*"; else printf '   PROBLEM: %s\n' "$*" >&2; fi
}

preflight() {
    say "preflight"
    [ "$(uname -s)" = Linux ] || problem "LineageOS builds on Linux only (this is $(uname -s))"
    [ "$(uname -m)" = x86_64 ] || problem "LineageOS's prebuilt toolchains are x86_64 only (this is $(uname -m))"
    if [ -r /etc/os-release ]; then note "OS: $(. /etc/os-release; echo "${PRETTY_NAME:-unknown}") (Ubuntu 22.04/24.04 LTS is what LineageOS documents)"; fi

    # The build refuses a tree whose path has a space (build/soong/ui/build/config.go: "You are building in a
    # directory whose absolute path contains a space character").
    case "$TOP" in *[[:space:]]*) problem "the tree's path has a space in it, which the Android build refuses: $TOP" ;; esac

    # Disk: a lineage-24.0 checkout plus one build of this product is ~300 GB.
    local probe=$TOP need_gb=300
    while [ ! -d "$probe" ]; do probe=$(dirname "$probe"); done
    [ -d "$TOP/.repo" ] && need_gb=150   # already synced: the build and the output still need room
    local free_gb
    free_gb=$(df -Pk "$probe" 2>/dev/null | awk 'NR==2 {print int($4/1024/1024)}' || true)
    free_gb=${free_gb:-0}   # df unable to read it: counted as no room (a problem), not a shell error
    note "free disk at $probe: ${free_gb} GB (need ${need_gb} GB)"
    [ "$free_gb" -ge "$need_gb" ] || problem "not enough disk: ${free_gb} GB free at $probe, ${need_gb} GB needed"

    # RAM: 32 GB is LineageOS's recommendation; below 16 GB Soong/metalava runs out of memory.
    local mem_gb swap_gb
    mem_gb=$(awk '/MemTotal/ {print int($2/1024/1024 + 0.5)}' /proc/meminfo 2>/dev/null || echo 0)
    swap_gb=$(awk '/SwapTotal/ {print int($2/1024/1024 + 0.5)}' /proc/meminfo 2>/dev/null || echo 0)
    note "RAM: ${mem_gb} GB, swap: ${swap_gb} GB"
    if [ "$mem_gb" -lt 16 ]; then
        problem "${mem_gb} GB of RAM: the build needs at least 16 GB (32 GB recommended)"
    elif [ "$mem_gb" -lt 30 ]; then
        note "warning: under 32 GB of RAM; add swap (${swap_gb} GB now) and expect a slower build, or use --jobs 4"
    fi
    # about 2 GB per compile job; more jobs than that is how a build gets OOM-killed hours in
    if [ "$mem_gb" -ge 16 ] && [ $((JOBS * 2)) -gt $((mem_gb + swap_gb)) ]; then
        note "warning: --jobs $JOBS wants about $((JOBS * 2)) GB; with ${mem_gb} GB RAM + ${swap_gb} GB swap, if the build is killed for memory, run again with --jobs $(( (mem_gb + swap_gb) / 2 ))"
    fi

    # Host tools (LineageOS's build guide: bc bison build-essential ccache curl flex g++-multilib gcc-multilib git
    # git-lfs gnupg gperf imagemagick lib32readline-dev lib32z1-dev libelf-dev liblz4-tool lz4 libsdl1.2-dev
    # libssl-dev libxml2 libxml2-utils lzop pngcrush rsync schedtool squashfs-tools xsltproc zip zlib1g-dev).
    local missing=() t
    for t in git python3 curl openssl bc bison flex gperf lz4 lzop rsync xsltproc zip unzip make gcc; do
        command -v "$t" >/dev/null 2>&1 || missing+=("$t")
    done
    [ ${#missing[@]} -eq 0 ] || problem "missing tools: ${missing[*]} (Ubuntu: sudo apt install bc bison build-essential ccache curl flex g++-multilib gcc-multilib git git-lfs gnupg gperf imagemagick lib32readline-dev lib32z1-dev libelf-dev liblz4-tool lz4 libsdl1.2-dev libssl-dev libxml2 libxml2-utils lzop pngcrush rsync schedtool squashfs-tools xsltproc zip zlib1g-dev)"
    if ! git lfs version >/dev/null 2>&1; then
        problem "git-lfs is missing: the Thor's firmware images are Git LFS files (sudo apt install git-lfs; git lfs install)"
    fi
    if ! command -v repo >/dev/null 2>&1; then
        problem "repo is missing: mkdir -p ~/bin && curl https://storage.googleapis.com/git-repo-downloads/repo > ~/bin/repo && chmod a+x ~/bin/repo, then add ~/bin to PATH"
    fi
    # Java: the tree brings its own JDK (prebuilts/jdk); a host one is not needed and is only reported.
    if command -v java >/dev/null 2>&1; then
        note "host java: $(java -version 2>&1 | grep -m1 -i version) (not used: the build uses prebuilts/jdk)"
    else
        note "host java: none (fine: the build uses the tree's prebuilts/jdk)"
    fi
    for t in adb fastboot; do
        command -v "$t" >/dev/null 2>&1 || note "note: $t not found; it is only needed to flash (sudo apt install adb fastboot, or the tree's out/host/linux-x86/bin after the build)"
    done
    if ! git config --global user.email >/dev/null 2>&1; then
        problem "git has no identity, which repo needs: git config --global user.name \"Your Name\"; git config --global user.email you@example.com"
    fi
    [ -f "$REPO/android/manifest/hypnos.xml" ] || problem "run this script from a HypnOS checkout (no android/manifest/hypnos.xml under $REPO)"
    if [ "$PROBLEMS" -gt 0 ] && ! $DRY; then
        fail "preflight found $PROBLEMS problem(s) above; fix them and run again"
    fi
    note "configuration: $CONFIG"
}

# --- init, manifests, sync ----------------------------------------------------------------------------------------

step_init() {
    say "init: LineageOS $BRANCH in $TOP"
    local key="$MANIFEST_URL $BRANCH lfs"
    if [ -d "$TOP/.repo/manifests" ] && stamp_ok init "$key"; then note "done before; skipped"; return; fi
    run mkdir -p "$TOP"
    run_script "$TOP" "repo init -u $MANIFEST_URL -b $BRANCH --git-lfs --no-clone-bundle"
    stamp_set init "$key"
}

step_manifests() {
    say "manifests: .repo/local_manifests"
    local lm="$TOP/.repo/local_manifests"
    run mkdir -p "$lm"
    if [ "$HYPNOS_FROM" = local ]; then
        # The same manifest without its vendor/hypnos project: vendor/hypnos is this checkout (step links).
        note "vendor/hypnos = this checkout ($REPO), linked after the sync"
        run_script "$TOP" "python3 -I - $(printf '%q %q' "$REPO/android/manifest/hypnos.xml" "$lm/hypnos.xml") <<'PY'
import sys, xml.etree.ElementTree as ET
src, dst = sys.argv[1], sys.argv[2]
tree = ET.parse(src)
root = tree.getroot()
for p in root.findall('project'):
    if p.get('path') == 'vendor/hypnos':
        root.remove(p)
tree.write(dst, encoding='UTF-8', xml_declaration=True)
PY"
    else
        run cp "$REPO/android/manifest/hypnos.xml" "$lm/hypnos.xml"
        # an earlier --hypnos-from local run linked vendor/hypnos to this checkout: repo sync would create its
        # clone through that link, inside this checkout. Remove the link (only the link: rm without a slash).
        if [ -L "$TOP/vendor/hypnos" ]; then
            note "vendor/hypnos links to a checkout (an earlier --hypnos-from local run): removing the link"
            run rm -f "$TOP/vendor/hypnos"
        fi
    fi
    if [ "$EDITION" = full ]; then
        run cp "$REPO/android/manifest/hypnos-gapps.xml" "$lm/hypnos-gapps.xml"
    else
        note "lite edition: hypnos-gapps.xml not needed (left in place if an earlier full build added it)"
    fi
}

step_sync() {
    say "sync"
    local key
    key=$({ cat "$TOP"/.repo/local_manifests/*.xml 2>/dev/null; echo "$BRANCH"; } | sha)
    if stamp_ok sync "$key"; then note "done before with the same manifests; skipped (--force to sync again)"; return; fi
    local try jobs=$JOBS   # fewer fetch jobs after a failure, for the sync only: the build keeps --jobs
    for try in 1 2 3; do
        if run_script "$TOP" "repo sync -c -j$jobs --force-sync --no-clone-bundle --no-tags --optimized-fetch --prune"; then
            stamp_set sync "$key"
            return
        fi
        [ "$try" = 3 ] && break
        note "repo sync failed (try $try of 3); retrying in 60 s with fewer jobs"
        $DRY || sleep 60
        jobs=$(( jobs > 4 ? jobs / 2 : jobs ))
    done
    fail "repo sync failed three times; check the network and run again (it resumes)"
}

step_links() {
    [ "$HYPNOS_FROM" = local ] || return 0
    say "links: vendor/hypnos -> this checkout"
    if [ -e "$TOP/vendor/hypnos" ] && [ ! -L "$TOP/vendor/hypnos" ]; then
        fail "$TOP/vendor/hypnos is a real directory (an earlier --hypnos-from github sync?); remove it or use --hypnos-from github"
    fi
    run mkdir -p "$TOP/vendor" "$TOP/vendor/extra"
    run ln -sfn "$REPO" "$TOP/vendor/hypnos"
    # hypnos.xml's linkfile, done by hand: LineageOS's board hook (build/make/core/board_config.mk
    # "-include vendor/extra/BoardConfigExtra.mk") reaches HypnOS's board additions.
    local extra="$TOP/vendor/extra/BoardConfigExtra.mk"
    if [ -e "$extra" ] && [ ! -L "$extra" ]; then
        fail "$extra exists and is not HypnOS's link; include vendor/hypnos/android/product/BoardConfigHypnos.mk from it yourself"
    fi
    run ln -sfn ../hypnos/android/product/BoardConfigHypnos.mk "$extra"
}

# --- LFS firmware -------------------------------------------------------------------------------------------------

lfs_pointers() {   # lfs_pointers DIR: print the LFS-tracked files of DIR that are still pointer files
    local dir=$1 f
    { git -C "$dir" lfs ls-files -n 2>/dev/null || true; } | while IFS= read -r f; do
        if [ ! -s "$dir/$f" ] || head -c 64 "$dir/$f" | grep -q '^version https://git-lfs'; then
            echo "$f"
        fi
    done
}

step_lfs() {
    say "lfs: firmware images are real files"
    local d bad
    for d in vendor/ayn/odin2thor vendor/ayn/qcs8550-common; do
        if $DRY; then
            printf '+ check %s: every "git lfs ls-files" entry is a real file; else: git -C %s lfs pull\n' "$d" "$TOP/$d"
            continue
        fi
        [ -d "$TOP/$d/.git" ] || [ -f "$TOP/$d/.git" ] || fail "$d is missing: the sync did not finish; run again"
        bad=$(lfs_pointers "$TOP/$d" | wc -l)
        if [ "$bad" -gt 0 ]; then
            note "$d: $bad Git LFS pointer file(s); pulling the real files"
            run git -C "$TOP/$d" lfs install --local
            run git -C "$TOP/$d" lfs pull
            bad=$(lfs_pointers "$TOP/$d" | wc -l)
            [ "$bad" -eq 0 ] || fail "$d still has $bad LFS pointer file(s): $(lfs_pointers "$TOP/$d" | head -3 | tr '\n' ' ')"
        fi
        note "$d: firmware files present ($(git -C "$TOP/$d" lfs ls-files -n 2>/dev/null | wc -l) LFS files)"
    done
}

# --- APKs from outside git ----------------------------------------------------------------------------------------

step_fetch() {
    say "fetch: APKs the image takes from outside git"
    local names=()
    case "$EMULATORS" in
        core) names=(retroarch) ;;
        all) names=(retroarch dolphin ppsspp scummvm flycast azahar melonds vita3k armsx2 gamenative winlator) ;;
        none) names=() ;;
    esac
    $AURORA && names+=(aurorastore)
    if [ ${#names[@]} -gt 0 ]; then
        # fetch.sh keeps a file that already has the right SHA-256, so this is cheap on a re-run.
        run_script "$TOP" "sh vendor/hypnos/android/system/emulators/fetch.sh ${names[*]}"
    else
        note "--emulators none: no emulator APKs"
    fi
    if [ "$LAUNCHER" = cocoon ]; then
        note "Cocoon is free but not redistributable: an image with it is for your own Thor only (android/cocoon/README.md)"
        if [ -n "$COCOON_APK" ]; then
            run_script "$TOP" "sh vendor/hypnos/android/cocoon/fetch.sh --apk $(printf '%q' "$COCOON_APK")"
        else
            run_script "$TOP" "sh vendor/hypnos/android/cocoon/fetch.sh"
        fi
    fi
}

# --- the owner's keys ---------------------------------------------------------------------------------------------

# keys_missing DIR: prints the files missing from the key set LineageOS's template makes, nothing if it is complete
# (a private .pk8 and its .x509.pem for the platform's own keys, build/make/target/product/security/*.pk8, and for
# each APEX/app override keys.mk names; avb.pk8 when keys.mk sets AVB_CUSTOM_KEY_PATH). The template's keys.sh has
# no "set -e": a make_key that fails half way leaves a set with holes and still exits 0, and signing would only
# fail an hour into the build.
keys_missing() {
    local dir=$1 k missing=() want=(testkey platform shared media networkstack)
    local sec="$TOP/build/make/target/product/security"
    if [ -d "$sec" ]; then
        for k in "$sec"/*.pk8; do [ -e "$k" ] && want+=("$(basename "$k" .pk8)"); done
    fi
    if [ -f "$dir/keys.mk" ]; then
        while IFS= read -r k; do want+=("${k#:}"); done < <(grep -o ':[^ ]*\.override' "$dir/keys.mk" | sort -u || true)
        grep -q '^AVB_CUSTOM_KEY_PATH' "$dir/keys.mk" && want+=(avb)
    else
        missing+=(keys.mk)
    fi
    for k in "${want[@]}"; do
        [ -s "$dir/$k.pk8" ] || missing+=("$k.pk8")
        [ "$k" = avb ] || [ -s "$dir/$k.x509.pem" ] || missing+=("$k.x509.pem")
    done
    [ "${#missing[@]}" = 0 ] || printf '%s\n' "${missing[@]}" | sort -u
}
# summary of keys_missing's list: the first few names and the count
missing_summary() { printf '%s' "$(printf '%s\n' "$1" | head -n 8 | tr '\n' ' ')($(printf '%s\n' "$1" | wc -l) in all)"; }

step_keys() {
    say "keys: your release keys (vendor/lineage-priv/keys)"
    local tk="$TOP/vendor/lineage-priv/keys"
    local missing
    if [ -f "$tk/testkey.pk8" ] && [ ! -L "$tk/testkey.pk8" ] && [ -f "$tk/keys.mk" ]; then
        note "keys present in the tree"
        # your existing keys are never replaced; a gap (a key a newer LineageOS signs with) is reported
        missing=$(keys_missing "$tk")
        [ -z "$missing" ] || note "WARNING: $tk lacks $(missing_summary "$missing"); a module signed with a missing key fails the build. Make just those with the template's make_key.sh in that folder, and back them up"
    elif [ -f "$KEYS/testkey.pk8" ] && [ -f "$KEYS/keys.mk" ]; then
        note "restoring your keys from $KEYS"
        run mkdir -p "$TOP/vendor/lineage-priv"
        run mkdir -p "$tk"
        run cp -a "$KEYS/." "$tk/"
        if ! $DRY; then
            missing=$(keys_missing "$tk")
            [ -z "$missing" ] || note "WARNING: your keys in $KEYS lack $(missing_summary "$missing"); a module signed with a missing key fails the build. Make just those with the template's make_key.sh in $tk, and back them up"
        fi
    else
        note "no keys yet: generating them with LineageOS's template (lineage/scripts/lineage-priv-template, keys.sh)"
        note "they have NO password; keep $KEYS private and backed up"
        [ -d "$TOP/lineage/scripts/lineage-priv-template" ] || $DRY || fail "lineage/scripts/lineage-priv-template is missing: the sync did not finish"
        run mkdir -p "$TOP/vendor/lineage-priv"
        if [ -d "$tk" ] && ! $DRY; then
            # never delete a private key: an earlier, unfinished generation is moved aside, not removed
            if ls "$tk"/*.pk8 >/dev/null 2>&1; then
                local aside
                aside="$tk.unfinished-$(date +%Y%m%d-%H%M%S)"
                note "$tk has keys but no complete set; moved to $aside (delete it once you are sure it is not needed)"
                run mv "$tk" "$aside"
            else
                run rm -rf "$tk"
            fi
        fi
        run cp -r "$TOP/lineage/scripts/lineage-priv-template" "$tk"
        # Never waits for an answer: stdin is /dev/null and, with setsid, there is no terminal for a /dev/tty prompt
        # either (the template's make_key.sh deletes make_key's password question, but a keys.sh or make_key that
        # asks anyway, an older template or a hand-edited one, would otherwise hang an unattended build). A question
        # then reads end-of-file: make_key takes that as "no password"; anything else fails and is reported below.
        # Either failure moves the half-made set aside (never deleted, never backed up), so the next run starts afresh.
        local why=""
        run_script "$tk" "if command -v setsid >/dev/null 2>&1; then setsid -w ./keys.sh < /dev/null; else ./keys.sh < /dev/null; fi" ||
            why="LineageOS's keys.sh failed (output above; it gets no terminal, so a question it asks reads end-of-file)"
        if ! $DRY && [ -z "$why" ]; then
            missing=$(keys_missing "$tk")
            [ -z "$missing" ] || why="LineageOS's keys.sh exited without making every key: $(missing_summary "$missing") are missing"
        fi
        if [ -n "$why" ]; then
            local aside
            aside="$tk.unfinished-$(date +%Y%m%d-%H%M%S)"
            mv "$tk" "$aside"
            fail "$why. The incomplete set was moved to $aside (nothing was backed up). Run the template's keys.sh by
hand in a copy of lineage/scripts/lineage-priv-template to see what fails or what it asks, then run build-rom.sh again"
        fi
    fi
    # vendor/lineage-priv/keys linked to the backup folder (LineageOS's own advice for keeping keys out of the tree):
    # the keys already live there, and "cp -a" onto themselves would fail on every run
    if [ "$(canon "$tk")" = "$(canon "$KEYS")" ]; then
        note "$tk is a link to $KEYS: the keys already live in the backup folder"
        run chmod -R go-rwx "$KEYS"
        return 0
    fi
    # Back up (or refresh the backup); never overwrite a backup made from different keys.
    if [ -f "$KEYS/testkey.x509.pem" ] && ! $DRY && ! cmp -s "$KEYS/testkey.x509.pem" "$tk/testkey.x509.pem"; then
        fail "$KEYS holds different keys from $tk; decide which to keep (see LineageOS's \"Changing keys\") and remove the other"
    fi
    run mkdir -p -m 700 "$KEYS"
    run cp -a "$tk/." "$KEYS/"
    # after the copy: cp -a gives the backup folder the tree folder's mode (usually 755)
    run chmod -R go-rwx "$KEYS"
}

# --- build --------------------------------------------------------------------------------------------------------

source_key() {   # what the build depends on: the synced revisions, this checkout and the configuration
    {
        echo "$CONFIG"
        (cd "$TOP" && repo manifest -r -o - 2>/dev/null) || true
        # ... which records only each project's revision: an uncommitted edit in a synced LineageOS project (a fix
        # tried in device/ayn/odin2thor, a hand-applied android/patches change) must change the key too, or the
        # build is skipped with the old image. One line per project (its path and a hash of its tracked changes and
        # untracked files), sorted, so the order -j gives does not matter. Python's caches are left out: the build
        # itself runs scripts in the source tree (releasetools), and a key that changes with every build never skips.
        (cd "$TOP" && repo forall -j "$JOBS" -c \
            'h=$( { git diff HEAD --binary; git ls-files -o --exclude-standard -z -- . ":(exclude)*.pyc" ":(exclude)*/__pycache__/*" | xargs -0r sha256sum; } 2>/dev/null | sha256sum); echo "$REPO_PATH ${h%% *}"' \
            2>/dev/null | sort) || true
        git -C "$REPO" rev-parse HEAD 2>/dev/null || true
        # the uncommitted changes themselves: "status --porcelain" alone reads the same after a second edit of an
        # already-modified file, and the build would be skipped with the old image
        git -C "$REPO" diff HEAD 2>/dev/null || true
        (cd "$REPO" && git ls-files -o --exclude-standard -z 2>/dev/null | xargs -0r sha256sum 2>/dev/null) || true
        ls -l "$TOP/vendor/hypnos/android/system/emulators/apks" "$TOP/vendor/hypnos/android/cocoon/prebuilt" 2>/dev/null || true
        cat "$TOP/vendor/lineage-priv/keys/testkey.x509.pem" 2>/dev/null || true
    } | sha
}

# The newest install zip, or nothing (never a failure: under set -e a failed $(...) assignment would end the script
# silently instead of reaching the step's own message).
newest_zip() { { ls -t "$OUT_DIR"/lineage-*-"$PRODUCT".zip 2>/dev/null || true; } | head -n 1; }

step_build() {
    say "build: breakfast $PRODUCT $VARIANT, m bacon"
    local key=""
    $DRY || key=$(source_key)
    if ! $DRY && [ -n "$(newest_zip)" ] && stamp_ok build "$key"; then
        note "done before with the same sources, configuration and keys; skipped ($(basename "$(newest_zip)"))"
        return
    fi
    local exports="" s stray
    for s in "${SWITCHES[@]}"; do exports+="export $(printf '%q' "$s")"$'\n'; done
    # the build is what the options say: a switch left exported in this shell (HYPNOS_STRIP_AGGRESSIVE=true from
    # an earlier manual build) would change the image without being in the printed configuration or the key
    stray=$(compgen -e | grep -E '^(HYPNOS_[A-Z0-9_]+|WITH_GMS)$' | tr '\n' ' ' || true)
    [ -z "$stray" ] || note "not passed to the build (set in your environment; use the options or --set): $stray"
    # envsetup.sh and its functions are not written for set -u or set -e (unset variables such as TOP, tests
    # that fail on purpose), so they run without them and each step's status is checked by hand
    run_script "$TOP" "set +e +u +o pipefail
for v in \$(compgen -e); do case \$v in HYPNOS_*|WITH_GMS) unset \$v ;; esac; done
${exports}source build/envsetup.sh || exit 1
breakfast $PRODUCT $VARIANT || exit 1
m -j$JOBS bacon || exit 1"
    if ! $DRY; then
        [ -n "$(newest_zip)" ] || fail "the build finished without $OUT_DIR/lineage-*-$PRODUCT.zip"
        stamp_set build "$key"
    else
        stamp_set build x
    fi
}

# --- collect and print the flashing steps -------------------------------------------------------------------------

IMAGES=(boot dtbo vbmeta vendor_boot recovery)

step_collect() {
    say "collect: signed OTA zip and install images into $DIST"
    local zip name dest
    if $DRY; then
        zip="$OUT_DIR/lineage-24.0-YYYYMMDD-UNOFFICIAL-$PRODUCT.zip"
    else
        zip=$(newest_zip)
        [ -n "$zip" ] || fail "no OTA zip in $OUT_DIR; run the build step"
    fi
    name=$(basename "$zip" .zip)
    dest="$DIST/$name"
    run mkdir -p "$dest"
    run cp -f "$zip" "$dest/"
    local img
    for img in "${IMAGES[@]}"; do
        if $DRY || [ -f "$OUT_DIR/$img.img" ]; then
            run cp -f "$OUT_DIR/$img.img" "$dest/$img.img"
        else
            fail "$OUT_DIR/$img.img is missing (the install needs it)"
        fi
    done
    run_script "$dest" "sha256sum *.zip *.img > SHA256SUMS"
    # Which keys signed what (LineageOS's check_keys.py from the template); a report, never fatal.
    if [ -x "$TOP/vendor/lineage-priv/keys/check_keys.py" ] || $DRY; then
        run_script "$TOP" "python3 vendor/lineage-priv/keys/check_keys.py $(printf '%q' "$OUT_DIR") > $(printf '%q' "$dest/check_keys.txt") 2>&1 || echo 'check_keys.py reported problems or needs: pip3 install -r vendor/lineage-priv/keys/requirements.txt (see check_keys.txt)'"
    fi
    COLLECTED="$dest"
    COLLECTED_ZIP="$(basename "$zip")"
}

print_flashing() {
    local d=${COLLECTED:-$DIST/<build>} z=${COLLECTED_ZIP:-lineage-24.0-<date>-UNOFFICIAL-$PRODUCT.zip}
    cat <<EOF

== flash: installing on the Thor (nothing above flashed anything)

Files: $d
  $z  the signed OTA (install package)
  boot.img dtbo.img vbmeta.img vendor_boot.img recovery.img   SHA256SUMS

Before the first install (LineageOS's odin2thor instructions; read them too: https://wiki.lineageos.org/devices/odin2thor/install):
  * The Thor must be on AYN's stock Android 13 firmware, with its bootloader unlocked. This build carries the Thor's
    firmware itself (abl, xbl, tz, ...: TheMuppets' Thor.20260112.215904) and installs it with the system.
  * That replaces the bootloader: if you use OpenABL (BananaOS's Linux image), you must flash it again afterwards.
  * Back up everything: the first install wipes the data partition.

1. Boot into fastboot: power off, hold Volume Down + Power. Connect USB. Check: fastboot devices
   and fastboot getvar unlocked (must say yes; "fastboot flashing unlock" erases the Thor)
2. Check the files, then flash the boot stack and the recovery (RELEASE.md section 3):
     (cd $d && sha256sum -c SHA256SUMS)
     fastboot flash boot $d/boot.img
     fastboot flash dtbo $d/dtbo.img
     fastboot flash vbmeta $d/vbmeta.img
     fastboot flash vendor_boot $d/vendor_boot.img
     fastboot reboot bootloader
     fastboot flash recovery $d/recovery.img
3. Boot the recovery: from the fastboot menu, pick Recovery Mode (Volume keys, Power to select).
4. In the recovery: Factory reset > Format data / factory reset (first install only).
5. Apply update > Apply from ADB, then on the PC:
     adb sideload $d/$z
   (The recovery flashed in step 2 comes from this same build and trusts your keys. A recovery from another
   build, such as LineageOS's own, shows "signature verification failed" for your zip.)
6. Reboot system now. The first boot takes a few minutes and lands on the launcher.

Later builds: flash only the new zip with adb sideload from the recovery (step 5, no factory reset), as long as
they were signed with the same keys ($KEYS).
EOF
}

# one run at a time per tree: two syncs or builds in one tree corrupt each other. The lock is held on fd 9 until the
# script exits (the kernel drops it with the process, also on kill -9: no stale lock to clean up).
lock_tree() {
    $DRY && return 0
    if ! command -v flock >/dev/null 2>&1; then
        note "warning: flock (util-linux) not found: nothing stops a second run in this tree; start only one"
        return 0
    fi
    mkdir -p "$TOP"
    exec 9> "$TOP/.hypnos-build.lock"
    flock -n 9 || fail "another build-rom.sh is already running in $TOP"
}

# --- main ---------------------------------------------------------------------------------------------------------

# Sourced (the host tests call the steps one by one): define everything, run nothing.
[ "${BASH_SOURCE[0]}" = "$0" ] || return 0

echo "build-rom.sh: HypnOS gaming LineageOS for the AYN Thor ($PRODUCT on $BRANCH)"
echo "  tree: $TOP   dist: $DIST   keys: $KEYS$($DRY && echo '   (dry run: nothing is executed)')"
preflight
lock_tree
step_init
step_manifests
step_sync
step_links
step_lfs
step_fetch
step_keys
step_build
step_collect
print_flashing
