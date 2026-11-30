#!/bin/sh
# usr/libexec/banana/game-ctl against a stand-in RetroArch (tests/fake/retroarch-netcmd.py: its slot and files as
# RetroArch 1.22.2 keeps them): the slot walked to before each save whatever it was (and the file moved when
# savestate_auto_index put it elsewhere), loads by number with the game kept in Undo first, the auto slot, delete, quit
# without saving putting the old auto state back, and an emulator it has no way into (caps empty, verbs refused 3).
# Synthetic files only.
HERE=$(cd "$(dirname "$0")/.." && pwd)
G=$HERE/../system/rootfs/usr/libexec/banana/game-ctl
FAKE=$HERE/tests/fake/retroarch-netcmd.py
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill $SRV 2>/dev/null; rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL game-ctl: $*"; fail=1; }
mkdir -p "$T/states/gba" "$T/run"
export BANANA_RUN="$T/run" BANANA_GAME_EMU="$T/run/game-emu" GAME_CTL_GAP_MS=0 GAME_CTL_WAIT_MS=3000
B="$T/states/gba/Peel Quest"
printf 'emu=retroarch\ncore=mgba\nsystem=gba\nrom=/roms/gba/Peel Quest.gba\nstates=%s/states/gba\n' "$T" > "$T/run/game-emu"
gc() { python3 -I "$G" "$@"; }
# start <slot> <auto_index>: a fresh stand-in, its port for game-ctl
start() {
    [ -n "$SRV" ] && kill $SRV 2>/dev/null
    rm -f "$T/port"; : > "$T/log"
    python3 -I "$FAKE" "$T/port" "$T/log" "$B" "$1" "$2" & SRV=$!
    i=0; while [ ! -s "$T/port" ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i + 1)); done
    BANANA_RA_PORT=$(cat "$T/port"); export BANANA_RA_PORT
}

# caps: RetroArch's
[ "$(gc caps)" = "save load undo auto delete reset emu-menu quit-save quit-nosave" ] || bad "caps: $(gc caps)"

# 1. a save to slot 3 from slot 5 (RetroArch left wherever): the slot walked down to -1 and up to 3; its picture beside
start 5 0
gc save 3 || bad "save 3 failed"
[ "$(cat "$B.state3" 2>/dev/null)" = "state 1" ] && [ -f "$B.state3.png" ] || bad "save 3: $(ls "$T/states/gba")"
[ -e "$B.state5" ] && bad "save 3 wrote slot 5"
grep -q '^SAVE_STATE (slot 3)' "$T/log" || bad "saved in the wrong slot: $(tail -3 "$T/log")"
# a slot from 0 too (RetroArch's own start)
start 0 0
gc save 1 && [ -f "$B.state1" ] || bad "save 1 from slot 0"
# undo is 9, cheats 8, auto -1
gc save undo && [ -f "$B.state9" ] || bad "save undo"
gc save cheats && [ -f "$B.state8" ] || bad "save cheats"
gc save auto && [ -f "$B.state.auto" ] && [ -f "$B.state.auto.png" ] || bad "save auto"

# 2. load: the game kept in Undo first, then RetroArch's LOAD_STATE_SLOT; auto is -1
start 0 0
before=$(cat "$B.state9")
gc load 3 || bad "load 3 failed"
grep -q '^LOAD_STATE_SLOT 3' "$T/log" && grep -q '^loaded state 1' "$T/log" || bad "load 3: $(cat "$T/log")"
[ "$(cat "$B.state9")" != "$before" ] || bad "load didn't keep the game in Undo first"
grep -n 'SAVE_STATE\|LOAD_STATE_SLOT' "$T/log" | head -1 | grep -q SAVE_STATE || bad "Undo saved after the load"
: > "$T/log"
gc load undo || bad "load undo"
grep -q '^SAVE_STATE' "$T/log" && bad "loading Undo overwrote Undo first"
gc load auto && grep -q '^LOAD_STATE_SLOT -1' "$T/log" || bad "load auto: $(cat "$T/log")"
gc load 6 2>/dev/null && bad "an empty slot loaded"

