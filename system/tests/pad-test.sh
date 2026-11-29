#!/bin/sh
# The AYN Thor's pad in games, checked against the sources that decide it, no device: RetroArch's autoconfig for the
# pad (buildroot/package/retroarch/ayn_odin2_gamepad.cfg) binds each RetroPad button to the number RetroArch's udev
# driver gives the key the kernel driver (rsinput, its keymap in the Thor's kernel patch) reports for that place, and
# the triggers to their axes; its name and ids are the device tree's; the image installs it; SDL's line for the
# standalone emulators (usr/share/banana/gamecontrollerdb.txt) numbers the same buttons the same way.
#   sh system/tests/pad-test.sh
cd "$(dirname "$0")/../.." || exit 1
CFG=buildroot/package/retroarch/ayn_odin2_gamepad.cfg
PATCH=buildroot/board/thor/linux-patches/2-linux-0031_input--Add-driver-for-RSInput-Gamepad.patch
DTS=buildroot/board/thor/dts/qcs8550-ayn-common.dtsi
DB=system/rootfs/usr/share/banana/gamecontrollerdb.txt
H=/usr/include/linux/input-event-codes.h
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
[ -f "$H" ] || { echo "pad test skipped (no $H)"; exit 0; }
# a key or axis name's value (a name defined as another name followed)
code() { v=$(awk -v n="$1" '$1 == "#define" && $2 == n { print $3; exit }' "$H"); case $v in BTN_*|KEY_*) code "$v" ;; *) echo $((v)) ;; esac; }

echo "the driver's keys as RetroArch's udev driver (and SDL) numbers them"
KEYS=$(sed -n '/^+static const unsigned int keymap\[\] = {/,/^+};/p' "$PATCH" | grep -o 'BTN_[A-Z_]*')
check "$(echo $KEYS | wc -w)" 16 "the keymap has 16 keys"
# BTN_JOYSTICK (0x120) and up first, in code order, then the codes under it (udev_joypad.c, SDL's linux joystick)
ORDER=$(for k in $KEYS; do c=$(code "$k"); if [ "$c" -ge 288 ]; then echo "0 $c $k"; else echo "1 $c $k"; fi; done | sort -k1,1n -k2,2n | awk '{ print $3 }')
idx() { echo "$ORDER" | awk -v k="$1" '$1 == k { print NR - 1; exit }'; }
bind() { sed -n "s/^$1 = \"\(.*\)\"/\1/p" "$CFG"; }
for p in "b BTN_SOUTH" "a BTN_EAST" "x BTN_NORTH" "y BTN_WEST" "l BTN_TL" "r BTN_TR" "select BTN_SELECT" "start BTN_START" \
    "l3 BTN_THUMBL" "r3 BTN_THUMBR" "up BTN_DPAD_UP" "down BTN_DPAD_DOWN" "left BTN_DPAD_LEFT" "right BTN_DPAD_RIGHT"; do
    set -- $p
    check "$(bind "input_$1_btn")" "$(idx "$2")" "RetroPad $1 on $2"
done
check "$(bind input_enable_hotkey_btn)" "$(idx BTN_MODE)" "the hotkey on the pad's Home (BTN_MODE)"
check "$(bind input_exit_emulator_btn)" "$(idx BTN_START)" "hotkey + Start quits"

