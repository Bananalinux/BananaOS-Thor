#!/bin/sh
# usr/libexec/banana/run-moonlight against a stand-in run-wayland (moonlight itself is never run here): no PC known,
# a notice and no stream; a PC known, moonlight-embedded's SDL platform streaming the tile's app (the desktop by default)
# from that address, its keys in the card's folder; the Thor's systems list has the tile, and the tile's file is there.
HERE=$(cd "$(dirname "$0")/.." && pwd)
R=$HERE/rootfs
X=$R/usr/libexec/banana/run-moonlight
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL moonlight: $*"; fail=1; }
mkdir -p "$T/lib" "$T/run"
printf '#!/bin/sh\necho "run-wayland $*" >> "%s/log"\necho "XDG_CACHE_DIR=$XDG_CACHE_DIR" >> "%s/log"\n' "$T" "$T" > "$T/lib/run-wayland"
cp "$R/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/lib/"*
ml() { env BANANA_LIBEXEC="$T/lib" BANANA_MOONLIGHT="$T/ml" BANANA_RUN="$T/run" sh "$X" "$@"; }
APP=$R/usr/share/banana/apps/moonlight/Moonlight.app
[ -f "$APP" ] || bad "no Moonlight.app in the apps folder"
: > "$T/log"; ml "$APP" 2>/dev/null && bad "no PC known, and it said yes"
[ -s "$T/log" ] && bad "a stream started with no PC: $(cat "$T/log")"
grep -qx "title=Moonlight: no PC yet" "$T/run/notices/"*.n 2>/dev/null || bad "no notice about the missing PC"
echo "192.168.1.5" > "$T/ml/host"; : > "$T/log"
ml "$APP"
grep -qx "run-wayland -- moonlight stream -platform sdl -app Desktop 192.168.1.5" "$T/log" || bad "the stream: $(tr '\n' '|' < "$T/log")"
grep -qx "XDG_CACHE_DIR=$T/ml" "$T/log" || bad "its keys aren't in the card's folder: $(tr '\n' '|' < "$T/log")"
printf 'app = Steam Big Picture\n' > "$T/steam.app"; : > "$T/log"
ml "$T/steam.app"
grep -q -- "-app Steam Big Picture 192.168.1.5$" "$T/log" || bad "the tile's app: $(head -n 1 "$T/log")"
S=$HERE/../buildroot/board/thor/systems.conf
sed -n '/^\[moonlight\]/,/^$/p' "$S" | grep -qx 'run = /usr/libexec/banana/run-moonlight %ROM%' || bad "the Thor's systems list has no Moonlight tile"
sed -n '/^\[moonlight\]/,/^$/p' "$S" | grep -qx 'folder = /usr/share/banana/apps/moonlight' || bad "the tile's folder"
[ $fail = 0 ] && echo "moonlight: all checks passed"
exit $fail
