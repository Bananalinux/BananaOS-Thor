#!/bin/sh
# SPDX-License-Identifier: MIT
# On the AYN Thor: one timed Artemis run, launched through the BananaOS menu as a user does: a test tile written to the
# Artemis tab's folder (Bench.artemis: the menu must have it in its library - restart the menu once after it is first
# made) and its path written to /run/banana/launch. While it runs, the system is sampled every 2 s (CPU load and big-core
# clock, GPU clock, decoder clock, temperatures, battery power, Wi-Fi rate / signal / power save); the bottom screen is
# grabbed half way (never the top one: the stream is full screen on it); after it, both screens are grabbed (the menu
# back) and the display errors counted. Results in $OUT/<tag>.*: the Artemis log, the samples, the shots, a summary.
#   thor-stream-test.sh <tag> <seconds> [tile key=value ...]      (keys: app, bitrate, fps, resolution, codec, pacing,
#                                                                   lowlatency, panel_page, test=yes for the Test stream)
# Run it under the device lock: flock /run/thor-panels.lock sh thor-stream-test.sh ... 9>&-
OUT=${OUT:-/storage/artemis-bench/results}
TILE=/storage/.config/banana-data/artemis/Bench.artemis
HOST=${ARTEMIS_HOST:-cachyos-x8664}
tag=$1 secs=$2; shift 2
mkdir -p "$OUT"
pidof retroarch bananads drastic legcord artemis >/dev/null && { echo "BUSY: $(pidof retroarch bananads drastic legcord artemis)"; exit 1; }
[ -e /var/run/power-fake-suspend-active.flag ] && { echo "ASLEEP"; exit 1; }
export XDG_RUNTIME_DIR=/var/run/0-runtime-dir WAYLAND_DISPLAY=wayland-1
d0=$(dmesg | grep -cE "frame done timeout|tx failed")

# the tile: the Desktop app by default, the run's keys after
{
    echo "# Artemis bench tile (rocknix/artemis/bench/thor-stream-test.sh): test runs only"
    echo "host = $HOST"
    app=Desktop
    for kv in "$@"; do case $kv in app=*) app=${kv#app=} ;; esac; done
    echo "app = $app"
    echo "seconds = $secs"
    for kv in "$@"; do case $kv in app=*) ;; *=*) echo "${kv%%=*} = ${kv#*=}" ;; esac; done
} > "$TILE.new" && mv "$TILE.new" "$TILE"
echo "/data/artemis/Bench.artemis" > /run/banana/launch.new && mv /run/banana/launch.new /run/banana/launch

# wait for Artemis
i=0; while ! pidof artemis >/dev/null && [ $i -lt 60 ]; do sleep 0.5; i=$((i+1)); done
pid=$(pidof artemis | cut -d' ' -f1)
[ -n "$pid" ] || { echo "== $tag: Artemis didn't start"; exit 1; }
t0=$(date +%s)

# the samples: t, cpu busy %, big-core MHz, GPU MHz, decoder MHz, max CPU / GPU / video temps, battery mW, Wi-Fi
cpu_prev=$(awk '/^cpu /{print $2+$3+$4+$6+$7+$8, $5}' /proc/stat)
echo "t cpu_busy cpu7_mhz gpu_mhz vdec_mhz t_cpu t_gpu t_video t_batt batt_mw wifi_tx_mbit wifi_signal ps" > "$OUT/$tag.samples"
while kill -0 "$pid" 2>/dev/null; do
    sleep 2
    cpu_now=$(awk '/^cpu /{print $2+$3+$4+$6+$7+$8, $5}' /proc/stat)
    busy=$(echo "$cpu_prev $cpu_now" | awk '{db=$3-$1; di=$4-$2; printf "%.0f", (db+di) ? 100*db/(db+di) : 0}')
    cpu_prev=$cpu_now
    c7=$(( $(cat /sys/devices/system/cpu/cpu7/cpufreq/scaling_cur_freq) / 1000 ))
    g=$(( $(cat /sys/class/devfreq/3d00000.gpu/cur_freq) / 1000000 ))
    v=$(( $(cat /sys/kernel/debug/clk/video_cc_mvs0_clk/clk_rate 2>/dev/null || echo 0) / 1000000 ))
    tc=0; tg=0
    for z in /sys/class/thermal/thermal_zone*; do
        case $(cat $z/type) in
            cpu*) t=$(cat $z/temp); [ $t -gt $tc ] && tc=$t ;;
            gpuss*) t=$(cat $z/temp); [ $t -gt $tg ] && tg=$t ;;
            video*) tv=$(cat $z/temp) ;;
            battery) tb=$(cat $z/temp) ;;
        esac
    done
    cur=$(cat /sys/class/power_supply/battery/current_now) vol=$(cat /sys/class/power_supply/battery/voltage_now)
    mw=$(echo "$cur $vol" | awk '{p=-$1*$2/1e9; printf "%.0f", p}')
    link=$(iw dev wlan0 link)
    tx=$(echo "$link" | sed -n 's/.*tx bitrate: \([0-9.]*\).*/\1/p')
    sig=$(echo "$link" | sed -n 's/.*signal: \(-[0-9]*\).*/\1/p')
    ps=$(iw dev wlan0 get power_save | sed -n 's/.*save: //p')
    echo "$(( $(date +%s) - t0 )) $busy $c7 $g $v $((tc/1000)) $((tg/1000)) $((tv/1000)) $((tb/1000)) $mw $tx $sig $ps" >> "$OUT/$tag.samples"
    [ $(( $(date +%s) - t0 )) -ge $((secs / 2)) ] && [ ! -e "$OUT/$tag-bottom.png" ] && grim -o DSI-1 "$OUT/$tag-bottom.png" 2>/dev/null
    [ $(( $(date +%s) - t0 )) -gt $((secs + 90)) ] && { echo "$tag: still running $((secs + 90)) s on: killed"; kill -9 "$pid"; }
done
sleep 4
grim -o DSI-1 "$OUT/$tag-after-bottom.png" 2>/dev/null
grim -o DSI-2 "$OUT/$tag-after-top.png" 2>/dev/null
d1=$(dmesg | grep -cE "frame done timeout|tx failed")
cp /storage/artemis/logs/artemis.log "$OUT/$tag.log"

# the summary
{
    echo "== $tag ($*) $(( $(date +%s) - t0 )) s, display errors $d0 -> $d1"
    grep -aE "Thor: decoder|Iris boost: on|Renderer '|Video stream:|Incoming frame rate|Rendering frame rate|Host processing latency|Frames dropped|Average network latency|Average decoding time|Average frame queue delay|Average rendering time|Thor pacing \(whole" "$OUT/$tag.log" |
        sed 's/^[0-9:]* - //; s/^SDL Info (0): //' | tail -16
    awk 'NR > 2 { n++; for (i = 2; i <= 12; i++) s[i] += $i; if ($6 > mt) mt = $6; po[$13]++ }
         END { if (n) printf "samples %d: cpu %.0f%%, cpu7 %.0f MHz, gpu %.0f MHz, vdec %.0f MHz, temps cpu %.0f (max %d) gpu %.0f video %.0f batt %.0f C, battery %.0f mW, wifi %.0f Mbit/s %.0f dBm, power save %s\n",
                     n, s[2]/n, s[3]/n, s[4]/n, s[5]/n, s[6]/n, mt, s[7]/n, s[8]/n, s[9]/n, s[10]/n, s[11]/n, s[12]/n, (po["off"] >= po["on"]) ? "off" : "on" }' "$OUT/$tag.samples"
} | tee "$OUT/$tag.summary"
