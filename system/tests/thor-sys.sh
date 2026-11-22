#!/bin/sh
# thor-sys.sh <dir>: a stand-in for the AYN Thor's /sys in <dir>, for tests of the tools (BANANA_SYS=<dir>) and of
# bananad (mounted over /sys in a namespace: system/bananad/tests/sleep-test.d/thor.sh). Shared by the four streams:
# add what your tool reads, never change what is here without running everyone's tests.
# The names come from the tree, not from a Thor (none has been seen by these tests):
#   drm          card0-DSI-1 (bottom, 1080x1240), card0-DSI-2 (top, 1080x1920), card0-DP-1 (empty)
#   backlights   the panels' own, named after their DSI hosts (thor.conf's HW_BACKLIGHT_TOP / _BOTTOM)
#   cpufreq      three clusters, policy0 (A510 x3), policy3 (A715/A710 x4), policy7 (X3) (banana-perf's comment)
#   cpuidle      cpu0..7 with state0..2, cpu0/state1 kept off (thor.conf's HW_CPUIDLE_OFF; tune)
#   devfreq      3d00000.gpu, the Adreno 740 (handheld's GPUFREQ), top clock 680 MHz as Linux 7.2 ships it
#   hwmon        the pwm-fan with its tach: pwm1, pwm1_enable, fan1_input (qcs8550-ayn-common.dtsi's pwm-fan)
#   leds         the rings, multi-led{l,r}{1-4}/leds/rgb:{l,r}N (qcs8550-ayn-thor.dts; handheld's rings)
#   thermal      cpuss0-3, cpu7-top, gpuss-0..7 (qcs8550-ayn-common.dtsi's thermal-zones, "-thermal" left off)
#   power_supply qcom_battmgr's (mainline names): qcom-battmgr-bat (the properties mainline gives; units as the kernel's:
#                uAh, uA, uW, uV, tenths of a degree, seconds), qcom-battmgr-usb (input_current_limit: patches 0051/0052)
#   power        state, mem_sleep (left alone when the caller made them, as the sleep test's FIFO)
# The values are a Thor at rest on the battery: 50 degrees, 72 %, 3.2 W out. A test changes what it needs after.
# Real sysfs has class/* as links into devices/; here they are directories, as the other stand-ins have them.
set -e
S=${1:?usage: thor-sys.sh <dir>}
w() { mkdir -p "$(dirname "$1")"; printf '%s\n' "$2" > "$1"; }
# the panels
for b in ae96000.dsi.0 ae94000.dsi.0; do
    w "$S/class/backlight/$b/max_brightness" 4095; w "$S/class/backlight/$b/brightness" 2048
    w "$S/class/backlight/$b/actual_brightness" 2048; w "$S/class/backlight/$b/bl_power" 0; w "$S/class/backlight/$b/type" raw
