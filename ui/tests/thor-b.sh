# The AYN Thor against Android, stream B: battery, charging, heat, speed (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh b. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Tb); the PNGs and logs are $OUT/thor-b-*.
Tb=$OUT/thor-b-fx
rm -rf "$Tb"; "$HERE/tests/fixture.sh" "$Tb" >/dev/null
mkdir -p "$Tb/run" "$Tb/ds" "$Tb/libexec"
[ ! -f "$Tb/data/settings.conf" ] || sed -i '/^theme *=/d' "$Tb/data/settings.conf"
touch "$Tb/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Tb/handheld"; chmod +x "$Tb/handheld"
# tb_run <name> <script> [VAR=value ...]: the log in $OUT/thor-b-<name>.log (stand-in tools go in $Tb/libexec,
# which BANANA_LIBEXEC names)
tb_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Tb/data/wifi.conf" BANANA_RUN="$Tb/run" BANANA_DS_ROOT="$Tb/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Tb/handheld" BANANA_LIBEXEC="$Tb/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-b-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Tb/roms" --data "$Tb/data" --script "$scr" 2> "$OUT/thor-b-$n.log" || { echo "FAIL thor-b: banana-ui ($n) exited $?"; fail=1; }
}
tb_check() { grep -q -- "$2" "$OUT/thor-b-$1.log" || { echo "FAIL thor-b ($1): no '$2'"; fail=1; }; }
tb_not() { if grep -q -- "$2" "$OUT/thor-b-$1.log"; then echo "FAIL thor-b ($1): '$2'"; fail=1; fi; }

# (the stream's checks go below)
