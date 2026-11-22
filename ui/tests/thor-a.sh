# The AYN Thor against Android, stream A: display and the two screens (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh a. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Ta); the PNGs and logs are $OUT/thor-a-*.
Ta=$OUT/thor-a-fx
rm -rf "$Ta"; "$HERE/tests/fixture.sh" "$Ta" >/dev/null
mkdir -p "$Ta/run" "$Ta/ds" "$Ta/libexec"
[ ! -f "$Ta/data/settings.conf" ] || sed -i '/^theme *=/d' "$Ta/data/settings.conf"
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