done
# the panels' connectors (msm's card0, unverified: DSI-1 the bottom panel, DSI-2 the top; the top's 120 and 60 Hz modes
# are both 1080x1920) and the USB-C port's DisplayPort, nothing plugged in
w "$S/class/drm/card0-DSI-1/modes" 1080x1240; w "$S/class/drm/card0-DSI-1/status" connected
mkdir -p "$S/class/drm/card0-DSI-2"; printf '1080x1920\n1080x1920\n' > "$S/class/drm/card0-DSI-2/modes"; w "$S/class/drm/card0-DSI-2/status" connected
mkdir -p "$S/class/drm/card0-DP-1"; : > "$S/class/drm/card0-DP-1/modes"; w "$S/class/drm/card0-DP-1/status" disconnected
# the CPU's clusters
C=$S/devices/system/cpu
cl() {  # cl <policy> <cpus> <min kHz> <max kHz> <available...>
    p=$C/cpufreq/policy$1; lo=$3; hi=$4; cpus=$2; shift 4
    w "$p/related_cpus" "$cpus"; w "$p/affected_cpus" "$cpus"
    w "$p/cpuinfo_min_freq" "$lo"; w "$p/cpuinfo_max_freq" "$hi"; w "$p/scaling_min_freq" "$lo"; w "$p/scaling_max_freq" "$hi"
    w "$p/scaling_cur_freq" "$lo"; w "$p/scaling_governor" schedutil; w "$p/scaling_available_frequencies" "$*"
    w "$p/scaling_available_governors" "performance schedutil powersave"
}
cl 0 "0 1 2" 307200 2016000 307200 441600 556800 672000 787200 902400 1017600 1132800 1248000 1363200 1478400 1593600 1708800 1824000 1939200 2016000
cl 3 "3 4 5 6" 499200 2803200 499200 614400 729600 844800 940800 1056000 1171200 1286400 1401600 1497600 1612800 1728000 1843200 1958400 2054400 2169600 2284800 2400000 2515200 2630400 2726400 2803200
cl 7 "7" 595200 3187200 595200 729600 864000 998400 1132800 1248000 1363200 1478400 1593600 1708800 1843200 1977600 2092800 2227200 2342400 2476800 2592000 2726400 2841600 2956800 3187200
for n in 0 1 2 3 4 5 6 7; do
    w "$C/cpu$n/online" 1
    for s in 0 1 2; do w "$C/cpu$n/cpuidle/state$s/disable" 0; w "$C/cpu$n/cpuidle/state$s/name" "state$s"; done
done
w "$C/cpu0/cpuidle/state1/disable" 1
w "$C/online" 0-7
# the GPU
G=$S/class/devfreq/3d00000.gpu
w "$G/available_frequencies" "220000000 285000000 350000000 401000000 487000000 545000000 610000000 680000000"
w "$G/cur_freq" 285000000; w "$G/min_freq" 220000000; w "$G/max_freq" 680000000; w "$G/governor" simple_ondemand
w "$G/available_governors" "simple_ondemand performance powersave userspace"
# the fan
H=$S/class/hwmon/hwmon0
w "$H/name" pwmfan; w "$H/pwm1" 0; w "$H/pwm1_enable" 1; w "$H/fan1_input" 0
# the rings round the sticks
for s in l r; do for n in 1 2 3 4; do
    d=$S/devices/platform/multi-led$s$n/leds/rgb:$s$n
    w "$d/brightness" 0; w "$d/max_brightness" 255; w "$d/multi_intensity" "0 0 0"; w "$d/multi_index" "blue green red"
done; done
# the thermal zones
i=0
for t in cpuss0 cpuss1 cpuss2 cpuss3 cpu7-top gpuss-0 gpuss-1 gpuss-2 gpuss-3 gpuss-4 gpuss-5 gpuss-6 gpuss-7; do
    w "$S/class/thermal/thermal_zone$i/type" "$t"; w "$S/class/thermal/thermal_zone$i/temp" 50000; i=$((i + 1))
done
# the battery and the USB port (qcom_battmgr)
B=$S/class/power_supply/qcom-battmgr-bat
w "$B/type" Battery; w "$B/status" Discharging; w "$B/health" Good; w "$B/present" 1; w "$B/technology" Li-poly
w "$B/capacity" 72; w "$B/cycle_count" 41; w "$B/charge_full" 7650000; w "$B/charge_full_design" 8000000
w "$B/charge_now" 5508000; w "$B/current_now" -820000; w "$B/voltage_now" 3900000; w "$B/power_now" 3198000
w "$B/temp" 312; w "$B/time_to_empty_avg" 23400; w "$B/time_to_full_avg" 0; w "$B/model_name" Thor
U=$S/class/power_supply/qcom-battmgr-usb
w "$U/type" USB; w "$U/online" 0; w "$U/usb_type" "[Unknown] SDP DCP CDP"; w "$U/input_current_limit" 3000000
w "$U/voltage_now" 0; w "$U/current_now" 0
# sleep
[ -e "$S/power/state" ] || w "$S/power/state" "freeze mem"
[ -e "$S/power/mem_sleep" ] || w "$S/power/mem_sleep" "[s2idle]"
exit 0
