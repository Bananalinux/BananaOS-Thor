#!/bin/sh
# usr/libexec/banana/handheld against a made-up /sys (the AYN Thor's fan and its two HTR3212 rings) and stand-ins for
# ROCKNIX's tools: what this handheld has, the fan profile as ROCKNIX's cooling.profile with its service restarted,
# the stick lights in a colour, by system, off, the battery's, the breathing effect, the GPU boost.
HERE=$(cd "$(dirname "$0")/.." && pwd)
H=$HERE/../system/rootfs/usr/libexec/banana/handheld
T=$(mktemp -d)
trap '[ -f "$T/run/leds-effect.pid" ] && kill $(cat "$T/run/leds-effect.pid") 2>/dev/null; rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL handheld: $*"; fail=1; }
mkdir -p "$T/sys/class/hwmon/hwmon3" "$T/tools" "$T/data" "$T/run"
: > "$T/sys/class/hwmon/hwmon3/pwm1"
for s in l r; do for n in 1 2 3 4; do d=$T/sys/devices/platform/multi-led$s$n/leds/rgb:$s$n; mkdir -p "$d"; echo 0 > "$d/brightness"; done; done
for t in analog_sticks_ledcontrol ledcontrol gpu_overclock systemctl; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$t" "$T" > "$T/tools/$t"; chmod +x "$T/tools/$t"
done
export BANANA_SYS="$T/sys" BANANA_TOOLS="$T/tools" BANANA_DATA="$T/data" BANANA_RUN="$T/run" ROCKNIX_SETTINGS="$T/system.cfg" \
    BANANA_SYSTEMCTL="$T/tools/systemctl" BANANA_LIBEXEC="$(dirname "$H")" BANANA_INPUTPLUMBER="$T/none"
ok() { grep -qF -- "$2" "$T/$1" || bad "no '$2' in $1"; }
[ "$(sh "$H" caps | tr '\n' ' ')" = "fan leds gpuboost " ] || bad "caps: $(sh "$H" caps | tr '\n' ' ')"
sh "$H" fan aggressive; ok system.cfg "cooling.profile=aggressive"; ok log "systemctl restart fancontrol"
sh "$H" fan loud 2>/dev/null && bad "an unknown fan profile was taken"
# the owner's own curve (Settings > Fan curve) on ROCKNIX: its fancontrol reads a custom profile from
# /storage/.config/fancontrol.conf (eight steps, highest first; without the file it goes back to moderate, as the owner's
# Thor did on 2026-11-23), so the curve is written there as steps, never slower than the curve at any temperature
FC=$T/fancontrol.conf; export BANANA_FANCONTROL_CONF="$FC"
echo "# the owner's own" > "$FC"
printf 'fan_curve = 45:0,55:25,65:45,75:70,85:100\n' > "$T/data/settings.conf"
: > "$T/log"; sh "$H" fan custom; ok system.cfg "cooling.profile=custom"; ok log "systemctl restart fancontrol"
[ "$(cat "$FC.before-banana" 2>/dev/null)" = "# the owner's own" ] || bad "fan custom: the owner's fancontrol.conf wasn't kept beside it"
if bash -c "source '$FC' && [ \${#SPEEDS[@]} = 8 ] && [ \${#TEMPS[@]} = 8 ] && [ \${SPEEDS[0]} = 255 ] && [ \${SPEEDS[7]} = 0 ] && [ \${TEMPS[7]} = 0 ] && [ \${TEMPS[0]} -le 85000 ]" 2>/dev/null; then
    # ROCKNIX's own loop over it (the first step the temperature is above), against the curve at each degree
    for t in 30 44 45 46 50 55 56 60 65 70 75 80 84 85 86 95; do
        got=$(bash -c "source '$FC'; i=0; for x in \"\${TEMPS[@]}\"; do (( $t * 1000 > x )) && break; i=\$((i + 1)); done; echo \${SPEEDS[\$i]}")
        want=$(sh "$H" fan-at $t)
        [ -n "$got" ] && [ "$got" -ge "$want" ] || bad "fan custom at $t degrees: ROCKNIX's steps give '$got', the curve $want"
    done
    [ "$(bash -c "source '$FC'; echo \${SPEEDS[*]}" | tr ' ' '\n' | sort -rn | tr '\n' ' ')" = "$(bash -c "source '$FC'; echo \${SPEEDS[*]}" | tr ' ' '\n' | tr '\n' ' ')" ] || bad "fan custom: the steps' speeds don't fall: $(cat "$FC")"
    [ "$(bash -c "source '$FC'; i=0; for x in \"\${TEMPS[@]}\"; do (( 40000 > x )) && break; i=\$((i + 1)); done; echo \${SPEEDS[\$i]}")" = 0 ] || bad "fan custom: the fan isn't off at 40 degrees, under the curve's first point"