echo "the axes: the driver's in code order (ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ)"
AXES=$(sed -n '/rsinput_probe\|static int rsinput/,$p' "$PATCH" | grep -o 'input_set_abs_params(drv->input, ABS_[A-Z]*' | grep -o 'ABS_[A-Z]*' | sort -u)
AORDER=$(for a in $AXES; do echo "$(code "$a") $a"; done | sort -n | awk '{ print $2 }')
aidx() { echo "$AORDER" | awk -v k="$1" '$1 == k { print NR - 1; exit }'; }
check "$(echo $AXES | wc -w)" 6 "six axes"
check "$(bind input_l2_axis)" "+$(aidx ABS_Z)" "L2 is ABS_Z's travel (an analog trigger, no BTN_TL2)"
check "$(bind input_r2_axis)" "+$(aidx ABS_RZ)" "R2 is ABS_RZ's travel"
check "$(bind input_l_x_plus_axis) $(bind input_l_y_plus_axis)" "+$(aidx ABS_X) +$(aidx ABS_Y)" "the left stick"
check "$(bind input_r_x_plus_axis) $(bind input_r_y_plus_axis)" "+$(aidx ABS_RX) +$(aidx ABS_RY)" "the right stick"
grep -q 'BTN_TL2\|BTN_TR2' "$PATCH"; check $? 1 "the driver has no digital L2/R2 (so no _btn binds for them)"
check "$(grep -c '^input_\(l2\|r2\)_btn' "$CFG")" 0 "none bound"

echo "matched to the device: the device tree's name and ids"
dt() { sed -n "/gamepad: gamepad {/,/};/s/^[[:space:]]*$1 = <\(0x[0-9a-f]*\)>;/\1/p" "$DTS"; }
check "$(bind input_device)" "$(sed -n '/gamepad: gamepad {/,/};/s/^[[:space:]]*gamepad-name = "\(.*\)";/\1/p' "$DTS")" "input_device is gamepad-name"
check "$(bind input_vendor_id)" "$(($(dt gamepad-vid)))" "vendor id"
check "$(bind input_product_id)" "$(($(dt gamepad-pid)))" "product id"
grep -q 'ayn_odin2_gamepad.cfg' buildroot/package/retroarch/retroarch.mk; check $? 0 "retroarch.mk installs it"

echo "SDL's line (the standalone emulators) numbers the same buttons the same way"
L=$(grep '^03000000202000000130000001000000,AYN Odin2 Gamepad,' "$DB")
sdl() { echo "$L" | tr ',' '\n' | sed -n "s/^$1:b//p"; }
check "$(sdl a) $(sdl b) $(sdl y) $(sdl x)" "$(idx BTN_SOUTH) $(idx BTN_EAST) $(idx BTN_NORTH) $(idx BTN_WEST)" "SDL's a b y x (by place) are South East North West"
check "$(sdl guide) $(sdl misc1)" "$(idx BTN_MODE) $(idx BTN_BACK)" "guide is BTN_MODE, misc1 BTN_BACK"
check "$(echo "$L" | tr ',' '\n' | sed -n 's/^lefttrigger://p') $(echo "$L" | tr ',' '\n' | sed -n 's/^righttrigger://p')" "a$(aidx ABS_Z) a$(aidx ABS_RZ)" "SDL's triggers are the same axes"

echo "the layout: run-retroarch's swap_ab, Xbox swapping every system and a system's own Swap turning it round"
eval "$(sed -n '/^swap_ab() {/,/^}/p' system/rootfs/usr/libexec/banana/run-retroarch)"
check "$(swap_ab nintendo off) $(swap_ab nintendo on) $(swap_ab xbox off) $(swap_ab xbox on) $(swap_ab '' '')" "off on on off off" "Nintendo as the profile, Xbox swapped, each turned round by the system's Swap"
grep -q 'swap_ab "$(setting ra_layout)" "$(setting "ra_swap_ab.$BANANA_SYSTEM")"' system/rootfs/usr/libexec/banana/run-retroarch; check $? 0 "run-retroarch asks it with both settings"