# 3. savestate_auto_index on: RetroArch writes a new index; game-ctl moves it to the slot
start 0 1
gc save 2 2>/dev/null || bad "save 2 (auto index) failed"
[ -f "$B.state2" ] && [ -f "$B.state2.png" ] || bad "auto index: the file not moved to slot 2: $(ls "$T/states/gba")"
[ -e "$B.state10" ] && bad "auto index: the new index left behind"

# 4. states: the slots there are, in order; delete takes the state and its picture
gc states | cut -f1 | tr '\n' ' ' | grep -qx 'auto 1 2 3 undo cheats ' || bad "states: $(gc states | cut -f1 | tr '\n' ' ')"
gc states | head -1 | cut -f3 | grep -qx "$B.state.auto" || bad "states' file: $(gc states | head -1)"
gc menu | head -1 | grep -qx 'caps save load undo auto delete reset emu-menu quit-save quit-nosave' && [ "$(gc menu | sed 1d)" = "$(gc states)" ] || bad "menu: $(gc menu | tr '\n' ';')"
gc delete 2 && [ ! -e "$B.state2" ] && [ ! -e "$B.state2.png" ] || bad "delete 2"

# 5. quit without saving: the auto state there was is back after the game; none there: the new one taken away
start 0 0
printf 'old spot\n' > "$B.state.auto"
gc quit-prepare nosave || bad "quit-prepare nosave"
printf 'quit spot\n' > "$B.state.auto"	# (RetroArch's own autosave as it closes)
gc quit-finish
[ "$(cat "$B.state.auto")" = "old spot" ] || bad "nosave: the old spot not back: $(cat "$B.state.auto")"
rm -f "$B.state.auto" "$B.state.auto.png"
gc quit-prepare nosave
printf 'quit spot\n' > "$B.state.auto"
gc quit-finish
[ -e "$B.state.auto" ] && bad "nosave with no spot before: the new one kept"
# quit and save: the spot written now
gc quit-prepare save && [ -f "$B.state.auto" ] || bad "quit-prepare save wrote no spot"
gc quit-finish
[ -f "$B.state.auto" ] || bad "quit-finish after save took the spot away"

# 6. other emulators: nothing but Quit; no game: nothing
printf 'emu=ppsspp\ncore=ppsspp-sa\nsystem=psp\nrom=/roms/psp/x.iso\n' > "$T/run/game-emu"
[ -z "$(gc caps)" ] || bad "an unknown emulator's caps: $(gc caps)"
gc save 1 2>/dev/null; [ $? = 3 ] || bad "an unknown emulator's save not refused with 3"
rm -f "$T/run/game-emu"
[ -z "$(gc caps)" ] || bad "caps with no game"
gc save 1 2>/dev/null; [ $? = 4 ] || bad "save with no game not 4"
gc save 7 2>/dev/null; [ $? = 4 ] || bad "a bad slot with no game"
printf 'emu=retroarch\nrom=/roms/gba/Peel Quest.gba\nstates=%s/states/gba\n' "$T" > "$T/run/game-emu"
gc save 7 2>/dev/null; [ $? = 2 ] || bad "slot 7 not refused as usage"
# RetroArch not listening: a failure, not a hang
BANANA_RA_PORT=9 GAME_CTL_WAIT_MS=300 gc save 1 2>/dev/null && bad "a save with no RetroArch said done"

