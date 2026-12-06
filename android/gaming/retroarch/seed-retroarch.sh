#!/system/bin/sh
# Puts BananaOS's RetroArch settings (retroarch-banana.cfg beside this script, /product/etc/banana/retroarch/) where
# RetroArch reads them when a frontend starts a game: the CONFIGFILE that Cocoon and launch.conf pass,
# /storage/emulated/0/Android/data/com.retroarch.aarch64/files/retroarch.cfg.
#
# Run it from a PC once RetroArch is installed (adb's shell may write another app's Android/data; no app can, not
# even a system one, since Android 11):
#   adb shell sh /product/etc/banana/retroarch/seed-retroarch.sh          only if RetroArch has no settings yet
#   adb shell sh /product/etc/banana/retroarch/seed-retroarch.sh --merge  add our keys to existing settings
#                                                                         (keys already there are kept)
# RetroArch must not be running (it writes its settings back when it quits): the script stops it first.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${BANANA_RA_SRC:-$HERE/retroarch-banana.cfg}
DIR=${BANANA_RA_DIR:-/storage/emulated/0/Android/data/com.retroarch.aarch64/files}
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
cp "$CFG" "$CFG.before-banana"
added=0
while IFS= read -r line; do
    case $line in ''|'#'*) continue ;; esac
    key=${line%% *}
    if ! grep -q "^$key *=" "$CFG"; then
        printf '%s\n' "$line" >>"$CFG"
        added=$((added + 1))
    fi
done <"$SRC"
echo "RetroArch settings merged: $added key(s) added to $CFG (the old file: $CFG.before-banana)"