echo "Dolphin's GameCube pad: run-dolphin's gc_pad on ROCKNIX's profile (Layout and Triggers)"
eval "$(sed -n '/^gc_pad() {/,/^}/p' system/rootfs/usr/libexec/banana/run-dolphin)"
G=$(mktemp); PROF=buildroot/package/dolphin/config/GamecubeControllerProfiles
gcv() { sed -n "s|^$1 = ||p" "$G" | tr -d '`'; }
cp "$PROF/GCPadNew.ini.south.inline" "$G"; gc_pad "$G" nintendo digital
check "$(diff "$PROF/GCPadNew.ini.east.inline" "$G" && echo same)" "same" "Nintendo, digital: exactly ROCKNIX's east profile"
cp "$PROF/GCPadNew.ini.east.inline" "$G"; gc_pad "$G" xbox digital
check "$(diff "$PROF/GCPadNew.ini.south.inline" "$G" && echo same)" "same" "Xbox, digital: exactly ROCKNIX's south profile"
gc_pad "$G" xbox analog
check "$(gcv Triggers/L)|$(gcv Triggers/R)|$(gcv Triggers/L-Analog)|$(gcv Triggers/R-Analog)|$(gcv Buttons/Z)|$(gcv Triforce/Service)" \
    "Trigger L|Trigger R|Trigger L|Trigger R|Shoulder R|Shoulder L" "analog: L and R on L2 and R2 (their travel), Z on R1"
check "$(grep -c . "$G") $(gcv Device)" "$(grep -c . "$PROF/GCPadNew.ini.south.inline") SDL/0/@SDL_DEVICE@" "nothing else changed"
gc_pad "$G" xbox digital
check "$(diff "$PROF/GCPadNew.ini.south.inline" "$G" && echo same)" "same" "and back to digital"
rm -f "$G"
grep -q 'gc_pad "$D/Config/GCPadNew.ini" "$(setting ra_layout)" "$(setting pad_triggers)"' system/rootfs/usr/libexec/banana/run-dolphin; check $? 0 "run-dolphin applies both settings each run"

echo "Azahar's 3DS buttons: run-azahar's az_layout on ROCKNIX's qt-config.ini"
C=$(mktemp)
eval "$(sed -n '/^ini() {/,/^}/p; /^az_layout() {/,/^}/p' system/rootfs/usr/libexec/banana/run-azahar)"
azb() { sed -n "s/^profiles.1.button_$1=\"api:controller,button:\([0-9]*\),.*/\1/p" "$C"; }
cp buildroot/package/azahar/config/qt-config.ini "$C"; az_layout nintendo
check "$(diff buildroot/package/azahar/config/qt-config.ini "$C" && echo same)" "same" "Nintendo: ROCKNIX's profile as it is"
az_layout xbox
check "$(azb a)$(azb b)$(azb x)$(azb y) $(grep -c '^profiles.1.button_[abxy].default=false$' "$C")" "0123 4" "Xbox: A bottom, B right, X left, Y top, kept as not Azahar's defaults"
check "$(diff buildroot/package/azahar/config/qt-config.ini "$C" | grep -c '^>')" "4" "four lines changed, nothing else"
rm -f "$C"
grep -q '^az_layout "$(sed' system/rootfs/usr/libexec/banana/run-azahar; check $? 0 "run-azahar applies it each run"

echo "player order: run-retroarch's pad_order (System > Pads > First player)"
eval "$(sed -n '/^pad_order() {/,/^}/p' system/rootfs/usr/libexec/banana/run-retroarch)"
check "$(pad_order builtin 2)|$(pad_order plugged 1)|$(pad_order plugged '')" "||" "the Thor's own first, or one pad only: nothing written"
check "$(pad_order plugged 2 | tr '\n' ' ')" 'input_player1_joypad_index = "1" input_player2_joypad_index = "0" ' "a plugged-in pad first with two: players 1 and 2 swapped"
grep -q "RBKEYS=.*joypad_index.*input_player2_joypad_index" system/rootfs/usr/libexec/banana/run-retroarch; check $? 0 "kept out of retroarch.cfg as the other per-game binds (RBKEYS)"
grep -q 'po=$(pad_order "$(setting pad_first)"' system/rootfs/usr/libexec/banana/run-retroarch; check $? 0 "run-retroarch asks it"