# 7. AzaharPlus: its control FIFO (patch 0010): the title id and folder asked once and kept, save into <tid>.<NN>.cst,
# load with Undo (9) first, reset, delete; not listening: a failure, not a hang
AZ=$T/azp; mkdir -p "$AZ/states"
python3 -I "$HERE/tests/fake/azaharplus-ctl.py" "$AZ/ctl" "$AZ/states" 0004000000055D00 "$AZ/log" & AZP=$!
i=0; while [ ! -p "$AZ/ctl" ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i + 1)); done
printf 'emu=azaharplus\ncore=azaharplus-sa\nsystem=3ds\nrom=/roms/3ds/Peel Quest.3ds\nstates=/storage/roms/savestates/3ds\n' > "$T/run/game-emu"
export BANANA_AZP_CTL="$AZ/ctl"
[ "$(gc caps)" = "save load undo delete reset" ] || bad "AzaharPlus caps: $(gc caps)"
gc save 2 && [ "$(cat "$AZ/states/0004000000055D00.02.cst")" = "state 1" ] || bad "AzaharPlus save 2: $(cat "$AZ/log" | tr '\n' ';')"
gc load 2 || bad "AzaharPlus load 2"
grep -q '^loaded state 1' "$AZ/log" && [ -f "$AZ/states/0004000000055D00.09.cst" ] || bad "AzaharPlus load / Undo: $(tr '\n' ';' < "$AZ/log")"
[ "$(grep -c '^info' "$AZ/log")" = 1 ] || bad "AzaharPlus asked info more than once: $(grep -c '^info' "$AZ/log")"
gc states | cut -f1 | tr '\n' ' ' | grep -qx '2 undo ' || bad "AzaharPlus states: $(gc states | cut -f1 | tr '\n' ' ')"
gc reset && grep -qx reset "$AZ/log" || bad "AzaharPlus reset"
gc delete 2 && [ ! -e "$AZ/states/0004000000055D00.02.cst" ] || bad "AzaharPlus delete 2"
gc quit-prepare save 2>/dev/null; [ $? = 3 ] || bad "AzaharPlus quit-prepare save not refused (no spot to keep)"
kill $AZP 2>/dev/null; wait $AZP 2>/dev/null || true
rm -f "$T/run/game-ctl-azp.info"
GAME_CTL_WAIT_MS=300 gc save 1 2>/dev/null && bad "AzaharPlus not listening: a save said done"
unset BANANA_AZP_CTL

# 8. DraStic: its hotkeys (drastic.cfg's keys) pressed by game-pilot; one slot, <states>/<rom>_0.dss; the save waited for
mkdir -p "$T/nds" "$T/drastic"
printf 'controls_a[CONTROL_INDEX_SAVE_STATE] = 107\ncontrols_a[CONTROL_INDEX_LOAD_STATE] = 108\n' > "$T/drastic/drastic.cfg"
printf 'emu=drastic\ncore=drastic-sa\nsystem=nds\nrom=/roms/nds/Peel Quest.nds\nstates=%s/nds\n' "$T" > "$T/run/game-emu"
# (the stand-in pilot: the key logged, and 'k' - this cfg's save key - writes the state as DraStic would)
cat > "$T/pilot" <<SH
#!/bin/sh
echo "\$*" >> "$T/keys"
[ "\$1" = k ] && echo state > "$T/nds/Peel Quest_0.dss"
exit 0
SH
chmod +x "$T/pilot"
export BANANA_GAME_PILOT="$T/pilot" BANANA_DRASTIC_CFG="$T/drastic/drastic.cfg"
[ "$(gc caps)" = "save load one-slot delete" ] || bad "DraStic caps: $(gc caps)"
gc save 1 && [ -f "$T/nds/Peel Quest_0.dss" ] && grep -qx k "$T/keys" || bad "DraStic save: $(cat "$T/keys" 2>/dev/null)"
gc load 1 && grep -qx l "$T/keys" || bad "DraStic load"
gc states | cut -f1,3 | grep -qx "1	$T/nds/Peel Quest_0.dss" || bad "DraStic states: $(gc states)"
gc save 2 2>/dev/null; [ $? = 2 ] || bad "DraStic slot 2 not refused"
rm -f "$T/nds/Peel Quest_0.dss"
printf '#!/bin/sh\nexit 0\n' > "$T/pilot"
GAME_CTL_WAIT_MS=300 gc save 1 2>/dev/null && bad "DraStic: a save with no state written said done"
unset BANANA_GAME_PILOT BANANA_DRASTIC_CFG

[ $fail = 0 ] && echo "game-ctl: all passed"
exit $fail
