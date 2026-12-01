# The game launch animation (launchfx.h; Display & sound > Launch animation, on by default on a Thor) on Thor OLED
# (sourced by run.sh after setup-thor.sh: $OUT, $HERE, $FX and $fail are its). Its first frame takes the case from where
# the menu drew it, the case comes forward and the rest goes black, it ends black and the game's launch follows; A and
# B skip it; off, the launch is the theme's own (the menu leaves, the game at its 290 ms) and no animation is drawn.
# The PNGs are $OUT/thor-launch-*.png
TL=$OUT/thor-launch; rm -rf "$TL"; mkdir -p "$TL/data" "$TL/roms/nds/media/box"
cp -r "$FX/data/." "$TL/data/"; echo "setup 2" > "$TL/data/setup-done"; echo "theme = user:thor-oled" >> "$TL/data/settings.conf"
# (the card's settings.conf as an RG DS's template wrote it says off: a Thor's own card has no word of it, and gets the
# board's default)
[ ! -f "$TL/data/settings.conf" ] || sed -i '/^launch_animation *=/d' "$TL/data/settings.conf"
head -c 4096 /dev/zero > "$TL/roms/nds/A Case.nds"
# (a DS cover: its case's front is wider than tall)
convert -size 566x500 gradient:'#ff7a3d'-'#5b1d8f' "$TL/roms/nds/media/box/A Case.png" 2>/dev/null
# tl_run <name> <script> [env...]: the log in $OUT/thor-launch-<name>.log
tl_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_CHECK=0 BANANA_SCRAPE=/bin/true "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-launch-$n-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$TL/roms" --data "$TL/data" --script "$scr" 2> "$OUT/thor-launch-$n.log" || { echo "FAIL thor launch: banana-ui ($n) exited $?"; fail=1; }
}
tl_check() { grep -q -- "$2" "$OUT/thor-launch-$1.log" || { echo "FAIL thor launch ($1): no '$2'"; fail=1; }; }
tl_not() { if grep -q -- "$2" "$OUT/thor-launch-$1.log"; then echo "FAIL thor launch ($1): '$2'"; fail=1; fi; }
tl_px() { convert "$OUT/thor-launch-$1.png" -format "%[fx:int(255*p{$2,$3}.r)] %[fx:int(255*p{$2,$3}.g)] %[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }
tl_mean() { convert "$OUT/thor-launch-$1.png" -colorspace gray -format '%[fx:int(1000*mean)]' info: 2>/dev/null; }
# on (the Thor's default): the press, then the animation from the menu's own frame (t 0: the case where it stood, the
# rest as it was), the case in front on black (300 ms), the bottom screen black (400 ms), all black at its end, the game
tl_run on "home nds; wait 2400; shot menu; press a; wait 140; shot t0; wait 300; shot t300; wait 100; shot t400; wait 300; shot t700; fxbench; wait 300; shot t1000; wait 40"
tl_check on "launchfx: start: case (ds, nds), its pictures ready"
tl_check on "shot t300 (launchfx at 300 ms"
tl_check on "launchfx: played (1020 ms)"
grep -A1 "launchfx: played" "$OUT/thor-launch-on.log" | grep -q "launch 0: .*A Case.nds" || { echo "FAIL thor launch (on): the game isn't launched after the animation"; fail=1; }
tl_not on "launch 0: .*shot t300"
# (the first frame on the top screen is the menu's, pixel for pixel: the case not moved, nothing gone yet)
d=$(compare -metric AE -fuzz 1% "$OUT/thor-launch-on-menu-top.png" "$OUT/thor-launch-on-t0-top.png" null: 2>&1); d=${d%% *}; d=${d%%.*}
[ "${d:-999999}" -lt 100 ] || { echo "FAIL thor launch (on): its first frame isn't the menu's ($d px differ)"; fail=1; }
set -- $(tl_px on-t300-top 960 540); [ $(( ${1:-0} + ${2:-0} + ${3:-0} )) -gt 150 ] || { echo "FAIL thor launch (on): no case in the middle at 300 ms ($*)"; fail=1; }
[ "$(tl_px on-t300-top 1880 1040)" = "0 0 0" ] || { echo "FAIL thor launch (on): the rest isn't black at 300 ms ($(tl_px on-t300-top 1880 1040))"; fail=1; }
[ "$(tl_mean on-t400-bot)" = 0 ] || { echo "FAIL thor launch (on): the bottom screen isn't black at 400 ms ($(tl_mean on-t400-bot))"; fail=1; }
[ "$(tl_mean on-t1000-top)" -le 2 ] || { echo "FAIL thor launch (on): not (nearly) black at its end ($(tl_mean on-t1000-top))"; fail=1; }
tl_check on "fxbench: 123 frames"
# A skips it (the game at once), and B; other buttons do nothing to it
tl_run skip "home nds; wait 2400; shot menu; press a; wait 140; wait 200; press down; press a; wait 10"
tl_check skip "press down: the launch animation plays"
tl_check skip "launchfx: skipped at 200 ms"
tl_not skip "launchfx: played"
tl_check skip "launch 0: .*A Case.nds"
tl_run skipb "home nds; wait 2400; shot menu; press a; wait 140; wait 500; press b; wait 10"
tl_check skipb "launchfx: skipped at 500 ms"
tl_check skipb "launch 0: .*A Case.nds"
# off: today's launch (the theme's leave: the menu rises and fades; the game at 290 ms), no animation
printf 'launch_animation = off\n' >> "$TL/data/settings.conf"
tl_run off "home nds; wait 2400; shot menu; press a; wait 120; shot l120; wait 130; shot l250; wait 50; wait 10"
tl_not off "launchfx"
tl_check off "launch 0: .*A Case.nds"
grep -A1 "shot l250" "$OUT/thor-launch-off.log" | grep -q "launch 0:" || { echo "FAIL thor launch (off): the game isn't launched at the theme's 290 ms"; fail=1; }
[ "$(tl_mean off-l250-top)" -lt "$(tl_mean off-menu-top)" ] || { echo "FAIL thor launch (off): the menu didn't fade as it leaves ($(tl_mean off-l250-top) vs $(tl_mean off-menu-top))"; fail=1; }
# (on, the menu stays as it is through the press: the animation takes it from there)
tl_run onpress "home nds; wait 2400; shot menu; press a; wait 120; shot l120"
[ "$(tl_mean onpress-l120-top)" -ge "$(( $(tl_mean onpress-menu-top) - 2 ))" ] || { echo "FAIL thor launch (on): the menu left during the press"; fail=1; }
tl_not onpress "launch 0"
# the setting: Display & sound > Launch animation on a Thor (after the Screensaver), none on the RG DS
tl_run rows "home 0; rows Display & sound"
tl_check rows "rows Display & sound: .*|Screensaver=[^|]*|Launch animation=On,Off|"
tl_run rows-rgds "home 0; rows Display & sound" BANANA_BOARD=rgds
tl_not rows-rgds "Launch animation"
