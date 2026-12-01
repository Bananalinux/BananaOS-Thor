#!/bin/sh
# usr/libexec/banana/pc-bench against stand-ins: a run-pc that writes the overlay layer's rows (or Wine's fps lines) as
# a game would, a made-up /sys (the Thor's three clusters, the Adreno's devfreq, a hot zone, a battery) and /proc (a
# game's processes). The warm-up's frames are left out, the average and the 1% low are the measured windows', the
# clocks, temperature and memory are summed up, a line goes to pc-bench.tsv, and the game is ended at the end.
HERE=$(cd "$(dirname "$0")/.." && pwd)
B=$HERE/rootfs/usr/libexec/banana/pc-bench
T=$(mktemp -d)
trap 'touch "$T/stop"; rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL pc-bench: $*"; fail=1; }
mkdir -p "$T/lx" "$T/data/logs" "$T/roms" "$T/layers" "$T/sys/class/devfreq/3d00000.gpu" "$T/sys/class/thermal/thermal_zone0" \
    "$T/sys/class/thermal/thermal_zone1" "$T/sys/class/power_supply/battery" "$T/proc/100" "$T/proc/200"
for p in 0 3 7; do mkdir -p "$T/sys/devices/system/cpu/cpufreq/policy$p"; done
echo 1000000 > "$T/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq"
echo 2000000 > "$T/sys/devices/system/cpu/cpufreq/policy3/scaling_cur_freq"
echo 3187200 > "$T/sys/devices/system/cpu/cpufreq/policy7/scaling_cur_freq"
echo 680000000 > "$T/sys/class/devfreq/3d00000.gpu/cur_freq"
echo cpu-7-top > "$T/sys/class/thermal/thermal_zone0/type"; echo 71000 > "$T/sys/class/thermal/thermal_zone0/temp"
echo battery > "$T/sys/class/thermal/thermal_zone1/type"; echo 99000 > "$T/sys/class/thermal/thermal_zone1/temp"
echo Battery > "$T/sys/class/power_supply/battery/type"; echo -1500000 > "$T/sys/class/power_supply/battery/current_now"
echo 4000000 > "$T/sys/class/power_supply/battery/voltage_now"
printf 'wine64-preloader\0C:\\g.exe\0' > "$T/proc/100/cmdline"; printf 'VmRSS:\t 2097152 kB\n' > "$T/proc/100/status"
printf 'sshd\0' > "$T/proc/200/cmdline"; printf 'VmRSS:\t 999999 kB\n' > "$T/proc/200/status"
printf 'MemTotal: 7800000 kB\nMemAvailable: 1048576 kB\nSwapTotal: 4194304 kB\nSwapFree: 3145728 kB\n' > "$T/proc/meminfo"
printf 'exe = G/g.exe\nfps = 40\npreset = fast\n' > "$T/roms/My Game.pc"
# run-pc: the warm-up's frames at once (10 fps), then, a tick and a half later, the measured ones (99 windows at 60, one
# at 20); it stays until pc-games ends Wine. Wine's fps lines the same way into pc-games.log
cat > "$T/lx/run-pc" <<RUN
#!/bin/sh
echo "run-pc \$* [\$VK_LAYER_MESA_OVERLAY_CONFIG] [\$WINEDEBUG]" >> "$T/calls"
o=\${VK_LAYER_MESA_OVERLAY_CONFIG##*output_file=}
log=$T/data/logs/pc-games.log
if [ -n "\$VK_LAYER_MESA_OVERLAY_CONFIG" ]; then echo "fps, frame, frame_timing(ns)" > "\$o"; for i in 1 2 3 4; do echo "10.00, 3, 100000" >> "\$o"; done; fi
for i in 1 2 3; do echo "trace:fps:vkQueuePresentKHR 0x1 @ approx 9.00fps, total 9.00fps" >> "\$log"; done
sleep 1.5
i=0; while [ \$i -lt 99 ]; do
    [ -n "\$VK_LAYER_MESA_OVERLAY_CONFIG" ] && echo "60.00, 15, 4000000" >> "\$o"
    echo "trace:fps:vkQueuePresentKHR 0x1 @ approx 50.00fps, total 50.00fps" >> "\$log"; i=\$((i + 1)); done
[ -n "\$VK_LAYER_MESA_OVERLAY_CONFIG" ] && echo "20.00, 5, 12000000" >> "\$o"
echo "trace:fps:vkQueuePresentKHR 0x1 @ approx 25.00fps, total 50.00fps" >> "\$log"
while [ ! -f "$T/stop" ]; do sleep 0.2; done
RUN
cat > "$T/lx/pc-games" <<PG
#!/bin/sh
case \$1 in shell) echo "pc-games \$*" >> "$T/calls"; touch "$T/stop" ;; get) sed -n "s/^[[:space:]]*\$3[[:space:]]*=[[:space:]]*//p" "\$2" ;; esac
PG
cp "$HERE/rootfs/usr/libexec/banana/pc-perf" "$T/lx/pc-perf"
chmod +x "$T/lx/"*
export BANANA_LIBEXEC="$T/lx" BANANA_DATA="$T/data" BANANA_PC_ROMS="$T/roms" BANANA_SYS="$T/sys" BANANA_PROC="$T/proc" \
    BANANA_PC="$T/pc" BANANA_VK_LAYERS="$T/layers"
