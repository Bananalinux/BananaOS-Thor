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

# B2: Sleep & power > Battery, from a stand-in battery tool (the tool itself: system/tests/battery-test.sh). The page's
# numbers, a day's history drawn, the games' list; the RG DS has no such page
cat > "$Tb/libexec/battery" <<'SH'
#!/bin/sh
case $1 in
info) printf 'percent=72\nstate=Discharging\nhealth=95\ncycles=41\ntemp_c=31.2\nwatts=-3.2\nminutes=214\n' ;;
history) [ -n "$TB_NOHIST" ] && exit 0; i=96; while [ $i -gt 0 ]; do echo "$((1767225600 - i * 900)) $((20 + i * 3 / 4)) -3000 Discharging"; i=$((i - 1)); done ;;
games) [ -n "$TB_NOHIST" ] && exit 0; printf '/roms/psx/Peel Quest.chd\tpsx\t3600\t3900\t7.6\n/roms/gba/Zelda.gba\tgba\t1800\t900\t16.5\n' ;;
sample) echo sample >> "${0%/*}/../battery-samples" ;;
limit-caps) echo limit ;;
limit) echo "limit $2" >> "${0%/*}/../battery-calls" ;;
esac
SH
chmod +x "$Tb/libexec/battery"
tb_run battery "batterypage; shot battery; press down; batterystate; press b; batterystate; rowstate"
tb_check battery "batterypage open: .*health=95 .*percent=72 .*history=96 games=2 sel=0"
tb_check battery "batterystate: .*sel=1"
tb_check battery "batterystate: closed"
tb_run battery-empty "batterypage; shot battery-empty" TB_NOHIST=1
tb_check battery-empty "history=0 games=0"
for s in top bot; do
    [ -f "$OUT/thor-b-battery-$s.png" ] || { echo "FAIL thor-b: no battery-$s.png"; fail=1; }
done
# the graph is drawn: the bottom screen's graph band differs from the one without history
if [ -f "$OUT/thor-b-battery-bot.png" ] && [ -f "$OUT/thor-b-battery-empty-bot.png" ]; then
    # (the graph's band alone, 86-236 of the page's 480 lines: the bars, not the games' rows below)
    d=$(compare -metric AE "$OUT/thor-b-battery-bot.png[1100x320+90+200]" "$OUT/thor-b-battery-empty-bot.png[1100x320+90+200]" null: 2>&1 | cut -d' ' -f1)
    [ "${d%.*}" -gt 20000 ] 2>/dev/null || { echo "FAIL thor-b: the battery page's graph not drawn ($d pixels differ)"; fail=1; }
fi
tb_run battery-rgds "batterypage" BANANA_BOARD=rgds
tb_check battery-rgds "batterypage none"
# B1: Charge limit, where the battery tool says the kernel has one (limit-caps): the row, a change calls "battery limit";
# Battery's row opens the page
D="press down; press down; press down; press down; press down; press down; press down"
tb_run limit "section Sleep & power; $D; rowstate; press left; wait 300; rowstate; press down; rowstate; press right; rowstate; press down; press a; batterystate"
tb_check limit "rowstate: row .*|Charge limit|charge_limit|.*|Full|choice"
tb_check limit "rowstate: row .*|Charge limit|charge_limit|.*|90%|choice"
tb_check limit "batterystate: .*percent=72"
sleep 0.3
grep -qx "limit 90" "$Tb/battery-calls" 2>/dev/null || { echo "FAIL thor-b: no 'battery limit 90' ($(cat "$Tb/battery-calls" 2>/dev/null))"; fail=1; }
grep -q "^charge_limit *= *90" "$Tb/data/settings.conf" || { echo "FAIL thor-b: charge_limit not kept"; fail=1; }
# B5: Battery saver's row (the work is battery saver-check's: system/tests/battery-test.sh)
tb_check limit "rowstate: row .*|Battery saver|battery_saver|.*|Off|choice"
tb_check limit "rowstate: row .*|Battery saver|battery_saver|.*|At 15%|choice"
grep -q "^battery_saver *= *15" "$Tb/data/settings.conf" || { echo "FAIL thor-b: battery_saver not kept"; fail=1; }
# B9: System > Memory from a stand-in /proc and zram (BANANA_PROC, BANANA_SYS): the RAM used, what zram holds
MP=$Tb/proc; mkdir -p "$MP/101" "$MP/202" "$Tb/sys/block/zram0"
printf 'MemTotal:        8388608 kB\nMemFree:          100 kB\nMemAvailable:    5242880 kB\n' > "$MP/meminfo"
printf 'Name:\tretroarch\nVmRSS:\t  900000 kB\n' > "$MP/101/status"; printf 'Name:\tbanana-ui\nVmRSS:\t  120000 kB\n' > "$MP/202/status"
echo "2147483648 536870912 600000000 0 600000000 0 0 0 0" > "$Tb/sys/block/zram0/mm_stat"
M10="press down; press down; press down; press down; press down; press down; press down; press down; press down; press down"
tb_run memory "section System; $M10; rowstate" BANANA_PROC="$MP" BANANA_SYS="$Tb/sys"
tb_check memory "rowstate: row .*|Memory|memory||3.0 of 8.0 GB used, 2.0 GB compressed into 0.5|info"
tb_run memory-rgds "section System; $M10; rowstate" BANANA_BOARD=rgds BANANA_PROC="$MP" BANANA_SYS="$Tb/sys"
tb_not memory-rgds "|Memory|memory|"
