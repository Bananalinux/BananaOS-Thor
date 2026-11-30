#!/bin/sh
# usr/libexec/banana/banana-cheats on made-up files: the list from the emulator's own file, the user's, or the database
# (matched by name), each emulator's format written back with only the changed line different, RetroArch's live
# changes against a stand-in RetroArch (fake-retroarch.py: its poll, edge and wrap rules, with slow frames), the
# signals to BananaDS and AzaharPlus only when they handle them, the session's one safety state, and prepare.
HERE=$(cd "$(dirname "$0")/.." && pwd)
C=$HERE/../system/rootfs/usr/libexec/banana/banana-cheats
T=$(mktemp -d)
PIDS=
cleanup() { for p in $PIDS $(cat "$T/stand-ins" 2>/dev/null); do kill "$p" 2>/dev/null; done; rm -rf "$T"; }
trap cleanup EXIT
fail=0
bad() { echo "FAIL rocknix cheats: $*"; fail=1; }
eq() { [ "$1" = "$2" ] || bad "$3: got '$1', want '$2'"; }
PORT=$((20000 + $$ % 20000))
export BANANA_CHEAT_DB="$T/db" BANANA_RA_INFO="$T/info" BANANA_RA_CFG="$T/retroarch.cfg" BANANA_RA_PORT=$PORT \
    BANANA_RUN="$T/run" BANANA_ROMS="$T/roms" BANANADS_DATA="$T/bananads" BANANA_DRASTIC_DIR="$T/drastic" \
    BANANA_AZP_USER="$T/azp" BANANA_AZAHAR_DIR="$T/azahar" BANANA_AZP_BUILTIN="$T/builtin.json" \
    BANANA_GAME_CTL="$T/bin/game-ctl" BANANA_SETTINGS_CONF="$T/settings.conf" ROCKNIX_SETTINGS="$T/system.cfg" \
    ROCKNIX_LOCK="$T/lock" ROCKNIX_ES_SYSTEMS="$HERE/tests/es_systems.cfg" ROCKNIX_ES_FEATURES="$HERE/tests/es_features.cfg" \
    ROCKNIX_ES_EXTRA="$T/extra.conf" BANANA_CHEATS_ANY_PROCESS=1
GBADB="$T/db/Nintendo - Game Boy Advance"; NDSDB="$T/db/Nintendo - Nintendo DS"
mkdir -p "$GBADB" "$NDSDB" "$T/info" "$T/run" "$T/roms/gba" "$T/roms/nds" "$T/roms/3ds" "$T/roms/cheats/gba" "$T/bin"
: > "$T/extra.conf"; : > "$T/system.cfg"
printf 'corename = "mGBA"\ncheats = "true"\n' > "$T/info/mgba_libretro.info"
printf 'corename = "gpSP"\ncheats = "false"\n' > "$T/info/gpsp_libretro.info"
printf 'corename = "VBA-M"\n' > "$T/info/vbam_libretro.info"
printf 'menu_driver = "ozone"\napply_cheats_after_load = "false"\n' > "$T/retroarch.cfg"
# the database's file for the game: 2 headings, 5 codes (index 0 and 3 headings), and the Europe one beside it
cat > "$GBADB/Peel Quest (USA).cht" <<'EOF'
cheats = 7

cheat0_desc = "Needed first"

cheat1_desc = "Master Code"
cheat1_code = "D8BAE4D9+4864DCE5"
cheat1_enable = false

cheat2_desc = "Max Money"
cheat2_code = "320375D4+0000"
cheat2_enable = false

cheat3_desc = "Battles"

cheat4_desc = "No Random Battle"
cheat4_code = "00000000+18059EB6"
cheat4_enable = false

cheat5_desc = "Skip Trainers"
cheat5_code = "73005E00+09CD"
cheat5_enable = false

cheat6_desc = "Walk Through Walls"
cheat6_code = "83005E00+0C19"
cheat6_enable = false
EOF
printf 'cheats = 1\n\ncheat0_desc = "Europe Only"\ncheat0_code = "11111111+2222"\ncheat0_enable = false\n' > "$GBADB/Peel Quest (Europe).cht"
GBA="$T/roms/gba/Peel Quest (USA, Europe) (Rev 1).gba"; : > "$GBA"
OWN="$T/db/mGBA/Peel Quest (USA, Europe) (Rev 1).cht"

