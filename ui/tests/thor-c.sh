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
tc_run controls "home 0; section System; press up; rowstate; controls; padaxis 0 900 -1800 1800; padaxis 1 -1800 -1800 1800; \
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
tc_run controls-rgds "home 0; section System; press up; rowstate" BANANA_BOARD=rgds
tc_not controls-rgds 'controls_page'
