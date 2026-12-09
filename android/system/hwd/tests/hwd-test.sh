#!/bin/sh
# hypnos-hwd against made-up /sys, /proc and /dev trees (no handheld, no Android): builds the daemon and its client
# with the host's compiler, then checks the protocol (PROTOCOL.md) on two kernels' worth of nodes:
#   vendor    AYN's Qualcomm 5.15 kernel as LineageOS runs it: fan trips bound to a pwm-fan cooling device,
#             left:stick:N lights (R G B), panel0/panel1-backlight, kgsl, walt
#   mainline  ROCKNIX's device tree: a pwm-fan hwmon nothing else drives, rgb:l1-r4 lights (B G R), the DSI
#             backlights, devfreq 3d00000.gpu with a 1 GHz clock, schedutil
# and the Home button through a pipe standing in for the input device (tap, then a hold); and the stock-parity
# commands (parity.c): PAD on a made-up moorechip-joystick node set, TOUCH on stand-in digitisers, BYPASS on a
# made-up qcom-battery class. tests/padmap-test.c covers the remap layer's transform, tests/hwd-fuzz.py fuzzes the
# line parser (FUZZ_LINES, FUZZ_SEED) and the files read at start (FUZZ_STATES sets), and tests/evshim.c (LD_PRELOAD)
# stands in for evdev where the choice between input devices is tested.
#   sh android/system/hwd/tests/hwd-test.sh        (CC=clang to use another compiler; KEEP=1 keeps the trees)
set -u
HERE=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/hwd-test.XXXXXX")
CC=${CC:-cc}
PASS=0
FAIL=0
DPID=
cleanup() { [ -n "$DPID" ] && kill "$DPID" 2>/dev/null; wait 2>/dev/null; [ -n "${KEEP:-}" ] || rm -rf "$T"; }
trap cleanup EXIT

ok() { PASS=$((PASS + 1)); echo "ok   $1"; }
no() { FAIL=$((FAIL + 1)); echo "FAIL $1"; [ -n "${2:-}" ] && echo "     got: $2"; }
# check <name> <expected substring> <command words...>
check() {
    n=$1; want=$2; shift 2
    got=$("$T/hypnos-hwc" -s "$SOCK" "$@" 2>&1)
    case $got in *"$want"*) ok "$n" ;; *) no "$n" "$got" ;; esac
}
# file <name> <path> <expected content>
# (read again once after a moment: the daemon's own timers, the battery colour's for one, may be rewriting the
# file, and a plain file, unlike a sysfs node, is empty between the truncation on open and the write)
file_is() {
    got=$(cat "$2" 2>/dev/null)
    [ "$got" = "$3" ] || { sleep 0.2; got=$(cat "$2" 2>/dev/null); }
    [ "$got" = "$3" ] && ok "$1" || no "$1" "$got (wanted $3)"
}
put() { mkdir -p "$(dirname "$1")"; printf '%s\n' "$2" > "$1"; }

F="-std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Werror -Wno-format-truncation"
GP=$HERE/../../gaming/profiles
$CC $F -I"$GP" -I"$HERE" -o "$T/hypnos-hwd" "$HERE/hypnos-hwd.c" "$HERE/hw.c" "$HERE/parity.c" "$HERE/pad.c" \
    "$HERE/padff.c" "$HERE/padmap.c" "$GP/gameprof.c" "$GP/topapp.c" "$GP/gameprof_hwd.c" -lm || { echo "FAIL build"; exit 1; }
printf "[@settings]\nrestore_delay_ms = 0\n[com.armsx2]\nperf = performance\nfan = max\nsystem = ps2\n" > "$T/gp-sys.conf"
export HYPNOS_GAMEPROF_SYS=$T/gp-sys.conf HYPNOS_GAMEPROF_USER=$T/gp-user.conf
$CC $F -o "$T/hypnos-hwc" "$HERE/hypnos-hwc.c" || { echo "FAIL build"; exit 1; }
# (with ASan and UBSan where the compiler has their runtimes, else plain)
SAN="ASan, UBSan"
SANF="-fsanitize=address,undefined -fno-sanitize-recover=all"
$CC $F $SANF -o "$T/padmap-test" "$HERE/tests/padmap-test.c" "$HERE/padmap.c" -lm 2>/dev/null || { SAN="no sanitizers here"; SANF=; }
$CC $F $SANF -o "$T/padmap-test" "$HERE/tests/padmap-test.c" "$HERE/padmap.c" -lm || { echo "FAIL build padmap-test"; exit 1; }
$CC $F $SANF -o "$T/padff-test" "$HERE/tests/padff-test.c" "$HERE/padff.c" || { echo "FAIL build padff-test"; exit 1; }
ok "builds with $CC -Werror"
"$T/padmap-test" && ok "padmap-test ($SAN)" || no "padmap-test"
"$T/padff-test" && ok "padff-test: rumble through the remap layer ($SAN)" || no "padff-test"

common_tree() {   # common_tree <root>: CPUs, memory, battery
    R=$1
    printf 'cpu  1000 0 1000 8000 0 0 0 0 0 0\n' > "$R/proc/stat"
    printf 'MemTotal:        8000000 kB\nMemFree:  100 kB\nMemAvailable:    6000000 kB\n' > "$R/proc/meminfo"
    put "$R/proc/sys/kernel/random/boot_id" "boot-1"
    for p in 0 3 7; do
        d=$R/sys/devices/system/cpu/cpufreq/policy$p
        put "$d/cpuinfo_min_freq" 300000
        put "$d/cpuinfo_max_freq" 2000000
        put "$d/scaling_available_frequencies" "300000 600000 1000000 1400000 1800000 2000000"
        put "$d/scaling_min_freq" 300000
        put "$d/scaling_max_freq" 2000000
        put "$d/scaling_cur_freq" $((900000 + p * 100000))
    done
    b=$R/sys/class/power_supply/battery
    put "$b/type" Battery; put "$b/status" Discharging; put "$b/capacity" 15
    put "$b/current_now" 500000; put "$b/voltage_now" 4000000
    put "$R/sys/class/power_supply/usb/type" USB
}