# 1. the database's list, matched by title (USA first), headings as sections
rows=$("$C" list gba "$GBA" retroarch mgba)
printf '%s\n' "$rows" | grep -qxF "#source	$GBADB/Peel Quest (USA).cht" || bad "the USA file not picked: $(printf '%s' "$rows" | grep '^#source')"
printf '%s\n' "$rows" | grep -qxF '#mode	live' || bad "mGBA not live"
printf '%s\n' "$rows" | grep -qxF '#emulator	RetroArch (mGBA)' || bad "the label"
eq "$(printf '%s\n' "$rows" | grep -v '^#' | tr '\t' '|' | tr '\n' ';')" \
    "1|Needed first|Master Code|0;2|Needed first|Max Money|0;4|Battles|No Random Battle|0;5|Battles|Skip Trainers|0;6|Battles|Walk Through Walls|0;" "the rows"
eq "$("$C" caps gba "$GBA" retroarch mgba)" "live 5 0" "caps"

# 2. a change with the game not running: the game's own copy made, only its line changed
eq "$("$C" set gba "$GBA" 4 1 retroarch mgba)" "kept" "set, not running"
[ -f "$OWN" ] || bad "no game-specific file $OWN"
d=$(diff "$GBADB/Peel Quest (USA).cht" "$OWN" | grep '^[<>]' | tr '\n' ';')
eq "$d" "< cheat4_enable = false;> cheat4_enable = true;" "the copy's difference"
eq "$("$C" caps gba "$GBA" retroarch mgba)" "live 5 1" "caps after"
printf '%s\n' "$("$C" list gba "$GBA" retroarch mgba)" | grep -qxF "#source	$OWN" || bad "the game's own file not the source now"
"$C" set gba "$GBA" 4 0 retroarch mgba >/dev/null
cmp -s "$GBADB/Peel Quest (USA).cht" "$OWN" || bad "off again isn't the file as it was"
eq "$("$C" set gba "$GBA" 3 1 retroarch mgba)" "failed no such cheat" "a heading isn't a cheat"

# 3. a core that can't (gpsp's .info says so): none, with mGBA offered; a core whose .info doesn't say: tried
"$C" list gba "$GBA" retroarch gpsp > "$T/l"
grep -qxF '#mode	none' "$T/l" || bad "gpsp not none"
grep -q '^#offer	retroarch/mgba	RetroArch (mGBA)$' "$T/l" || bad "no offer of mGBA: $(grep '^#' "$T/l" | tr '\n' ';')"
eq "$("$C" caps gba "$GBA" retroarch gpsp)" "none 0 0" "gpsp caps"
eq "$("$C" caps gba "$GBA" retroarch vbam)" "live 5 0" "no flag: tried"
# with no emulator named: the system's default (es_systems.cfg: mgba), and the one the game was given
eq "$("$C" caps gba "$GBA")" "live 5 0" "the default emulator"
ROCKNIX_ES_EXTRA="$T/extra.conf" "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" set gba "$(basename "$GBA")" emulator retroarch/gpsp
eq "$("$C" caps gba "$GBA")" "none 0 0" "the game's own emulator"
: > "$T/system.cfg"
# the user's own file wins over the database
printf 'cheats = 1\ncheat0_desc = "Mine"\ncheat0_code = "AAAAAAAA+BBBB"\ncheat0_enable = false\n' > "$T/roms/cheats/gba/Peel Quest.cht"
: > "$T/roms/gba/Peel Quest.gba"
eq "$("$C" list gba "$T/roms/gba/Peel Quest.gba" retroarch mgba | grep -v '^#' | cut -f3)" "Mine" "the user's file"
rm -f "$T/roms/cheats/gba/Peel Quest.cht" "$T/roms/gba/Peel Quest.gba"
# hardcore noted
echo 'global.retroachievements.hardcore=1' > "$T/system.cfg"
"$C" list gba "$GBA" retroarch mgba | grep -qxF '#hardcore	1' || bad "hardcore not noted"
: > "$T/system.cfg"

