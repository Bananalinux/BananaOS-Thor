# The AYN Thor against Android, stream B: battery, charging, heat, speed (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# once ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh b. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Tb); the PNGs and logs are $OUT/thor-b-*.
Tb=$OUT/thor-b-fx
rm -rf "$Tb"; "$HERE/tests/fixture.sh" "$Tb" >/dev/null
mkdir -p "$Tb/run" "$Tb/ds" "$Tb/libexec"
[ ! -f "$Tb/data/settings.conf" ] || sed -i '/^theme *=/d' "$Tb/data/settings.conf"
touch "$Tb/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds" || echo "handheld $*" >> "%s/handheld-calls"\nexit 0\n' "$Tb" > "$Tb/handheld"; chmod +x "$Tb/handheld"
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
tb_run limit "section Sleep & power; rowkey charge_limit; rowstate; press left; wait 300; rowstate; rowkey battery_saver; rowstate; press right; rowstate; rowkey battery_page; press a; batterystate"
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
tb_run memory "section System; rowkey memory; rowstate" BANANA_PROC="$MP" BANANA_SYS="$Tb/sys"
tb_check memory "rowstate: row .*|Memory|memory||3.0 of 8.0 GB used, 2.0 GB compressed into 0.5|info"
tb_run memory-rgds "section System; rowkey memory" BANANA_BOARD=rgds BANANA_PROC="$MP" BANANA_SYS="$Tb/sys"
tb_check memory-rgds "rowkey memory: no such row"

# B3: the fan curve page (Fan, lights & speed > Fan curve): the pad moves the picked point (up: 5 %, R: a degree), the
# last point stays 100 %, X the reference; a tap on a point picks it, elsewhere moves it; Done keeps the curve and
# turns the fan to it (handheld fan custom); the meters from a stand-in sysstat. (The taps: the material look draws
# the 640x480 page scaled and centred on the 1240x1080 screen, so the third point, (377,239) on the page, is (374,181))
printf '#!/bin/sh\necho cpu_c=61\necho gpu_c=57\necho fan_pct=35\necho fan_rpm=4200\n' > "$Tb/libexec/sysstat"; chmod +x "$Tb/libexec/sysstat"
rm -f "$Tb/handheld-calls"; sed -i '/^fan\(_curve\|_ref\)\? *=/d' "$Tb/data/settings.conf"
tb_run fancurve "section Fan, lights & speed; rowkey fan_curve_page; rowstate; press a; fanstate; wait 100; shot fancurve; press up; press r; fanstate; \
    press right; press right; press right; press right; press up; press down; fanstate; press x; fanstate; touch 1 374 181; fanstate; touch 1 331 224; fanstate; press b; fanstate" \
    BANANA_SYSSTAT="$Tb/libexec/sysstat"
tb_check fancurve "rowstate: row .*|Fan curve|fan_curve_page|||page"
tb_check fancurve "fanstate: curve=45:0,55:25,65:45,75:70,85:100 sel=0 ref=mean"
tb_check fancurve "fanstate: curve=46:5,55:25,65:45,75:70,85:100 sel=0 ref=mean"
tb_check fancurve "fanstate: curve=46:5,55:25,65:45,75:70,85:100 sel=4 ref=mean"
tb_check fancurve "fanstate: curve=46:5,55:25,65:45,75:70,85:100 sel=4 ref=cpu"
tb_check fancurve "fanstate: curve=46:5,55:25,65:45,75:70,85:100 sel=2 ref=cpu"
tb_check fancurve "fanstate: curve=46:5,55:25,60:30,75:70,85:100 sel=2 ref=cpu"
tb_check fancurve "fanstate: closed"
grep -q "^fan_curve = 46:5,55:25,60:30,75:70,85:100" "$Tb/data/settings.conf" && grep -q "^fan_ref = cpu" "$Tb/data/settings.conf" && grep -q "^fan = custom" "$Tb/data/settings.conf" ||
    { echo "FAIL thor-b: the fan curve not kept: $(grep '^fan' "$Tb/data/settings.conf" | tr '\n' ' ')"; fail=1; }