vendor_tree() {
    R=$T/vendor; mkdir -p "$R/proc" "$R/sys" "$R/dev/input" "$R/data"
    common_tree "$R"
    for p in 0 3 7; do
        d=$R/sys/devices/system/cpu/cpufreq/policy$p
        put "$d/scaling_available_governors" "walt performance"; put "$d/scaling_governor" walt
        put "$d/walt/hispeed_freq" 1400000
    done
    put "$R/dev/cpuctl/top-app/cpu.uclamp.min" 0
    # AYN's pad driver (moorechip-joystick.c's attributes), the charger's bypass node, two stand-in digitisers
    j=$R/sys/class/moorechip-joystick/joystick
    put "$j/layout" xbox; put "$j/triggers" both; put "$j/digital_trigger_threshold" 127; put "$j/ignore_mask" 0
    put "$j/m0_function" none; put "$j/m1_function" none; put "$j/firmware_version" 0x0105
    put "$j/calibration" "0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0"
    put "$R/sys/class/qcom-battery/charging_enabled" 1
    put "$R/dev/input/by-name/fts_ts" ""
    put "$R/dev/input/by-name/fts_ts_secondary" ""
    th=$R/sys/class/thermal
    put "$th/cooling_device35/type" pwm-fan; put "$th/cooling_device35/cur_state" 2; put "$th/cooling_device35/max_state" 8
    put "$th/cooling_device3/type" thermal-cpufreq-0
    # three zones bound to the fan, one bound elsewhere
    z=$th/thermal_zone1; put "$z/type" cpu-0-0-0; put "$z/temp" 52000
    put "$z/trip_point_2_temp" 50000; put "$z/trip_point_3_temp" 55000
    mkdir -p "$z/cdev0" "$z/cdev1"; put "$z/cdev0/type" pwm-fan; put "$z/cdev0_trip_point" 2
    put "$z/cdev1/type" pwm-fan; put "$z/cdev1_trip_point" 3
    z=$th/thermal_zone2; put "$z/type" gpuss-0; put "$z/temp" 48000; put "$z/trip_point_3_temp" 70000
    mkdir -p "$z/cdev0"; put "$z/cdev0/type" pwm-fan; put "$z/cdev0_trip_point" 3
    z=$th/thermal_zone9; put "$z/type" usb-therm; put "$z/temp" 41000
    put "$z/trip_point_2_temp" 43000; put "$z/trip_point_3_temp" 45000
    mkdir -p "$z/cdev0" "$z/cdev1"; put "$z/cdev0/type" pwm-fan; put "$z/cdev0_trip_point" 2
    put "$z/cdev1/type" pwm-fan; put "$z/cdev1_trip_point" 3
    z=$th/thermal_zone4; put "$z/type" xo-therm; put "$z/temp" 39000; put "$z/trip_point_0_temp" 90000
    mkdir -p "$z/cdev0"; put "$z/cdev0/type" thermal-cpufreq-0; put "$z/cdev0_trip_point" 0
    put "$R/sys/class/hwmon/hwmon0/pwm1" 60
    for s in left right; do for n in 0 1 2 3; do
        put "$R/sys/class/leds/$s:stick:$n/multi_intensity" "0 0 0"; put "$R/sys/class/leds/$s:stick:$n/brightness" 0
    done; done
    for p in 0 1; do
        put "$R/sys/class/backlight/panel$p-backlight/brightness" 100
        put "$R/sys/class/backlight/panel$p-backlight/max_brightness" 4095
    done
    k=$R/sys/class/kgsl/kgsl-3d0
    put "$k/gpu_busy_percentage" "37 %"
    put "$k/devfreq/cur_freq" 680000000; put "$k/devfreq/governor" msm-adreno-tz
    put "$k/devfreq/available_governors" "msm-adreno-tz performance powersave"
    put "$k/devfreq/available_frequencies" "719000000 680000000 220000000"; put "$k/devfreq/max_freq" 719000000
    mkdir -p "$R/sys/class/devfreq/soc:qcom,gpubw"   # (must not be taken for the GPU)
    mkfifo "$R/dev/input/event0"
}

mainline_tree() {
    R=$T/mainline; mkdir -p "$R/proc" "$R/sys" "$R/dev/input" "$R/data"
    common_tree "$R"
    for p in 0 3 7; do
        d=$R/sys/devices/system/cpu/cpufreq/policy$p
        put "$d/scaling_available_governors" "schedutil performance"; put "$d/scaling_governor" schedutil
    done
    th=$R/sys/class/thermal
    put "$th/thermal_zone0/type" cpu0-top-thermal; put "$th/thermal_zone0/temp" 72000
    put "$th/thermal_zone1/type" gpuss0-thermal; put "$th/thermal_zone1/temp" 68000
    put "$th/thermal_zone2/type" pm8550-thermal; put "$th/thermal_zone2/temp" 30000
    put "$R/sys/class/hwmon/hwmon2/name" pwmfan; put "$R/sys/class/hwmon/hwmon2/pwm1" 0
    put "$R/sys/class/hwmon/hwmon2/pwm1_enable" 0
    for s in l r; do for n in 1 2 3 4; do
        put "$R/sys/class/leds/rgb:$s$n/multi_intensity" "0 0 0"; put "$R/sys/class/leds/rgb:$s$n/brightness" 0
    done; done
    put "$R/sys/class/backlight/ae96000.dsi.0/brightness" 10; put "$R/sys/class/backlight/ae96000.dsi.0/max_brightness" 255
    g=$R/sys/class/devfreq/3d00000.gpu
    put "$g/cur_freq" 680000000; put "$g/governor" simple_ondemand
    put "$g/available_governors" "simple_ondemand performance powersave"
    put "$g/available_frequencies" "220000000 680000000 1000000000"; put "$g/max_freq" 680000000
}