# the overlay layer installed: its rows
: > "$T/layers/VkLayer_MESA_overlay.json"
sh "$B" -w 1 -t 2 -l before "My Game" > "$T/out" 2>&1 || bad "exit status: $(cat "$T/out")"
grep -q "no_display,.*output_file=$T/data/logs/pc-bench/My_Game-.*-before/frames.csv" "$T/calls" || bad "the overlay not asked for: $(cat "$T/calls")"
grep -q -- '-all,+fps' "$T/calls" || bad "Wine's fps channel not on"
grep -q '^pc-games shell' "$T/calls" || bad "the game not ended"
S=$(ls -d "$T"/data/logs/pc-bench/My_Game-*-before 2>/dev/null)/summary.txt
grep -q 'frames (overlay, 100 windows): average 59.6 fps, 1% low 20.0 fps, lowest window 20.0 fps' "$S" || bad "frames: $(cat "$S")"
grep -q 'A510 1000, A715/A710 2000, X3 3187, GPU 680' "$S" || bad "clocks: $(grep clocks "$S")"
grep -q 'hottest 71' "$S" || bad "temperature (the battery's zone isn't the SoC's): $(grep temp "$S")"
grep -q "the game's peak RSS 2048, least available 1024, most swap in use 1024" "$S" || bad "memory: $(grep memory "$S")"
grep -q 'battery: 6.00 W' "$S" || bad "battery: $(grep battery "$S")"
grep -q 'ran with: preset=fast cores=all .*fps=40 ' "$S" || bad "keys: $(grep ran "$S")"
[ "$(awk -F'\t' 'NR == 2 { print $2, $3, $4, $6, $7 }' "$T/data/pc-bench.tsv")" = "My Game before overlay 59.6 20.0" ] ||
    bad "pc-bench.tsv: $(cat "$T/data/pc-bench.tsv")"
# no overlay layer: Wine's own fps lines (the warm-up's left out as well)
rm -f "$T/layers/VkLayer_MESA_overlay.json" "$T/stop"; : > "$T/calls"
sh "$B" -w 1 -t 2 "$T/roms/My Game.pc" > "$T/out" 2>&1
grep -q 'frames (wine, 100 windows): average 49.8 fps, 1% low 25.0 fps' "$T/out" || bad "wine's fps: $(cat "$T/out")"
grep -q 'no_display' "$T/calls" && bad "the overlay asked for without its layer"
[ "$(sh "$B" report "My Game" | wc -l)" = 3 ] || bad "report: $(sh "$B" report "My Game")"
sh "$B" -t x "My Game" >/dev/null 2>&1 && bad "a bad -t taken"
sh "$B" -l 'a b' "My Game" >/dev/null 2>&1 && bad "a label with a space taken"
sh "$B" "No Such" >/dev/null 2>&1 && bad "a missing game taken"
sh -n "$B" || bad "sh -n"
[ $fail = 0 ] && echo "pc-bench: all passed"
exit $fail
