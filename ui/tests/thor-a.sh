# The AYN Thor against Android, stream A: display and the two screens (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh a. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Ta); the PNGs and logs are $OUT/thor-a-*.
Ta=$OUT/thor-a-fx
rm -rf "$Ta"; "$HERE/tests/fixture.sh" "$Ta" >/dev/null
mkdir -p "$Ta/run" "$Ta/ds" "$Ta/libexec"
[ ! -f "$Ta/data/settings.conf" ] || sed -i '/^theme *=/d' "$Ta/data/settings.conf"
# (stream A was made on Thor OLED, the Thor's default before E14: pinned, Peel draws no wallpaper)
echo "theme = user:thor-oled" >> "$Ta/data/settings.conf"
touch "$Ta/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Ta/handheld"; chmod +x "$Ta/handheld"
# ta_run <name> <script> [VAR=value ...]: the log in $OUT/thor-a-<name>.log (stand-in tools go in $Ta/libexec,
# which BANANA_LIBEXEC names)
ta_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Ta/data/wifi.conf" BANANA_RUN="$Ta/run" BANANA_DS_ROOT="$Ta/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Ta/handheld" BANANA_LIBEXEC="$Ta/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-a-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Ta/roms" --data "$Ta/data" --script "$scr" 2> "$OUT/thor-a-$n.log" || { echo "FAIL thor-a: banana-ui ($n) exited $?"; fail=1; }
}
ta_check() { grep -q -- "$2" "$OUT/thor-a-$1.log" || { echo "FAIL thor-a ($1): no '$2'"; fail=1; }; }
ta_not() { if grep -q -- "$2" "$OUT/thor-a-$1.log"; then echo "FAIL thor-a ($1): '$2'"; fail=1; fi; }

# (the stream's checks go below)

# F7: what the menu's helpers say the handheld is. Bshare answers LocalSend's phones with the AYN Thor's own name
# (it said "RG DS Plus" on any board but the RG DS)
if [ -x "$HERE/banana-bshare" ]; then
    mkdir -p "$Ta/bshare/run" "$Ta/bshare/data/banana"
    BANANA_BOARD=thor BSHARE_RUN="$Ta/bshare/run" BSHARE_DATA="$Ta/bshare/data" BSHARE_PORT=53397 "$HERE/banana-bshare" serve 2> "$OUT/thor-a-bshare.log" & tap=$!
    for i in $(seq 50); do [ -f "$Ta/bshare/run/bshare.pid" ] && break; sleep 0.1; done
    curl -s --max-time 5 --noproxy '*' http://127.0.0.1:53397/api/localsend/v2/info > "$OUT/thor-a-bshare.json" 2>/dev/null
    kill $tap 2>/dev/null; wait $tap 2>/dev/null
    grep -q '"deviceModel":"AYN Thor"' "$OUT/thor-a-bshare.json" || { echo "FAIL thor-a (bshare): the Thor's model isn't \"AYN Thor\" ($(head -c 160 "$OUT/thor-a-bshare.json"))"; fail=1; }
else echo "thor-a: banana-bshare not built: its model check skipped"; fi

