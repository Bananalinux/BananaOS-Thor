#!/bin/sh
# usr/libexec/banana/rocknix-options against sample es_systems.cfg / es_features.cfg: a game's and a system's rows (the
# emulator first, then the options its emulator and core have), choices kept where EmulationStation keeps them in
# ROCKNIX's settings, and run-rocknix starting the game with the chosen emulator and core.
HERE=$(cd "$(dirname "$0")/.." && pwd)
L=$HERE/../system/rootfs/usr/libexec/banana
O=$L/rocknix-options
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL rocknix options: $*"; fail=1; }
export ROCKNIX_SETTINGS="$T/system.cfg" ROCKNIX_LOCK="$T/lock" ROCKNIX_ES_SYSTEMS="$HERE/tests/es_systems.cfg" \
    ROCKNIX_ES_FEATURES="$HERE/tests/es_features.cfg" ROCKNIX_SHADERS="$T/shaders"
mkdir -p "$T/shaders/crt"; : > "$T/shaders/crt/crt-easy.glslp"
printf 'global.rewind=0\nnds.screen_layout=1\n' > "$T/system.cfg"
keys() { "$O" rows "$@" | cut -f1 | tr '\n' ' '; }
# the GBA's default (RetroArch's mgba): the shared options, its own ones
[ "$(keys gba Zelda.gba)" = "emulator ratio integerscale smooth shaderset bezel runahead rewind autosave retroachievements " ] || bad "gba rows: $(keys gba Zelda.gba)"
"$O" rows gba - | grep -q "	crt / crt-easy	crt/crt-easy.glslp" || bad "no shader from the folder"
# the DS's: the standalone melonDS's own option, and what the system says over the game
[ "$(keys nds a.nds)" = "emulator retroachievements screen_layout " ] || bad "nds rows: $(keys nds a.nds)"
"$O" rows nds a.nds | grep -q "^screen_layout	Screen layout	[^	]*		As the system's (Top emphasis)	Even	0" || bad "the system's screen layout not shown"
# a choice for the system and for one game
"$O" set gba - emulator retroarch/gpsp
"$O" set gba "Zelda.gba" ratio 16/9
grep -qx 'gba.emulator=retroarch' "$T/system.cfg" && grep -qx 'gba.core=gpsp' "$T/system.cfg" || bad "the system's emulator not kept"
grep -qxF 'gba["Zelda.gba"].ratio=16/9' "$T/system.cfg" || bad "the game's ratio not kept"
[ "$(keys gba Zelda.gba)" = "emulator ratio integerscale smooth shaderset bezel runahead rewind " ] || bad "gpsp's rows: $(keys gba Zelda.gba)"
[ "$("$O" resolve gba Zelda.gba retroarch mgba)" = "retroarch gpsp" ] || bad "resolve: the system's"
"$O" set gba "Zelda.gba" emulator retroarch/mgba
[ "$("$O" resolve gba Zelda.gba retroarch mgba)" = "retroarch mgba" ] || bad "resolve: the game's"
[ "$("$O" resolve gba Other.gba retroarch mgba)" = "retroarch gpsp" ] || bad "resolve: another game"
"$O" set gba "Zelda.gba" ratio
grep -qF 'Zelda.gba"].ratio' "$T/system.cfg" && bad "an emptied choice stayed"
grep -qx 'global.rewind=0' "$T/system.cfg" || bad "another setting was lost"
"$O" set 'gba;x' - ratio 4/3 2>/dev/null && bad "a bad system name was taken"
# the menu's "dos" shelf is ROCKNIX's "pc" (es-systems-to-banana.py): its choices kept as pc's
"$O" set dos - emulator retroarch/dosbox_core
grep -qx 'pc.emulator=retroarch' "$T/system.cfg" && grep -qx 'pc.core=dosbox_core' "$T/system.cfg" || bad "dos isn't kept as ROCKNIX's pc"
[ "$("$O" resolve dos Doom.exe retroarch dosbox_pure)" = "retroarch dosbox_core" ] || bad "dos resolve: $("$O" resolve dos Doom.exe retroarch dosbox_pure)"
"$O" rows dos - | cut -f1 | grep -qx emulator || bad "no rows for dos"
# run-rocknix: the game's emulator and core in place of the run line's default
mkdir -p "$T/bin" "$T/run" "$T/lib"
printf '#!/bin/sh\necho "runemu $*" >> "%s/log"\ncat "%s/run/game-emu" >> "%s/log" 2>/dev/null\n' "$T" "$T" "$T" > "$T/bin/runemu.sh"; chmod +x "$T/bin/runemu.sh"
for s in rocknix-options; do ln -s "$L/$s" "$T/lib/$s"; done
printf '#!/bin/sh\n:\n' > "$T/lib/backlight"; cp "$T/lib/backlight" "$T/lib/handheld"; chmod +x "$T/lib/backlight" "$T/lib/handheld"
printf 'ra_user=player1\nra_password=secret\n' > "$T/accounts.conf"
env BANANA_LIBEXEC="$T/lib" BANANA_RUNEMU="$T/bin/runemu.sh" BANANA_RUN="$T/run" BANANA_DATA="$T" \
    sh "$L/run-rocknix" gba "/roms/gba/Other.gba" --core=mgba --emulator=retroarch --controllers=""
