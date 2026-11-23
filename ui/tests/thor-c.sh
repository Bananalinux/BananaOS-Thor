# The AYN Thor against Android, stream C: controls (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh c. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Tc); the PNGs and logs are $OUT/thor-c-*.
Tc=$OUT/thor-c-fx
rm -rf "$Tc"; "$HERE/tests/fixture.sh" "$Tc" >/dev/null
mkdir -p "$Tc/run" "$Tc/ds" "$Tc/libexec"
[ ! -f "$Tc/data/settings.conf" ] || sed -i '/^theme *=/d' "$Tc/data/settings.conf"
touch "$Tc/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Tc/handheld"; chmod +x "$Tc/handheld"
# tc_run <name> <script> [VAR=value ...]: the log in $OUT/thor-c-<name>.log (stand-in tools go in $Tc/libexec,
# which BANANA_LIBEXEC names)
tc_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Tc/data/wifi.conf" BANANA_RUN="$Tc/run" BANANA_DS_ROOT="$Tc/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Tc/handheld" BANANA_LIBEXEC="$Tc/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-c-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Tc/roms" --data "$Tc/data" --script "$scr" 2> "$OUT/thor-c-$n.log" || { echo "FAIL thor-c: banana-ui ($n) exited $?"; fail=1; }
}
tc_check() { grep -q -- "$2" "$OUT/thor-c-$1.log" || { echo "FAIL thor-c ($1): no '$2'"; fail=1; }; }
tc_not() { if grep -q -- "$2" "$OUT/thor-c-$1.log"; then echo "FAIL thor-c ($1): '$2'"; fail=1; fi; }

# (the stream's checks go below)

# F6: the own image's profile names both Home buttons: the pad's BTN_MODE (316) and the AYN key, KEY_F24 (194), which
# the device tree puts alone on gpio-keys-ayn (the menu reads them through input.cpp's parseHomeKeys/inputHomeCode)
tc_conf=$HERE/../system/rootfs/etc/banana/hw/thor.conf
tc_hk=$(sed -n 's/^HW_HOME_KEY=//p' "$tc_conf" | tr -d '"' | tr ',' ' ')
for c in 316 194; do
    case " $tc_hk " in *" $c "*) ;; *) echo "FAIL thor-c (F6): thor.conf's HW_HOME_KEY ($tc_hk) doesn't name $c"; fail=1;; esac
done
grep -q '^HW_HOME=yes' "$tc_conf" || { echo "FAIL thor-c (F6): thor.conf without HW_HOME=yes"; fail=1; }
tc_dts=$HERE/../buildroot/board/thor/dts/qcs8550-ayn-thor.dts
sed -n '/gpio-keys-ayn {/,/^	};/p' "$tc_dts" | grep -q 'linux,code = <KEY_F24>' ||
    { echo "FAIL thor-c (F6): the device tree's gpio-keys-ayn isn't KEY_F24 any more (thor.conf's 194)"; fail=1; }

# C1: Settings > System > Controls, the controller test: the row on the Thor only; raw axes and keys (padaxis/padkey
# stand in for the pad's events) shown and reported; B three times in a row leaves, another button in between doesn't
tc_run controls "home 0; section System; rowkey controls_page; rowstate; controls; padaxis 0 900 -1800 1800; padaxis 1 -1800 -1800 1800; \
padaxis 3 0 -1800 1800; padaxis 4 1800 -1800 1800; padaxis 2 600 0 1023; padaxis 5 1023 0 1023; padkey 305 1; padkey 194 1; settle; \
controlsstate; shot controls; press b; press b; press a; press b; press b; controlsstate; press b; controlsstate"
tc_check controls 'rowstate: row sel=[0-9]* System|Controls|controls_page'
tc_check controls 'controlsstate: open a0=900 a1=-1800 a2=600 a3=0 a4=1800 a5=1023 East AYN back=0'
tc_check controls 'controlsstate: open .* back=2'
tc_check controls 'controlsstate: closed .* back=3'
tc_not controls 'controlsstate: closed .* back=2'
# (the pad's picture: the left stick's dot up and right of its centre, R2's bar full, East lit; 1240x1080 bottom)
for px in "+427+78" "+1130+100" "+780+520"; do
    c=$(convert "$OUT/thor-c-controls-bot.png" -crop "1x1$px" -format '%[fx:int(255*r)] %[fx:int(255*g)]' info: 2>/dev/null)
    case $c in 2[0-9][0-9]\ 1[5-9][0-9]|2[0-9][0-9]\ 2[0-9][0-9]) ;; *) echo "FAIL thor-c (controls): not the accent at $px ($c)"; fail=1;; esac