else bad "fan custom: no eight steps in fancontrol.conf: $(cat "$FC" 2>/dev/null | tr '\n' '|')"; fi
# a second time: its own file written again, the owner's kept one not overwritten by it
sh "$H" fan custom; [ "$(cat "$FC.before-banana" 2>/dev/null)" = "# the owner's own" ] || bad "fan custom twice lost the owner's fancontrol.conf"
sh "$H" fan quiet; ok system.cfg "cooling.profile=quiet"; [ -s "$FC" ] || bad "fan quiet took the custom file away"
: > "$T/data/settings.conf"
sh "$H" leds blue high; ok log "analog_sticks_ledcontrol 255 0 0 255 0 0 255"; ok system.cfg "led.color=rgb"
printf 'leds = system\nleds_level = low\n' > "$T/data/settings.conf"
sh "$H" leds-system psx; ok log "analog_sticks_ledcontrol 64 0 220 255 0 220 255"
sh "$H" leds off; ok log "ledcontrol off"; ok system.cfg "led.color=off"
sh "$H" leds battery; ok log "ledcontrol battery"
printf 'leds = red\nleds_effect = breathe\n' > "$T/data/settings.conf"
sh "$H" leds red; sleep 0.5
[ -f "$T/run/leds-effect.pid" ] || bad "no breathing effect running"
[ "$(cat "$T/sys/devices/platform/multi-ledl1/leds/rgb:l1/brightness")" != 0 ] || bad "the effect didn't touch the rings"
sh "$H" leds-effect none; [ ! -f "$T/run/leds-effect.pid" ] || bad "the effect didn't stop"
sh "$H" gpu on; ok log "gpu_overclock enable"
sh "$H" poweroff-after 60; ok system.cfg "system.shutdown_delay=3600"; ok system.cfg "system.suspend.enable_timed_shutdown=1"
sh "$H" poweroff-after 0; ok system.cfg "system.suspend.enable_timed_shutdown=0"
# a handheld with none of it: nothing listed, nothing done
[ -z "$(BANANA_SYS="$T/none" BANANA_TOOLS="$T/none" sh "$H" caps)" ] || bad "caps on a plain handheld"
# BananaOS's own image (none of ROCKNIX's tools): the same commands done here. The fan's speed from the CPU and GPU
# zones' mean temperature by the profile's curve, the rings' files written (blue, green, red), the GPU's top clock, the battery's colour
N=$T/native; mkdir -p "$N/sys/class/hwmon/hwmon1" "$N/sys/class/thermal/thermal_zone0" "$N/sys/class/thermal/thermal_zone1" "$N/sys/class/thermal/thermal_zone2" \
    "$N/sys/class/devfreq/3d00000.gpu" "$N/sys/class/power_supply/battery" "$N/tools" "$N/run" "$N/data"