start() {   # start <root> <conf>
    SOCK=$1/hwd.sock
    HYPNOS_SYS=$1/sys HYPNOS_PROC=$1/proc HYPNOS_DEV=$1/dev HYPNOS_HWD_STATE=$1/data/hwd.state \
        "$T/hypnos-hwd" -c "$2" -s "$SOCK" 2>"$1/hwd.log" &
    DPID=$!
    i=0; while [ ! -S "$SOCK" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    [ -S "$SOCK" ] && ok "starts ($(basename "$1"))" || { no "starts"; cat "$1/hwd.log"; exit 1; }
}
stop() { kill "$DPID"; wait "$DPID" 2>/dev/null; DPID=; rm -f "$SOCK"; }

# ---------------------------------------------------------------- vendor kernel (LineageOS)
vendor_tree
R=$T/vendor
# (reassert_ms far off: no timer rewrites the lights in the middle of the checks below)
printf '# test\nhome_devices =\nhome_hold_ms = 300\nreassert_ms = 600000\n' > "$R/hwd.conf"
start "$R" "$R/hwd.conf"
check "ping" "OK pong 1" PING
# the client with more words than its line holds: refused (exit 2), not written past its buffer
words=$(printf 'word%.0s ' $(seq 1 1500))
# shellcheck disable=SC2086
"$T/hypnos-hwc" -s "$SOCK" PING $words >/dev/null 2>&1; rc=$?
[ $rc -eq 2 ] && ok "client: an over-long request refused" || no "client: an over-long request refused" "exit $rc"
check "caps" "fan fan_trips leds perf backlight_top backlight_bottom temps home" CAPS
check "caps: parity" "home pad pad_m1 pad_m2 touch_top touch_bottom bypass remap" CAPS
# the boot default, quiet: the CPU/GPU ladder as at boot, usb-therm's 43/45 C moved to 60/62 C
file_is "quiet: usb-therm first trip 60 C" "$R/sys/class/thermal/thermal_zone9/trip_point_2_temp" 60000
file_is "quiet: usb-therm keeps its gap" "$R/sys/class/thermal/thermal_zone9/trip_point_3_temp" 62000
file_is "quiet: cpu ladder untouched" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 50000
check "fan mode aggressive" "OK" FAN MODE aggressive
file_is "aggressive: cpu trip 10 C sooner" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 40000
file_is "aggressive: cpu trip 2 10 C sooner" "$R/sys/class/thermal/thermal_zone1/trip_point_3_temp" 45000
file_is "aggressive: gpu trip 10 C sooner" "$R/sys/class/thermal/thermal_zone2/trip_point_3_temp" 60000
file_is "a trip not bound to the fan is never touched" "$R/sys/class/thermal/thermal_zone4/trip_point_0_temp" 90000
file_is "pwm1 never written on this kernel" "$R/sys/class/hwmon/hwmon0/pwm1" 60
check "fan get" "mode=aggressive backend=trips pwm=60 pct=23 state=2 max_state=8 trips=5" FAN
check "fan trips listed" "usb-therm:trip_point_2_temp=60000/43000" FAN TRIPS
check "no fan off on this kernel" "ERR unsupported" FAN MODE off
check "no fixed speed on this kernel" "ERR unsupported" FAN SET 40
check "bad fan mode" "ERR badarg" FAN MODE loud
check "fan mode stock" "OK" FAN MODE stock
file_is "stock: usb-therm back" "$R/sys/class/thermal/thermal_zone9/trip_point_2_temp" 43000
file_is "stock: cpu back" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 50000
check "fan mode max" "OK" FAN MODE max
file_is "max: floored at 40 C" "$R/sys/class/thermal/thermal_zone2/trip_point_3_temp" 40000
# lights: AYN's names, R G B
check "leds color" "OK" LEDS COLOR ff8000
file_is "leds: R G B on left:stick:0" "$R/sys/class/leds/left:stick:0/multi_intensity" "255 128 0"
file_is "leds: right:stick:3 too" "$R/sys/class/leds/right:stick:3/multi_intensity" "255 128 0"
file_is "leds: medium" "$R/sys/class/leds/left:stick:2/brightness" 140
check "leds level high" "OK" LEDS LEVEL high
file_is "leds: high" "$R/sys/class/leds/left:stick:2/brightness" 255
check "leds system colour" "OK" LEDS MODE system
check "game start" "OK" GAME START psx performance
file_is "leds: PlayStation cyan" "$R/sys/class/leds/right:stick:1/multi_intensity" "0 220 255"
check "leds battery" "OK" LEDS MODE battery
file_is "leds: battery under 20 % is red" "$R/sys/class/leds/left:stick:1/multi_intensity" "255 0 0"
check "leds get" "mode=battery color=ff8000 level=255 effect=none system=psx rings=8" LEDS
check "bad colour" "ERR badarg" LEDS COLOR nope
check "colour with a sign" "ERR badarg" LEDS COLOR -00001
check "colour with a 0x" "ERR badarg" LEDS COLOR 0x1234
check "leds get: colour unchanged" "color=ff8000" LEDS
# clocks (docs/gaming-lineage/perf.md): walt kept on every cluster, only limits and floors move
file_is "performance: walt kept" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_governor" walt
file_is "performance: floor at hispeed_freq" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_min_freq" 1400000
file_is "performance: gpu's own governor" "$R/sys/class/kgsl/kgsl-3d0/devfreq/governor" msm-adreno-tz
file_is "performance: top-app uclamp.min 10" "$R/dev/cpuctl/top-app/cpu.uclamp.min" 10
check "perf superdrastic" "OK" PERF SET superdrastic
file_is "superdrastic: performance governor on the big clusters" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_governor" performance
file_is "superdrastic: walt on the little cluster" "$R/sys/devices/system/cpu/cpufreq/policy0/scaling_governor" walt
file_is "superdrastic: gpu performance" "$R/sys/class/kgsl/kgsl-3d0/devfreq/governor" performance
file_is "superdrastic: uclamp.min 20" "$R/dev/cpuctl/top-app/cpu.uclamp.min" 20
check "perf powersave" "OK" PERF SET powersave
file_is "powersave: walt kept" "$R/sys/devices/system/cpu/cpufreq/policy0/scaling_governor" walt
file_is "powersave: 71 % cap" "$R/sys/devices/system/cpu/cpufreq/policy3/scaling_max_freq" 1400000
file_is "powersave: gpu back to its own" "$R/sys/class/kgsl/kgsl-3d0/devfreq/governor" msm-adreno-tz
file_is "powersave: prime cluster at 60 %" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_max_freq" 1000000
file_is "powersave: little cluster never capped" "$R/sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq" 2000000
file_is "powersave: gpu at 70 %" "$R/sys/class/kgsl/kgsl-3d0/devfreq/max_freq" 220000000
file_is "powersave: uclamp.min back to 0" "$R/dev/cpuctl/top-app/cpu.uclamp.min" 0
check "perf steady" "OK" PERF SET steady
file_is "steady: 55 % floor" "$R/sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq" 1000000
check "game end" "OK" GAME END
check "perf get" "profile=ui" PERF
# a policy whose cap can't be read shows 0, not the policy before it's
pm=$R/sys/devices/system/cpu/cpufreq/policy3/scaling_max_freq
mv "$pm" "$pm.away"
got=$("$T/hypnos-hwc" -s "$SOCK" PERF); case $got in *" policy3="*":0/2000"*) ok "perf get: unreadable cap is 0" ;;
    *) no "perf get: unreadable cap" "$got" ;; esac
mv "$pm.away" "$pm"
check "no gpu boost here" "ERR unsupported" GPUBOOST on
# the custom fan curve: on the trips backend the k-th of a zone's n fan trips goes where the curve reaches k/n
check "fan curve" "OK" FAN CURVE 30:0,40:50,44:100
file_is "curve: cpu's first trip at 50 %" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 40000
file_is "curve: cpu's second trip at 100 %" "$R/sys/class/thermal/thermal_zone1/trip_point_3_temp" 44000
file_is "curve: usb-therm kept quiet" "$R/sys/class/thermal/thermal_zone9/trip_point_2_temp" 60000
check "fan get: custom" "mode=custom" FAN
check "fan get: the curve" "curve=30:0,40:50,44:100" FAN
check "curve must rise" "ERR badarg" FAN CURVE 40:50,30:60
check "curve needs two points" "ERR badarg" FAN CURVE 40:50
# zero-padded points, each one valid, too long to keep whole: refused, the curve kept
p0=000000000000; long="${p0}30:${p0}0,${p0}40:${p0}50,${p0}44:${p0}100,${p0}50:${p0}100,${p0}60:${p0}100"
check "curve too long to keep" "ERR badarg" FAN CURVE "$long"
check "curve too long: old one kept" "curve=30:0,40:50,44:100" FAN
check "fan modes stock names" "OK" FAN MODE smart
check "fan mode max back" "OK" FAN MODE max
# the lights follow the screen: its sampled colour, and its brightness. The launcher sends LEDS SCREEN on every
# focus move whatever the mode: it never takes the owner's mode away (Off stays off)
check "leds off" "OK" LEDS MODE off
check "leds screen colour, lights off" "OK" LEDS SCREEN 00ff00
check "leds screen: the mode stays off" "mode=off" LEDS
file_is "leds screen: off stays dark" "$R/sys/class/leds/left:stick:0/brightness" 0
check "leds mode screen" "OK" LEDS MODE screen
# the sampled colour, a few times a second, is never written to the state: the file is not even rewritten
fid() { python3 -I -c 'import os, sys; s = os.stat(sys.argv[1]); print(s.st_ino, s.st_mtime_ns)' "$1"; }
ino=$(fid "$R/data/hwd.state")
"$T/hypnos-hwc" -s "$SOCK" LEDS SCREEN 0000ff >/dev/null; "$T/hypnos-hwc" -s "$SOCK" LEDS SCREEN 00ff00 >/dev/null
[ "$(fid "$R/data/hwd.state")" = "$ino" ] && ok "leds screen: state file not rewritten" \
    || no "leds screen: state file not rewritten"
# and the same colour again is not written to the lights (on the Thor each write is an I2C transfer)
put "$R/sys/class/leds/left:stick:0/multi_intensity" "1 2 3"
check "leds screen: same colour" "OK" LEDS SCREEN 00ff00
file_is "leds screen: same colour not rewritten" "$R/sys/class/leds/left:stick:0/multi_intensity" "1 2 3"
check "leds screen: new colour" "OK" LEDS SCREEN 0000ff
file_is "leds screen: new colour written" "$R/sys/class/leds/left:stick:0/multi_intensity" "0 0 255"
check "leds screen: back" "OK" LEDS SCREEN 00ff00
file_is "leds: the screen's colour" "$R/sys/class/leds/left:stick:0/multi_intensity" "0 255 0"
check "leds follow" "OK" LEDS FOLLOW 128
file_is "leds: half the screen's brightness" "$R/sys/class/leds/left:stick:0/brightness" 128
# breathing, a new screen colour keeps the pulse's level: not a flash to the full 128 with every colour (the full
# level is one step in 20, so a few reads may still find it)
check "leds breathe on the screen's colour" "OK" LEDS EFFECT breathe
full=0
for c in ff0000 00ff00 ff0000 00ff00 ff0000 00ff00 ff0000 00ff00 ff0000 00ff00; do
    "$T/hypnos-hwc" -s "$SOCK" LEDS SCREEN $c >/dev/null
    [ "$(cat "$R/sys/class/leds/left:stick:0/brightness")" = 128 ] && full=$((full + 1))
    sleep 0.03