done
tc_run controls-rgds "home 0; section System; rowkey controls_page; rowstate" BANANA_BOARD=rgds
tc_check controls-rgds 'rowkey controls_page: no such row'

# C1: the sticks' calibration: Start three times, let go (A), rolled (A); controls.conf has what was measured and the
# stand-in banana-pad was run on it; a stick not rolled is left out; Start x3 does nothing under ROCKNIX
printf '#!/bin/sh\necho "$@" >> "%s/pad.calls"\nexit 0\n' "$Tc" > "$Tc/libexec/banana-pad"; chmod +x "$Tc/libexec/banana-pad"
rm -f "$Tc/pad.calls" "$Tc/data/controls.conf"
tc_run calibrate "home 0; controls; padaxis 0 10 -1800 1800; padaxis 1 -5 -1800 1800; padaxis 3 0 -1800 1800; padaxis 4 0 -1800 1800; settle; \
press start; press start; press start; controlsstate; padaxis 0 30; settle; padaxis 0 -10; settle; shot calrest; press a; controlsstate; \
padaxis 0 -1790; settle; padaxis 0 1760; settle; padaxis 1 -1800; settle; padaxis 1 1800; settle; padaxis 3 100; settle; press a; controlsstate; shot caldone"
tc_check calibrate 'controlsstate: open .* cal=1'
tc_check calibrate 'controlsstate: open .* cal=2'
tc_check calibrate 'controlsstate: open .* cal=0 note=2 axes. Calibrated'
grep -qx 'lx = -10 30 -1790 1760' "$Tc/data/controls.conf" && grep -qx 'ly = -5 -5 -1800 1800' "$Tc/data/controls.conf" &&
    ! grep -q '^r[xy]' "$Tc/data/controls.conf" && grep -q '^device = ' "$Tc/data/controls.conf" ||
    { echo "FAIL thor-c (calibrate): controls.conf: $(tr '\n' '|' < "$Tc/data/controls.conf" 2>/dev/null)"; fail=1; }
grep -qx "apply $Tc/data/controls.conf" "$Tc/pad.calls" 2>/dev/null || { echo "FAIL thor-c (calibrate): banana-pad not applied ($(cat "$Tc/pad.calls" 2>/dev/null))"; fail=1; }
tc_run calibrate-rocknix "home 0; controls; padaxis 0 10 -1800 1800; settle; press start; press start; press start; controlsstate" BANANA_ROCKNIX=1
tc_check calibrate-rocknix 'controlsstate: open .* cal=0'

# C6: Home + a button: the Thor's rows on System > Hotkeys, and the pair's shortcut run (a stand-in home-shortcut);
# a button with no row (South, RetroArch's own with Home) does nothing; a changed row counts at once
printf '#!/bin/sh\necho "$@" >> "%s/shortcut.calls"\n' "$Tc" > "$Tc/libexec/home-shortcut"; chmod +x "$Tc/libexec/home-shortcut"
rm -f "$Tc/shortcut.calls"; sed -i '/^home_/d' "$Tc/data/settings.conf"
tc_run shortcuts "home 0; section Hotkeys; rowkey home_r3; rowstate; homecombo 544; homecombo 545; homecombo 314; homecombo 304; homecombo 546"
tc_check shortcuts 'rowstate: row sel=[0-9]* Hotkeys|Home + R3|home_r3|'
tc_check shortcuts 'homecombo 544: brighter'
tc_check shortcuts 'homecombo 314: screenshot'
tc_check shortcuts 'homecombo 304: -'
tc_check shortcuts 'homecombo 546: off'
tc_check shortcuts "homecombo 314: screenshot (the menu's)"
# (Home + L3 by default: stream B's monitor strip on the game panel, on and off again)
tc_run shortcutstrip "home 0; homecombo 317; homecombo 317"
tc_check shortcutstrip "homecombo 317: strip (the menu's)"
tc_check shortcutstrip "homecombo: the monitor strip on"
tc_check shortcutstrip "homecombo: the monitor strip off"
[ "$(tr '\n' '|' < "$Tc/shortcut.calls" 2>/dev/null)" = "brighter|dimmer|" ] ||
    { echo "FAIL thor-c (shortcuts): home-shortcut got '$(tr '\n' '|' < "$Tc/shortcut.calls" 2>/dev/null)'"; fail=1; }