echo "Flycast: the Thor's pad's mapping (Flycast's SDL_<name>.cfg; joystick numbers as SDL's line has them)"
F="buildroot/package/flycast/config/mappings/SDL_AYN Odin2 Gamepad.cfg"
D="buildroot/package/flycast/config/mappings/SDL_Sony Interactive Entertainment DualSense Wireless Controller.cfg"
fb() { sed -n "/^\[$2\]/,/^\[/s/^bind[0-9]* = \(.*\):$3\(:0\)\{0,1\}$/\1/p" "$1"; }
for p in "a btn_a" "b btn_b" "x btn_x" "y btn_y" "leftshoulder btn_z" "rightshoulder btn_c" "start btn_start" "dpup btn_dpad1_up" "dpdown btn_dpad1_down" "dpleft btn_dpad1_left" "dpright btn_dpad1_right"; do
    set -- $p
    check "$(fb "$F" digital "$2")" "$(sdl "$1")" "Dreamcast $2 on SDL's $1"
done
G=$(sdl guide)
check "$(fb "$F" combo btn_menu) $(fb "$F" combo btn_escape) $(fb "$F" combo btn_fforward)" "$G,$(sdl y) $G,$(sdl start) $G,5+" "Home + Y its menu, + Start quits, + R2 fast-forward (as ROCKNIX's DualSense file with Guide)"
check "$(sed -n '/^\[analog\]/,/^\[/p' "$F")" "$(sed -n '/^\[analog\]/,/^\[/p' "$D")" "the sticks and triggers: the same axes as ROCKNIX's file (both pads' kernel order)"
check "$(sed -n 's/^mapping_name = //p' "$F")" "$(sed -n 's/^[[:space:]]*gamepad-name = "\(.*\)";/\1/p' buildroot/board/thor/dts/qcs8550-ayn-common.dtsi)" "named as the pad (the file Flycast looks for: SDL_ and that name)"
grep -q 'for f in "$T"/mappings/\*' system/rootfs/usr/libexec/banana/run-flycast; check $? 0 "run-flycast copies the image's mappings onto the card"

echo "PPSSPP: ROCKNIX's controls.ini by place (PPSSPP's SDL front end: SDLJoystick.cpp gives SDL's A, the bottom button,"
echo "NKCODE_BUTTON_2 = 189; B, the right one, 190; X, the left one, 191; Y, the top one, 188: KeyCodes.h)"
PC=buildroot/package/ppsspp/config/PSP/SYSTEM/controls.ini
pp() { sed -n "s/^$1 = 10-\([0-9]*\)$/\1/p" "$PC"; }
check "$(pp Cross) $(pp Circle) $(pp Square) $(pp Triangle)" "189 190 191 188" "Cross bottom, Circle right, Square left, Triangle top: the PlayStation's places, as RetroArch's PlayStation, whatever the Layout"

echo "a trigger's job (Other systems > Buttons: L2/R2): moved off the game as a button and as an axis (review finding)"
eval "$(sed -n '/^button_off() {/,/^}/p' system/rootfs/usr/libexec/banana/run-retroarch)"
check "$(button_off l2 30 | tr '\n' ' ')" 'input_player1_l2_btn = "30" input_player1_l2_axis = "+30" ' "L2: its button and its axis (the profile's +2) on 30, which no pad has"
check "$(button_off r2 31 | tr '\n' ' ')" 'input_player1_r2_btn = "31" input_player1_r2_axis = "+31" ' "R2 likewise on 31 (the profile's +5)"
check "$(button_off l3 32 | tr '\n' ' ')" 'input_player1_l3_btn = "32" ' "L3: a button only"
grep -q 'button_off "$b" "$n" >> $RBCFG' system/rootfs/usr/libexec/banana/run-retroarch; check $? 0 "run-retroarch moves a button with a job that way"
grep -q "(l2|r2)_axis" system/rootfs/usr/libexec/banana/run-retroarch; check $? 0 "and keeps the axis lines out of retroarch.cfg (RBKEYS)"
check "$(sed -n 's/^input_l2_axis = //p; s/^input_r2_axis = //p' buildroot/package/retroarch/ayn_odin2_gamepad.cfg | tr '\n' ' ')" '"+2" "+5" ' "(the profile's trigger axes this covers)"

echo "pad test: $passed passed, $failed failed"
[ $failed = 0 ]
