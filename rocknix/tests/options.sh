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
printf '#!/bin/sh\necho "runemu $*" >> "%s/log"\n' "$T" > "$T/bin/runemu.sh"; chmod +x "$T/bin/runemu.sh"
for s in rocknix-options; do ln -s "$L/$s" "$T/lib/$s"; done
printf '#!/bin/sh\n:\n' > "$T/lib/backlight"; cp "$T/lib/backlight" "$T/lib/handheld"; chmod +x "$T/lib/backlight" "$T/lib/handheld"
printf 'ra_user=player1\nra_password=secret\n' > "$T/accounts.conf"
printf 'video_driver = "gl"\nnetwork_cmd_bind_address = ""\nnetwork_cmd_bind_address = "0.0.0.0"\n' > "$T/retroarch.cfg"
env BANANA_LIBEXEC="$T/lib" BANANA_RUNEMU="$T/bin/runemu.sh" BANANA_RUN="$T/run" BANANA_DATA="$T" BANANA_RA_CONF="$T/retroarch.cfg" \
    sh "$L/run-rocknix" gba "/roms/gba/Other.gba" --core=mgba --emulator=retroarch --controllers=""
grep -qF 'runemu /roms/gba/Other.gba -Pgba --core=gpsp --emulator=retroarch --controllers=' "$T/log" || bad "run-rocknix: $(cat "$T/log")"
# NET-04: RetroArch's command port (UDP 55355) bound to this handheld only, not every interface; the rest of its config kept
[ "$(grep -c '^ *network_cmd_bind_address' "$T/retroarch.cfg")" = 1 ] && grep -qx 'network_cmd_bind_address = "127.0.0.1"' "$T/retroarch.cfg" ||
    bad "NET-04: RetroArch's command port isn't bound to 127.0.0.1: $(grep network_cmd "$T/retroarch.cfg" | tr '\n' ' ')"
grep -qx 'video_driver = "gl"' "$T/retroarch.cfg" || bad "NET-04: another RetroArch setting was lost"
grep -qx 'global.retroachievements.username=player1' "$T/system.cfg" && grep -qx 'global.retroachievements=1' "$T/system.cfg" ||
    bad "the RetroAchievements account not given to ROCKNIX"
# the menu's own emulators (emulators-extra.conf, the Thor's sideload: BananaDS for the DS): listed after ROCKNIX's,
# and "default" takes the system's default from the run line's; a choice for the system or the game still wins; without
# the list, the run line's emulator as before
# the Thor's shipped list against the Thor's real DS and 3DS systems (owner 2026-11-30: our own emulators only): the DS
# offers BananaDS alone, the 3DS AzaharPlus alone; a game with no choice starts ours (before: the first not hidden in
# ROCKNIX's order, DraStic), and one set to ROCKNIX's DraStic or Azahar starts ours too
SHIP=$HERE/sideload/emulators-extra.conf
THOR=$HERE/tests/es_systems-thor-ds-3ds.cfg
emus() { ROCKNIX_ES_SYSTEMS="$THOR" ROCKNIX_ES_EXTRA="$SHIP" "$O" rows "$1" "$2" | grep '^emulator' | cut -f6- | tr '\t' '\n' | grep '/' | sort | tr '\n' ' '; }
[ "$(emus nds e.nds)" = "bananads/bananads-sa " ] || bad "the Thor's DS offers more than BananaDS: $(emus nds e.nds)"
[ "$(emus 3ds e.3ds)" = "azaharplus/azaharplus-sa " ] || bad "the Thor's 3DS offers more than AzaharPlus: $(emus 3ds e.3ds)"
th() { ROCKNIX_ES_SYSTEMS="$THOR" ROCKNIX_ES_EXTRA="$SHIP" "$O" "$@"; }
[ "$(th resolve nds e.nds melonds melonds-sa)" = "bananads bananads-sa" ] || bad "a DS game with no choice: $(th resolve nds e.nds melonds melonds-sa)"
[ "$(th resolve 3ds e.3ds azahar azahar-sa)" = "azaharplus azaharplus-sa" ] || bad "a 3DS game with no choice: $(th resolve 3ds e.3ds azahar azahar-sa)"
th set nds "f.nds" emulator "drastic/drastic-sa"
[ "$(th resolve nds f.nds melonds melonds-sa)" = "bananads bananads-sa" ] || bad "a DS game set to DraStic: $(th resolve nds f.nds melonds melonds-sa)"
th set 3ds "f.3ds" emulator "azahar/azahar-sa"
[ "$(th resolve 3ds f.3ds azahar azahar-sa)" = "azaharplus azaharplus-sa" ] || bad "a 3DS game set to Azahar: $(th resolve 3ds f.3ds azahar azahar-sa)"
th set nds - emulator "retroarch/desmume"
[ "$(th resolve nds g.nds melonds melonds-sa)" = "bananads bananads-sa" ] || bad "the DS system set to DeSmuME: $(th resolve nds g.nds melonds melonds-sa)"
th set nds - emulator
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
want_az="emulator internal_resolution screen_layout secondary_display_layout enable_secondary_display swap_screens small_screen_position large_screen_proportion screen_gap aspect_ratio prepare_shaders_before_start "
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