sleep 0.3; grep -qx "handheld fan custom" "$Tb/handheld-calls" 2>/dev/null || { echo "FAIL thor-b: no 'handheld fan custom' ($(cat "$Tb/handheld-calls" 2>/dev/null))"; fail=1; }
for s in top bot; do [ -f "$OUT/thor-b-fancurve-$s.png" ] || { echo "FAIL thor-b: no fancurve-$s.png"; fail=1; }; done

# B4: a game's profile page (the game page's Game profile row and the quick menu's tile open it): each row from "As in
# Settings"; Back keeps the choices through game-profile set (a stand-in here)
printf '#!/bin/sh\n[ "$1" = get ] && { echo leds=red; exit 0; }\necho "game-profile $*" >> "%s/profile-calls"\n' "$Tb" > "$Tb/libexec/game-profile"; chmod +x "$Tb/libexec/game-profile"
rm -f "$Tb/profile-calls"
rm -f "$Tb/data/per-game-refresh.conf"
tb_run profile "gameprofile /roms/psx/Peel Quest.chd; shot profile; press right; press right; press down; press down; press down; press left; press down; press right; profilestate; press b; profilestate; quick /roms/psx/Peel Quest.chd; quickstate"
tb_check profile "gameprofile: sel=0 fan=- leds=red leds_level=- brightness=- refresh=-"
tb_check profile "profilestate: sel=4 fan=moderate leds=red leds_level=- brightness=100 refresh=60"
# (the refresh row is stream A's per-game refresh rate: its file, as the quick menu's Refresh rate tile keeps it)
grep -q "Peel Quest.chd.*60" "$Tb/data/per-game-refresh.conf" 2>/dev/null || { echo "FAIL thor-b: the profile's refresh not in per-game-refresh.conf ($(cat "$Tb/data/per-game-refresh.conf" 2>/dev/null))"; fail=1; }
tb_check profile "quickstate: .* profile"
grep -qx "game-profile set /roms/psx/Peel Quest.chd fan=moderate leds=red leds_level= brightness=100" "$Tb/profile-calls" 2>/dev/null ||
    { echo "FAIL thor-b: profile not kept ($(cat "$Tb/profile-calls" 2>/dev/null))"; fail=1; }
for s in top bot; do [ -f "$OUT/thor-b-profile-$s.png" ] || { echo "FAIL thor-b: no profile-$s.png"; fail=1; }; done

# A Steam game's profile (settings_steamprofile.cpp; the tool itself: system/tests/steam-profile-test.sh): from a Steam
# tab entry (ROCKNIX's .desktop), what applies and why from "steam-profile show", every row "Recommended" but the
# owner's own; Back keeps the rows through "set", Y twice resets. A shortcut (id above 2^31) has no profile
cat > "$Tb/libexec/steam-profile" <<SH
#!/bin/sh
case \$1 in
show) printf 'd3d = wined3d (learned)\nfps = 40 (yours)\npreset = balanced (default)\nargs = -force-d3d11 -screen-fullscreen 1 (engine unity)\nengine = unity (curated)\nstep = 1 of 3\nwhy = Unity: D3D11 through DXVK, held to 60 fps. stepped down 1 time(s) after starts that ended early: d3d=wined3d; your own keys over it\n' ;;
*) echo "steam-profile \$*" >> "$Tb/steamprofile-calls" ;;
esac
SH
chmod +x "$Tb/libexec/steam-profile"; rm -f "$Tb/steamprofile-calls"
printf '#!/bin/sh\n' > "$Tb/libexec/pc-perf"; chmod +x "$Tb/libexec/pc-perf"
mkdir -p "$Tb/roms/steam"
printf '[Desktop Entry]\nName=Hollow Knight\nExec=steam steam://rungameid/367520\n' > "$Tb/roms/steam/Hollow Knight.desktop"
printf '[Desktop Entry]\nName=Shortcut\nExec=steam steam://rungameid/12345678901234567\n' > "$Tb/roms/steam/Shortcut.desktop"
tb_run steamprofile "steamprofile $Tb/roms/steam/Hollow Knight.desktop; shot steamprofile; press down; press right; press right; steamprofilestate; press b; steamprofile $Tb/roms/steam/Hollow Knight.desktop; press y; steamprofilestate; press y; steamprofile $Tb/roms/steam/Shortcut.desktop"
tb_check steamprofile "steamprofile: app=367520 sel=0 d3d=- fps=40 preset=- applies:d3d=wined3d,fps=40,preset=balanced step=1 of 3"
tb_check steamprofile "steamprofilestate: app=367520 sel=1 d3d=- fps=off preset=- "
tb_check steamprofile "steamprofile: app= sel=0"
# without pc-perf (PR #15) no Frame cap row: it would change nothing
rm -f "$Tb/libexec/pc-perf"
tb_run steamprofile-noperf "steamprofile $Tb/roms/steam/Hollow Knight.desktop"
tb_check steamprofile-noperf "steamprofile: app=367520 sel=0 d3d=- preset=- applies"
grep -qx "steam-profile set 367520 fps=off" "$Tb/steamprofile-calls" 2>/dev/null || { echo "FAIL thor-b: steam profile not kept ($(cat "$Tb/steamprofile-calls" 2>/dev/null))"; fail=1; }
grep -qx "steam-profile reset 367520" "$Tb/steamprofile-calls" 2>/dev/null || { echo "FAIL thor-b: steam profile not reset ($(cat "$Tb/steamprofile-calls" 2>/dev/null))"; fail=1; }
[ "$(grep -c . "$Tb/steamprofile-calls" 2>/dev/null)" = 2 ] || { echo "FAIL thor-b: steam profile calls ($(cat "$Tb/steamprofile-calls" 2>/dev/null))"; fail=1; }
for s in top bot; do [ -f "$OUT/thor-b-steamprofile-$s.png" ] || { echo "FAIL thor-b: no steamprofile-$s.png"; fail=1; }; done