echo 0 > "$N/sys/class/hwmon/hwmon1/pwm1"; echo 0 > "$N/sys/class/hwmon/hwmon1/pwm1_enable"
echo cpu-0-0 > "$N/sys/class/thermal/thermal_zone0/type"; echo 70000 > "$N/sys/class/thermal/thermal_zone0/temp"
echo battery > "$N/sys/class/thermal/thermal_zone1/type"; echo 20000 > "$N/sys/class/thermal/thermal_zone1/temp"
echo gpuss-0 > "$N/sys/class/thermal/thermal_zone2/type"; echo 80000 > "$N/sys/class/thermal/thermal_zone2/temp"
echo 680000000 > "$N/sys/class/devfreq/3d00000.gpu/max_freq"
echo 12 > "$N/sys/class/power_supply/battery/capacity"; echo Discharging > "$N/sys/class/power_supply/battery/status"
for s in l r; do for n in 1 2 3 4; do d=$N/sys/devices/platform/multi-led$s$n/leds/rgb:$s$n; mkdir -p "$d"; echo 0 > "$d/brightness"; : > "$d/multi_intensity"; done; done
nat() { env BANANA_SYS="$N/sys" BANANA_TOOLS="$N/tools" BANANA_DATA="$N/data" BANANA_RUN="$N/run" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$H" "$@"; }
L1="$N/sys/devices/platform/multi-ledl1/leds/rgb:l1"
# a GPU whose table ends at 680 MHz (Linux 7.2's Adreno 740): no boost to offer, and none set
echo "220000000 310000000 680000000" > "$N/sys/class/devfreq/3d00000.gpu/available_frequencies"
[ "$(nat caps | tr '\n' ' ')" = "fan leds " ] || bad "native caps, no 1 GHz clock: $(nat caps | tr '\n' ' ')"
nat gpu on; [ "$(cat "$N/sys/class/devfreq/3d00000.gpu/max_freq")" = 680000000 ] || bad "a boost set with no 1 GHz clock"
echo "220000000 310000000 680000000 1000000000" > "$N/sys/class/devfreq/3d00000.gpu/available_frequencies"
[ "$(nat caps | tr '\n' ' ')" = "fan leds gpuboost " ] || bad "native caps: $(nat caps | tr '\n' ' ')"
# (the CPU zone at 70 and the GPU's at 80: their mean, 75, is the next step up; the battery's zone doesn't count)
nat fan moderate; sleep 0.6
[ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" = 119 ] || bad "native fan at 70 and 80 degrees, moderate: $(cat "$N/sys/class/hwmon/hwmon1/pwm1")"
echo 70000 > "$N/sys/class/thermal/thermal_zone2/temp"; sleep 0.6
[ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" = 102 ] || bad "native fan at 70 degrees, moderate: $(cat "$N/sys/class/hwmon/hwmon1/pwm1")"
echo 40000 > "$N/sys/class/thermal/thermal_zone0/temp"; echo 40000 > "$N/sys/class/thermal/thermal_zone2/temp"; sleep 0.6
[ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" = 0 ] || bad "native fan at 40 degrees: $(cat "$N/sys/class/hwmon/hwmon1/pwm1")"
kill "$(cat "$N/run/fan.pid")" 2>/dev/null
nat leds blue high
[ "$(cat "$L1/multi_intensity")" = "255 0 0" ] && [ "$(cat "$L1/brightness")" = 255 ] || bad "native leds blue: $(cat "$L1/multi_intensity") $(cat "$L1/brightness")"
nat leds battery; sleep 0.3
[ "$(cat "$L1/multi_intensity")" = "0 0 255" ] || bad "native battery colour at 12 %: $(cat "$L1/multi_intensity")"
nat leds off; [ "$(cat "$L1/brightness")" = 0 ] || bad "native leds off"
[ -f "$N/run/leds-battery.pid" ] && bad "the battery's loop outlived leds off"
nat gpu on; [ "$(cat "$N/sys/class/devfreq/3d00000.gpu/max_freq")" = 1000000000 ] || bad "native gpu boost"
# a colour chosen with the effect Steady stops a breathing loop still running (it overwrote the level each 0.1 s)
printf 'leds = red\nleds_effect = breathe\n' > "$N/data/settings.conf"; nat leds red; sleep 0.3
[ -f "$N/run/leds-effect.pid" ] || bad "native: no breathing to stop"
printf 'leds = red\nleds_effect = none\n' > "$N/data/settings.conf"; nat leds green low; sleep 0.3
[ -f "$N/run/leds-effect.pid" ] && { bad "native: the breathing outlived a steady colour"; kill "$(cat "$N/run/leds-effect.pid")"; }
[ "$(cat "$L1/brightness")" = 64 ] || bad "native steady green low: brightness $(cat "$L1/brightness")"
# a sleep: the rings dark and every loop gone (the fan's, the battery colour's, the breathing), the fan stopped; then
# boot's restore brings the fan's loop and the rings back as Settings keeps them
printf 'fan = moderate\nleds = blue\nleds_effect = breathe\n' > "$N/data/settings.conf"
echo 70000 > "$N/sys/class/thermal/thermal_zone0/temp"; echo 70000 > "$N/sys/class/thermal/thermal_zone2/temp"
nat boot; sleep 0.6
[ -f "$N/run/fan.pid" ] && [ -f "$N/run/leds-effect.pid" ] || bad "native boot: the fan's loop and the breathing"
nat sleep
[ -f "$N/run/fan.pid" ] || [ -f "$N/run/leds-effect.pid" ] || [ -f "$N/run/leds-battery.pid" ] && bad "a loop outlived the sleep"
sleep 0.3
[ "$(cat "$L1/brightness")" = 0 ] && [ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" = 0 ] || bad "asleep: rings $(cat "$L1/brightness"), fan $(cat "$N/sys/class/hwmon/hwmon1/pwm1")"
nat boot; sleep 0.6
[ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" = 102 ] && [ "$(cat "$L1/multi_intensity")" = "255 0 0" ] || bad "after the sleep: fan $(cat "$N/sys/class/hwmon/hwmon1/pwm1"), rings $(cat "$L1/multi_intensity")"
for l in fan leds-effect leds-battery; do [ -f "$N/run/$l.pid" ] && kill "$(cat "$N/run/$l.pid")" 2>/dev/null; done
# on ROCKNIX its own sleep hooks do it: nothing here
n=$(wc -l < "$T/log"); sh "$H" sleep; [ "$(wc -l < "$T/log")" = "$n" ] || bad "sleep under ROCKNIX called its tools"
# Settings > Power > Sleep on ROCKNIX: what its power key does (input_sense: rocknix-fake-suspend power), started as a
# unit of its own through systemd-run (the menu's chroot can't run it in ROCKNIX's view), with input.service's HOME;
# not waited for (asleep, the script stays until the wake or its timed shutdown)
printf '#!/bin/sh\necho "systemd-run $*" >> "%s/log"\n' "$T" > "$T/tools/systemd-run"; chmod +x "$T/tools/systemd-run"
: > "$T/log"; BANANA_SYSTEMD_RUN="$T/tools/systemd-run" sh "$H" sleep-now 2>/dev/null && bad "sleep-now ran with no rocknix-fake-suspend"
[ -s "$T/log" ] && bad "sleep-now with no rocknix-fake-suspend: $(cat "$T/log")"
printf '#!/bin/sh\necho "fake-suspend $*" >> "%s/log"\n' "$T" > "$T/tools/rocknix-fake-suspend"; chmod +x "$T/tools/rocknix-fake-suspend"
BANANA_SYSTEMD_RUN="$T/tools/systemd-run" sh "$H" sleep-now || bad "sleep-now failed"
[ "$(cat "$T/log")" = "systemd-run --no-block --collect --quiet -p Environment=HOME=/storage $T/tools/rocknix-fake-suspend power" ] || bad "sleep-now: $(cat "$T/log")"
# asleep already (ROCKNIX's flag for the power key's sleep, or the lid closed): sleep-now does nothing, as another
# rocknix-fake-suspend power would wake it (the menu's idle sleep coming due while it sleeps)
mkdir -p "$T/varrun"; : > "$T/varrun/power-fake-suspend-active.flag"; : > "$T/log"
BANANA_VAR_RUN="$T/varrun" BANANA_SYSTEMD_RUN="$T/tools/systemd-run" sh "$H" sleep-now || bad "sleep-now asleep failed"
[ -s "$T/log" ] && bad "sleep-now while asleep: $(cat "$T/log")"
rm -f "$T/varrun/power-fake-suspend-active.flag"; : > "$T/varrun/lid-closed.flag"
BANANA_VAR_RUN="$T/varrun" BANANA_SYSTEMD_RUN="$T/tools/systemd-run" sh "$H" sleep-now
[ -s "$T/log" ] && bad "sleep-now with the lid closed: $(cat "$T/log")"
# Settings > Sleep & power > Battery (handheld battery): the AYN Thor's power_supply as ROCKNIX's kernel gives it
# (qcom-battmgr, read on the owner's Thor 2026-11-18): the battery's state, its power from current x voltage (µA x µV;
# its power_now didn't match them), out of it negative; health and the kernel's own time to empty where it has them, a
# cycle count of 0 and an empty charge_full left out; the charge limit (charge_control_end_threshold) and whether it
# can be written; the charger plugged in; a paired controller's battery (scope Device: never taken for the handheld's)
B=$T/bat/class/power_supply
mkdir -p "$B/battery" "$B/qcom-battmgr-usb" "$B/qcom-battmgr-wls" "$B/ps-controller-battery-aa:bb"
w() { printf '%s\n' "$2" > "$B/$1"; }
w battery/type Battery; w battery/status Discharging; w battery/capacity 63; w battery/health Good; w battery/cycle_count 0
w battery/charge_full ""; w battery/current_now -1250000; w battery/voltage_now 4000000; w battery/power_now 39029075
w battery/time_to_empty_avg 7200; w battery/charge_control_end_threshold 0; w battery/charge_control_start_threshold 0
chmod 644 "$B/battery/charge_control_end_threshold" "$B/battery/charge_control_start_threshold"; chmod 444 "$B/battery/capacity"
w qcom-battmgr-usb/type USB; w qcom-battmgr-usb/online 0; w qcom-battmgr-wls/type Wireless; w qcom-battmgr-wls/online 0
w ps-controller-battery-aa:bb/type Battery; w ps-controller-battery-aa:bb/scope Device; w ps-controller-battery-aa:bb/capacity 80
w ps-controller-battery-aa:bb/status Discharging; w ps-controller-battery-aa:bb/model_name "DualSense Wireless Controller"
bat() { BANANA_SYS="$T/bat" sh "$H" battery; }
got=$(bat | tr '\n' ';')
[ "$got" = "status=Discharging;capacity=63;power_mw=-5000;health=Good;tte_s=7200;limit=0;limit_w=1;controller=80 DualSense Wireless Controller;" ] ||
    bad "battery: $got"
# charging on USB-C: the power into it positive, whichever sign the driver gives; a real cycle count; no kernel estimate
w battery/status Charging; w battery/current_now 2000000; w battery/cycle_count 41; w battery/time_to_empty_avg 0; w qcom-battmgr-usb/online 1
got=$(bat | tr '\n' ';')
[ "$got" = "status=Charging;capacity=63;power_mw=8000;health=Good;cycles=41;limit=0;limit_w=1;charger=usb;controller=80 DualSense Wireless Controller;" ] ||
    bad "battery charging: $got"
# a driver with power_now alone (µW, the ABI's unit); health Unknown and a read-only threshold
rm -f "$B/battery/current_now"; w battery/health Unknown; w battery/status Discharging; chmod 444 "$B/battery/charge_control_end_threshold"
got=$(bat | tr '\n' ';')
case $got in "status=Discharging;capacity=63;power_mw=-39029;cycles=41;limit=0;limit_w=0;charger=usb;"*) ;; *) bad "battery, power_now only: $got" ;; esac
# the charge limit (handheld charge-limit): charge_control_end_threshold, the ABI's "level above which charging
# stops" (0-100; it says nothing of 0, which the Thor reads while none is set: qcom-battmgr keeps 0 until a write), and
# the start threshold 5 below it, the order chosen so the start is never above the end; off is 100 (and 95): charging
# to full again. Read-only, missing or a bad value: nothing written
chmod 644 "$B/battery/charge_control_end_threshold"
E=$B/battery/charge_control_end_threshold; S=$B/battery/charge_control_start_threshold
lim() { BANANA_SYS="$T/bat" sh "$H" charge-limit "$@"; }
lim 80; [ "$(cat "$E") $(cat "$S")" = "80 75" ] || bad "charge-limit 80: $(cat "$E") $(cat "$S")"
lim 90; [ "$(cat "$E") $(cat "$S")" = "90 85" ] || bad "charge-limit 90: $(cat "$E") $(cat "$S")"
# (down from 90/85 to 80: the start first, or a driver refusing an end under the start would keep 90)
lim 80; [ "$(cat "$E") $(cat "$S")" = "80 75" ] || bad "charge-limit 90 to 80: $(cat "$E") $(cat "$S")"
lim off; [ "$(cat "$E") $(cat "$S")" = "100 95" ] || bad "charge-limit off: $(cat "$E") $(cat "$S")"
lim 7 2>/dev/null && bad "charge-limit 7 taken"
lim abc 2>/dev/null && bad "charge-limit abc taken"
[ "$(cat "$E")" = 100 ] || bad "a bad charge limit was written: $(cat "$E")"
chmod 444 "$E"; lim 80 2>/dev/null; [ "$(cat "$E")" = 100 ] || bad "a read-only threshold was written"
# (no threshold at all: nothing, and no error)
BANANA_SYS="$T/none" sh "$H" charge-limit 80 || bad "charge-limit with no battery failed"
# the menu's start (start_banana.sh) puts the limit Settings keeps back at every boot, as the other rows of the handheld
grep -q 'handheld charge-limit "$(conf charge_limit)"' "$HERE/packages/ui/banana-frontend/sources/start_banana.sh" ||
    bad "start_banana.sh doesn't put the charge limit back at boot"
# no battery at all: nothing
[ -z "$(BANANA_SYS="$T/none" sh "$H" battery)" ] || bad "battery on a handheld without one"
# the face buttons (Settings > System > Controls, ROCKNIX): A/B and X/Y swapped by an InputPlumber profile, loaded into
# each composite device over D-Bus (its CompositeDevice.LoadProfilePath, through busctl as ROCKNIX's own
# inputplumber-suspend.service calls it). The profile is ROCKNIX's default.yaml with the four swaps after its mappings,
# written to /run/banana (InputPlumber, outside the menu's namespace, can read it there); "normal" loads default.yaml
# again. Offered (caps: faceswap) only where InputPlumber's default profile and busctl are both there
IP=$T/ip; mkdir -p "$IP/profiles"
cat > "$IP/profiles/default.yaml" <<'YAML'
version: 1
kind: DeviceProfile
name: Default
mapping:
  - name: LeftTop
    source_event:
      gamepad:
        button: LeftTop
    target_events:
      - gamepad:
          button: LeftPaddle1
YAML
cat > "$T/tools/busctl" <<BUS
#!/bin/sh
echo "busctl \$*" >> "$T/log"
case "\$*" in
"--list tree org.shadowblip.InputPlumber") [ -f "$T/ip-down" ] && exit 1
    printf '/\n/org\n/org/shadowblip\n/org/shadowblip/InputPlumber\n/org/shadowblip/InputPlumber/CompositeDevice0\n/org/shadowblip/InputPlumber/CompositeDevice1\n/org/shadowblip/InputPlumber/Manager\n/org/shadowblip/InputPlumber/devices/source/event5\n' ;;
esac
exit 0
BUS
chmod +x "$T/tools/busctl"
[ "$(BANANA_INPUTPLUMBER="$IP" sh "$H" caps | tr '\n' ' ')" = "fan leds gpuboost faceswap " ] || bad "caps with InputPlumber: $(BANANA_INPUTPLUMBER="$IP" sh "$H" caps | tr '\n' ' ')"
case $(sh "$H" caps) in *faceswap*) bad "faceswap offered with no InputPlumber profile" ;; esac
: > "$T/log"
BANANA_INPUTPLUMBER="$IP" sh "$H" face-buttons swapped || bad "face-buttons swapped failed"
S=$T/run/inputplumber-swapped.yaml
for d in 0 1; do
    ok log "busctl call org.shadowblip.InputPlumber /org/shadowblip/InputPlumber/CompositeDevice$d org.shadowblip.Input.CompositeDevice LoadProfilePath s $S"
done
grep -q "Manager org.shadowblip.Input.CompositeDevice\|event5 org.shadowblip.Input.CompositeDevice" "$T/log" && bad "a profile loaded into something not a composite device"
head -n "$(wc -l < "$IP/profiles/default.yaml")" "$S" | cmp -s - "$IP/profiles/default.yaml" || bad "the swapped profile doesn't start with ROCKNIX's default"
for p in South:East East:South North:West West:North; do
    awk -v a="${p%:*}" -v b="${p#*:}" '/^  - name:/{s=""} /button:/{ if (s=="") s=$2; else if (s==a && $2==b) f=1 } END{exit !f}' "$S" ||
        bad "no ${p%:*} -> ${p#*:} in the swapped profile"
done
[ "$(grep -c '^  - name:' "$S")" = 5 ] || bad "the swapped profile's mappings: $(grep -c '^  - name:' "$S")"
: > "$T/log"
BANANA_INPUTPLUMBER="$IP" sh "$H" face-buttons normal || bad "face-buttons normal failed"
ok log "busctl call org.shadowblip.InputPlumber /org/shadowblip/InputPlumber/CompositeDevice0 org.shadowblip.Input.CompositeDevice LoadProfilePath s $IP/profiles/default.yaml"
# InputPlumber not up yet (the menu's start can come before it at boot): a failure, for the start's retry
: > "$T/ip-down"; BANANA_INPUTPLUMBER="$IP" sh "$H" face-buttons swapped 2>/dev/null && bad "face-buttons with no InputPlumber said it worked"; rm -f "$T/ip-down"
BANANA_INPUTPLUMBER="$IP" sh "$H" face-buttons sideways 2>/dev/null && bad "an unknown layout was taken"
# a default profile whose mappings aren't last: nothing appended to it, nothing loaded
printf 'version: 1\nmapping:\n  - name: X\nname: Default\n' > "$IP/profiles/default.yaml"; : > "$T/log"
BANANA_INPUTPLUMBER="$IP" sh "$H" face-buttons swapped 2>/dev/null && bad "face-buttons swapped on a profile it can't extend"
grep -q LoadProfilePath "$T/log" && bad "a profile loaded from a default it couldn't extend"
# the menu's start puts the layout back (InputPlumber forgets a loaded profile when it restarts: at every boot)
grep -q 'handheld face-buttons' "$HERE/packages/ui/banana-frontend/sources/start_banana.sh" ||
    bad "start_banana.sh doesn't put the face buttons back at the menu's start"
# the top screen's refresh (Settings > Display & sound > Top screen refresh, ROCKNIX): sway's mode for the top output
# (BANANA_TOP, the menu's: DSI-2 on the AYN Thor) at 60 or 120 Hz, the size it has now (the panel's native 1080x1920:
# sway's modes are before its rotation) and the refresh sway lists nearest the one asked for. Offered (caps: refresh)
# only where that output lists both
cat > "$T/tools/swaymsg" <<SWAY
#!/bin/sh
echo "swaymsg \$*" >> "$T/log"
[ "\$*" = "-t get_outputs" ] && cat "$T/outputs.json"
exit 0
SWAY
chmod +x "$T/tools/swaymsg"
cat > "$T/outputs.json" <<'JSON'
[ { "name": "DSI-1", "current_mode": { "width": 1080, "height": 1240, "refresh": 60000 },
    "modes": [ { "width": 1080, "height": 1240, "refresh": 60000 } ] },
  { "name": "DSI-2", "current_mode": { "width": 1080, "height": 1920, "refresh": 119998 },
    "modes": [ { "width": 1080, "height": 1920, "refresh": 119998 }, { "width": 1080, "height": 1920, "refresh": 60001 },
               { "width": 720, "height": 1280, "refresh": 60000 } ] } ]
JSON
case $(BANANA_TOP=DSI-2 sh "$H" caps) in *refresh*) ;; *) bad "caps: no refresh where the top output has 60 and 120 Hz" ;; esac
: > "$T/log"
BANANA_TOP=DSI-2 sh "$H" refresh 60 || bad "refresh 60 failed"
ok log "swaymsg output DSI-2 mode 1080x1920@60.001Hz"
: > "$T/log"
# (the mode it is in already: nothing set, no modeset at a game's end)
BANANA_TOP=DSI-2 sh "$H" refresh 120 || bad "refresh 120 (as it is) failed"
grep -q " mode " "$T/log" && bad "refresh 120 set the mode the output is in: $(cat "$T/log")"
sed -i 's/"refresh": 119998 },$/"refresh": 60001 },/' "$T/outputs.json"
: > "$T/log"
BANANA_TOP=DSI-2 sh "$H" refresh 120 || bad "refresh 120 failed"
ok log "swaymsg output DSI-2 mode 1080x1920@119.998Hz"
# (no BANANA_TOP: the Thor's top output, DSI-2)
: > "$T/log"; sh "$H" refresh 120; ok log "swaymsg output DSI-2 mode 1080x1920@119.998Hz"
# a display fault in the kernel log (the Thor's top-panel wedge): no modeset, a failure said
printf '#!/bin/sh\necho "[ 9.9] [dpu error]enc38 frame done timeout"\n' > "$T/fault-dmesg"; chmod +x "$T/fault-dmesg"
: > "$T/log"; BANANA_DMESG="$T/fault-dmesg" sh "$H" refresh 120 2>/dev/null && bad "refresh with a display fault said it worked"
grep -q " mode " "$T/log" && bad "refresh set a mode with a display fault logged: $(cat "$T/log")"
# an output with no such mode (the bottom panel: 60 Hz only): nothing set, a failure, and not offered
: > "$T/log"
BANANA_TOP=DSI-1 sh "$H" refresh 120 2>/dev/null && bad "refresh 120 on an output without it said it worked"
grep -q "mode" "$T/log" && bad "a mode set on an output without it: $(cat "$T/log")"
case $(BANANA_TOP=DSI-1 sh "$H" caps) in *refresh*) bad "refresh offered for a 60 Hz-only output" ;; esac
sh "$H" refresh 90 2>/dev/null && bad "an unknown refresh was taken"
# no sway (BananaOS's own image): not offered
rm -f "$T/tools/swaymsg"
case $(sh "$H" caps) in *refresh*) bad "refresh offered with no swaymsg" ;; esac
# the menu's start puts the refresh back (sway starts in the panel's own mode), and run-rocknix after a game (ROCKNIX's
# runemu.sh puts system.display_mode or the preferred mode back after a game that has its own)
grep -q 'handheld refresh "$(conf top_refresh)"' "$HERE/packages/ui/banana-frontend/sources/start_banana.sh" ||
    bad "start_banana.sh doesn't put the top screen's refresh back at the menu's start"
[ $fail = 0 ] && echo "handheld: all passed"
exit $fail
