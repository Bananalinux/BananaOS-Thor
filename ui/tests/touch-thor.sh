# The bottom touchscreen on the AYN Thor under ROCKNIX (sourced by run.sh: $OUT, $HERE and $fail are its; guide
# docs/cloud/07-touch-mapping-tests.md). Taps go in as the kernel sends them - type-B evdev events with the Thor's
# range, ABS_MT_POSITION_X 0..1239 and ABS_MT_POSITION_Y 0..1079 - through the real reader (input.cpp) and the device's
# mapping (main.cpp's touchToMenu, the headless "evtouch"), and must select the Peel tile drawn under the finger.
#
# Where the finger is, in the touchscreen's numbers: sway maps bottom_touchscreen to DSI-1 (ROCKNIX's 111-sway-init,
# map_to_output) and wlroots turns a touch on a mapped output by that output's transform (wlr_cursor.c,
# apply_output_transform; DSI-1 is "transform 90"): a point at (lx, ly) of the upright 1240x1080 screen, as fractions,
# is what the touchscreen reports at (nx, ny) = (ly, 1 - lx). ROCKNIX's own apps get their touches through that, so the
# evdev numbers for a spot on the screen are these. The menu learns the outputs' transforms from sway's get_outputs
# (kms_sdl.cpp); headless, BANANA_TOUCH_TRANSFORM=90,90 says what sway says on the Thor (both outputs "transform 90").
TT=$OUT/touch-thor; rm -rf "$TT"; "$HERE/tests/fixture.sh" "$TT" >/dev/null
echo "setup 2" > "$TT/data/setup-done"
[ ! -f "$TT/data/settings.conf" ] || sed -i '/^theme *=/d' "$TT/data/settings.conf"
echo "theme = user:peel" >> "$TT/data/settings.conf"
# tt_raw <x> <y>: the Thor's bottom touchscreen's raw numbers for the screen's pixel (x, y) (of 1240x1080)
tt_raw() { awk -v x="$1" -v y="$2" 'BEGIN { printf "%d %d", (y + 0.5) * 1240 / 1080, (1 - (x + 0.5) / 1240) * 1080 }'; }
tt_run() {
    n=$1; scr=$2; shift 2
    env BANANA_NOW=0 BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 "$@" \
        "$HERE/banana-ui" --headless "$OUT/touch-thor-$n-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$TT/roms" --data "$TT/data" --script "$scr" 2> "$OUT/touch-thor-$n.log" || { echo "FAIL touch-thor: banana-ui ($n) exited $?"; fail=1; }
}
tt_check() { grep -q -- "$2" "$OUT/touch-thor-$1.log" || { echo "FAIL touch-thor ($1): no '$2' ($(grep -m1 "^banana-ui: evtouch $3" "$OUT/touch-thor-$1.log" | cut -c 12-))"; fail=1; }; }

# Peel's home on the bottom screen (1240x1080): two rows of four system tiles, their centres in the screen's pixels
# (tests/out/touch-thor-tiles-bot.png), and the system each one is (the fixture's order: DS, GBA, GB, SNES, then
# Bshare, Files, Favourites, Recent). Each tile tapped from another one selected: it becomes the selection, the home
# stays (a tap on the selected tile would open it: never a game started here)
tiles="175:163:0 471:163:1 767:163:2 1063:163:3 175:460:4 471:460:5 767:460:6 1063:460:7"
scr="home 0; wait 900; frame; shot tiles"
for t in $tiles; do
    IFS=: read -r x y i <<EOF
$t
EOF
    from=$(( i == 0 ? 1 : 0 ))
    scr="$scr; home $from; frame; evtouch $(tt_raw "$x" "$y")"
done
tt_run tiles "$scr" BANANA_EVTOUCH_RANGE=1239x1079 BANANA_TOUCH_TRANSFORM=90,90
for t in $tiles; do
    IFS=: read -r x y i <<EOF
$t
EOF
    r=$(tt_raw "$x" "$y")
    tt_check tiles "evtouch $r: canvas [0-9]* [0-9]*, used, view 0 sys $i " "$r"
done
# the hint bar's gear (Settings, at 312,992) and the black between the grid and the bar (620,760: nothing there)
gear=$(tt_raw 312 992); empty=$(tt_raw 620 760)
tt_run bar "home 0; wait 900; frame; evtouch $empty; frame; evtouch $gear" BANANA_EVTOUCH_RANGE=1239x1079 BANANA_TOUCH_TRANSFORM=90,90
tt_check bar "evtouch $empty: canvas [0-9]* [0-9]*, unused, view 0 sys 0 " "$empty"
tt_check bar "evtouch $gear: settings" "$gear"

# the RG DS and RG DS Plus (one canvas size for both screens, upright, their touchscreens' range the panel's): no turn
# and no fit, the raw numbers are the canvas's own
for size in 640x480 1024x768; do
    w=${size%x*}; h=${size#*x}; x=$((w / 6)); y=$((h * 5 / 12)); x2=$((w - 7)); y2=$((h - 5))
    BANANA_NOW=0 BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
    "$HERE/banana-ui" --headless "$OUT/touch-rgds-$size-" --size "$size" --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" \
        --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$TT/roms" --data "$TT/data" \
        --script "home 0; wait 300; frame; evtouch $x $y; home 0; frame; evtouch $x2 $y2" 2> "$OUT/touch-rgds-$size.log" ||
        { echo "FAIL touch-rgds $size: banana-ui exited $?"; fail=1; }
    for p in "$x $y" "$x2 $y2"; do
        grep -q "evtouch $p: canvas $p," "$OUT/touch-rgds-$size.log" ||
            { echo "FAIL touch-rgds $size: a raw $p isn't the canvas's $p ($(grep -m1 "evtouch $p" "$OUT/touch-rgds-$size.log"))"; fail=1; }
    done
done