# B6: the monitor strip on the game panel (toggleMonitorStrip(), the verb togglestrip; Settings' row keeps the same
# key), the meters from a stand-in sysstat in the header's place; and the Performance log row (sysstat --log)
cat > "$Tb/libexec/sysstat" <<SH
#!/bin/sh
if [ "\$1" = --log ]; then echo "sysstat \$*" >> "$Tb/sysstat-calls"; if [ "\$2" = stop ]; then rm -f "$Tb/run/sysstat-log.pid"; else echo 1 > "$Tb/run/sysstat-log.pid"; fi; exit 0; fi
printf 'cpu=34\ncpu_c=61\ngpu_c=57\nfan_pct=35\nfan_rpm=4200\npower_mw=-6100\nbattery=72\nmem_pct=41\n'
SH
chmod +x "$Tb/libexec/sysstat"; rm -f "$Tb/sysstat-calls" "$Tb/run/sysstat-log.pid"
sed -i '/^monitor_strip *=/d' "$Tb/data/settings.conf"
tb_run strip "gamepanel 1 /roms/gba/none.gba; stripstate; gshot strip-off; togglestrip; wait 50; stripstate; gshot strip-on; togglestrip; stripstate" BANANA_SYSSTAT="$Tb/libexec/sysstat"
tb_check strip "stripstate: off"
tb_check strip "togglestrip: on"
tb_check strip "stripstate: on CPU 34% 61° *GPU 57° *Fan 35% *6.1 W *72% *RAM 41%"
tb_check strip "togglestrip: off"
if [ -f "$OUT/thor-b-strip-on-bot.png" ] && [ -f "$OUT/thor-b-strip-off-bot.png" ]; then
    d=$(compare -metric AE "$OUT/thor-b-strip-on-bot.png" "$OUT/thor-b-strip-off-bot.png" null: 2>&1 | cut -d' ' -f1)
    [ "${d%.*}" -gt 2000 ] 2>/dev/null || { echo "FAIL thor-b: the strip not drawn ($d pixels differ)"; fail=1; }
else echo "FAIL thor-b: no strip shots"; fail=1; fi
tb_run perflog "section Sleep & power; rowkey monitor_strip; rowstate; rowkey perf_log; rowstate; press a; rowstate; press a; rowstate" BANANA_SYSSTAT="$Tb/libexec/sysstat"
tb_check perflog "rowstate: row .*|Monitor strip in games|monitor_strip|.*|Off|choice"
tb_check perflog "rowstate: row .*|Performance log|perf_log||Off|action"
tb_check perflog "rowstate: row .*|Performance log|perf_log||Recording|action"
grep -q "^sysstat --log .*/logs/meters-.*\.log$" "$Tb/sysstat-calls" 2>/dev/null && grep -qx "sysstat --log stop" "$Tb/sysstat-calls" ||
    { echo "FAIL thor-b: the log's calls: $(tr '\n' '|' < "$Tb/sysstat-calls" 2>/dev/null)"; fail=1; }

