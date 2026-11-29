#!/bin/sh
# handheld's custom fan curve on BananaOS's own image (the AYN Thor's stand-in /sys, system/tests/thor-sys.sh): the
# speed along the owner's five points, silent below the first, the reference temperature (the mean, the processor's,
# the graphics', the hottest zone), and the safety: the last point always 100 % at or under the ceiling, full speed
# from the ceiling whatever the curve says, a curve made of nonsense falling back to the safe one.
#   sh system/tests/fan-curve-test.sh
cd "$(dirname "$0")/../.." || exit 1
H=$PWD/system/rootfs/usr/libexec/banana/handheld
T=$(mktemp -d)
trap '[ -f "$T/run/fan.pid" ] && kill "$(cat "$T/run/fan.pid")" 2>/dev/null; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL fan-curve: $*"; fail=1; }
sh system/tests/thor-sys.sh "$T/sys"; mkdir -p "$T/data" "$T/tools"
export BANANA_SYS="$T/sys" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_TOOLS="$T/tools" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS=
at() { for t; do printf '%s ' "$(sh "$H" fan-at "$t")"; done; }
# the default curve (45:0 ... 85:100)
[ "$(at 30 45 50 60 85 99)" = "0 0 32 89 255 255 " ] || bad "default curve: $(at 30 45 50 60 85 99)"
# the owner's, out of order and with a last point too high and too slow: sorted, the last point 85 degrees and 100 %
echo "fan_curve = 70:50,40:0,95:20" > "$T/data/settings.conf"
[ "$(at 39 55 70 80 85 90)" = "0 64 128 213 255 255 " ] || bad "custom curve made safe: $(at 39 55 70 80 85 90)"
# a curve that would keep the fan off: its last point made 100 %, so it rises to full by 80 degrees
echo "fan_curve = 40:0,50:0,60:0,70:0,80:0" > "$T/data/settings.conf"
[ "$(at 70 79 80 90)" = "0 230 255 255 " ] || bad "an all-off curve: $(at 70 79 80 90)"
# nonsense: the safe single point (full at the ceiling)
echo "fan_curve = hot:loud" > "$T/data/settings.conf"
[ "$(at 50 85)" = "0 255 " ] || bad "nonsense curve: $(at 50 85)"
# the loop: the processor's zones at 60, the graphics' at 80 (the stand-in's 13 zones: cpuss0-3, cpu7-top, gpuss-0..7)
for z in 0 1 2 3 4; do echo 60000 > "$T/sys/class/thermal/thermal_zone$z/temp"; done
for z in 5 6 7 8 9 10 11 12; do echo 80000 > "$T/sys/class/thermal/thermal_zone$z/temp"; done
echo 81000 > "$T/sys/class/thermal/thermal_zone7/temp"
pw() { sleep 0.7; cat "$T/sys/class/hwmon/hwmon0/pwm1"; }
# (the curve's 90-degree point brought down to the 85-degree ceiling: 81 degrees, the hottest, is 84 %)
for r in cpu:64 gpu:204 mean:143 hottest:214; do
    printf 'fan_curve = 50:0,60:25,70:50,80:80,90:100\nfan_ref = %s\n' "${r%:*}" > "$T/data/settings.conf"
    sh "$H" fan custom; v=$(pw)
    [ "$v" = "${r#*:}" ] || bad "custom loop by $(echo "${r%:*}"): pwm $v, want ${r#*:}"
done
# the profiles are as they were
printf 'fan_ref = mean\n' > "$T/data/settings.conf"; sh "$H" fan moderate
[ "$(pw)" = 119 ] || bad "moderate at a 72 degree mean: $(cat "$T/sys/class/hwmon/hwmon0/pwm1")"
[ $fail = 0 ] && echo "fan-curve: all checks passed"
exit $fail