grep -qF 'runemu /roms/gba/Other.gba -Pgba --core=gpsp --emulator=retroarch --controllers=' "$T/log" || bad "run-rocknix: $(cat "$T/log")"
# (the Game menu's game-ctl: what runs, while it runs - the resolved core, not the run line's - and gone after)
for l in emu=retroarch core=gpsp system=gba rom=/roms/gba/Other.gba states=/storage/roms/savestates/gba; do
    grep -qx "$l" "$T/log" || bad "run-rocknix's game-emu: no $l: $(cat "$T/log")"
done
[ -e "$T/run/game-emu" ] && bad "run-rocknix left game-emu after the game"
# (and when the menu ends the game: SIGTERM to the launcher and its emulator, the Game menu's Quit)
printf '#!/bin/sh\necho $$ > "%s/emu.pid"\nsleep 20 &\nwait\n' "$T" > "$T/bin/runemu-long.sh"; chmod +x "$T/bin/runemu-long.sh"
rm -f "$T/emu.pid"
env BANANA_LIBEXEC="$T/lib" BANANA_RUNEMU="$T/bin/runemu-long.sh" BANANA_RUN="$T/run" BANANA_DATA="$T" \
    sh "$L/run-rocknix" gba "/roms/gba/Other.gba" --core=mgba --emulator=retroarch --controllers="" & RR=$!
i=0; while [ ! -s "$T/emu.pid" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
[ -e "$T/run/game-emu" ] || bad "no game-emu while the game runs"
kill -TERM $RR "$(cat "$T/emu.pid")" 2>/dev/null
i=0; while kill -0 $RR 2>/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
[ -e "$T/run/game-emu" ] && bad "run-rocknix ended by SIGTERM left game-emu"
grep -qx 'global.retroachievements.username=player1' "$T/system.cfg" && grep -qx 'global.retroachievements=1' "$T/system.cfg" ||
    bad "the RetroAchievements account not given to ROCKNIX"
# the menu's own emulators (emulators-extra.conf, the Thor's sideload: BananaDS for the DS): listed after ROCKNIX's,
# and "default" takes the system's default from the run line's; a choice for the system or the game still wins; without
# the list, the run line's emulator as before
printf '# test\nnds bananads bananads-sa default\ngba bogus "bad name\n' > "$T/extra.conf"
NDS_DEF=$(sed -n '/<name>nds</,/<\/system>/p' "$HERE/tests/es_systems.cfg" | sed -n 's/.*<emulator name="\([^"]*\)".*/\1/p' | head -1)
NDS_CORE=$(sed -n '/<name>nds</,/<\/system>/p' "$HERE/tests/es_systems.cfg" | sed -n 's/.*<core[^>]*>\([^<]*\)<.*/\1/p' | head -1)
[ "$(ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" resolve nds b.nds "$NDS_DEF" "$NDS_CORE")" = "bananads bananads-sa" ] ||
    bad "the extra default: $(ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" resolve nds b.nds "$NDS_DEF" "$NDS_CORE")"
ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" rows nds b.nds | grep '^emulator' | grep -q 'bananads/bananads-sa' || bad "BananaDS not offered in the DS's emulators"
ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" set nds "b.nds" emulator "$NDS_DEF/$NDS_CORE"
[ "$(ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" resolve nds b.nds "$NDS_DEF" "$NDS_CORE")" = "$NDS_DEF $NDS_CORE" ] || bad "the game's choice lost to the extra default"
[ "$(ROCKNIX_ES_EXTRA="$T/none.conf" "$O" resolve nds c.nds "$NDS_DEF" "$NDS_CORE")" = "$NDS_DEF $NDS_CORE" ] || bad "without the list: not the run line's"
# "hide" (the Thor's standalone melonDS, which wedged its top panel): not offered, and a game set to it gets the default
printf 'nds bananads bananads-sa\nnds melonds melonds-sa hide\n' > "$T/hide.conf"
ROCKNIX_ES_EXTRA="$T/hide.conf" "$O" rows nds d.nds | grep '^emulator' | grep -q 'melonds/melonds-sa' && bad "a hidden emulator is offered"
ROCKNIX_ES_EXTRA="$T/hide.conf" "$O" rows nds d.nds | grep '^emulator' | grep -q 'bananads/bananads-sa' || bad "hiding one took BananaDS out too"
ROCKNIX_ES_EXTRA="$T/hide.conf" "$O" set nds "d.nds" emulator "melonds/melonds-sa"
[ "$(ROCKNIX_ES_EXTRA="$T/hide.conf" "$O" resolve nds d.nds bananads bananads-sa)" = "bananads bananads-sa" ] ||
    bad "a game set to a hidden emulator still starts it: $(ROCKNIX_ES_EXTRA="$T/hide.conf" "$O" resolve nds d.nds bananads bananads-sa)"