# B5: the battery saver asks the top screen for 60 Hz through <run>/refresh-ask, which refreshWanted takes over
# refresh_top while it is there (stream A's refresh.cpp, one line)
mkdir -p "$Tb/rft" "$Tb/rft-run"; echo "refresh_top = 120" > "$Tb/rft/settings.conf"
cat > "$Tb/rft/t.cpp" <<'CPP'
#include "refresh.h"
#include <cstdio>
int main(int, char** v) { printf("%d\n", banana::refreshWanted(v[1])); return 0; }
CPP
if ${CXX:-g++} -std=c++17 -O1 -I"$HERE/src" -o "$Tb/rft/t" "$Tb/rft/t.cpp" "$HERE/src/refresh.cpp" 2> "$OUT/thor-b-rft.log"; then
    [ "$(BANANA_RUN="$Tb/rft-run" "$Tb/rft/t" "$Tb/rft")" = 120 ] || { echo "FAIL thor-b: refresh_top without the saver"; fail=1; }
    echo 60 > "$Tb/rft-run/refresh-ask"
    [ "$(BANANA_RUN="$Tb/rft-run" "$Tb/rft/t" "$Tb/rft")" = 60 ] || { echo "FAIL thor-b: the saver's 60 Hz not taken"; fail=1; }
else echo "FAIL thor-b: the refresh check didn't build: $(tail -2 "$OUT/thor-b-rft.log")"; fail=1; fi

# the menu pokes (SIGHUP) only a bananad of its own PID namespace: the sleep test's bananad, in a namespace of its own
# on the same machine, was signalled by every headless test's settings change. The other namespace is a user and PID
# namespace of the tester's own (unshare -r -p -f: no root needed, so CI's make test runs it); skipped where the kernel
# doesn't allow one
if command -v unshare >/dev/null 2>&1 && command -v cc >/dev/null 2>&1 && unshare -r -p -f true 2>/dev/null; then
    PK=$Tb/poke; mkdir -p "$PK"
    printf '#include <signal.h>\n#include <stdio.h>\n#include <unistd.h>\nstatic const char *o;\nstatic void h(int s) { FILE *f = fopen(o, "a"); if (f) { fputs("HUP\\n", f); fclose(f); } (void)s; }\nint main(int c, char **v) { o = v[1]; signal(SIGHUP, h); for (int i = 0; i < 300; i++) sleep(1); return 0; }\n' > "$PK/b.c"
    if cc -o "$PK/bananad" "$PK/b.c" 2>/dev/null; then
        rm -f "$PK/same" "$PK/other"
        "$PK/bananad" "$PK/same" & PS=$!
        unshare -r -p -f "$PK/bananad" "$PK/other" & PO=$!
        sleep 1
        # (other menus on this machine, older ones, poke every bananad too: only judged when none did meanwhile)
        quiet=1; [ -s "$PK/other" ] && quiet=0
        tb_run poke "section Sleep & power; rowkey autosleep_minutes; press right; wait 200"
        sleep 0.3
        [ -s "$PK/same" ] || { echo "FAIL thor-b: the menu's own bananad wasn't poked"; fail=1; }
        if [ $quiet = 1 ] && [ -s "$PK/other" ] && [ "$(wc -l < "$PK/other")" -ge "$(wc -l < "$PK/same")" ]; then echo "FAIL thor-b: a bananad in another PID namespace was poked"; fail=1; fi
        kill $PS $PO 2>/dev/null; pkill -f "$PK/bananad" 2>/dev/null
    fi
fi

# toggleMonitorStrip: a settings.conf that can't be read (an I/O error: here a link to /proc/self/mem, which reads EIO)
# is left alone, not replaced by the strip's one line (the function before the game panel has looked: BANANA_DATA's)
mkdir -p "$Tb/eio"; rm -f "$Tb/eio/settings.conf"; ln -s /proc/self/mem "$Tb/eio/settings.conf"
tb_run strip-eio "togglestrip" BANANA_DATA="$Tb/eio"
[ -L "$Tb/eio/settings.conf" ] || { echo "FAIL thor-b: an unreadable settings.conf was replaced by togglestrip"; fail=1; }
