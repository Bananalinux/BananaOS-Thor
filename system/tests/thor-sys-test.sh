#!/bin/sh
# system/tests/thor-sys.sh (the AYN Thor's stand-in /sys) read by the tools that run on it: sysstat's meters, handheld's
# native caps, fan and rings, banana-perf's three clusters and the GPU, tune's idle-state quirk around a sleep. Each
# check is something a tool would get wrong if a name in the stand-in were not the one it looks for.
#   sh system/tests/thor-sys-test.sh
cd "$(dirname "$0")/../.." || exit 1
R=$PWD/system/rootfs
L=$R/usr/libexec/banana
T=$(mktemp -d)
trap 'for p in "$T"/run/*.pid; do [ -f "$p" ] && kill "$(cat "$p")" 2>/dev/null; done; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL thor-sys: $*"; fail=1; }
sh system/tests/thor-sys.sh "$T/sys" || { echo "FAIL thor-sys: the tree wasn't made"; exit 1; }
S=$T/sys
mkdir -p "$T/proc" "$T/run" "$T/data" "$T/tools"
printf 'MemTotal:       16000000 kB\nMemAvailable:   12000000 kB\n' > "$T/proc/meminfo"
echo "cpu  1000 0 500 8000 500 0 0 0 0 0" > "$T/proc/stat"
export BANANA_SYS="$S" BANANA_PROC="$T/proc" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_TOOLS="$T/tools" ROCKNIX_SETTINGS=

# sysstat: the hottest zones by the Thor's names (cpuss*, cpu7-top, gpuss-*), the X3's clock, the battery's power
echo 61000 > "$S/class/thermal/thermal_zone4/temp"; echo 57000 > "$S/class/thermal/thermal_zone9/temp"
echo 2956800 > "$S/devices/system/cpu/cpufreq/policy7/scaling_cur_freq"
o=$(sh "$L/sysstat")
for want in cpu_c=61 gpu_c=57 cpu_mhz=2956 gpu_mhz=285 battery=72 power_state=Discharging power_mw=-3198 fan_pct=0 mem_total_mb=15625; do
    echo "$o" | grep -qx "$want" || bad "sysstat: no $want in: $(echo "$o" | tr '\n' ' ')"
done

# handheld on BananaOS's own image: a fan and rings, no GPU boost (680 MHz is the table's top)
[ "$(sh "$L/handheld" caps | tr '\n' ' ')" = "fan leds " ] || bad "handheld caps: $(sh "$L/handheld" caps | tr '\n' ' ')"
sh "$L/handheld" leds cyan high
[ "$(cat "$S/devices/platform/multi-ledr4/leds/rgb:r4/multi_intensity")" = "255 220 0" ] || bad "rings: $(cat "$S/devices/platform/multi-ledr4/leds/rgb:r4/multi_intensity")"
[ "$(cat "$S/devices/platform/multi-ledl1/leds/rgb:l1/brightness")" = 255 ] || bad "rings' brightness"
for z in 0 1 2 3 4 5 6 7 8 9 10 11 12; do echo 80000 > "$S/class/thermal/thermal_zone$z/temp"; done
BANANA_FAN_INTERVAL=0.2 sh "$L/handheld" fan moderate; sleep 0.6
[ "$(cat "$S/class/hwmon/hwmon0/pwm1")" = 153 ] || bad "fan at 80 degrees, moderate: $(cat "$S/class/hwmon/hwmon0/pwm1")"
sh "$L/handheld" sleep
[ "$(cat "$S/class/hwmon/hwmon0/pwm1")" = 0 ] && [ ! -f "$T/run/fan.pid" ] || bad "fan after handheld sleep: $(cat "$S/class/hwmon/hwmon0/pwm1")"
[ "$(cat "$S/devices/platform/multi-ledr4/leds/rgb:r4/brightness")" = 0 ] || bad "rings lit after handheld sleep"

# banana-perf: each cluster capped at its own share, the GPU's governor
BANANA_CPUFREQ="$S/devices/system/cpu/cpufreq" BANANA_DEVFREQ="$S/class/devfreq" sh "$R/usr/bin/banana-perf" powersave
[ "$(cat "$S/devices/system/cpu/cpufreq/policy0/scaling_max_freq")" = 1363200 ] || bad "perf powersave policy0: $(cat "$S/devices/system/cpu/cpufreq/policy0/scaling_max_freq")"
[ "$(cat "$S/devices/system/cpu/cpufreq/policy7/scaling_max_freq")" = 2227200 ] || bad "perf powersave policy7: $(cat "$S/devices/system/cpu/cpufreq/policy7/scaling_max_freq")"
BANANA_CPUFREQ="$S/devices/system/cpu/cpufreq" BANANA_DEVFREQ="$S/class/devfreq" sh "$R/usr/bin/banana-perf" performance
[ "$(cat "$S/devices/system/cpu/cpufreq/policy3/scaling_governor")" = performance ] && [ "$(cat "$S/class/devfreq/3d00000.gpu/governor")" = performance ] ||
    bad "perf performance: $(cat "$S/devices/system/cpu/cpufreq/policy3/scaling_governor") / $(cat "$S/class/devfreq/3d00000.gpu/governor")"

# tune: thor.conf's quirk (cpu0/state1 off) lifted for a sleep and back after
export BANANA_HW_CONF="$R/etc/banana/hw/thor.conf"
sh "$L/tune" sleep pre; [ "$(cat "$S/devices/system/cpu/cpu0/cpuidle/state1/disable")" = 0 ] || bad "tune sleep pre: state1 still off"
sh "$L/tune" sleep post; [ "$(cat "$S/devices/system/cpu/cpu0/cpuidle/state1/disable")" = 1 ] || bad "tune sleep post: state1 on"

# the names the profile gives are the stand-in's
. "$R/etc/banana/hw/thor.conf"
[ -d "$S/class/backlight/$HW_BACKLIGHT_TOP" ] && [ -d "$S/class/backlight/$HW_BACKLIGHT_BOTTOM" ] || bad "thor.conf's backlights aren't in the tree"
[ $fail = 0 ] && echo "thor-sys: all checks passed"
exit $fail
