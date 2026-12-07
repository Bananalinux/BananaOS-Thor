#!/system/bin/sh
# Puts HypnOS's Thor settings for the emulators (the files beside this script, /product/etc/hypnos/emulators/)
# where each emulator reads them: the pad mapped, MODE hotkeys, Vulkan and a resolution for the 1920x1080 top panel,
# and Azahar's bottom screen on the bottom panel. docs/gaming-lineage/gaming.md, "Emulator settings", says what each
# file sets and why, and which emulators can't be set up this way.
#
# The settings live in each emulator's own Android/data folder (or a folder the owner picked), which no app may
# write, a system one included; adb's shell may. So, from a PC, once the emulators are installed:
#   adb shell sh /product/etc/hypnos/emulators/seed-emulators.sh             all of them, only where the
#                                                                           emulator has no settings file yet
#   adb shell sh /product/etc/hypnos/emulators/seed-emulators.sh --merge     also add our keys to existing files
#                                                                           (a key the owner already set is kept)
#   adb shell sh /product/etc/hypnos/emulators/seed-emulators.sh ppsspp ...  only those
# Each emulator is stopped first (they write their settings back when they quit); a merged file keeps a copy of
# what was there before the first merge as <file>.before-hypnos (a later merge leaves that copy as it is).
# RetroArch has its own script (../retroarch/seed-retroarch.sh), run too.
#
# Emulators that pick their folder at first start (PPSSPP's memory stick, Azahar's user folder): start each once
# and choose, then run this. PPSSPP: choose its app storage; or set HYPNOS_PPSSPP_DIR to the PSP folder you chose.
# Azahar: the folder is found by its config/config.ini; or set HYPNOS_AZAHAR_DIR.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
STORAGE=${HYPNOS_STORAGE:-/storage/emulated/0}
DATA=$STORAGE/Android/data
merge=0
names=
for a in "$@"; do
    case $a in
        --merge) merge=1 ;;
        -*) echo "usage: seed-emulators.sh [--merge] [retroarch|ppsspp|dolphin|flycast|azahar ...]" >&2; exit 2 ;;
        *) names="$names $a" ;;
    esac
done
[ -n "$names" ] || names="retroarch ppsspp dolphin flycast azahar"
TMP=${TMPDIR:-/data/local/tmp}/hypnos-seed.$$
mkdir -p "$TMP" || exit 1
trap 'rm -rf "$TMP"' EXIT
status=0

stop() { command -v am >/dev/null 2>&1 && am force-stop "$1" 2>/dev/null; return 0; }

# strip: the seed file without comments and blank lines
strip() { grep -v '^[[:space:]]*#' "$1" | grep -v '^[[:space:]]*$'; }

trim() { t=$1; t=${t#"${t%%[![:space:]]*}"}; t=${t%"${t##*[![:space:]]}"}; printf '%s' "$t"; }

# ini_merge SEED TARGET: add each "key = value" of SEED to TARGET's same [section] when TARGET lacks the key or has
# it empty; sections TARGET lacks are added at the end. Prints the number of keys added.
ini_merge() {
    seed=$1 target=$2 out=$TMP/merged
    strip "$seed" >"$TMP/seed"
    : >"$TMP/done"
    : >"$out"
    added=0
    # seed_lookup SECTION KEY: the seed's value, if the seed has the key
    seed_lookup() {
        s= ; found=1
        while IFS= read -r l; do
            case $l in
                '['*']') s=$l ;;
                *=*) [ "$s" = "$1" ] && [ "$(trim "${l%%=*}")" = "$2" ] && { printf '%s' "$(trim "${l#*=}")"; found=0; return 0; } ;;
            esac
        done <"$TMP/seed"
        return 1
    }
    # flush SECTION: the seed's keys of SECTION not yet written
    flush() {
        s=
        while IFS= read -r l; do
            case $l in
                '['*']') s=$l ;;
                *=*)
                    [ "$s" = "$1" ] || continue
                    k=$(trim "${l%%=*}")
                    grep -qxF "$1$k" "$TMP/done" && continue
                    printf '%s = %s\n' "$k" "$(trim "${l#*=}")" >>"$out"
                    printf '%s\n' "$1$k" >>"$TMP/done"
                    added=$((added + 1)) ;;
            esac
        done <"$TMP/seed"
    }
    sec= ; seen=
    while IFS= read -r l || [ -n "$l" ]; do
        case $l in
            '['*']')
                [ -n "$sec" ] && flush "$sec"
                sec=$(trim "$l"); seen="$seen
$sec"
                printf '%s\n' "$l" >>"$out" ;;
            *=*)
                k=$(trim "${l%%=*}"); v=$(trim "${l#*=}")
                if [ -n "$sec" ] && v2=$(seed_lookup "$sec" "$k"); then
                    printf '%s\n' "$sec$k" >>"$TMP/done"
                    if [ -z "$v" ]; then
                        printf '%s = %s\n' "$k" "$v2" >>"$out"; added=$((added + 1)); continue
                    fi
                fi
                printf '%s\n' "$l" >>"$out" ;;
            *) printf '%s\n' "$l" >>"$out" ;;
        esac
    done <"$target"
    [ -n "$sec" ] && flush "$sec"
    # sections the target didn't have
    while IFS= read -r l; do
        case $l in
            '['*']')
                printf '%s\n' "$seen" | grep -qxF "$l" && continue
                seen="$seen
