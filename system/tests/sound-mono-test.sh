#!/bin/sh
# usr/libexec/banana/sound-server mono against a stand-in wpctl: on and off set WirePlumber's
# node.features.audio.mono; without a value the card's sound_mono decides; WirePlumber refusing is an error.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/sound-server
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL sound-mono: $*"; fail=1; }
mkdir -p "$T/bin" "$T/data"
printf '#!/bin/sh\necho "wpctl $*" >> "%s/log"\n[ -f "%s/refuse" ] && exit 1\nexit 0\n' "$T" "$T" > "$T/bin/wpctl"; chmod +x "$T/bin/wpctl"
ss() { env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" PIPEWIRE_RUNTIME_DIR="$T/pw" sh "$X" "$@"; }
: > "$T/log"; ss mono on >/dev/null || bad "mono on failed"
[ "$(cat "$T/log")" = "wpctl settings node.features.audio.mono true" ] || bad "mono on: $(cat "$T/log")"
: > "$T/log"; ss mono off >/dev/null
[ "$(cat "$T/log")" = "wpctl settings node.features.audio.mono false" ] || bad "mono off: $(cat "$T/log")"
echo "sound_mono = on" > "$T/data/settings.conf"; : > "$T/log"; ss mono >/dev/null
grep -q "mono true$" "$T/log" || bad "the card's sound_mono = on not applied: $(cat "$T/log")"
touch "$T/refuse"; ss mono on 2>/dev/null && bad "WirePlumber refusing wasn't an error"
[ $fail = 0 ] && echo "sound-mono: all checks passed"
exit $fail
