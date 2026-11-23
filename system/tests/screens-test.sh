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
hook() { BANANA_BOARD=${HB:-thor} BANANA_DATA=$T/data BANANA_RUN=$T/run BANANA_LIBEXEC=$T/lib BANANA_SYSTEMS=$T/systems.conf $SH "$H" "$@"; }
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
# one system's own choice (the quick menu's Bottom screen tile) over the global one; the game's system kept for the
# tile while it plays; resumed decides again after the tile changed it
conf "bottom_in_games = auto" "retroarch_panel = off" "bottom_in_games.gba = on"
hook start gba /roms/gba/a.gba; check "$(calls)" "" "bottom_in_games.gba = on: lit"
check "$(cat "$T/run/screens-game" 2>/dev/null)" gba "the game's system kept"
conf "bottom_in_games = auto" "retroarch_panel = off" "bottom_in_games.gba = off"
hook held gba /roms/gba/a.gba; check "$(calls)" "" "held, lit already: nothing"
hook resumed gba /roms/gba/a.gba; check "$(calls)" "off 1," "the tile set Off: dark as the game goes on"
conf "bottom_in_games = auto" "retroarch_panel = off" "bottom_in_games.gba = on"
hook resumed gba /roms/gba/a.gba; check "$(calls)" "on 1," "then On: lit again"
hook end gba /roms/gba/a.gba; check "$(calls)" "" "end: nothing to put back"
check "$([ -e "$T/run/screens-game" ] && echo kept || echo gone)" gone "the game's system gone at the end"
conf "bottom_in_games.nds = off"
hook start nds /roms/nds/a.nds; check "$(calls)" "off 1," "bottom_in_games.nds = off: the DS dark"
calls >/dev/null; hook end nds /roms/nds/a.nds; calls >/dev/null
# Screens in the menu, Top only: the bottom one stays dark after a game (on ROCKNIX too, after run-rocknix lit it)
conf "screens = top"
hook start nds /roms/nds/a.nds; hook end nds /roms/nds/a.nds; check "$(calls)" "off 1," "top only: dark again at the end"
BANANA_ROCKNIX=1 hook end gba /roms/gba/a.gba; check "$(calls)" "off 1," "top only on ROCKNIX: dark again at the end"
# the RG DS: nothing at all (its launchers' own way)
conf "bottom_in_games = off"
HB=rgds hook start gba /roms/gba/a.gba; check "$(calls)" "" "an RG DS: left alone"
# Screens in the menu, Bottom only: the top screen lit for the game and dark again at its end (on ROCKNIX too)
conf "screens = bottom" "bottom_in_games = on"
hook start gba /roms/gba/a.gba; check "$(calls)" "on 0," "bottom only: the top lit for the game"
hook end gba /roms/gba/a.gba; check "$(calls)" "off 0," "bottom only: the top dark again after it"
BANANA_ROCKNIX=1 hook start gba /roms/gba/a.gba; check "$(calls)" "on 0," "bottom only on ROCKNIX: the top lit for the game"
BANANA_ROCKNIX=1 hook end gba /roms/gba/a.gba; check "$(calls)" "off 0," "...and dark after it"
echo "screens-test: $passed passed, $failed failed"
[ $failed = 0 ]