# A6: screenshots. The composer (two portrait buffers in every rotation -> one upright picture), the file's name
# and folder, unit-tested; then the menu's own: both screens in one PNG under <card>/screenshots (the card: the roms
# folder's parent), top above bottom, centred, black between, from the script verb and from the quick menu's tile
mkdir -p "$Ta/sst"
${CXX:-g++} -std=c++17 -O1 -DSCREENSHOT_PURE -I"$HERE/src" -o "$Ta/sst/screenshot-test" "$HERE/tests/screenshot-test.cpp" "$HERE/src/screenshot.cpp" 2> "$OUT/thor-a-sst-build.log" &&
    "$Ta/sst/screenshot-test" "$Ta/sst" > "$OUT/thor-a-sst.log" 2>&1 && grep -q 'screenshot-test: all passed' "$OUT/thor-a-sst.log" ||
    { echo "FAIL thor-a (screenshot-test): $(tail -3 "$OUT/thor-a-sst-build.log" "$OUT/thor-a-sst.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
ta_run shot "home 0; wait 600; shot pic; screenshot nds Banana Kart DS.nds; quick Banana Kart DS.nds; quickstate; quicktile screenshot; press a; quickstate"
ta_check shot 'screenshot: Screenshot saved: .*/screenshots/nds/Banana Kart DS-'
ta_check shot 'quickstate: .* shot power'	# (the Thor's own Screenshot tile: on its own image the menu's picture)
ta_check shot 'screenshot: Screenshot saved: .*/screenshots/menu-'
p=$(ls "$Ta/screenshots/nds/"*.png 2>/dev/null | head -n 1)
if [ -z "$p" ]; then echo "FAIL thor-a (shot): no picture in screenshots/nds"; fail=1
else
    [ "$(identify -format '%wx%h' "$p" 2>/dev/null)" = 1920x2214 ] || { echo "FAIL thor-a (shot): $(identify -format '%wx%h' "$p") is not 1920x2214 (both screens, 54 rows between)"; fail=1; }
    convert "$p" -crop 1920x1080+0+0 +repage "$Ta/sst/top.png" 2>/dev/null
    convert "$p" -crop 1240x1080+340+1134 +repage "$Ta/sst/bot.png" 2>/dev/null
    [ "$(compare -metric AE "$Ta/sst/top.png" "$OUT/thor-a-pic-top.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (shot): its top isn't the top screen"; fail=1; }
    [ "$(compare -metric AE "$Ta/sst/bot.png" "$OUT/thor-a-pic-bot.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (shot): its bottom isn't the bottom screen, centred"; fail=1; }
    [ "$(convert "$p" -crop 1920x54+0+1080 -format '%[fx:maxima]' info: 2>/dev/null)" = 0 ] || { echo "FAIL thor-a (shot): the gap between the screens isn't black"; fail=1; }
    [ "$(convert "$p" -crop 340x1080+0+1134 -format '%[fx:maxima]' info: 2>/dev/null)" = 0 ] || { echo "FAIL thor-a (shot): the bottom screen's sides aren't black"; fail=1; }
fi

# A1: Night light. The menu's picture warmed as it goes out (Display::present's copy; the headless pictures the
# same way): off, nothing (pixel for pixel the picture with no night keys at all, and no tint pass logged); on, the
# blue and green down and the red as it was; by the clock at 00:00 (BANANA_NOW, TZ=UTC) on from 21:00, fading at
# 23:55 (five minutes in: half way), off from 01:00; one screen alone leaves the other as it was
ta_nl() { sed -i '/^night_/d' "$Ta/data/settings.conf"; for kv in "$@"; do echo "$kv" >> "$Ta/data/settings.conf"; done; }
ta_mean() { convert "$OUT/thor-a-$1.png" -format "%[fx:int(1000*mean.r)] %[fx:int(1000*mean.b)]" info: 2>/dev/null; }
ta_nl; ta_run nl0 "home 0; wait 600; shot nl0" TZ=UTC
ta_nl "night_light = off"; ta_run nloff "home 0; wait 600; shot nloff" TZ=UTC
ta_not nloff 'night light'
[ "$(compare -metric AE "$OUT/thor-a-nl0-top.png" "$OUT/thor-a-nloff-top.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (night light): off isn't the picture without it"; fail=1; }
ta_nl "night_light = on"; ta_run nlon "home 0; wait 600; shot nlon" TZ=UTC
ta_nl "night_light = clock" "night_from = 21:00" "night_to = 07:00"; ta_run nlclock "home 0; wait 600; shot nlclock" TZ=UTC
ta_nl "night_light = clock" "night_from = 23:55" "night_to = 07:00"; ta_run nlfade "home 0; wait 600; shot nlfade" TZ=UTC
ta_nl "night_light = clock" "night_from = 01:00" "night_to = 07:00"; ta_run nlday "home 0; wait 600; shot nlday" TZ=UTC
ta_nl "night_light = on" "night_screens = top"; ta_run nltop "home 0; wait 600; shot nltop" TZ=UTC
ta_nl
ta_m="$(ta_mean nloff-top) $(ta_mean nlon-top) $(ta_mean nlfade-top)"
read -r r0 b0 r1 b1 r2 b2 <<EOM
$ta_m
EOM
[ -n "$b2" ] && [ "$r1" = "$r0" ] && [ "$b1" -lt $(( b0 * 70 / 100 )) ] && [ "$b2" -lt "$b0" ] && [ "$b2" -gt "$b1" ] ||
    { echo "FAIL thor-a (night light): on isn't warmer, or the fade isn't between (r b off / on / fading: $ta_m)"; fail=1; }
ta_check nlclock 'night light: screen 0 tinted (256 215 154)'
ta_not nlday 'night light'
ta_check nltop 'night light: screen 0 tinted'
ta_not nltop 'night light: screen 1'
[ "$(compare -metric AE "$OUT/thor-a-nltop-bot.png" "$OUT/thor-a-nloff-bot.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (night light): the bottom screen was tinted with Top only"; fail=1; }
# (its page: Display & sound > Night light, the first row stepped from Off to On and kept in settings.conf; none on the RG DS)
ta_run nlrows "section Night light; rowstate; press right; rowstate" TZ=UTC
ta_check nlrows 'rowstate: .*|Night light|night_light|.*|Off|choice'
ta_check nlrows 'rowstate: .*|Night light|night_light|.*|On|choice'
grep -q '^night_light *= *on' "$Ta/data/settings.conf" || { echo "FAIL thor-a (night light): the row didn't keep night_light = on"; fail=1; }
ta_nl
ta_run nlrgds "section Night light; rowstate" BANANA_BOARD=rgds
ta_not nlrgds 'rowstate: .*|night_light|'
# (and its tile in the quick menu over a game, before Screenshot)
ta_check shot 'quickstate: .* night_light=off .* shot power'

# A2: the Thor's brightness in ones under 10%: from 100% ten steps down is 9% (90 thousandths), the quick menu's
# slider drawn at its level (the RG DS's ten tens as they were)
ta_run bright "quick Banana Kart DS.nds; quickstate; press left; press left; press left; press left; press left; press left; press left; press left; press left; quickstate; press left; quickstate; press left; press left; press left; press left; press left; press left; press left; press left; press left; quickstate"
ta_check bright 'quickstate: sel=0 top=100 '
ta_check bright 'quickstate: sel=0 top=90 '
ta_check bright 'quickstate: sel=0 top=10 '
grep -q '^10 ' "$Ta/data/backlight" 2>/dev/null || { echo "FAIL thor-a (bright): banana/backlight doesn't keep 1% ($(cat "$Ta/data/backlight" 2>/dev/null))"; fail=1; }

# A9: colour filters through the same pass. Greyscale: every pixel's red, green and blue equal (the game's green
# screenshot behind the selection grey too); a colour-blindness correction and Vivid change the picture, Off is
# pixel for pixel the picture without the key
ta_nl "color_filter = grey"; ta_run cfgrey "home 0; wait 600; shot cfgrey" TZ=UTC
ta_nl "color_filter = deutan"; ta_run cfdeut "home 0; wait 600; shot cfdeut" TZ=UTC
ta_nl "color_filter = vivid"; ta_run cfviv "home 0; wait 600; shot cfviv" TZ=UTC
ta_nl "color_filter = off"; ta_run cfoff "home 0; wait 600; shot cfoff" TZ=UTC
ta_nl; sed -i '/^color_filter/d' "$Ta/data/settings.conf"
[ "$(convert "$OUT/thor-a-cfgrey-top.png" -fx 'abs(r-g)+abs(g-b)' -format '%[fx:maxima]' info: 2>/dev/null)" = 0 ] || { echo "FAIL thor-a (colour filter): greyscale has colour left"; fail=1; }
[ "$(convert "$OUT/thor-a-nl0-top.png" -fx 'abs(r-g)+abs(g-b)' -format '%[fx:int(1000*maxima)]' info: 2>/dev/null)" -gt 50 ] 2>/dev/null || { echo "FAIL thor-a (colour filter): the unfiltered picture has no colour to take away"; fail=1; }
for f in cfdeut cfviv; do
    [ "$(compare -metric AE "$OUT/thor-a-$f-top.png" "$OUT/thor-a-nl0-top.png" null: 2>&1 | awk '{ printf "%d", $1 }')" -gt 1000 ] 2>/dev/null || { echo "FAIL thor-a (colour filter): $f didn't change the picture"; fail=1; }
done
[ "$(compare -metric AE "$OUT/thor-a-cfoff-top.png" "$OUT/thor-a-nl0-top.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (colour filter): Off isn't the picture without it"; fail=1; }

# A3: the top screen's refresh. The mode choice (refresh.cpp) unit-tested on the Thor's panels' modes; the row on
# the Thor's own image (not on ROCKNIX, whose compositor sets the mode)
mkdir -p "$Ta/rft"
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Ta/rft/refresh-test" "$HERE/tests/refresh-test.cpp" "$HERE/src/refresh.cpp" 2> "$OUT/thor-a-rft-build.log" &&
    "$Ta/rft/refresh-test" "$Ta/rft" > "$OUT/thor-a-rft.log" 2>&1 && grep -q 'refresh-test: all passed' "$OUT/thor-a-rft.log" ||
    { echo "FAIL thor-a (refresh-test): $(tail -3 "$OUT/thor-a-rft-build.log" "$OUT/thor-a-rft.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
ta_run refresh "section Display & sound; rowkey refresh_top; rowstate; press right; rowstate"
ta_check refresh "rowstate: .*|Top screen refresh|refresh_top|.*|The panel's|choice"
ta_check refresh "rowstate: .*|Top screen refresh|refresh_top|.*|60 Hz|choice"
grep -q '^refresh_top *= *60' "$Ta/data/settings.conf" || { echo "FAIL thor-a (refresh): refresh_top = 60 wasn't kept"; fail=1; }
sed -i '/^refresh_top/d' "$Ta/data/settings.conf"
ta_run refreshrx "section Display & sound; rowkey refresh_top; rowstate" BANANA_ROCKNIX=1
ta_check refreshrx 'rowkey refresh_top: no such row'

# A8: OLED care's pixel shift. At 00:03 (BANANA_NOW + 180 s) the picture is one pixel to the right of its place:
# the shot's column 0 black, the rest the unshifted picture's columns moved by one; off, at the same time, as it is
ta_nl "oled_shift = on"; ta_run shift "home 0; wait 600; shot shift" TZ=UTC BANANA_NOW=1767225780
ta_nl "oled_shift = off"; ta_run noshift "home 0; wait 600; shot noshift" TZ=UTC BANANA_NOW=1767225780
ta_nl; sed -i '/^oled_shift/d' "$Ta/data/settings.conf"
ta_check shift 'oled care: screen 0 moved 1 0'
ta_not noshift 'oled care'
convert "$OUT/thor-a-shift-top.png" -crop 1919x1080+1+0 +repage "$Ta/rft/shifted.png" 2>/dev/null
convert "$OUT/thor-a-noshift-top.png" -crop 1919x1080+0+0 +repage "$Ta/rft/unshifted.png" 2>/dev/null
[ "$(compare -metric AE "$Ta/rft/shifted.png" "$Ta/rft/unshifted.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (pixel shift): the picture isn't the same one pixel to the right"; fail=1; }
[ "$(convert "$OUT/thor-a-shift-top.png" -crop 1x1080+0+0 -format '%[fx:maxima]' info: 2>/dev/null)" = 0 ] || { echo "FAIL thor-a (pixel shift): the uncovered column isn't black"; fail=1; }
ta_run shiftrow "section Display & sound; rowkey oled_shift; rowstate"
ta_check shiftrow "rowstate: .*|Pixel shift|oled_shift|.*|choice"

# (the stream's rows' help and hints fit their boxes at the Thor's screens, as ux.sh's helpcheck does for the RG DS)
ta_run help "home 0; helpcheck"
grep -q 'helpcheck: [0-9]* texts' "$OUT/thor-a-help.log" || { echo "FAIL thor-a (help): helpcheck didn't run"; fail=1; }
grep 'helpcheck .*OVERFLOW' "$OUT/thor-a-help.log" | grep -i 'night\|colour filter\|refresh\|pixel shift\|bottom screen in games\|brightness' | sed 's/^banana-ui: helpcheck /FAIL thor-a (help): too long: /' | grep . && fail=1

# A1/A9 in games: the tint as the CRTC's colour matrix (CTM) on a lease of the menu's device; its conversion
# unit-tested (the display's side can't be tried here)
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Ta/rft/nightlight-test" "$HERE/tests/nightlight-test.cpp" "$HERE/src/nightlight.cpp" 2> "$OUT/thor-a-nlt-build.log" &&
    "$Ta/rft/nightlight-test" > "$OUT/thor-a-nlt.log" 2>&1 && grep -q 'nightlight-test: all passed' "$OUT/thor-a-nlt.log" ||
    { echo "FAIL thor-a (nightlight-test): $(tail -3 "$OUT/thor-a-nlt-build.log" "$OUT/thor-a-nlt.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }

# A5: the external display's picture: the top screen's canvas fitted into a monitor's mode (the DRM side can't be
# tried here)
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Ta/rft/external-test" "$HERE/tests/external-test.cpp" "$HERE/src/panelfit.cpp" 2> "$OUT/thor-a-ext-build.log" &&
    "$Ta/rft/external-test" > "$OUT/thor-a-ext.log" 2>&1 && grep -q 'external-test: all passed' "$OUT/thor-a-ext.log" ||
    { echo "FAIL thor-a (external-test): $(tail -3 "$OUT/thor-a-ext-build.log" "$OUT/thor-a-ext.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }

# A4: Screens in the menu. Top only darkens the bottom screen now and at the menu's start (backlight off 1, through
# the tool: a stand-in that logs here), Both lights it again where it was darkened; and the quick menu's Bottom screen
# tile over a game whose system game.d/20-screens kept (gba): Auto, Lit, Dark in turn, kept as bottom_in_games.gba
printf '#!/bin/sh\necho "$*" >> "%s/backlight.log"\n[ "$1" = off ] && touch "%s/run/backlight-off-$2"\n[ "$1" = on ] && rm -f "%s/run/backlight-off-$2"\nexit 0\n' "$Ta" "$Ta" "$Ta" > "$Ta/libexec/backlight"; chmod +x "$Ta/libexec/backlight"
rm -f "$Ta/backlight.log"
ta_run screens "section Display & sound; rowkey screens; rowstate; press right; rowstate; press right; rowstate; press right; rowstate"
ta_check screens 'rowstate: .*|Screens in the menu|screens|.*|Top only|choice'
ta_check screens 'rowstate: .*|Screens in the menu|screens|.*|Bottom only|choice'
[ "$(tr '\n' ',' < "$Ta/backlight.log" 2>/dev/null)" = "off 1,off 0,on 1,on 0," ] || { echo "FAIL thor-a (screens): the backlight tool got '$(tr '\n' ',' < "$Ta/backlight.log" 2>/dev/null)', not 'off 1,off 0,on 1,on 0,'"; fail=1; }
echo "screens = top" >> "$Ta/data/settings.conf"; rm -f "$Ta/backlight.log"
ta_run screens2 "home 0; wait 100"
sed -i '/^screens *=/d' "$Ta/data/settings.conf"
grep -qx 'off 1' "$Ta/backlight.log" 2>/dev/null || { echo "FAIL thor-a (screens): top only didn't darken the bottom screen at the menu's start"; fail=1; }
echo gba > "$Ta/run/screens-game"
ta_run bottomtile "quick Banana Kart DS.nds; quickstate; quicktile bottom_screen; quickstate; press a; quickstate; press a; quickstate; press a; quickstate"
rm -f "$Ta/run/screens-game" "$Ta/run/backlight-off-1"
ta_check bottomtile 'quickstate: .* bottom_screen=auto'
ta_check bottomtile 'quickstate: sel=[0-9]* .* bottom_screen=on'
ta_check bottomtile 'quickstate: sel=[0-9]* .* bottom_screen=off'
grep -q '^bottom_in_games.gba *= *auto' "$Ta/data/settings.conf" || { echo "FAIL thor-a (bottom tile): bottom_in_games.gba isn't back at auto"; fail=1; }
sed -i '/^bottom_in_games/d' "$Ta/data/settings.conf"
# A2's rest: Settings' brightness through the tool (backlight set <screen> <level>), not /sys itself
rm -f "$Ta/backlight.log"; echo "500 500" > "$Ta/data/backlight"
ta_run brighttool "quick Banana Kart DS.nds; press left"
grep -qx 'set 0 400' "$Ta/backlight.log" 2>/dev/null || { echo "FAIL thor-a (brightness): the backlight tool wasn't asked 'set 0 400' ($(tr '\n' ',' < "$Ta/backlight.log" 2>/dev/null))"; fail=1; }
rm -f "$Ta/libexec/backlight" "$Ta/backlight.log"

# A3's rest: the quick menu's Refresh rate tile over a game (where refresh-for is: a stand-in here) steps the
# system's -> 60 -> 120 for this game, kept in per-game-refresh.conf for the launchers (refresh-for's own checks:
# system/tests/refresh-for-test.sh)
printf '#!/bin/sh\nexit 0\n' > "$Ta/libexec/refresh-for"; chmod +x "$Ta/libexec/refresh-for"
rm -f "$Ta/data/per-game-refresh.conf"
ta_run refreshtile "quick Banana Kart DS.nds; quickstate; quicktile refresh; press a; quickstate; press a; quickstate"
rm -f "$Ta/libexec/refresh-for"
ta_check refreshtile 'quickstate: sel=0 .* refresh=system'
ta_check refreshtile 'quickstate: .* refresh=60'
ta_check refreshtile 'quickstate: .* refresh=120'
grep -qx 'Banana Kart DS.nds = 120' "$Ta/data/per-game-refresh.conf" 2>/dev/null || { echo "FAIL thor-a (refresh tile): per-game-refresh.conf has '$(cat "$Ta/data/per-game-refresh.conf" 2>/dev/null)'"; fail=1; }
rm -f "$Ta/data/per-game-refresh.conf"

# A8's rest: the screensaver over a game held under the Home menu: its input rule unit-tested (the Home menu
# itself runs only with a game, not headless); the menu's own saver checks are run.sh's thor-saver
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Ta/rft/saver-test" "$HERE/tests/saver-test.cpp" 2> "$OUT/thor-a-svt-build.log" &&
    "$Ta/rft/saver-test" > "$OUT/thor-a-svt.log" 2>&1 && grep -q 'saver-test: all passed' "$OUT/thor-a-svt.log" ||
    { echo "FAIL thor-a (saver-test): $(tail -3 "$OUT/thor-a-svt-build.log" "$OUT/thor-a-svt.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }

# A5's rest: docked. A monitor on a DisplayPort connector as sysfs says (a made-up /sys), and what docking does: the
# menu keeps run/docked (bananad's "no idle sleep while docked" reads it), and the handheld's screens as Handheld
# screens when docked says (dim: backlight push/pop "docked"; off: both off and on again), through a stand-in tool
mkdir -p "$Ta/dsys/class/drm/card0-DP-1" "$Ta/dsys/class/drm/card0-DSI-1"
echo connected > "$Ta/dsys/class/drm/card0-DP-1/status"; echo connected > "$Ta/dsys/class/drm/card0-DSI-1/status"
printf '#!/bin/sh\necho "$*" >> "%s/backlight.log"\nexit 0\n' "$Ta" > "$Ta/libexec/backlight"; chmod +x "$Ta/libexec/backlight"
rm -f "$Ta/backlight.log" "$Ta/run/docked"
echo "docked_screens = dim" >> "$Ta/data/settings.conf"
ta_run dock "docked 1; docked 1" BANANA_SYS="$Ta/dsys"
ta_check dock 'docked 1 (a monitor connected)'
[ "$(cat "$Ta/run/docked" 2>/dev/null)" = dim ] || { echo "FAIL thor-a (docked): run/docked isn't kept ($(cat "$Ta/run/docked" 2>/dev/null))"; fail=1; }
ta_run undock "docked 0" BANANA_SYS="$Ta/dsys"
[ -e "$Ta/run/docked" ] && { echo "FAIL thor-a (docked): run/docked left after undocking"; fail=1; }
sed -i '/^docked_screens/d' "$Ta/data/settings.conf"; echo "docked_screens = off" >> "$Ta/data/settings.conf"
echo disconnected > "$Ta/dsys/class/drm/card0-DP-1/status"
ta_run dock2 "docked 1; docked 0" BANANA_SYS="$Ta/dsys"
ta_check dock2 'docked 1 (a monitor not connected)'
[ "$(tr '\n' ',' < "$Ta/backlight.log" 2>/dev/null)" = "push docked 100 100,pop docked,off 0,off 1,on 0,on 1," ] ||
    { echo "FAIL thor-a (docked): the tool got '$(tr '\n' ',' < "$Ta/backlight.log" 2>/dev/null)'"; fail=1; }
sed -i '/^docked_screens/d' "$Ta/data/settings.conf"; rm -f "$Ta/libexec/backlight" "$Ta/backlight.log" "$Ta/run/docked"
ta_run dockrow "section Display & sound; rowkey docked_screens; rowstate"
ta_check dockrow 'rowstate: .*|Handheld screens when docked|docked_screens|.*|Lit|choice'

# A11: a picture of your own behind each screen (banana/wallpapers on the card, the data folder's): the top's set,
# the top screen redder than without it (the picture dimmed behind the theme), the bottom one untouched; the row
# lists the picture by its name
mkdir -p "$Ta/data/wallpapers"; convert -size 400x300 xc:'#ff2020' "$Ta/data/wallpapers/sky.png" 2>/dev/null
ta_nl; echo "wallpaper_top = sky.png" >> "$Ta/data/settings.conf"
ta_run wall "home 0; wait 600; shot wall; section Display & sound; rowkey wallpaper_top; rowstate" TZ=UTC
sed -i '/^wallpaper_/d' "$Ta/data/settings.conf"; rm -rf "$Ta/data/wallpapers"
ta_check wall 'rowstate: .*|Top wallpaper|wallpaper_top|.*|sky|choice'
wr0=$(convert "$OUT/thor-a-nl0-top.png" -format '%[fx:int(1000*mean.r)]' info: 2>/dev/null)
wr1=$(convert "$OUT/thor-a-wall-top.png" -format '%[fx:int(1000*mean.r)]' info: 2>/dev/null)
[ "${wr1:-0}" -gt $(( ${wr0:-0} + 40 )) ] 2>/dev/null || { echo "FAIL thor-a (wallpaper): the top screen isn't redder with the picture behind it ($wr0 -> $wr1)"; fail=1; }
# a picture put in banana/wallpapers while the menu runs is on the rows the next time Settings opens (they were made
# once, at the menu's start: the Thor's owner's new picture showed only after a restart, 2026-11-29)
rm -rf "$Ta/data/wallpapers"; mkdir -p "$Ta/data/wallpapers"
( sleep 2; convert -size 64x64 xc:'#203040' "$Ta/data/wallpapers/later.png" 2>/dev/null ) &
ta_run wall2 "home 0; section Display & sound; rowkey wallpaper_top; rowstate; sleep 4000; press b; press b; section Display & sound; rowkey wallpaper_top; press right; rowstate" TZ=UTC
wait
sed -i '/^wallpaper_/d' "$Ta/data/settings.conf"; rm -rf "$Ta/data/wallpapers"
ta_check wall2 'rowstate: .*|Top wallpaper|wallpaper_top|.*|later|choice'
[ "$(compare -metric AE "$OUT/thor-a-wall-bot.png" "$OUT/thor-a-nl0-bot.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] || { echo "FAIL thor-a (wallpaper): the bottom screen changed with the top's picture"; fail=1; }

# A3: the per-system rate in games, Display & sound > Refresh rate in games: a system's row steps Its own -> 60 Hz and
# keeps refresh.<system> for refresh-for (whose own reading of it is system/tests/refresh-for-test.sh)
ta_run refreshsys "section Refresh rate in games; rowkey refresh.gba; rowstate; press right; rowstate"
ta_check refreshsys 'rowstate: .*|Game Boy Advance|refresh.gba|.*|Its own|choice'
ta_check refreshsys 'rowstate: .*|Game Boy Advance|refresh.gba|.*|60 Hz|choice'
grep -q '^refresh.gba *= *60' "$Ta/data/settings.conf" || { echo "FAIL thor-a (refresh per system): refresh.gba = 60 wasn't kept"; fail=1; }
sed -i '/^refresh\./d' "$Ta/data/settings.conf"

# Text size Large (E11's rnds::textScale, which replaced A10's own Thor sizes): the top screen's explanations at the
# first step where they fit (logged before the scale: 20 px, drawn at 23), stepping down where a long one wouldn't (so
# nothing overflows that didn't at Normal); a page's top screen differs
echo "text_size = large" >> "$Ta/data/settings.conf"
ta_run helplarge "home 0; helpcheck"
ta_run textlarge "section Display & sound; rowkey text_size; shot tlarge"
sed -i '/^text_size/d' "$Ta/data/settings.conf"
ta_run textnormal "section Display & sound; rowkey text_size; shot tnormal"
[ "$(grep -c 'fits at 20 px' "$OUT/thor-a-helplarge.log")" -gt 100 ] || { echo "FAIL thor-a (text size): few explanations at Large's first step ($(grep -c 'fits at 20 px' "$OUT/thor-a-helplarge.log"))"; fail=1; }
[ "$(grep -c 'OVERFLOW' "$OUT/thor-a-helplarge.log")" = "$(grep -c 'OVERFLOW' "$OUT/thor-a-help.log")" ] || { echo "FAIL thor-a (text size): Large overflows where Normal doesn't"; fail=1; }
[ "$(compare -metric AE "$OUT/thor-a-tlarge-top.png" "$OUT/thor-a-tnormal-top.png" null: 2>&1 | awk '{ printf "%d", $1 }')" -gt 1000 ] 2>/dev/null || { echo "FAIL thor-a (text size): Large didn't change the top screen's explanation"; fail=1; }
# (and the rows on the bottom screen: Large letters, the row in the same place: the label's lines taller)
[ "$(compare -metric AE "$OUT/thor-a-tlarge-bot.png" "$OUT/thor-a-tnormal-bot.png" null: 2>&1 | awk '{ printf "%d", $1 }')" -gt 1000 ] 2>/dev/null || { echo "FAIL thor-a (text size): Large didn't change the rows"; fail=1; }

# Night light during a game: Display::retintGame (the tints the clock asks for while a game holds a lease) unit-tested
# without a display; the CRTC side is a Thor's
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" $(pkg-config --cflags libdrm) -o "$Ta/rft/retint-test" "$HERE/tests/retint-test.cpp" "$HERE/src/kms.cpp" "$HERE/src/demorec.cpp" "$HERE/src/nightlight.cpp" \
    "$HERE/src/panelfit.cpp" "$HERE/src/refresh.cpp" "$HERE/src/colors.cpp" $(pkg-config --libs libdrm) 2> "$OUT/thor-a-rtt-build.log" &&
    "$Ta/rft/retint-test" > "$OUT/thor-a-rtt.log" 2>&1 && grep -q 'retint-test: all passed' "$OUT/thor-a-rtt.log" ||
    { echo "FAIL thor-a (retint-test): $(tail -3 "$OUT/thor-a-rtt-build.log" "$OUT/thor-a-rtt.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }

# Files' preview: a picture under the cursor (the screenshot taken above, in screenshots/nds) shown on the top screen
# with its name; up in screenshots (a folder under the cursor) the top screen is Files' own again
ta_run fmpic "filesat $Ta/screenshots/nds; wait 300; shot fmpic; press b; wait 100; shot fmdir"
fp1=$(convert "$OUT/thor-a-fmpic-top.png" -crop 720x820+600+80 -format '%[fx:int(1000*mean)]' info: 2>/dev/null)
fp2=$(convert "$OUT/thor-a-fmdir-top.png" -crop 720x820+600+80 -format '%[fx:int(1000*mean)]' info: 2>/dev/null)
[ "${fp1:-0}" -gt 25 ] && [ "${fp2:-99}" -lt 15 ] || { echo "FAIL thor-a (files preview): the picture isn't on the top screen ($fp1), or stays on a folder ($fp2)"; fail=1; }
# (Games on the monitor when docked: its row; the lease itself, Display::lease, needs a display)
ta_run gamesmon "section Display & sound; rowkey games_on_monitor; rowstate"
ta_check gamesmon 'rowstate: .*|Games on the monitor when docked|games_on_monitor|.*|Off|choice'

# (the RG DS's brightness steps write the panel themselves, no tool forked on every step, unless a level is pushed)
printf '#!/bin/sh\necho "$*" >> "%s/backlight.log"\nexit 0\n' "$Ta" > "$Ta/libexec/backlight"; chmod +x "$Ta/libexec/backlight"
rm -f "$Ta/backlight.log" "$Ta/run/backlight-push"; echo "500 500" > "$Ta/data/backlight"
ta_run rgdsbright "section Display & sound; rowkey top; press left" BANANA_BOARD=rgds
[ -s "$Ta/backlight.log" ] && { echo "FAIL thor-a (rgds brightness): the tool was run on an RG DS ($(tr '\n' ',' < "$Ta/backlight.log"))"; fail=1; }
echo "saver 300 300" > "$Ta/run/backlight-push"
ta_run rgdsbright2 "section Display & sound; rowkey top; press left" BANANA_BOARD=rgds
grep -q '^set 0 ' "$Ta/backlight.log" 2>/dev/null || { echo "FAIL thor-a (rgds brightness): a pushed level present, the tool wasn't asked"; fail=1; }
rm -f "$Ta/libexec/backlight" "$Ta/backlight.log" "$Ta/run/backlight-push"

# Text size Large in Files (its rows on the bottom screen, its page's explanation on the top) and in the first-time
# setup (a slide's explanation, where it fits above the slide's own rows): each differs from Normal
echo "text_size = large" >> "$Ta/data/settings.conf"
ta_run fmlarge "filesat $Ta/screenshots; wait 200; shot fmlarge; setup; wait 200; shot sularge"
sed -i '/^text_size/d' "$Ta/data/settings.conf"
ta_run fmnormal "filesat $Ta/screenshots; wait 200; shot fmnormal; setup; wait 200; shot sunormal"
ta_bigger() { [ "$(compare -metric AE "$OUT/thor-a-$1.png" "$OUT/thor-a-$2.png" null: 2>&1 | awk '{ printf "%d", $1 }')" -gt 500 ] 2>/dev/null || { echo "FAIL thor-a (text size): $3 not larger at Large"; fail=1; }; }
ta_bigger fmlarge-bot fmnormal-bot "Files' rows"
ta_bigger fmlarge-top fmnormal-top "Files' explanation"
ta_bigger sularge-top sunormal-top "the setup's explanation"

# A7: recording the menu's screens. The composition and YUV unit-tested; then the menu's own picture through the
# host's FFmpeg (the image's is the same program, every native encoder, no libswscale: the frames go as YUV): an
# MPEG-4 file in recordings on the card at half size (960 x 1106 here) with the menu's top screen in it; no frames
# while a game runs (run/game.pid); a missing FFmpeg is said, not crashed on
${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Ta/rft/screenrec-test" "$HERE/tests/screenrec-test.cpp" "$HERE/src/screenrec.cpp" -lpthread 2> "$OUT/thor-a-srt-build.log" &&
    "$Ta/rft/screenrec-test" > "$OUT/thor-a-srt.log" 2>&1 && grep -q 'screenrec-test: all passed' "$OUT/thor-a-srt.log" ||
    { echo "FAIL thor-a (screenrec-test): $(tail -3 "$OUT/thor-a-srt-build.log" "$OUT/thor-a-srt.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
if command -v ffmpeg >/dev/null && command -v ffprobe >/dev/null; then
    rm -rf "$Ta/recordings"
    ta_run rec "home 0; wait 600; record start; shot recshot; record frame; wait 500; record frame; record stop"
    ta_check rec 'record: stopped, [1-9][0-9]* frames, 960x1106, saved'
    rf=$(ls "$Ta/recordings/"*.mp4 2>/dev/null | head -n 1)
    [ "$(ffprobe -v error -show_entries stream=codec_name,width,height -of csv=p=0 "$rf" 2>/dev/null)" = "mpeg4,960,1106" ] || { echo "FAIL thor-a (recording): '$rf' isn't a 960x1106 MPEG-4 video"; fail=1; }
    ffmpeg -v error -i "$rf" -frames:v 1 -y "$Ta/rft/recframe.png" 2>/dev/null
    rm1=$(convert "$Ta/rft/recframe.png" -crop 960x540+0+0 -format '%[fx:int(1000*mean.r)]' info: 2>/dev/null)
    rm0=$(convert "$OUT/thor-a-recshot-top.png" -format '%[fx:int(1000*mean.r)]' info: 2>/dev/null)
    [ -n "$rm1" ] && [ "$rm1" -gt 3 ] && [ $(( rm1 - rm0 )) -lt 15 ] && [ $(( rm0 - rm1 )) -lt 15 ] || { echo "FAIL thor-a (recording): its first frame isn't the menu's top screen (red $rm1, the screen's $rm0)"; fail=1; }
    rm -rf "$Ta/recordings"; : > "$Ta/run/game.pid"
    ta_run recgame "home 0; record start; record frame; wait 500; record stop"
    rm -f "$Ta/run/game.pid"
    ta_check recgame 'record: stopped, 0 frames'
else echo "thor-a: no ffmpeg/ffprobe here: the recording's file checks skipped"; fi
# (an FFmpeg that goes away - a full card, an encoder's error: a stand-in that ends at once with 1 - is a failure, not
# "saved")
printf '#!/bin/sh\nexit 1\n' > "$Ta/rft/ffmpeg-dies"; chmod +x "$Ta/rft/ffmpeg-dies"
ta_run recdies "home 0; record start; record frame; record stop" BANANA_FFMPEG="$Ta/rft/ffmpeg-dies"
ta_check recdies 'record: stopped, 0 frames, 960x1106, failed'
ta_run recnone "home 0; record start" BANANA_FFMPEG=/nonexistent/ffmpeg
ta_check recnone 'record: /nonexistent/ffmpeg: No such file'
# the Thor's sideload has no ffmpeg program, only FFmpeg's libraries (ROCKNIX's, which the menu's videos use): there the
# recording is encoded in-process (BANANA_VIDEO builds). Before 2026-11-29 the row did nothing on the Thor but log
# "ffmpeg: No such file or directory". A red top screen recorded: an MPEG-4 MP4 of the half-size picture, red on top
if pkg-config --exists libavcodec libavformat libavutil 2>/dev/null && command -v ffprobe >/dev/null; then
    rm -rf "$Ta/rft/lav"; mkdir -p "$Ta/rft/lav/roms"
    ${CXX:-g++} -std=c++17 -O1 -DBANANA_VIDEO -I"$HERE/src" $(pkg-config --cflags libavcodec libavformat libavutil) -o "$Ta/rft/screenrec-libav-test" \
        "$HERE/tests/screenrec-libav-test.cpp" "$HERE/src/screenrec.cpp" $(pkg-config --libs libavcodec libavformat libavutil) -lpthread 2> "$OUT/thor-a-srl-build.log" &&
        "$Ta/rft/screenrec-libav-test" "$Ta/rft/lav/roms" > "$OUT/thor-a-srl.log" 2>&1 ||
        { echo "FAIL thor-a (in-process recording): $(tail -3 "$OUT/thor-a-srl-build.log" "$OUT/thor-a-srl.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
    lf=$(sed -n 's/^screenrec-libav-test: .* \(\/.*\.mp4\)$/\1/p' "$OUT/thor-a-srl.log")
    [ "$(ffprobe -v error -show_entries stream=codec_name,width,height -of csv=p=0 "$lf" 2>/dev/null)" = "mpeg4,320,368" ] ||
        { echo "FAIL thor-a (in-process recording): '$lf' isn't a 320x368 MPEG-4 video: $(ffprobe -v error -show_entries stream=codec_name,width,height -of csv=p=0 "$lf" 2>&1 | head -2)"; fail=1; }
    ffmpeg -v error -i "$lf" -frames:v 1 -y "$Ta/rft/lav/f.png" 2>/dev/null
    lr=$(convert "$Ta/rft/lav/f.png" -crop 320x170+0+0 -format '%[fx:int(1000*mean.r)]' info: 2>/dev/null)
    [ -n "$lr" ] && [ "$lr" -gt 800 ] || { echo "FAIL thor-a (in-process recording): its top isn't red (red $lr)"; fail=1; }
else echo "thor-a: no FFmpeg development files or ffprobe here: the in-process recording's check skipped"; fi

# (Files' preview reads a picture's size from its header first: one too large, 12000 x 9000 here, is never decoded)
mkdir -p "$Ta/bigpic"; convert -size 12000x9000 xc:'#203040' "$Ta/bigpic/huge.png" 2>/dev/null
ta_run fmhuge "filesat $Ta/bigpic; wait 200; shot fmhuge"
ta_check fmhuge 'huge.png is 12000x9000: too large for a preview, not decoded'
rm -rf "$Ta/bigpic"