ROCKNIX_ES_EXTRA="$T/extra.conf" "$O" rows gba - | grep '^emulator' | grep -q bogus && bad "a bad extra line was taken"
# the menu's own options for its own emulators (sideload/es_features-extra.cfg beside ROCKNIX's es_features.cfg):
# AzaharPlus' screen layout rows, Azahar Android's names and order, kept in system.cfg as any ROCKNIX option
printf 'nds azaharplus azaharplus-sa default\n' > "$T/az.conf"
AZX="$HERE/sideload/es_features-extra.cfg"
azk() { ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$1" "$O" rows nds "$2" | cut -f1 | tr '\n' ' '; }
want_az="emulator internal_resolution screen_layout secondary_display_layout enable_secondary_display swap_screens small_screen_position large_screen_proportion screen_gap aspect_ratio "
[ "$(azk "$AZX" e.nds)" = "$want_az" ] || bad "AzaharPlus rows: $(azk "$AZX" e.nds)"
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" rows nds e.nds | grep -q "^internal_resolution	Internal resolution	.*	Native (400x240)	1	" || bad "the resolution row's label or choices"
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" set nds - screen_layout hybrid
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" set nds e.nds internal_resolution 3
grep -qx 'nds.screen_layout=hybrid' "$T/system.cfg" && grep -qxF 'nds["e.nds"].internal_resolution=3' "$T/system.cfg" || bad "AzaharPlus choices not kept"
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" rows nds e.nds | grep -q "^screen_layout	[^	]*	[^	]*		As the system's (Hybrid Screens)	" || bad "the system's layout not shown on the game"
# a feature's own help and default (es_features-extra.cfg's help= and default=): the row says what it is and what "" gives
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" rows nds - | grep -q "^internal_resolution	Internal resolution	[^	]*3DS[^	]*		Default (Native (400x240))	" || bad "the resolution row's help or default"
ROCKNIX_ES_EXTRA="$T/az.conf" ROCKNIX_ES_FEATURES_EXTRA="$AZX" "$O" rows nds g.nds | grep -q "^secondary_display_layout	[^	]*	[^	]*bottom screen[^	]*		As the system's (Opposite Screen)	" || bad "the second display row's help or the game's inherit"
[ "$(azk "$T/no-such.cfg" f.nds)" = "emulator " ] || bad "without the extra file: $(azk "$T/no-such.cfg" f.nds)"
[ $fail = 0 ] && echo "rocknix options: all passed"
exit $fail