echo "home_left = save" >> "$Tc/data/settings.conf"
tc_run shortcuts2 "home 0; homecombo 546"
tc_check shortcuts2 'homecombo 546: save'
tc_run shortcuts-rgds "home 0; section Hotkeys; rowkey home_r3; rowstate" BANANA_BOARD=rgds
tc_check shortcuts-rgds 'rowkey home_r3: no such row'

# C5: Vibration, on the Thor where the vibration tool finds a motor (a stand-in says so, or not); a change runs
# "vibration set <level>"
printf '#!/bin/sh\n[ "$1" = caps ] && { echo yes; exit 0; }\necho "$@" >> "%s/vib.calls"\n' "$Tc" > "$Tc/libexec/vibration"; chmod +x "$Tc/libexec/vibration"
rm -f "$Tc/vib.calls"; sed -i '/^vibration *=/d' "$Tc/data/settings.conf"
tc_run vibration "home 0; section System; rowkey vibration; rowstate; press right; rowstate"
tc_check vibration 'rowstate: row sel=[0-9]* System|Vibration|vibration|[^|]*|Medium|choice'
tc_check vibration 'rowstate: row sel=[0-9]* System|Vibration|vibration|[^|]*|High|choice'
i=0; while [ ! -s "$Tc/vib.calls" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
grep -qx 'set high' "$Tc/vib.calls" 2>/dev/null || { echo "FAIL thor-c (vibration): no 'vibration set high' ($(cat "$Tc/vib.calls" 2>/dev/null))"; fail=1; }
printf '#!/bin/sh\necho no\n' > "$Tc/libexec/vibration"
tc_run vibration-none "home 0; section System; rowkey vibration; rowstate"
tc_check vibration-none 'rowkey vibration: no such row'
rm -f "$Tc/libexec/vibration"

# C2: Other systems > Buttons > Layout (RetroArch's A on the right or the bottom button), on the Thor only
tc_run layout "home 0; section Other systems buttons; rowkey ra_layout; rowstate; press right; rowstate; rowkey pad_triggers; rowstate; press right; rowstate"
tc_check layout 'rowstate: row sel=[0-9]* Other systems buttons|Layout|ra_layout|[^|]*|Nintendo|choice'
tc_check layout 'rowstate: row sel=[0-9]* Other systems buttons|Layout|ra_layout|[^|]*|Xbox|choice'
grep -qx 'ra_layout = xbox' "$Tc/data/settings.conf" || { echo "FAIL thor-c (layout): settings.conf has no 'ra_layout = xbox'"; fail=1; }
# (and Triggers, the GameCube's L and R in Dolphin: run-dolphin's gc_pad, pad-test.sh)
tc_check layout 'rowstate: row sel=[0-9]* Other systems buttons|Triggers|pad_triggers|[^|]*|Digital|choice'
tc_check layout 'rowstate: row sel=[0-9]* Other systems buttons|Triggers|pad_triggers|[^|]*|Analog|choice'
grep -qx 'pad_triggers = analog' "$Tc/data/settings.conf" || { echo "FAIL thor-c (layout): settings.conf has no 'pad_triggers = analog'"; fail=1; }
tc_run layout-rgds "home 0; section Other systems buttons; rowkey ra_layout; rowkey pad_triggers" BANANA_BOARD=rgds
tc_check layout-rgds 'rowkey ra_layout: no such row'
tc_check layout-rgds 'rowkey pad_triggers: no such row'
tc_run layout-rocknix "home 0; section Other systems buttons; rowkey ra_layout; rowkey pad_triggers" BANANA_ROCKNIX=1
tc_check layout-rocknix 'rowkey ra_layout: no such row'
tc_check layout-rocknix 'rowkey pad_triggers: no such row'

# C3: Stick as a mouse, on the Thor's own image (System, beside Controls); off by default, a change written
tc_run stickmouse "home 0; section System; rowkey stick_mouse; rowstate; press right; rowstate"
tc_check stickmouse 'rowstate: row sel=[0-9]* System|Stick as a mouse|stick_mouse|[^|]*|Off|choice'
tc_check stickmouse 'rowstate: row sel=[0-9]* System|Stick as a mouse|stick_mouse|[^|]*|On|choice'
grep -qx 'stick_mouse = on' "$Tc/data/settings.conf" || { echo "FAIL thor-c (stickmouse): settings.conf has no 'stick_mouse = on'"; fail=1; }
tc_run stickmouse-rocknix "home 0; section System; rowkey stick_mouse" BANANA_ROCKNIX=1
tc_check stickmouse-rocknix 'rowkey stick_mouse: no such row'

# C8: a keyboard's Backspace in a text field (typeback stands in for the key; the characters themselves are input.cpp's
# keyText, input-test): the setup's name typed, two taken back, one more, kept as the DS name
rm -f "$Tc/data/setup-done"
tc_run keyboard "home 0; setup; setupat name; press a; type Joar; typeback; typeback; type e; press start"
grep -q '^firmware.nickname = Joe$' "$Tc/ds/bananads/bananads.conf" 2>/dev/null ||
    { echo "FAIL thor-c (keyboard): the name: $(grep nickname "$Tc/ds/bananads/bananads.conf" 2>/dev/null)"; fail=1; }
touch "$Tc/data/setup-done"

# The menu's confirm button on the Thor's own image (System, beside Controls; ROCKNIX's frontend has its own row in
# Display & sound): a change counts at once, and the next start reads it from settings.conf
sed -i '/^confirm_button *=/d' "$Tc/data/settings.conf"
tc_run confirm "home 0; section System; rowkey confirm_button; rowstate; confirmstate; press right; rowstate; confirmstate"
tc_check confirm 'rowstate: row sel=[0-9]* System|Confirm button|confirm_button|[^|]*|Right|choice'
tc_check confirm 'confirmstate: - south=B'
tc_check confirm 'rowstate: row sel=[0-9]* System|Confirm button|confirm_button|[^|]*|Bottom|choice'
tc_check confirm 'confirmstate: south south=A'
tc_run confirm2 "home 0; confirmstate"
tc_check confirm2 'confirmstate: south south=A'
sed -i '/^confirm_button *=/d' "$Tc/data/settings.conf"
tc_run confirm-rocknix "home 0; section System; rowkey confirm_button; rowstate" BANANA_ROCKNIX=1
tc_check confirm-rocknix 'rowkey confirm_button: no such row'

# C4: the PC hub's sheet has Keys (the real pc-games tool on a made-up shelf): a change written to the game's .pc,
# which game.d/42-mouse reads (banana-pad-test.sh)
tc_pc=$Tc/pcroms; rm -rf "$tc_pc"; mkdir -p "$tc_pc/Alpha"; head -c 3000 /dev/zero > "$tc_pc/Alpha/alpha.exe"
printf 'exe = Alpha/alpha.exe\n' > "$tc_pc/Alpha.pc"
tc_run pckeys "home 0; pcgames; press a; press down; press down; press down; press down; pcstate; press right; pcstate; press right; pcstate" \
    BANANA_PCGAMES="$HERE/../system/rootfs/usr/libexec/banana/pc-games" BANANA_PC_ROMS="$tc_pc" BANANA_STEAM=
tc_check pckeys 'pcstate: level=1 .* row=4 rows=play|preset:Balanced|hud:Off|d3d:DXVK (Vulkan)|keys:The pad|'
tc_check pckeys 'pcstate: level=1 .* row=4 .*keys:WASD and mouse|'
tc_check pckeys 'pcstate: level=1 .* row=4 .*keys:Arrows and mouse|'
grep -qx 'keys = arrows' "$tc_pc/Alpha.pc" || { echo "FAIL thor-c (pckeys): Alpha.pc: $(tr '\n' '|' < "$tc_pc/Alpha.pc")"; fail=1; }

# C5: Menu ticks (beside Vibration, where there is a motor): off by default, no tick; on, each press ticks
printf '#!/bin/sh\n[ "$1" = caps ] && { echo yes; exit 0; }\n' > "$Tc/libexec/vibration"; chmod +x "$Tc/libexec/vibration"
sed -i '/^vibration_ticks *=/d' "$Tc/data/settings.conf"
tc_run ticks "home 0; section System; rowkey vibration_ticks; tickstate; rowstate; press right; rowstate; press down; press up; tickstate"
tc_check ticks 'tickstate: 0'
tc_check ticks 'rowstate: row sel=[0-9]* System|Menu ticks|vibration_ticks|[^|]*|Off|choice'
tc_check ticks 'rowstate: row sel=[0-9]* System|Menu ticks|vibration_ticks|[^|]*|On|choice'
tc_check ticks 'tickstate: 2'
tc_run ticks2 "home 0; press right; tickstate"
tc_check ticks2 'tickstate: 1'
sed -i '/^vibration_ticks *=/d' "$Tc/data/settings.conf"; rm -f "$Tc/libexec/vibration"

# C8: System > Pads: the pads there (BANANA_PADS stands in for input.cpp's), four rows, and First player written
sed -i '/^pad_first *=/d' "$Tc/data/settings.conf"
tc_run pads "home 0; section System; rowkey pads; rowstate; section Pads; rowkey pad_1; rowstate; rowkey pad_2; rowstate; rowkey pad_3; rowstate; rowkey pad_first; rowstate; press right; rowstate" \
    BANANA_PADS="AYN Odin2 Gamepad,8BitDo Pro 2"
tc_check pads 'rowstate: row sel=[0-9]* System|Pads|pads|||page'
tc_check pads 'rowstate: row sel=[0-9]* Pads|Pad 1|pad_1||AYN Odin2 Gamepad|info'
tc_check pads 'rowstate: row sel=[0-9]* Pads|Pad 2|pad_2||8BitDo Pro 2|info'
tc_check pads 'rowstate: row sel=[0-9]* Pads|Pad 3|pad_3||None|info'
tc_check pads "rowstate: row sel=[0-9]* Pads|First player|pad_first|[^|]*|The Thor's own|choice"
tc_check pads 'rowstate: row sel=[0-9]* Pads|First player|pad_first|[^|]*|A plugged-in pad|choice'
grep -qx 'pad_first = plugged' "$Tc/data/settings.conf" || { echo "FAIL thor-c (pads): no 'pad_first = plugged'"; fail=1; }
sed -i '/^pad_first *=/d' "$Tc/data/settings.conf"
tc_run pads-rgds "home 0; section System; rowkey pads" BANANA_BOARD=rgds
tc_check pads-rgds 'rowkey pads: no such row'

# C2's remapper: Pads > Remap buttons, over a held game (remap <system> <rom> stands in for the Home button's menu):
# the game's own scope first, then the systems; a change written to remap.conf as game.d/41-remap reads it; Y puts a
# scope back (its line gone); B back to the list
rm -f "$Tc/data/remap.conf"
tc_run remap "home 0; section Pads; rowkey remap_page; rowstate; remap snes /roms/snes/Mario.sfc; remapstate; press right; remapstate; press down; press left; remapstate; shot remap; \
press r; remapstate; press right; remapstate; press l; remapstate; press y; remapstate; press b; remapstate"
tc_check remap 'rowstate: row sel=[0-9]* Pads|Remap buttons|remap_page|||page'
tc_check remap 'remapstate: scope=snes/Mario.sfc row=0 $'
tc_check remap 'remapstate: scope=snes/Mario.sfc row=0 A (right)>B (bottom);'
tc_check remap 'remapstate: scope=snes/Mario.sfc row=1 A (right)>B (bottom);B (bottom)>A (right);'
tc_check remap 'remapstate: scope=nds row=1 B (bottom)>X (top);'
tc_check remap 'remapstate: scope=snes/Mario.sfc row=1 $'
tc_check remap 'remapstate: closed'
grep -qx "$(printf 'nds\t304=307')" "$Tc/data/remap.conf" && ! grep -q '^snes/Mario.sfc' "$Tc/data/remap.conf" ||
    { echo "FAIL thor-c (remap): remap.conf: $(tr '\n' '|' < "$Tc/data/remap.conf")"; fail=1; }
# a game whose file name has spaces (No-Intro's): its line written whole (a tab after it), read back on the page, and
# a second change replaces it rather than adding another
rm -f "$Tc/data/remap.conf"
tc_run remapspace "home 0; remap snes /roms/snes/Super Mario World (USA).sfc; press right; press b; remap snes /roms/snes/Super Mario World (USA).sfc; remapstate; press down; press right; remapstate"
tc_check remapspace 'remapstate: scope=snes/Super Mario World (USA).sfc row=0 A (right)>B (bottom);$'
tc_check remapspace 'remapstate: scope=snes/Super Mario World (USA).sfc row=1 A (right)>B (bottom);B (bottom)>X (top);'
[ "$(grep -c 'Super Mario' "$Tc/data/remap.conf")" = 1 ] && grep -qx "$(printf 'snes/Super Mario World (USA).sfc\t305=304 304=307')" "$Tc/data/remap.conf" ||
    { echo "FAIL thor-c (remapspace): remap.conf: $(tr '\n' '|' < "$Tc/data/remap.conf")"; fail=1; }
tc_run remap-rocknix "home 0; section Pads; rowkey remap_page; rowkey pad_first; rowkey pad_1" BANANA_ROCKNIX=1
tc_check remap-rocknix 'rowkey remap_page: no such row'
tc_check remap-rocknix 'rowkey pad_first: no such row'
tc_check remap-rocknix 'rowkey pad_1: selected'
