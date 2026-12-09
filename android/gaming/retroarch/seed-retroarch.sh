#!/system/bin/sh
# Puts HypnOS's RetroArch settings (retroarch-hypnos.cfg beside this script, /product/etc/hypnos/retroarch/) where
# RetroArch reads them when a frontend starts a game: the CONFIGFILE that Cocoon and launch.conf pass,
# /storage/emulated/0/Android/data/com.retroarch.aarch64/files/retroarch.cfg.
#
# Run it from a PC once RetroArch is installed (adb's shell may write another app's Android/data; no app can, not
# even a system one, since Android 11):
#   adb shell sh /product/etc/hypnos/retroarch/seed-retroarch.sh          only if RetroArch has no settings yet
#   adb shell sh /product/etc/hypnos/retroarch/seed-retroarch.sh --merge  add our keys to existing settings
#                                                                         (keys already there are kept)
# RetroArch must not be running (it writes its settings back when it quits): the script stops it first.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${HYPNOS_RA_SRC:-$HERE/retroarch-hypnos.cfg}
DIR=${HYPNOS_RA_DIR:-/storage/emulated/0/Android/data/com.retroarch.aarch64/files}
CFG=$DIR/retroarch.cfg
mode=${1:-}

command -v am >/dev/null 2>&1 && am force-stop com.retroarch.aarch64 2>/dev/null || true
mkdir -p "$DIR"

if [ ! -s "$CFG" ]; then
    cp "$SRC" "$CFG"
    echo "RetroArch settings written: $CFG"
    exit 0
fi
if [ "$mode" != "--merge" ]; then
    echo "RetroArch already has settings ($CFG): left alone. --merge adds the missing keys." >&2
    exit 0
fi
# the file before HypnOS's first merge: a later merge leaves that copy as it is
[ -e "$CFG.before-hypnos" ] || cp "$CFG" "$CFG.before-hypnos" || exit 1
# a file that doesn't end in a newline: one first, or the first key added would run on from its last line
[ -z "$(tail -c 1 "$CFG")" ] || echo >>"$CFG"
added=0
while IFS= read -r line; do
    case $line in ''|'#'*) continue ;; esac
    key=${line%% *}
    if ! grep -q "^$key *=" "$CFG"; then
        printf '%s\n' "$line" >>"$CFG"
        added=$((added + 1))
    fi
done <"$SRC"
echo "RetroArch settings merged: $added key(s) added to $CFG (the old file: $CFG.before-hypnos)"