$l"
                printf '\n%s\n' "$l" >>"$out"; flush "$l" ;;
        esac
    done <"$TMP/seed"
    # the copy is of the file before HypnOS's first merge: a second merge must not replace it with a merged one
    { [ -e "$target.before-hypnos" ] || cp "$target" "$target.before-hypnos"; } && cp "$out" "$target" || return 1
    echo "$added"
}

# put SEED TARGET [FILTER]: write TARGET if it is missing or empty, merge with --merge; FILTER edits the seed first
put() {
    seed=$1 target=$2
    if [ -n "${3:-}" ]; then "$3" "$seed" >"$TMP/filtered" || return 1; seed=$TMP/filtered; fi
    mkdir -p "$(dirname "$target")" || return 1
    if [ ! -s "$target" ]; then
        strip "$seed" >"$target" && echo "  written: $target"
    elif [ $merge = 1 ]; then
        n=$(ini_merge "$seed" "$target") && echo "  merged: $target ($n key(s) added; the old file: $target.before-hypnos)"
    else
        echo "  kept: $target (has settings; --merge adds ours)"
    fi
}

# the built-in pad's name as Android reports it (vendor 045e, product 028e: hardware/ayn's key layout)
pad_name() {
    [ -n "${HYPNOS_PAD_NAME:-}" ] && { printf '%s' "$HYPNOS_PAD_NAME"; return 0; }
    command -v dumpsys >/dev/null 2>&1 || return 1
    name=
    dumpsys input 2>/dev/null | while IFS= read -r l; do
        case $l in
            *[0-9]': '*) case $(trim "$l") in [0-9]*': '*) n=$(trim "$l"); name=${n#*: } ;; esac ;;
            *[Ii]dentifier:*vendor=0x045e*product=0x028e*) printf '%s' "$name"; break ;;
        esac
    done
}

with_pad() {
    p=$(pad_name)
    [ -n "$p" ] || { echo "  the built-in pad was not found in dumpsys input; set HYPNOS_PAD_NAME" >&2; return 1; }
    while IFS= read -r l; do
        case $l in
            *@PAD@*) printf '%s%s%s\n' "${l%%@PAD@*}" "$p" "${l#*@PAD@}" ;;
            *) printf '%s\n' "$l" ;;
        esac
    done <"$1"
}

for n in $names; do
    case $n in
        retroarch)
            echo "RetroArch:"
            # (its status, not sed's: a pipeline's is its last command's)
            sh "$HERE/../retroarch/seed-retroarch.sh" $( [ $merge = 1 ] && echo --merge ) >"$TMP/retroarch"
            r=$?
            sed 's/^/  /' "$TMP/retroarch"
            [ $r = 0 ] || status=1 ;;
        ppsspp)
            echo "PPSSPP:"
            stop org.ppsspp.ppsspp
            dir=${HYPNOS_PPSSPP_DIR:-}
            [ -n "$dir" ] || { [ -d "$STORAGE/PSP/SYSTEM" ] && dir=$STORAGE/PSP; }
            [ -n "$dir" ] || dir=$DATA/org.ppsspp.ppsspp/files/PSP
            put "$HERE/ppsspp/ppsspp.ini" "$dir/SYSTEM/ppsspp.ini" || status=1
            put "$HERE/ppsspp/controls.ini" "$dir/SYSTEM/controls.ini" || status=1 ;;
        dolphin)
            echo "Dolphin:"
            stop org.dolphinemu.dolphinemu
            dir=$DATA/org.dolphinemu.dolphinemu/files
            [ -d "$STORAGE/dolphin-emu/Config" ] && dir=$STORAGE/dolphin-emu
            put "$HERE/dolphin/Dolphin.ini" "$dir/Config/Dolphin.ini" || status=1
            put "$HERE/dolphin/GFX.ini" "$dir/Config/GFX.ini" || status=1
            put "$HERE/dolphin/GCPadNew.ini" "$dir/Config/GCPadNew.ini" with_pad || status=1 ;;
        flycast)
            echo "Flycast:"
            stop com.flycast.emulator
            put "$HERE/flycast/emu.cfg" "$DATA/com.flycast.emulator/files/emu.cfg" || status=1 ;;
        azahar)
            echo "Azahar:"
            stop org.azahar_emu.azahar
            dir=${HYPNOS_AZAHAR_DIR:-}
            if [ -z "$dir" ]; then
                for c in "$STORAGE"/*/config/config.ini "$STORAGE"/*/*/config/config.ini "$DATA"/org.azahar_emu.azahar/files/config/config.ini; do
                    [ -f "$c" ] || continue
                    d=${c%/config/config.ini}
                    [ -d "$d/sdmc" ] || [ -d "$d/nand" ] || continue
                    dir=$d; break
                done
            fi
            if [ -z "$dir" ]; then
                echo "  Azahar's user folder not found: start Azahar once and pick it, or set HYPNOS_AZAHAR_DIR" >&2
                status=1
            else
                put "$HERE/azahar/config.ini" "$dir/config/config.ini" || status=1
            fi ;;
        *) echo "unknown emulator: $n (retroarch ppsspp dolphin flycast azahar)" >&2; status=2 ;;
    esac
done
exit $status
