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
