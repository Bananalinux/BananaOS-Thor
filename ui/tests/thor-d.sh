# The AYN Thor against Android, stream D: system, storage, network, notices, access, safety (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh d. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Td); the PNGs and logs are $OUT/thor-d-*.
Td=$OUT/thor-d-fx
rm -rf "$Td"; "$HERE/tests/fixture.sh" "$Td" >/dev/null
mkdir -p "$Td/run" "$Td/ds" "$Td/libexec"
[ ! -f "$Td/data/settings.conf" ] || sed -i '/^theme *=/d' "$Td/data/settings.conf"
touch "$Td/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Td/handheld"; chmod +x "$Td/handheld"
# td_run <name> <script> [VAR=value ...]: the log in $OUT/thor-d-<name>.log (stand-in tools go in $Td/libexec,
# which BANANA_LIBEXEC names)
td_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Td/data/wifi.conf" BANANA_RUN="$Td/run" BANANA_DS_ROOT="$Td/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Td/handheld" BANANA_LIBEXEC="$Td/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-d-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Td/roms" --data "$Td/data" --script "$scr" 2> "$OUT/thor-d-$n.log" || { echo "FAIL thor-d: banana-ui ($n) exited $?"; fail=1; }
}
td_check() { grep -q -- "$2" "$OUT/thor-d-$1.log" || { echo "FAIL thor-d ($1): no '$2'"; fail=1; }; }
td_not() { if grep -q -- "$2" "$OUT/thor-d-$1.log"; then echo "FAIL thor-d ($1): '$2'"; fail=1; fi; }

# (the stream's checks go below)
