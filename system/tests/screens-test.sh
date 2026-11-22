#!/bin/sh
# usr/libexec/banana/game.d/20-screens against a stand-in backlight tool: the bottom screen dark for a one-screen
# system's game (auto), lit for the DS and for a RetroArch system whose game panel is on, lit for the menu over the
# held game and dark again as it goes on, lit at the end; on and off as asked; nothing on ROCKNIX (run-rocknix's).
#   sh system/tests/screens-test.sh
cd "$(dirname "$0")/../.." || exit 1
H=$PWD/system/rootfs/usr/libexec/banana/game.d/20-screens
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
SH=sh; command -v busybox >/dev/null && SH="busybox ash"
mkdir -p "$T/lib" "$T/data" "$T/run"
printf '#!/bin/sh\necho "$*" >> "%s/calls"\n' "$T" > "$T/lib/backlight"; chmod +x "$T/lib/backlight"
cp system/rootfs/etc/banana/systems.conf "$T/systems.conf"
hook() { BANANA_DATA=$T/data BANANA_RUN=$T/run BANANA_LIBEXEC=$T/lib BANANA_SYSTEMS=$T/systems.conf $SH "$H" "$@"; }
calls() { { tr '\n' ',' < "$T/calls"; } 2>/dev/null; rm -f "$T/calls"; }
conf() { printf '%s\n' "$@" > "$T/data/settings.conf"; }

conf "bottom_in_games = auto" "retroarch_panel = off"
hook start gba /roms/gba/a.gba; check "$(calls)" "off 1," "auto, a one-screen system with the panel off: dark"
hook held gba /roms/gba/a.gba; check "$(calls)" "on 1," "held: lit for the menu"
hook resumed gba /roms/gba/a.gba; check "$(calls)" "off 1," "resumed: dark again"
hook end gba /roms/gba/a.gba; check "$(calls)" "on 1," "end: lit"
check "$([ -e "$T/run/screens-dark" ] && echo kept || echo gone)" gone "the mark gone at the end"
hook start nds /roms/nds/a.nds; check "$(calls)" "" "auto, the DS: lit"
hook end nds /roms/nds/a.nds; check "$(calls)" "" "the DS's end: nothing to put back"
conf "bottom_in_games = auto" "retroarch_panel = panel"
hook start gba /roms/gba/a.gba; check "$(calls)" "" "auto, RetroArch's system with the game panel on: lit"
hook start psp /roms/psp/a.iso; hook end psp /roms/psp/a.iso; calls >/dev/null
conf "bottom_in_games = on"
hook start gba /roms/gba/a.gba; check "$(calls)" "" "on: lit"
conf "bottom_in_games = off"
hook start nds /roms/nds/a.nds; check "$(calls)" "off 1," "off: dark even for the DS"
hook end nds /roms/nds/a.nds; check "$(calls)" "on 1," "off: lit at the end"
printf 'POCKET_SCREENS=1\n' > "$T/pokedaisy.sh"
conf "bottom_in_games = auto" "retroarch_panel = off"
hook start ports "$T/pokedaisy.sh"; check "$(calls)" "" "a two-screen port (POCKET_SCREENS): lit"
BANANA_ROCKNIX=1 hook start gba /roms/gba/a.gba; check "$(calls)" "" "ROCKNIX: left to run-rocknix"
echo "screens-test: $passed passed, $failed failed"
[ $failed = 0 ]
