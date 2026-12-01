#!/bin/sh
# "Compile shaders before start" on the game page and the system's page (rocknix-options rows, from shader-prep caps):
# one row with one label wherever there's a real way to do it - Steam, AzaharPlus, Dolphin (ROCKNIX's own key and
# default, which its start script reads) - and none where the emulator does it by itself or there's nothing to do
# (PPSSPP, Vita3K, RetroArch); a choice kept where the start scripts read it; rocknix-options get gives the value a
# game starts with (its own, else its system's).
HERE=$(cd "$(dirname "$0")/.." && pwd)
O=$HERE/../system/rootfs/usr/libexec/banana/rocknix-options
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL shader options: $*"; fail=1; }
cat > "$T/es_systems.cfg" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<systemList>
  <system><name>steam</name><path>/storage/roms/steam</path><extension>.desktop</extension>
    <emulators><emulator name="steam"><cores><core default="true">steam</core></cores></emulator></emulators></system>
  <system><name>gamecube</name><path>/storage/roms/gamecube</path><extension>.iso</extension>
    <emulators><emulator name="dolphin"><cores><core default="true">dolphin-sa</core></cores></emulator>
      <emulator name="retroarch"><cores><core>dolphin</core></cores></emulator></emulators></system>
  <system><name>psp</name><path>/storage/roms/psp</path><extension>.iso</extension>
    <emulators><emulator name="ppsspp"><cores><core default="true">ppsspp-sa</core></cores></emulator></emulators></system>
  <system><name>psvita</name><path>/storage/roms/psvita</path><extension>.psvita</extension>
    <emulators><emulator name="vita3k"><cores><core default="true">vita3k-sa</core></cores></emulator></emulators></system>
</systemList>
XML
printf '<features/>\n' > "$T/es_features.cfg"
export ROCKNIX_SETTINGS="$T/system.cfg" ROCKNIX_LOCK="$T/lock" ROCKNIX_ES_SYSTEMS="$T/es_systems.cfg" \
    ROCKNIX_ES_FEATURES="$T/es_features.cfg" ROCKNIX_ES_EXTRA="$T/none" ROCKNIX_ES_FEATURES_EXTRA="$T/none" \
    ROCKNIX_SHADERS="$T/shaders"
: > "$T/system.cfg"
row() { "$O" rows "$1" "$2" | grep "	Compile shaders before start	"; }
# Steam: off by default, its help says what it does there
r=$(row steam "Peel Quest.desktop")
[ "$(echo "$r" | cut -f1,4,5,6,7,8,9)" = "prepare_shaders_before_start		As the system's (Off)	Off	off	On	on" ] || bad "Steam's game row: $r"
echo "$r" | cut -f3 | grep -q "Steam records the shaders" || bad "Steam's row help: $(echo "$r" | cut -f3)"
[ "$(row steam - | cut -f5)" = "Default (Off)" ] || bad "Steam's system row: $(row steam -)"
# Dolphin: ROCKNIX's shader_precompile, true/false, on by default (its GFX.ini for this handheld)
r=$(row gamecube "Zelda.iso")
[ "$(echo "$r" | cut -f1,5,6,7,8,9)" = "shader_precompile	As the system's (On)	Off	false	On	true" ] || bad "Dolphin's game row: $r"
"$O" set gamecube Zelda.iso shader_precompile false
grep -qxF 'gamecube["Zelda.iso"].shader_precompile=false' "$T/system.cfg" || bad "Dolphin's choice not kept as its start script reads it: $(cat "$T/system.cfg")"
[ "$(row gamecube Zelda.iso | cut -f4)" = false ] || bad "the game's choice not shown"
# the game set to RetroArch's Dolphin core: no row (the core has no such step here)
"$O" set gamecube Other.iso emulator retroarch/dolphin
[ -z "$(row gamecube Other.iso)" ] || bad "a row for RetroArch's Dolphin core"
# none where the emulator does it itself
[ -z "$(row psp G.iso)" ] || bad "a row for PPSSPP"
[ -z "$(row psvita G.psvita)" ] || bad "a row for Vita3K"
# without shader-prep: no row, the others still there
[ -z "$(BANANA_SHADER_PREP="$T/none" "$O" rows steam X.desktop | grep 'Compile shaders')" ] || bad "a row with no shader-prep"
[ "$(BANANA_SHADER_PREP="$T/none" "$O" rows steam X.desktop | cut -f1)" = emulator ] || bad "the rows went with shader-prep"
# get: the game's own, else the system's, else nothing
"$O" set steam - prepare_shaders_before_start on
[ "$("$O" get steam "Peel Quest.desktop" prepare_shaders_before_start)" = on ] || bad "get: the system's value"
"$O" set steam "Peel Quest.desktop" prepare_shaders_before_start off
[ "$("$O" get steam "Peel Quest.desktop" prepare_shaders_before_start)" = off ] || bad "get: the game's own value"
[ "$("$O" get steam - prepare_shaders_before_start)" = on ] || bad "get: the system's, asked for the system"
[ -z "$("$O" get psp G.iso prepare_shaders_before_start)" ] || bad "get: a value from nowhere"
[ "$(row steam "Peel Quest.desktop" | cut -f5)" = "As the system's (On)" ] || bad "the system's On not shown on the game: $(row steam "Peel Quest.desktop")"
[ $fail = 0 ] && echo "shader options: all passed"
exit $fail
