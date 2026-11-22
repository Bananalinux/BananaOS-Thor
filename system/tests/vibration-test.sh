#!/bin/sh
# vibration (Settings > System > Vibration) against a stand-in /sys and banana-pad: where the row shows, what each
# level writes (the pad driver's rumble_enable, the haptics' gain) and that a change buzzes once; off never buzzes.
# The gain and the buzz reaching the Thor's motor (EV_FF on qcom-hv-haptics) can't be proven here.
#   sh system/tests/vibration-test.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
V=$PWD/system/rootfs/usr/libexec/banana/vibration
mkdir -p "$T/sys" "$T/lx" "$T/data"
printf '#!/bin/sh\necho "$@" >> "%s/pad.calls"\n' "$T" > "$T/lx/banana-pad"; chmod +x "$T/lx/banana-pad"
run() { BANANA_SYS=$T/sys BANANA_LIBEXEC=$T/lx BANANA_DATA=$T/data sh "$V" "$@"; }
calls() { tr '\n' '|' 2>/dev/null < "$T/pad.calls"; rm -f "$T/pad.calls"; }

check "$(run caps)" "no" "no motor: no row"
mkdir -p "$T/sys/class/input/input7"; echo qcom-hv-haptics > "$T/sys/class/input/input7/name"
check "$(run caps)" "yes" "the PMIC haptics' input device: the row"
mkdir -p "$T/sys/module/rsinput/parameters"; echo Y > "$T/sys/module/rsinput/parameters/rumble_enable"
R=$T/sys/module/rsinput/parameters/rumble_enable
run set low; check "$(cat "$R") $(calls)" "1 gain 16384|buzz 300|" "low: on, the lowest gain the driver keeps, a buzz"
run set high; check "$(cat "$R") $(calls)" "1 gain 32767|buzz 300|" "high: the top gain"
run set off; check "$(cat "$R") [$(calls)]" "0 []" "off: the driver's rumble off, no buzz"
run test; check "[$(calls)]" "[]" "the test while off: nothing"
echo 1 > "$R"; run test; check "$(calls)" "buzz 300|" "the test while on"
run set loud 2>/dev/null; check $? 2 "an unknown level: refused"
printf 'vibration = medium\n' > "$T/data/settings.conf"
run boot; check "$(cat "$R") $(calls)" "1 gain 24576|" "boot: settings.conf's level, no buzz"

echo "vibration test: $passed passed, $failed failed"
[ $failed = 0 ]