# 4. prepare: RetroArch told to apply cheats at load, the session new, the copy made where none was
rm -f "$OWN"
"$C" prepare gba "$GBA" retroarch mgba
cmp -s "$GBADB/Peel Quest (USA).cht" "$OWN" || bad "prepare made no copy"
grep -qxF 'apply_cheats_after_load = "true"' "$T/retroarch.cfg" || bad "apply_cheats_after_load not set"
[ "$(grep -c apply_cheats_after_load "$T/retroarch.cfg")" = 1 ] || bad "apply_cheats_after_load twice"
grep -qx 'menu_driver = "ozone"' "$T/retroarch.cfg" || bad "the rest of retroarch.cfg lost"
grep -qx 'loaded=7' "$T/run/cheats-state" && grep -qx 'ptr=0' "$T/run/cheats-state" || bad "the session: $(tr '\n' ' ' < "$T/run/cheats-state")"

# 5. live: the game running in RetroArch (the stand-in, a slow frame every 3rd), changes forward, back, round the
# end; each lands where the file says; the safety state once, before the first "on"
printf '#!/bin/sh\necho "$*" >> %s/gamectl\n' "$T" > "$T/bin/game-ctl"; chmod +x "$T/bin/game-ctl"
printf 'emu=retroarch\ncore=mgba\nsystem=gba\nrom=%s\n' "$GBA" > "$T/run/game-emu"
python3 -I "$HERE/tests/fake-retroarch.py" $PORT "$OWN" "$T/ra" 0.016 3 0.12 & PIDS="$PIDS $!"
i=0; while [ ! -f "$T/ra" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
for step in "5 1" "1 1" "6 1" "5 0" "2 1" "6 0"; do
    set -- $step
    r=$("$C" set gba "$GBA" "$1" "$2")
    [ "$r" = live ] || bad "live set $step: $r"
done
want_on=$(grep -o 'cheat[0-9]*_enable = true' "$OWN" | sed 's/cheat\([0-9]*\).*/\1/' | sort -n | tr '\n' ',' | sed 's/,$//')
eq "$want_on" "1,2" "the file's cheats on"
eq "$(sed -n 's/^on=//p' "$T/ra")" "$want_on" "RetroArch's cheats on (the stand-in)"
eq "$(sed -n 's/^ptr=//p' "$T/ra")" "$(sed -n 's/^ptr=//p' "$T/run/cheats-state")" "RetroArch's index = the kept one"
eq "$(cat "$T/gamectl" 2>/dev/null | tr '\n' ';')" "save cheats;" "one safety state"
r=$("$C" alloff gba "$GBA"); eq "$r" live "all off"
eq "$(sed -n 's/^on=//p' "$T/ra")" "" "RetroArch's cheats after all off"
# (the check above discriminates: presses sent 40 ms apart without the replies, as a sender that only waits would,
# leave the stand-in's index somewhere else after its slow frames)
python3 -I - "$PORT" <<'PY'
import socket, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
for _ in range(14):
    s.sendto(b'CHEAT_INDEX_PLUS', ('127.0.0.1', int(sys.argv[1])))
    time.sleep(0.04)
time.sleep(0.4)
PY
before=$(sed -n 's/^ptr=//p' "$T/run/cheats-state")
[ "$(sed -n 's/^ptr=//p' "$T/ra")" != "$before" ] || bad "the naive sender didn't lose presses: the stand-in isn't strict enough"
# a game restarted: the session new (the safety state again)
"$C" prepare gba "$GBA" retroarch mgba
: > "$T/gamectl"
kill $PIDS 2>/dev/null; PIDS=
python3 -I "$HERE/tests/fake-retroarch.py" $PORT "$OWN" "$T/ra" 0.016 0 0 & PIDS="$PIDS $!"
i=0; while [ ! -s "$T/ra" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done; sleep 0.2
eq "$("$C" set gba "$GBA" 4 1)" live "live after a restart"
eq "$(sed -n 's/^on=//p' "$T/ra")" "4" "RetroArch after a restart"
eq "$(cat "$T/gamectl" | tr '\n' ';')" "save cheats;" "a new session's safety state"
# a safety state that fails: nothing changed
printf '#!/bin/sh\nexit 1\n' > "$T/bin/game-ctl"
"$C" prepare gba "$GBA" retroarch mgba
eq "$("$C" set gba "$GBA" 5 1)" "failed safety state" "a failed safety state stops the change"
grep -q 'cheat5_enable = false' "$OWN" || bad "changed though the safety state failed"
kill $PIDS 2>/dev/null; PIDS=
# RetroArch not answering (no stand-in on the port): the change kept for the next start ("restart"), and no more
# presses this session (its index isn't known any more)
printf '#!/bin/sh\nexit 0\n' > "$T/bin/game-ctl"
"$C" prepare gba "$GBA" retroarch mgba
eq "$("$C" set gba "$GBA" 5 1)" restart "RetroArch silent: restart"
grep -qx 'loaded=0' "$T/run/cheats-state" || bad "the session's index not dropped after a silent RetroArch"
eq "$("$C" set gba "$GBA" 5 0)" restart "and no walk after it"

rm -f "$T/run/game-emu"

# 6. BananaDS: the database's DS codes named as BananaDS names them, its .mch written as it writes it, line by line after
cat > "$NDSDB/Peel Quest DS (USA).cht" <<'EOF'
cheats = 4

cheat0_desc = "Miscellaneous Codes"

cheat1_desc = "Enable Running Shoes"
cheat1_code = "94000130+FFFB0000+62101D2C+00000000"
cheat1_enable = false

cheat2_desc = "Odd words"
cheat2_code = "12345678"
cheat2_enable = false

cheat3_desc = "Max Money"
cheat3_code = "021C4E84 000F423F"
cheat3_enable = false
EOF
NDS="$T/roms/nds/Peel Quest DS (USA).nds"; : > "$NDS"
eq "$("$C" list nds "$NDS" bananads bananads-sa | grep -v '^#' | tr '\t' '|' | tr '\n' ';')" \
    "0|Miscellaneous Codes|Miscellaneous Codes: Enable Running Shoes|0;1|Odd words|Odd words: Max Money|0;" "BananaDS rows (an odd code is a heading, as BananaDS reads it)"
eq "$("$C" set nds "$NDS" 1 1 bananads bananads-sa)" kept "BananaDS set"
eq "$(cat "$T/bananads/cheats/Peel Quest DS (USA).mch")" "CAT Cheats
CODE 0 Miscellaneous Codes: Enable Running Shoes
94000130 FFFB0000
62101D2C 00000000
CODE 1 Odd words: Max Money
021C4E84 000F423F" "the .mch"
"$C" set nds "$NDS" 0 1 bananads bananads-sa >/dev/null
eq "$("$C" caps nds "$NDS" bananads bananads-sa)" "live 2 2" "BananaDS caps"
# running: a BananaDS that handles SIGUSR2 is sent it; one that doesn't (an older build) is left alone
printf 'emu=bananads\ncore=bananads-sa\nsystem=nds\nrom=%s\n' "$NDS" > "$T/run/game-emu"
: > "$T/bin/game-ctl.log"; printf '#!/bin/sh\nexit 3\n' > "$T/bin/game-ctl"
mkdir -p "$T/emu"
printf '#!/bin/sh\ntrap "echo usr2 >> %s/usr2" USR2\nwhile :; do sleep 0.05; done\n' "$T" > "$T/emu/bananads"; chmod +x "$T/emu/bananads"
"$T/emu/bananads" & BP=$!; PIDS="$PIDS $BP"; sleep 0.3
eq "$("$C" set nds "$NDS" 0 0)" live "BananaDS live"
i=0; while [ ! -s "$T/usr2" ] && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done
[ -s "$T/usr2" ] || bad "BananaDS not signalled"
kill $BP; wait $BP 2>/dev/null
printf '#!/bin/sh\nwhile :; do sleep 0.05; done\n' > "$T/emu/bananads"
"$T/emu/bananads" & BP=$!; PIDS="$PIDS $BP"; sleep 0.3
eq "$("$C" set nds "$NDS" 0 1)" restart "an old BananaDS: restart"
kill -0 $BP 2>/dev/null || bad "an old BananaDS was signalled (and ended)"
kill $BP; wait $BP 2>/dev/null
rm -f "$T/run/game-emu"

# 7. DraStic: its own .cht from the database, [Name]+ for on; "restart" while it runs
eq "$("$C" set nds "$NDS" 1 1 drastic drastic-sa)" kept "DraStic set"
eq "$(cat "$T/drastic/cheats/Peel Quest DS (USA).cht")" "[Miscellaneous Codes: Enable Running Shoes]
94000130 fffb0000
62101d2c 00000000

[Odd words: Max Money]+
021c4e84 000f423f" "DraStic's .cht"
printf 'emu=drastic\ncore=drastic-sa\nsystem=nds\nrom=%s\n' "$NDS" > "$T/run/game-emu"
eq "$("$C" set nds "$NDS" 1 0)" restart "DraStic running: restart"
eq "$("$C" caps nds "$NDS")" "restart 2 0" "DraStic caps"
# (game-emu left behind by a launcher ended by force, no DraStic running: not running, the change only kept)
eq "$(BANANA_CHEATS_ANY_PROCESS= "$C" set nds "$NDS" 1 1)" kept "a stale game-emu"
"$C" set nds "$NDS" 1 0 >/dev/null
rm -f "$T/run/game-emu"

# 8. AzaharPlus: the title ID from the ROM, the user's roms/cheats file, the built-in list after it in a fixed order
python3 -I - "$T/roms/3ds/Peel Quest 3D.3ds" "$T/roms/3ds/Peel.cxi" "$T/roms/3ds/Peel.cia" <<'PY'
import struct, sys
def ncch(tid):
    h = bytearray(0x200); h[0x100:0x104] = b'NCCH'; struct.pack_into('<Q', h, 0x118, tid); return bytes(h)
ncsd = bytearray(0x4000); ncsd[0x100:0x104] = b'NCSD'; struct.pack_into('<I', ncsd, 0x120, 0x20)
open(sys.argv[1], 'wb').write(bytes(ncsd) + ncch(0x000400000011C500))
open(sys.argv[2], 'wb').write(ncch(0x0004000000055D00))
hdr = bytearray(0x2020); struct.pack_into('<IxxxxIIII', hdr, 0, 0x2020, 0xA00, 0x350, 0xB34, 0)
al = lambda x: (x + 63) & ~63
cia = bytes(hdr) + b'\0' * (al(0x2020) - 0x2020 + al(0xA00) + al(0x350) + al(0xB34)) + ncch(0x00040000001B5000)
open(sys.argv[3], 'wb').write(cia)
PY
GAME3="$T/roms/3ds/Peel Quest 3D.3ds"
cat > "$T/builtin.json" <<'EOF'
{"000400000011C500": [["No outlines (v.1.0)", ["00379EB4 00000000", "00379EB8 00000000"], []], ["Infinite Money", ["D3000000 08000000", "1006F198 0000270F"], ["Shops only"]]]}
EOF
eq "$("$C" list 3ds "$GAME3" azaharplus azaharplus-sa | grep -v '^#' | tr '\t' '|' | tr '\n' ';')" \
    "0|Built in|No outlines (v.1.0)|0;1|Built in|Infinite Money|0;" "the built-in list"
"$C" list 3ds "$T/roms/3ds/Peel.cxi" azaharplus azaharplus-sa | grep -qxF "#file	$T/azp/cheats/0004000000055D00.txt" || bad "NCCH title ID"
"$C" list 3ds "$T/roms/3ds/Peel.cia" azaharplus azaharplus-sa | grep -qxF "#file	$T/azp/cheats/00040000001B5000.txt" || bad "CIA title ID"
# the user's file (the owner's place for them: roms/cheats/<title ID>.txt) with a code of its own and a built-in one on
printf '[My Code]\n*a note\n0011C500 00000001\n[No outlines (v.1.0)]\n*azaharplus_built_in\n*citra_enabled\n00379EB4 00000000\n00379EB8 00000000\n' \
    > "$T/roms/cheats/000400000011C500.txt"
eq "$("$C" list 3ds "$GAME3" azaharplus azaharplus-sa | grep -v '^#' | tr '\t' '|' | tr '\n' ';')" \
    "0||My Code|0;1|Built in|No outlines (v.1.0)|1;2|Built in|Infinite Money|0;" "the user's file and the built-in list"
"$C" prepare 3ds "$GAME3" azaharplus azaharplus-sa
cmp -s "$T/roms/cheats/000400000011C500.txt" "$T/azp/cheats/000400000011C500.txt" || bad "prepare didn't copy the user's file"
eq "$("$C" set 3ds "$GAME3" 2 1 azaharplus azaharplus-sa)" kept "AzaharPlus set"
eq "$("$C" list 3ds "$GAME3" azaharplus azaharplus-sa | grep -v '^#' | tr '\t' '|' | tr '\n' ';')" \
    "0||My Code|0;1|Built in|No outlines (v.1.0)|1;2|Built in|Infinite Money|1;" "the order kept after a change"
eq "$(cat "$T/azp/cheats/000400000011C500.txt")" "[My Code]
*a note
0011C500 00000001
[No outlines (v.1.0)]
*azaharplus_built_in
*citra_enabled
00379EB4 00000000
00379EB8 00000000
[Infinite Money]
*azaharplus_built_in
*citra_enabled
*Shops only
D3000000 08000000
1006F198 0000270F" "AzaharPlus' file as it writes it"
"$C" set 3ds "$GAME3" 1 0 azaharplus azaharplus-sa >/dev/null
grep -q 'No outlines' "$T/azp/cheats/000400000011C500.txt" && bad "a built-in cheat off is still in the file (AzaharPlus keeps only those on)"
# running: SIGUSR2 to the AzaharPlus in the pid file when it handles it; ROCKNIX's Azahar: restart
printf 'emu=azaharplus\ncore=azaharplus-sa\nsystem=3ds\nrom=%s\n' "$GAME3" > "$T/run/game-emu"
printf '#!/bin/sh\ntrap "echo usr2 >> %s/azusr2" USR2\nwhile :; do sleep 0.05; done\n' "$T" > "$T/emu/azahar"; chmod +x "$T/emu/azahar"
"$T/emu/azahar" & AP=$!; PIDS="$PIDS $AP"; echo $AP > "$T/run/azaharplus.pid"; sleep 0.3
eq "$("$C" set 3ds "$GAME3" 0 1)" live "AzaharPlus live"
i=0; while [ ! -s "$T/azusr2" ] && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done
[ -s "$T/azusr2" ] || bad "AzaharPlus not signalled"
kill $AP; wait $AP 2>/dev/null
printf 'emu=azahar\ncore=azahar-sa\nsystem=3ds\nrom=%s\n' "$GAME3" > "$T/run/game-emu"
eq "$("$C" caps 3ds "$GAME3")" "restart 2 1" "ROCKNIX's Azahar: the user's file, no built-in list"
rm -f "$T/run/game-emu"
# a ROM with no title ID: none
: > "$T/roms/3ds/Empty.3ds"
eq "$("$C" caps 3ds "$T/roms/3ds/Empty.3ds" azaharplus azaharplus-sa)" "none 0 0" "no title ID"
# an emulator with no backend
eq "$("$C" caps psp "$T/roms/x.iso" ppsspp ppsspp-sa)" "none 0 0" "PPSSPP (second round)"

# 9. run-rocknix: game-emu while the game runs (the resolved emulator), prepare before runemu.sh, game-emu gone after
mkdir -p "$T/lib" "$T/data"
ln -s "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" "$T/lib/rocknix-options"
ln -s "$C" "$T/lib/banana-cheats"
printf '#!/bin/sh\ncat "%s/run/game-emu" > "%s/during"; cat "%s/run/cheats-state" >> "%s/during"\n' "$T" "$T" "$T" "$T" > "$T/bin/runemu.sh"
chmod +x "$T/bin/runemu.sh"
rm -f "$T/run/cheats-state" "$OWN"
env BANANA_LIBEXEC="$T/lib" BANANA_RUNEMU="$T/bin/runemu.sh" BANANA_DATA="$T/data" ROCKNIX_SETTINGS="$T/system.cfg" \
    sh "$HERE/../system/rootfs/usr/libexec/banana/run-rocknix" gba "$GBA" --core=mgba --emulator=retroarch --controllers=""
eq "$(head -n 5 "$T/during" | tr '\n' ';')" "emu=retroarch;core=mgba;system=gba;rom=$GBA;states=/storage/roms/savestates/gba;" "game-emu during the game"
grep -qx 'loaded=7' "$T/during" || bad "prepare didn't run before the game: $(tr '\n' ' ' < "$T/during")"
[ -f "$OWN" ] || bad "run-rocknix: no game-specific copy"
[ ! -e "$T/run/game-emu" ] || bad "game-emu left after the game"

# 9b. DraStic's "Restart game for me": the state key, the game ended (TERM to its group), started again through the
# launch file, the load key; the user's own state in that slot put back. A stand-in DraStic (saves a state on 's'
# = 31) and a stand-in menu (starts it again when the launch file appears, game-emu as run-rocknix writes it)
ST="$T/states"; mkdir -p "$ST"; printf 'mine' > "$ST/Peel Quest DS (USA)_0.dss"
mkdir -p "$T/emu"
cat > "$T/emu/drastic" <<SH
#!/bin/sh
trap 'rm -f "$T/run/game-emu"; exit 0' TERM
printf 'emu=drastic\ncore=drastic-sa\nsystem=nds\nrom=%s\n' "$NDS" > "$T/run/game-emu"
while :; do
    if grep -qx 31 "$T/keys" 2>/dev/null && [ ! -f "$T/saved" ]; then printf 'game' > "$ST/Peel Quest DS (USA)_0.dss"; touch "$T/saved"; fi
    sleep 0.1
done
SH
cat > "$T/bin/fake-menu" <<SH
#!/bin/sh
while :; do
    if [ -f "$T/run/launch" ]; then echo "launch \$(cat "$T/run/launch")" >> "$T/menu.log"; rm -f "$T/run/launch"; "$T/emu/drastic" & echo \$! >> "$T/stand-ins"; fi
    sleep 0.1
done
SH
chmod +x "$T/emu/drastic" "$T/bin/fake-menu"
rm -f "$T/keys" "$T/saved"
# (no game.pid: the Thor's menu may not have one for the game; DraStic's own process is found by its name)
rm -f "$T/run/game.pid"; "$T/emu/drastic" & PIDS="$PIDS $!"
"$T/bin/fake-menu" & MP=$!; PIDS="$PIDS $MP"
sleep 0.3
r=$(BANANA_KEYS_LOG="$T/keys" BANANA_DRASTIC_STATES="$ST" BANANA_RESTART_SETTLE=0.5 "$C" restart nds "$NDS")
eq "$r" restarted "DraStic restart"
eq "$(tr '\n' ' ' < "$T/keys")" "31 38 " "the keys: save, then load"
eq "$(cat "$T/menu.log")" "launch $NDS" "started again through the launch file"
eq "$(cat "$ST/Peel Quest DS (USA)_0.dss")" mine "the user's own state put back"
kill $MP $(cat "$T/stand-ins" 2>/dev/null) 2>/dev/null; rm -f "$T/run/game-emu"
eq "$("$C" restart nds "$NDS")" "failed not running" "restart with no game"

# 10. the AzaharPlus pieces for the coordinator's kit (rocknix/azaharplus-cheats): the build.sh change applies to the kit
# as it is here, and its cheats-builtin.py takes the list out of a made-up gateway_cheat.cpp (a C string, escapes in it)
K="$T/kit"; mkdir -p "$K/rocknix/azaharplus" "$T/azsrc/src/core/cheats"
cp "$HERE/azaharplus/build.sh" "$K/rocknix/azaharplus/"
(cd "$K" && patch -s -p1 < "$HERE/azaharplus-cheats/bundle-cheats-builtin.diff") || bad "bundle-cheats-builtin.diff doesn't apply"
grep -q 'cheats-builtin.py" "$SRC" "$BUNDLE/share/cheats-builtin.json"' "$K/rocknix/azaharplus/build.sh" || bad "build.sh: no cheats-builtin step"
printf '%s\n' 'static nlohmann::json cheats_json = nlohmann::json::parse("{\"000400000011C500\": [[\"No \\\"outlines\\\"\", [\"00379EB4 00000000\"], []]], "' \
    '    "\"0004000000055D00\": [[\"Money\", [\"1006F198 0000270F\"], [\"Shops\"]]]}");' > "$T/azsrc/src/core/cheats/gateway_cheat.cpp"
python3 -I "$K/rocknix/azaharplus/cheats-builtin.py" "$T/azsrc" "$T/cb.json" >/dev/null || bad "cheats-builtin.py failed"
eq "$(python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d["000400000011C500"][0][0], d["0004000000055D00"][0][2][0])' "$T/cb.json")" \
    'No "outlines" Shops' "the built-in list taken out"
grep -q '^Subject: \[PATCH 8/8\] qt: SIGUSR2' "$HERE"/azaharplus-cheats/0008-*.patch || bad "no patch 0008"

[ $fail = 0 ] && echo "rocknix cheats: ok"
exit $fail