done
[ $full -le 4 ] && ok "leds: breathing, a new colour doesn't flash to full" || no "leds: breathe flash" "$full of 10 at full"
check "leds breathe off" "OK" LEDS EFFECT none
check "leds follow off" "OK" LEDS FOLLOW off
file_is "leds: own level again" "$R/sys/class/leds/left:stick:0/brightness" 255
check "leds follow bad" "ERR badarg" LEDS FOLLOW 300
# panels
check "backlight top" "OK 100 4095" BACKLIGHT top
check "backlight bottom set" "OK" BACKLIGHT bottom 2000
file_is "bottom is panel1" "$R/sys/class/backlight/panel1-backlight/brightness" 2000
check "backlight out of range" "ERR failed" BACKLIGHT top 5000
# stock parity: the pad's own settings (AynParts' names and values), kept and put back at start
j=$R/sys/class/moorechip-joystick/joystick
check "pad get" "layout=xbox triggers=both threshold=127 m1=none m2=none ignore=0 firmware=0x0105 remap=off" PAD
check "pad layout" "OK" PAD LAYOUT nintendo
file_is "pad: layout node" "$j/layout" nintendo
check "pad layout bad" "ERR badarg" PAD LAYOUT sega
check "pad triggers" "OK" PAD TRIGGERS digital
check "pad threshold by name" "OK" PAD THRESHOLD three_quarters
file_is "pad: threshold 189" "$j/digital_trigger_threshold" 189
# the pad's settings can't be kept (a directory where the temporary file goes): the change is made, and logged
mkdir "$R/data/hwd.state.parity.new"
check "pad M1" "OK" PAD M1 screenshot
grep -q "could not keep the pad's settings" "$R/hwd.log" && ok "pad: a failed save is logged" || no "pad: failed save logged"
rmdir "$R/data/hwd.state.parity.new"
file_is "pad: m0_function" "$j/m0_function" screenshot
check "pad M2 bad" "ERR badarg" PAD M2 fly
check "pad ignore (ban on use) triggers" "OK" PAD IGNORE triggers
file_is "pad: ignore mask" "$j/ignore_mask" 30000
check "pad ignore hex" "OK" PAD IGNORE c0000
check "pad ignore too wide" "ERR badarg" PAD IGNORE 100000
check "pad calibration" "OK" PAD CALIBRATION 1:2:3:4:5:6:7:8:9:10:11:12:13:14:15:16:17:18:19:20
check "pad calibration short" "ERR badarg" PAD CALIBRATION 1:2:3
# twenty valid zero-padded numbers, too long to keep whole (it would be kept cut short, and written back so)
c8=00000009; long=$c8; for i in 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do long=$long:$c8; done
check "pad calibration too long to keep" "ERR badarg" PAD CALIBRATION "$long"
check "pad remap kept, waiting for a pad" "OK waiting" PAD REMAP SET deadzone=8 abxy=1
check "pad remap get" "OK on active=0" PAD REMAP
check "pad remap words" "deadzone=8" PAD REMAP
check "pad remap bad word" "ERR badarg" PAD REMAP SET wobble=3
check "pad mouse without the layer" "ERR unsupported" PAD MOUSE on
# touch off: the digitiser grabbed (here a stand-in file: no ioctl, taken as grabbed)
check "touch get" "OK top=on bottom=on" TOUCH
check "touch bottom off" "OK" TOUCH bottom off
check "touch get: bottom off" "OK top=on bottom=off" TOUCH
check "touch restore" "OK" TOUCH RESTORE
check "touch get: both on" "OK top=on bottom=on" TOUCH
check "touch bad" "ERR badarg" TOUCH left off
# bypass: charging_enabled 0 while asked for, back to 1 under the floor (the battery here is at 15 %)
put "$R/sys/class/power_supply/battery/capacity" 50
check "bypass on" "OK" BYPASS ON
file_is "bypass: charging off" "$R/sys/class/qcom-battery/charging_enabled" 0
check "bypass get" "OK on held=0 charging_enabled=0 battery=50" BYPASS
put "$R/sys/class/power_supply/battery/capacity" 10
check "bypass on, under the floor" "OK" BYPASS ON
file_is "bypass: the battery charges under the floor" "$R/sys/class/qcom-battery/charging_enabled" 1
check "bypass held" "held=1" BYPASS
check "bypass off" "OK" BYPASS OFF
file_is "bypass off: charging back on" "$R/sys/class/qcom-battery/charging_enabled" 1
# a battery level that can't be read: the battery keeps charging, until a level at the resume point is read
rm "$R/sys/class/power_supply/battery/capacity"
check "bypass on, level unknown" "OK" BYPASS ON
file_is "bypass: unknown level, the battery charges" "$R/sys/class/qcom-battery/charging_enabled" 1
check "bypass: unknown level held" "held=1" BYPASS
put "$R/sys/class/power_supply/battery/capacity" full
check "bypass: a level that isn't a number is unknown, not 0" "battery=-1 " BYPASS
put "$R/sys/class/power_supply/battery/capacity" 50
check "bypass on, level back" "OK" BYPASS ON
file_is "bypass: level back, charging off" "$R/sys/class/qcom-battery/charging_enabled" 0
check "bypass off again" "OK" BYPASS OFF
check "bypass bad" "ERR badarg" BYPASS MAYBE
# a floor under 0 in hwd.conf: not taken (charging would stay off with the level unknown), 15/20 used instead
stop
printf '# test\nhome_devices =\nhome_hold_ms = 300\nreassert_ms = 600000\nbypass_floor_pct = -1\n' > "$R/hwd.conf.floor"
start "$R" "$R/hwd.conf.floor"
rm "$R/sys/class/power_supply/battery/capacity"
check "bypass on, floor -1 in hwd.conf" "OK" BYPASS ON
file_is "bypass: a floor under 0 is not taken, the battery charges" "$R/sys/class/qcom-battery/charging_enabled" 1
grep -q "bypass_floor_pct -1, bypass_resume_pct 20: out of range" "$R/hwd.log" && ok "bypass: a bad floor is logged" \
    || no "bypass: bad floor logged" "$(cat "$R/hwd.log")"
