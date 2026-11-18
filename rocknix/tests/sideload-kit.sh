#!/bin/sh
# The sideload's kit parts beside the menu: bananads-install.sh (BananaDS into /storage/bananads) on a made-up
# destination: the first install brings the kit's bananads.conf; a second keeps the owner's conf, saves and states,
# keeps the replaced binary as bananads.prev; a kit without the binary is refused. And tools/rocknix-sideload.sh's
# stage puts BananaDS (when its aarch64 build is there), the boot animation's unit and banana-libcheck in kit/.
HERE=$(cd "$(dirname "$0")/.." && pwd)
I=$HERE/sideload/bananads/bananads-install.sh
fail=0
f() { echo "FAIL sideload-kit: $*"; fail=1; }
command -v dash >/dev/null && { dash -n "$I" || f "bananads-install.sh isn't POSIX sh"; }
T=$(mktemp -d)
K=$T/kit; D=$T/storage/bananads
mkdir -p "$K/shaders" "$K/rnds/fonts" "$K/rnds/sounds"
printf '#!/bin/sh\necho v1\n' > "$K/bananads"; chmod 755 "$K/bananads"
for x in bananads.sh bananads-session.sh vtswitch.py bananads.conf; do cp "$HERE/sideload/bananads/$x" "$K/"; done
echo 'void main(){}' > "$K/shaders/ds-crisp.frag"; echo font > "$K/rnds/fonts/a.ttf"; echo wav > "$K/rnds/sounds/select.wav"
sh "$I" "$K" "$D" >/dev/null || f "first install failed"
cmp -s "$K/bananads.conf" "$D/bananads.conf" || f "the first install has no bananads.conf"
[ -x "$D/bananads" ] && [ -x "$D/bananads.sh" ] && [ -f "$D/shaders/ds-crisp.frag" ] && [ -f "$D/rnds/sounds/select.wav" ] || f "files missing after the first install"
[ -e "$D/bananads.prev" ] && f "a bananads.prev with nothing replaced"
# the owner's settings and play
echo 'render.scale = 2' > "$D/bananads.conf"; echo save > "$D/saves/game.sav"; echo st > "$D/states/game.st1"
printf '#!/bin/sh\necho v2\n' > "$K/bananads"
sh "$I" "$K" "$D" >/dev/null || f "second install failed"
[ "$(cat "$D/bananads.conf")" = 'render.scale = 2' ] || f "the owner's bananads.conf was replaced"
[ -f "$D/saves/game.sav" ] && [ -f "$D/states/game.st1" ] || f "saves or states lost"
[ "$("$D/bananads")" = v2 ] && [ "$("$D/bananads.prev")" = v1 ] || f "the new binary isn't in place, or the old one isn't kept as bananads.prev"
rm "$K/bananads"
sh "$I" "$K" "$D" >/dev/null 2>&1 && f "a kit without bananads was installed"
# stage: BananaDS and the boot animation's unit in kit/ (a stand-in aarch64 file: any ELF the file tool calls aarch64)
S=$T/stage
if command -v file >/dev/null && [ -f "${BANANADS_BIN:-$HOME/Projects/thor-rocknix/bananads/build-wide/bananads}" ] && \
   ls "$HERE/../ui/banana-ui" >/dev/null 2>&1 && file "$HERE/../ui/banana-ui" | grep -q 'ARM aarch64'; then
    bash "$HERE/../tools/rocknix-sideload.sh" stage "$S" >/dev/null 2>&1 || f "stage failed"
    [ -x "$S/kit/bananads/bananads" ] && [ -f "$S/kit/bananads/bananads-install.sh" ] && [ -n "$(ls "$S/kit/bananads/shaders")" ] || f "stage: no BananaDS in kit/"
    [ -f "$S/kit/banana-bootsplash.service" ] || f "stage: no banana-bootsplash.service in kit/"
    [ -x "$S/kit/banana-libcheck" ] || f "stage: no banana-libcheck in kit/"
fi
# install puts the boot guard where banana-root.service runs it
grep -q 'install -m 0755 $B/new/kit/banana-libcheck $B/bin/banana-libcheck' "$HERE/../tools/rocknix-sideload.sh" ||
    f "install doesn't put banana-libcheck in /storage/.banana/bin (banana-root.service's ExecStartPre)"
# no function in the installer is named after a program it runs (an install() hid /usr/bin/install: endless staging)
for fn in $(sed -n 's/^\([a-z_][a-z_0-9]*\)() {.*/\1/p' "$HERE/../tools/rocknix-sideload.sh"); do
    command -v "$fn" >/dev/null 2>&1 && f "tools/rocknix-sideload.sh defines $fn(), which hides the $fn program"
done
rm -rf "$T"
[ $fail = 0 ] && echo "sideload-kit: all passed"
exit $fail