check "bypass off, floor -1" "OK" BYPASS OFF
stop
put "$R/sys/class/power_supply/battery/capacity" 50
start "$R" "$R/hwd.conf"
# the remaining command paths
check "pad threshold number" "OK" PAD THRESHOLD 200
file_is "pad: threshold 200" "$j/digital_trigger_threshold" 200
check "pad threshold too high" "ERR badarg" PAD THRESHOLD 256
check "pad triggers bad" "ERR badarg" PAD TRIGGERS sometimes
check "pad ignore by name: none" "OK" PAD IGNORE none
check "pad no value" "ERR badarg" PAD LAYOUT
check "pad unknown setting" "ERR badarg" PAD WOBBLE 1
check "pad remap merged" "OK waiting" PAD REMAP SET invert=rx
check "pad remap keeps earlier words" "abxy=1" PAD REMAP
check "pad remap off" "OK" PAD REMAP OFF
check "pad remap get: off" "OK off active=0" PAD REMAP
check "pad remap identity is off" "OK" PAD REMAP SET deadzone=0
check "pad get: remap off" "remap=off" PAD
check "pad remap set again" "OK waiting" PAD REMAP SET abxy=1
check "pad remap bad sub" "ERR badarg" PAD REMAP FLIP
check "touch top off" "OK" TOUCH top off
check "touch top off twice" "OK" TOUCH top off
check "touch get: top off" "OK top=off bottom=on" TOUCH
check "touch top on" "OK" TOUCH top on
check "touch on when on" "OK" TOUCH bottom on
check "touch no state" "ERR badarg" TOUCH top
check "leds screen bad" "ERR badarg" LEDS SCREEN purple-ish
check "fan curve too hot" "ERR badarg" FAN CURVE 40:0,120:100
check "fan curve falling speed" "ERR badarg" FAN CURVE 40:50,60:20
# a node the driver refuses (here a directory where the file should be): ERR failed, nothing kept
rm -f "$j/m1_function"; mkdir "$j/m1_function"
check "pad M2 refused by the node" "ERR failed" PAD M2 home
rmdir "$j/m1_function"; put "$j/m1_function" none
put "$R/sys/class/power_supply/battery/capacity" 15
# statistics
"$T/hypnos-hwc" -s "$SOCK" STATS >/dev/null
printf 'cpu  1500 0 1500 8500 0 0 0 0 0 0\n' > "$R/proc/stat"
check "stats" "OK cpu=67 cpu_mhz=1600 cpu_c=52 gpu_c=48 gpu_mhz=680 gpu=37 mem_used_mb=1953 mem_total_mb=7812 mem_pct=25 power_state=Discharging battery=15 power_mw=-2000 fan_pct=23" STATS
# a status of two words (charging off: bypass) stays one word, so the line still splits into key=value words
st=$(ls -d "$R"/sys/class/power_supply/*/status | head -1); cp "$st" "$st.was"; printf 'Not charging\n' > "$st"
check "stats: power_state one word" "power_state=Not_charging battery=" STATS
mv "$st.was" "$st"
# iowait going backwards (proc(5) allows it): clamped, never wrapped into a huge busy figure
printf 'cpu  1600 0 1600 8500 50 0 0 0 0 0\n' > "$R/proc/stat"
"$T/hypnos-hwc" -s "$SOCK" STATS >/dev/null
printf 'cpu  1700 0 1700 8500 0 0 0 0 0 0\n' > "$R/proc/stat"
check "stats: iowait going backwards" "OK cpu=100 " STATS
# sleep: lights off, back after
check "suspend" "OK" SUSPEND
file_is "asleep: lights off" "$R/sys/class/leds/left:stick:0/brightness" 0
check "resume" "OK" RESUME
file_is "awake: lights back" "$R/sys/class/leds/left:stick:0/brightness" 255
check "unknown command" "ERR unknown" FROB
# the Home button: a tap, then a hold of 0.6 s (hold_ms 300 here): down, tap, down, hold, release
"$T/hypnos-hwc" -s "$SOCK" -e 6 -t 4000 > "$R/events" 2>&1 &
EPID=$!
sleep 0.3
python3 -I -c '
import struct, sys, time
def ev(f, v):
    f.write(struct.pack("llHHi", 0, 0, 1, 194, v)); f.write(struct.pack("llHHi", 0, 0, 0, 0, 0)); f.flush()
with open(sys.argv[1], "wb", buffering=0) as f:
    ev(f, 1); time.sleep(0.1); ev(f, 0); time.sleep(0.2)
    ev(f, 1); time.sleep(0.2); ev(f, 2); time.sleep(0.4); ev(f, 0); time.sleep(0.2)
' "$R/dev/input/event0"
wait $EPID
want="subscribed
EVENT home down
EVENT home tap
EVENT home down
EVENT home hold
EVENT home release"
[ "$(cat "$R/events")" = "$want" ] && ok "home: tap, then hold mid-press and release" || no "home events" "$(cat "$R/events" | tr '\n' '|')"
# events dropped by the kernel after a press (SYN_DROPPED, the release lost in the gap): the key's state is read at
# the next report (a pipe can't say: up), so the press ends there and no hold follows. (The pipe was closed by the
# last writer: a new file in dev/input makes the daemon look again and reopen it.)
touch "$R/dev/input/rescan"
"$T/hypnos-hwc" -s "$SOCK" -e 3 -t 1500 > "$R/events" 2>&1 &
EPID=$!
sleep 0.3
python3 -I -c '
import struct, sys, time
with open(sys.argv[1], "wb", buffering=0) as f:
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 1) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
    f.write(struct.pack("llHHi", 0, 0, 0, 3, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.6)
' "$R/dev/input/event0"
wait $EPID
want="subscribed
EVENT home down
EVENT home tap"
[ "$(cat "$R/events")" = "$want" ] && ok "home: a release lost to SYN_DROPPED ends the press, no hold" \
    || no "home after SYN_DROPPED" "$(cat "$R/events" | tr '\n' '|')"
# another device going away while Home is held on the first ends nothing: the press is the first device's
mkfifo "$R/dev/input/event1"
sleep 0.3
"$T/hypnos-hwc" -s "$SOCK" -e 4 -t 1500 > "$R/events" 2>&1 &
EPID=$!
sleep 0.3
python3 -I -c '
import struct, sys, time
other = open(sys.argv[2], "wb", buffering=0)
with open(sys.argv[1], "wb", buffering=0) as f:
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 1) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
    other.close(); time.sleep(0.6)
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
' "$R/dev/input/event0" "$R/dev/input/event1"
wait $EPID
rm -f "$R/dev/input/event1"
want="subscribed
EVENT home down
EVENT home hold
EVENT home release"
[ "$(cat "$R/events")" = "$want" ] && ok "home: another device going away doesn't end the press" \
    || no "home, other device gone" "$(cat "$R/events" | tr '\n' '|')"
# nor does another device's Home released while the first one's is held
mkfifo "$R/dev/input/event2"
sleep 0.3
"$T/hypnos-hwc" -s "$SOCK" -e 4 -t 1500 > "$R/events" 2>&1 &
EPID=$!
sleep 0.3
python3 -I -c '
import struct, sys, time
other = open(sys.argv[2], "wb", buffering=0)
with open(sys.argv[1], "wb", buffering=0) as f:
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 1) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
    other.write(struct.pack("llHHi", 0, 0, 1, 194, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.6)
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
other.close()
' "$R/dev/input/event0" "$R/dev/input/event2"
wait $EPID
rm -f "$R/dev/input/event2"
[ "$(cat "$R/events")" = "$want" ] && ok "home: another device's release doesn't end the press" \
    || no "home, other device's release" "$(cat "$R/events" | tr '\n' '|')"
stop
grep -q '^fan_mode=max$' "$R/data/hwd.state" && grep -q '^leds_mode=screen$' "$R/data/hwd.state" && grep -q '^fan_curve=30:0,40:50,44:100$' "$R/data/hwd.state" && ok "settings kept" || no "settings kept" "$(cat "$R/data/hwd.state")"
grep -q 'thermal_zone9/trip_point_2_temp 43000' "$R/data/hwd.state.trips" && ok "boot trips recorded" || no "boot trips recorded"
grep -q '^pad_layout=nintendo$' "$R/data/hwd.state.parity" && grep -q '^pad_remap=.*abxy=1' "$R/data/hwd.state.parity" \
    && ok "pad settings kept" || no "pad settings kept" "$(cat "$R/data/hwd.state.parity")"
# a kernel (or AynParts) that put the pad back to its defaults: the kept settings come back at start
put "$j/layout" xbox; put "$j/ignore_mask" fffff
# a restart in the same boot: the moved trips are not taken for the boot values; the mode comes back
start "$R" "$R/hwd.conf"
check "restart keeps boot trips" "cpu-0-0-0:trip_point_2_temp=40000/50000" FAN TRIPS
file_is "restart: max back on" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 40000
file_is "restart: pad layout back" "$j/layout" nintendo
file_is "restart: ignore mask back" "$j/ignore_mask" 0
# another writer (AynParts' settings page or its boot restore): a kept setting is put back at once (inotify)
printf 'xbox\n' > "$j/layout"
sleep 0.5
file_is "another writer's layout: put back" "$j/layout" nintendo
printf '5\n' > "$j/digital_trigger_threshold"
sleep 0.5
file_is "another writer's threshold: put back" "$j/digital_trigger_threshold" 200
# its calibration wizard: a new calibration is taken in and kept
printf '9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9\n' > "$j/calibration"
sleep 0.5
grep -q '^pad_calibration=9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9:9$' "$R/data/hwd.state.parity" \
    && ok "a new calibration from the wizard is kept" || no "calibration taken in" "$(grep calibration "$R/data/hwd.state.parity")"
printf 'garbage\n' > "$j/calibration"
sleep 0.5
grep -q '^pad_calibration=9:9:9' "$R/data/hwd.state.parity" && ok "a malformed calibration is not kept" || no "bad calibration kept"
printf '%s\n' "$long" > "$j/calibration"
sleep 0.5
grep -q '^pad_calibration=9:9:9' "$R/data/hwd.state.parity" && ok "a calibration too long to keep is not taken in" \
    || no "long calibration taken in" "$(grep calibration "$R/data/hwd.state.parity")"
stop
# the vendor's CPU floors (hwd.conf cpu_floor_khz): no profile goes under them
printf 'home_devices =\ncpu_floor_khz = policy0:600000 policy7:1000000\nreassert_ms = 600\n' > "$R/hwd.conf"
# and a damaged pad state: values no command would take are not written to the driver
printf 'pad_layout=snes\npad_triggers=both\npad_m1=rocket\npad_ignore=zz\npad_calibration=1:2\npad_remap=bogus\n' \
    > "$R/data/hwd.state.parity"
put "$j/layout" xbox; put "$j/m0_function" none; put "$j/ignore_mask" 0; put "$j/calibration" 0; put "$j/triggers" analog
start "$R" "$R/hwd.conf"
file_is "damaged pad state: no layout written" "$j/layout" xbox
file_is "damaged pad state: no M1 written" "$j/m0_function" none
file_is "damaged pad state: no ignore mask written" "$j/ignore_mask" 0
file_is "damaged pad state: no calibration written" "$j/calibration" 0
file_is "damaged pad state: a valid value still written" "$j/triggers" both
check "damaged pad state: no remap" "remap=off" PAD
# AynParts' RGB restore after hypnos-hwd started: the lights are put back at reassert_ms
check "leds colour before the other writer" "OK" LEDS COLOR ff8000
put "$R/sys/class/leds/left:stick:0/multi_intensity" "1 2 3"
sleep 1
file_is "lights put back after another writer" "$R/sys/class/leds/left:stick:0/multi_intensity" "255 128 0"
check "perf balanced" "OK" PERF SET balanced
file_is "balanced: vendor floor on policy0" "$R/sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq" 600000
file_is "balanced: vendor floor on policy7" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_min_freq" 1000000
file_is "balanced: no floor where none is given" "$R/sys/devices/system/cpu/cpufreq/policy3/scaling_min_freq" 300000
stop
# a damaged record of the boot trips: a value no trip has is not taken for the boot value (stock would write it)
sed 's#\(thermal_zone1/trip_point_2_temp\) .*#\1 999999999#' "$R/data/hwd.state.trips" > "$R/trips.new"
mv "$R/trips.new" "$R/data/hwd.state.trips"
start "$R" "$R/hwd.conf"
check "damaged boot trip: not taken" "cpu-0-0-0:trip_point_2_temp=40000/40000" FAN TRIPS
check "damaged boot trip: stock" "OK" FAN MODE stock
file_is "damaged boot trip: never written" "$R/sys/class/thermal/thermal_zone1/trip_point_2_temp" 40000
stop

# ---------------------------------------------------------------- mainline (ROCKNIX's device tree)
mainline_tree
R=$T/mainline
printf 'fan_interval_ms = 200\n' > "$R/hwd.conf"
start "$R" "$R/hwd.conf"
check "caps" "fan fan_pwm leds perf gpuboost backlight_top temps home" CAPS
sleep 0.4
# quiet's curve at the 70 C mean of cpu0-top and gpuss0: > base+10 (60+10) is false, > base+5 is true -> 77
file_is "pwm curve: quiet at 70 C" "$R/sys/class/hwmon/hwmon2/pwm1" 77
file_is "pwm enabled" "$R/sys/class/hwmon/hwmon2/pwm1_enable" 1
check "fan aggressive" "OK" FAN MODE aggressive
file_is "pwm curve: aggressive at 70 C (> base+15)" "$R/sys/class/hwmon/hwmon2/pwm1" 119
check "fan manual" "OK" FAN SET 40
file_is "manual 40 %" "$R/sys/class/hwmon/hwmon2/pwm1" 102
check "fan set wrapping past int" "ERR badarg" FAN SET 4294967346
check "fan set negative" "ERR badarg" FAN SET -1
# the zones' temperatures gone (a driver that went away): full speed, not the 0 C a failed read would give
check "fan quiet, temperatures unreadable" "OK" FAN MODE quiet
mv "$R/sys/class/thermal/thermal_zone0/temp" "$R/tz0"; mv "$R/sys/class/thermal/thermal_zone1/temp" "$R/tz1"
sleep 0.4
file_is "pwm: no temperature to read, full speed" "$R/sys/class/hwmon/hwmon2/pwm1" 255
mv "$R/tz0" "$R/sys/class/thermal/thermal_zone0/temp"; mv "$R/tz1" "$R/sys/class/thermal/thermal_zone1/temp"
sleep 0.4
file_is "pwm: temperatures back, the curve again" "$R/sys/class/hwmon/hwmon2/pwm1" 77
check "fan manual again" "OK" FAN SET 40
check "leds color" "OK" LEDS COLOR ff8000
file_is "leds: B G R on rgb:l1" "$R/sys/class/leds/rgb:l1/multi_intensity" "0 128 255"
check "gpu boost" "OK" GPUBOOST on
file_is "gpu 1 GHz" "$R/sys/class/devfreq/3d00000.gpu/max_freq" 1000000000
# the boost and the clock profile's GPU cap together: off under powersave keeps powersave's cap (it wrote the stock
# top, 680 MHz, undoing the cap: a per-game profile with gpuboost=on restored over an owner on powersave)
check "powersave with the boost" "OK" PERF SET powersave
file_is "powersave: 70 % of the raised top" "$R/sys/class/devfreq/3d00000.gpu/max_freq" 680000000
check "gpu boost off under powersave" "OK" GPUBOOST off
file_is "boost off: powersave's cap kept" "$R/sys/class/devfreq/3d00000.gpu/max_freq" 220000000
check "gpu boost on under performance" "OK" PERF SET performance
check "gpu boost on again" "OK" GPUBOOST on
file_is "performance: the raised top" "$R/sys/class/devfreq/3d00000.gpu/max_freq" 1000000000
check "perf balanced" "OK" PERF SET balanced
file_is "balanced: schedutil" "$R/sys/devices/system/cpu/cpufreq/policy7/scaling_governor" schedutil
file_is "balanced: gpu's own governor" "$R/sys/class/devfreq/3d00000.gpu/governor" simple_ondemand
check "suspend" "OK" SUSPEND
file_is "asleep: fan stopped" "$R/sys/class/hwmon/hwmon2/pwm1" 0
# the screens off with the SoC still hot (a game left running, charging): the fan still spins at 90 C
put "$R/sys/class/thermal/thermal_zone0/temp" 95000
sleep 0.4
file_is "asleep but at 95 C: full speed" "$R/sys/class/hwmon/hwmon2/pwm1" 255
put "$R/sys/class/thermal/thermal_zone0/temp" 72000
sleep 0.4
file_is "asleep, cool again: fan stopped" "$R/sys/class/hwmon/hwmon2/pwm1" 0
check "backlight top" "OK 10 255" BACKLIGHT top
check "no bottom backlight node" "ERR unsupported" BACKLIGHT bottom
check "no pad driver here" "ERR unsupported" PAD LAYOUT xbox
check "no bypass node here" "ERR unsupported" BYPASS ON
check "no digitiser here" "ERR unsupported" TOUCH top off
check "resume" "OK" RESUME
check "profile: none active" "OK active=none" PROFILE
check "profile: game in front" "OK active=com.armsx2" PROFILE FOREGROUND com.armsx2 rip.moth.cocoonshell
check "profile: perf applied" "profile=performance" PERF
check "profile: fan applied" "mode=max" FAN
check "profile: owner's settings kept" "OK" LEDS LEVEL high
grep -q '^perf=balanced$' "$R/data/hwd.state" && ok "profile: state file keeps the owner's perf" || no "state perf" "$(grep perf "$R/data/hwd.state")"
check "profile: game gone" "OK active=none" PROFILE FOREGROUND rip.moth.cocoonshell
check "profile: perf back" "profile=balanced" PERF
check "profile: fan back" "mode=manual" FAN
# a global change during a profiled game: to a key the profile sets (perf), it lasts until the game leaves and the
# setting from before the game comes back; to a key it leaves unset (GPU boost), it is the owner's and stays
check "profile: game in front again" "OK active=com.armsx2" PROFILE FOREGROUND com.armsx2
check "profile: owner's perf changed during the game" "OK" PERF SET powersave
check "profile: owner's gpu boost changed during the game" "OK" GPUBOOST off
grep -q '^gpu_boost=0$' "$R/data/hwd.state" && grep -q '^perf=balanced$' "$R/data/hwd.state" &&
    ok "profile: state file keeps the owner's gpu boost change, not the game's perf" || no "state during a game" "$(cat "$R/data/hwd.state")"
check "profile: game gone again" "OK active=none" PROFILE FOREGROUND rip.moth.cocoonshell
check "profile: the change during the game is undone" "profile=balanced" PERF
check "profile: the change to an unset key stays" "OK off" GPUBOOST
# the launcher's GAME START/END and ThorMenu's PROFILE FOREGROUND, in either order: the profile's keys win while
# the game is in front, and the session's (the system's perf, then GAME END's ui) are what come back after it
check "session: game start before the profile" "OK" GAME START psx steady
check "session: profile in front" "OK active=com.armsx2" PROFILE FOREGROUND com.armsx2
check "session: the profile's perf" "profile=performance" PERF
check "session: game end while the profile is still applied" "OK" GAME END
check "session: the profile's perf still, while it is in front" "profile=performance" PERF
check "session: game gone" "OK active=none" PROFILE FOREGROUND rip.moth.cocoonshell
check "session: GAME END's ui after the game, not GAME START's perf" "profile=ui" PERF
grep -q '^perf=ui$' "$R/data/hwd.state" && ok "session: ui kept" || no "session: state perf" "$(grep perf "$R/data/hwd.state")"
check "session: profile in front first" "OK active=com.armsx2" PROFILE FOREGROUND com.armsx2
check "session: game start after the profile" "OK" GAME START psx steady
check "session: GAME START doesn't override the profile's perf" "profile=performance" PERF
check "session: nor its lights" "system=ps2" LEDS
check "session: bad perf refused" "ERR badarg perf" GAME START psx turbo
check "session: game gone first" "OK active=none" PROFILE FOREGROUND rip.moth.cocoonshell
check "session: the system's perf while the session lasts" "profile=steady" PERF
check "session: and its lights" "system=psx" LEDS
check "session: game end" "OK" GAME END
check "session: ui" "profile=ui" PERF
check "profile: set" "OK pkg=org.ppsspp.ppsspp perf=powersave" PROFILE SET org.ppsspp.ppsspp perf=powersave
check "profile: bad value" "ERR badarg profile" PROFILE SET org.ppsspp.ppsspp perf=turbo
check "profile: list" "OK com.armsx2 org.ppsspp.ppsspp" PROFILE LIST
stop
# LineageOS's hwd.conf: the backlights are the framework's ("none")
printf 'backlight_top = none\nbacklight_bottom = none\n' > "$R/hwd.conf"
# and a damaged state file: values no daemon writes fall back to the defaults
printf 'perf=turbo\nleds_mode=disco\nleds_effect=wobble\nfan_mode=custom\nfan_curve=40:50,85:\n' > "$R/data/hwd.state"
start "$R" "$R/hwd.conf"
check "backlight none" "ERR unsupported" BACKLIGHT top
check "damaged state: perf balanced" "profile=balanced" PERF
check "damaged state: lights' defaults" "mode=system color=8a58ea level=140 effect=none" LEDS
check "damaged state: custom without a curve is moderate" "mode=moderate " FAN
check "damaged state: the bad curve dropped" "curve=-" FAN
stop

# every client slot taken (an app that opens connections and never closes them): a new client is turned away while
# they are fresh; once one has been idle for client_idle_ms (1 s here) it makes way. A subscriber never does.
export HYPNOS_HWD_CLIENT_IDLE_MS=1000
start "$R" "$R/hwd.conf"
unset HYPNOS_HWD_CLIENT_IDLE_MS
got=$(python3 -I -c '
import socket, subprocess, sys, time
hwc, sock = sys.argv[1], sys.argv[2]
def conn():
    s = socket.socket(socket.AF_UNIX); s.connect(sock); return s
held = [conn() for _ in range(15)]
sub = conn(); sub.sendall(b"SUBSCRIBE\n"); time.sleep(0.2)
r1 = subprocess.run([hwc, "-s", sock, "PING"], capture_output=True, text=True).stdout.strip()
time.sleep(1.3)
r2 = subprocess.run([hwc, "-s", sock, "PING"], capture_output=True, text=True).stdout.strip()
sub.setblocking(False)
alive = True
try:
    while True:
        if not sub.recv(100):
            alive = False
            break
except BlockingIOError:
    pass
print(r1 + "|" + r2 + "|" + ("sub-open" if alive else "sub-closed"))
' "$T/hypnos-hwc" "$SOCK" 2>&1)
# (turned away: "ERR busy", or nothing when the close beats hypnos-hwc's write)
case $got in "ERR busy|OK pong"*"|sub-open"|"|OK pong"*"|sub-open") ok "clients: full is busy; an idle one makes way, the subscriber stays" ;;
    *) no "clients: idle one makes way" "$got" ;; esac
grep -q "busy: a client idle for" "$R/hwd.log" && ok "clients: the dropped idle client is logged" || no "idle drop logged"
stop

# which pad the remap layer takes when two devices carry its name (a Bluetooth Xbox pad is also "Xbox Wireless
# Controller"): the one with AYN's ids, 045e:028e v1234, in either directory order; the name alone when none has
# them. tests/evshim.c stands in for evdev (plain files answer EVIOCGNAME and EVIOCGID).
if $CC -shared -fPIC -o "$T/evshim.so" "$HERE/tests/evshim.c" -ldl 2>/dev/null; then
    Rs=$R
    R=$T/evshim; mkdir -p "$R/dev/input" "$R/sys" "$R/proc" "$R/data"
    printf 'home_devices = none\npad_name = Test Pad\n' > "$R/hwd.conf"
    picked() {   # picked <event0's ids> <event1's ids>: the event file the remap layer went on to use
        rm -f "$R/dev/input/event"* "$R/data/"* "$R/evshim.log"
        [ -n "$1" ] && printf 'Test Pad\n%s\n' "$1" > "$R/dev/input/event0"
        [ -n "$2" ] && printf 'Test Pad\n%s\n' "$2" > "$R/dev/input/event1"
        LD_PRELOAD=$T/evshim.so EVSHIM_LOG=$R/evshim.log start "$R" "$R/hwd.conf" >/dev/null
        "$T/hypnos-hwc" -s "$SOCK" PAD REMAP SET abxy=1 >/dev/null 2>&1
        stop
        sort -u "$R/evshim.log" 2>/dev/null   # (each try at the pad logs one line)
    }
    [ "$(picked "045e 0b13 0509" "045e 028e 1234")" = event1 ] && ok "pad: AYN's ids win over a Bluetooth pad's (after it)" \
        || no "pad: AYN's ids, after" "$(cat "$R/evshim.log")"
    [ "$(picked "045e 028e 1234" "045e 0b13 0509")" = event0 ] && ok "pad: AYN's ids win over a Bluetooth pad's (before it)" \
        || no "pad: AYN's ids, before" "$(cat "$R/evshim.log")"
    [ "$(picked "045e 0b13 0509" "")" = event0 ] && ok "pad: the name alone when no device has AYN's ids" \
        || no "pad: name alone" "$(cat "$R/evshim.log")"
    # a remap waiting for its pad takes it as soon as it appears in /dev/input, not at the next 5 s retry
    rm -f "$R/dev/input/event"* "$R/data/"* "$R/evshim.log"
    LD_PRELOAD=$T/evshim.so EVSHIM_LOG=$R/evshim.log start "$R" "$R/hwd.conf" >/dev/null
    "$T/hypnos-hwc" -s "$SOCK" PAD REMAP SET abxy=1 >/dev/null 2>&1
    sleep 0.3
    # (as ueventd makes a node: created, then its mode set)
    printf 'Test Pad\n045e 028e 1234\n' > "$R/dev/input/event3"; chmod 0640 "$R/dev/input/event3"
    sleep 1
    stop
    [ "$(sort -u "$R/evshim.log" 2>/dev/null)" = event3 ] && ok "pad: a waiting remap takes the pad when it appears" \
        || no "pad: waiting remap, pad appears" "$(cat "$R/evshim.log" 2>/dev/null)"
    # Home after SYN_DROPPED with the key still down (EVIOCGKEY says so): the press goes on to its hold
    rm -f "$R/dev/input/event"* "$R/data/"*
    printf 'home_devices =\nhome_hold_ms = 300\n' > "$R/hwd.conf"
    mkfifo "$R/dev/input/event9"
    LD_PRELOAD=$T/evshim.so EVSHIM_KEYS=194 start "$R" "$R/hwd.conf" >/dev/null
    "$T/hypnos-hwc" -s "$SOCK" -e 4 -t 1500 > "$R/events" 2>&1 &
    EPID=$!
    sleep 0.3
    python3 -I -c '
import struct, sys, time
with open(sys.argv[1], "wb", buffering=0) as f:
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 1) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.05)
    f.write(struct.pack("llHHi", 0, 0, 0, 3, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.6)
    f.write(struct.pack("llHHi", 0, 0, 1, 194, 0) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(0.1)
' "$R/dev/input/event9"
    wait $EPID
    stop
    [ "$(tr '\n' '|' < "$R/events")" = "subscribed|EVENT home down|EVENT home hold|EVENT home release|" ] \
        && ok "home: after SYN_DROPPED a key still down stays down" || no "home, held through a gap" "$(tr '\n' '|' < "$R/events")"
    R=$Rs
else
    ok "pad: choice between same-named pads (skipped: no shared-library build here)"
fi

# the line parser fuzzed (tests/hwd-fuzz.py): random bytes and random protocol words at a sanitizer build on the
# vendor tree; it must still answer, and ASan/UBSan must have nothing to say
if [ -n "$SANF" ] && $CC $F $SANF -I"$GP" -I"$HERE" -o "$T/hypnos-hwd-san" "$HERE/hypnos-hwd.c" "$HERE/hw.c" \
        "$HERE/parity.c" "$HERE/pad.c" "$HERE/padff.c" "$HERE/padmap.c" "$GP/gameprof.c" "$GP/topapp.c" \
        "$GP/gameprof_hwd.c" -lm; then
    R=$T/vendor
    printf 'home_devices =\n' > "$R/hwd.conf"
    SOCK=$R/hwd.sock
    HYPNOS_SYS=$R/sys HYPNOS_PROC=$R/proc HYPNOS_DEV=$R/dev HYPNOS_HWD_STATE=$R/data/hwd.state \
        "$T/hypnos-hwd-san" -c "$R/hwd.conf" -s "$SOCK" 2>"$R/fuzz.log" &
    DPID=$!
    i=0; while [ ! -S "$SOCK" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    if python3 -I "$HERE/tests/hwd-fuzz.py" "$SOCK" "${FUZZ_LINES:-3000}" "${FUZZ_SEED:-1}" &&
            ! grep -q 'AddressSanitizer\|runtime error\|LeakSanitizer' "$R/fuzz.log"; then
        ok "fuzzed protocol lines ($SAN)"
    else
        no "fuzzed protocol lines" "$(grep -m3 'ERROR\|runtime error' "$R/fuzz.log")"
    fi
    stop
    # and the files it reads at start, damaged (hwd-fuzz.py --state): it must start, answer, and stay quiet
    bad=
    for seed in $(seq 1 "${FUZZ_STATES:-25}"); do
        python3 -I "$HERE/tests/hwd-fuzz.py" --state "$R/data/hwd.state" "$R/data/profiles.conf" "$seed" \
            "$R/sys" "$(cat "$R/proc/sys/kernel/random/boot_id")"
        HYPNOS_SYS=$R/sys HYPNOS_PROC=$R/proc HYPNOS_DEV=$R/dev HYPNOS_HWD_STATE=$R/data/hwd.state \
            HYPNOS_GAMEPROF_USER=$R/data/profiles.conf \
            "$T/hypnos-hwd-san" -c "$R/hwd.conf" -s "$SOCK" 2>"$R/fuzz.log" &
        DPID=$!
        i=0; while [ ! -S "$SOCK" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
        case $("$T/hypnos-hwc" -s "$SOCK" PING 2>&1) in "OK pong"*) ;; *) bad="$bad $seed(no pong)" ;; esac
        "$T/hypnos-hwc" -s "$SOCK" FAN >/dev/null 2>&1; "$T/hypnos-hwc" -s "$SOCK" PAD >/dev/null 2>&1
        "$T/hypnos-hwc" -s "$SOCK" PROFILE LIST >/dev/null 2>&1
        stop
        grep -q 'AddressSanitizer\|runtime error\|LeakSanitizer' "$R/fuzz.log" && bad="$bad $seed"
        # whatever the record said, no fan trip was moved past 150 C (out of the fan's reach) or under 0
        for f in "$R"/sys/class/thermal/thermal_zone*/trip_point_*_temp; do
            v=$(cat "$f"); case $v in *[!0-9]*|'') bad="$bad $seed(${f##*/thermal/}=$v)" ;; *)
                [ "$v" -le 150000 ] || bad="$bad $seed(${f##*/thermal/}=$v)" ;; esac
        done
    done
    [ -z "$bad" ] && ok "fuzzed state files (${FUZZ_STATES:-25} sets, $SAN)" \
        || no "fuzzed state files" "seeds:$bad; $(grep -m3 'ERROR\|runtime error' "$R/fuzz.log")"
else
    ok "fuzzed protocol lines (skipped: no sanitizers here)"
fi

echo "$PASS passed, $FAIL failed"
[ "$FAIL" = 0 ]
