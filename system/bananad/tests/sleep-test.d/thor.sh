# sleep-test.sh scenario: the AYN Thor (BananaOS's own image). Its /sys from system/tests/thor-sys.sh mounted over the
# RG DS's for the length of this file: the panels' backlights named after their DSI hosts (thor.conf, given to bananad
# as rcS does, BANANA_BACKLIGHT_TOP/_BOTTOM), the fan, the rings, cpu0's idle state kept off. The real sleep.d hooks
# for it (10-wifi, 30-handheld, 40-standby, 80-cpuidle) run with the real tools (usr/libexec/banana mounted at its place).
# (sourced by sleep-test.sh, after its own: its helpers start, stop, ev, wake, asleep, ok and bad; ROOTFS, HERE)

mount -t tmpfs none /sys/class
mount -t tmpfs none /sys/devices
sh "$HERE/../tests/thor-sys.sh" /sys
mkdir -p /run/test/thor-hooks /usr/libexec
mount -t tmpfs none /usr/libexec; mkdir -p /usr/libexec/banana; cp -a "$ROOTFS/usr/libexec/banana/." /usr/libexec/banana/
# (Wi-Fi: a stand-in that says what it was asked)
printf '#!/bin/sh\necho "wifi $*" >> /run/test/wifi.log\n[ "$1" = down ] && rm -f /run/banana/wpa.pid\n[ "$1" = up ] && : > /run/banana/wpa.pid\nexit 0\n' > /usr/libexec/banana/wifi
chmod +x /usr/libexec/banana/wifi
# (the battery tool: a stand-in that says it was asked for a sample)
printf '#!/bin/sh\necho "battery $*" >> /run/test/battery.log\nexit 0\n' > /usr/libexec/banana/battery; chmod +x /usr/libexec/banana/battery
for h in /etc/banana/sleep.d/*; do case $h in */10-wifi|*/30-handheld|*/40-standby|*/80-cpuidle) ;; *) mv "$h" /run/test/thor-hooks/ ;; esac; done
cp /etc/banana/hw.conf /run/test/hw.conf.rgds 2>/dev/null || :
cp "$ROOTFS/etc/banana/hw/thor.conf" /etc/banana/hw.conf
echo thor > /etc/banana/board
printf 'fan = moderate\nleds = blue\nleds_level = high\n' > /data/banana/settings.conf
export BANANA_BACKLIGHT_TOP=ae96000.dsi.0 BANANA_BACKLIGHT_BOTTOM=ae94000.dsi.0
TB=/sys/class/backlight/ae96000.dsi.0 BB=/sys/class/backlight/ae94000.dsi.0
RING=/sys/devices/platform/multi-ledr2/leds/rgb:r2 PWM=/sys/class/hwmon/hwmon0/pwm1 IDLE=/sys/devices/system/cpu/cpu0/cpuidle/state1/disable
for z in /sys/class/thermal/thermal_zone*; do echo 70000 > "$z/temp"; done
rm -f /run/banana/game.pid
/usr/libexec/banana/handheld boot; sleep 0.3       # (rcS's: the fan's loop and the rings as Settings keeps them)
tbl() { echo "$(cat $TB/bl_power)$(cat $BB/bl_power)"; }

echo "thor 1. the lid shut: both DSI panels dark, the rings off, the fan stopped, cpu0's idle state allowed; all back after"
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
if asleep; then ok "asleep on the lid"; else bad "no sleep on the lid"; fi
[ "$(tbl)" = 44 ] && ok "both DSI panels dark" || bad "bl_power $(tbl)"
[ "$(cat $RING/brightness)" = 0 ] && ok "rings off" || bad "rings lit: $(cat $RING/brightness)"
[ "$(cat $PWM)" = 0 ] && [ ! -f /run/banana/fan.pid ] && ok "fan stopped, its loop gone" || bad "fan pwm $(cat $PWM), loop $(cat /run/banana/fan.pid 2>/dev/null)"
[ "$(cat $IDLE)" = 0 ] && ok "cpu0/state1 allowed for the sleep" || bad "cpu0/state1 disable $(cat $IDLE)"
echo 0 > /run/test/lid; wake; sleep 1
[ "$(tbl)" = 00 ] && ok "both DSI panels lit after the wake" || bad "bl_power $(tbl) after the wake"
[ "$(cat $IDLE)" = 1 ] && ok "cpu0/state1 off again" || bad "cpu0/state1 disable $(cat $IDLE) after the wake"
[ -f /run/banana/fan.pid ] && [ "$(cat $PWM)" = 102 ] && ok "the fan's loop back (70 degrees, moderate)" || bad "fan after the wake: pwm $(cat $PWM)"
[ "$(cat $RING/brightness)" = 255 ] && [ "$(cat $RING/multi_intensity)" = "255 0 0" ] && ok "rings blue again" || bad "rings after the wake: $(cat $RING/brightness) $(cat $RING/multi_intensity)"
stop

echo "thor 2. lid sleep off: the lid only darkens both DSI panels"
start "lid_sleep = no"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 0.3
[ "$(tbl)" = 44 ] && ok "both dark" || bad "bl_power $(tbl)"
asleep 2>/dev/null && bad "it suspended" || ok "no suspend"
echo 0 > /run/test/lid; ev $EV_SW $SW_LID 0; sleep 0.3
[ "$(tbl)" = 00 ] && ok "both lit again" || bad "bl_power $(tbl)"
stop

P7=/sys/devices/system/cpu/cpufreq/policy7 GPU=/sys/class/devfreq/3d00000.gpu
echo "thor 3. stand-by (thor.conf's HW_STANDBY, BANANA_STANDBY from hw-env): the lid shut makes it dark and awake, no suspend"
export BANANA_STANDBY=1
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
: > /run/banana/wpa.pid; : > /run/test/wifi.log      # (Wi-Fi up)
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
asleep 2>/dev/null && bad "it suspended" || ok "no kernel suspend"
grep -qx "battery sample" /run/test/battery.log 2>/dev/null && ok "a game running: bananad took the battery's sample" || bad "no battery sample with a game running"
[ "$(cat /run/test/wifi.log)" = "wifi down" ] && ok "Wi-Fi down for the stand-by" || bad "wifi: $(tr '\n' '|' < /run/test/wifi.log)"
[ "$(tbl)" = 44 ] && ok "both panels dark" || bad "bl_power $(tbl)"
[ "$(gstate)" = T ] && ok "the game stopped" || bad "game $(gstate)"
[ "$(cat $RING/brightness)" = 0 ] && [ "$(cat $PWM)" = 0 ] && ok "rings off, fan stopped" || bad "rings $(cat $RING/brightness), fan $(cat $PWM)"
[ "$(cat $P7/scaling_max_freq)" = 595200 ] && [ "$(cat $GPU/governor)" = powersave ] && ok "the clocks at their lowest, the GPU on powersave" || bad "clocks: $(cat $P7/scaling_max_freq), GPU $(cat $GPU/governor)"
ev $EV_KEY 304 1; ev $EV_KEY 304 0; sleep 0.8
[ "$(tbl)" = 44 ] && ok "a button doesn't wake it" || bad "woken by a button: bl_power $(tbl)"
echo 0 > /run/test/lid; sleep 1.5
[ "$(tbl)" = 00 ] && ok "the lid opened: both panels lit" || bad "bl_power $(tbl) after the lid opened"
[ "$(gstate)" != T ] && ok "the game goes on" || bad "game still stopped"
sleep 0.5
[ "$(tr '\n' '|' < /run/test/wifi.log)" = "wifi down|wifi up|" ] && ok "Wi-Fi up again" || bad "wifi: $(tr '\n' '|' < /run/test/wifi.log)"
[ "$(cat $P7/scaling_max_freq)" = 3187200 ] && [ "$(cat $GPU/governor)" = simple_ondemand ] && [ ! -f /run/banana/standby-clocks ] && ok "the clocks as they were" || bad "clocks after: $(cat $P7/scaling_max_freq), GPU $(cat $GPU/governor)"
grep -q 'stand-by (lid closed): dark and awake' /data/banana/logs/sleep.log && grep -q 'stand-by for' /data/banana/logs/sleep.log && ok "sleep.log says stand-by" || bad "sleep.log: $(tail -n 2 /data/banana/logs/sleep.log | tr '\n' '|')"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0; sleep 1
[ "$(tbl)" = 44 ] && ok "the power key with the lid shut doesn't wake it" || bad "woken in a bag: bl_power $(tbl)"
echo 0 > /run/test/lid; sleep 1.5
stop

echo "thor 3b. the lid's guarantees in stand-by: shut means dark whatever is plugged in or pressed"
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
U=/sys/class/power_supply/qcom-battmgr-usb
echo 1 > $U/online; echo Charging > /sys/class/power_supply/qcom-battmgr-bat/status; sleep 1.5
[ "$(tbl)" = 44 ] && [ "$(gstate)" = T ] && ok "a charger plugged in with the lid shut: still dark, the game still stopped" || bad "charger in: bl_power $(tbl), game $(gstate)"
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0; sleep 1
[ "$(tbl)" = 44 ] && ok "the power key on the charger, lid shut: dark" || bad "woken on the charger: bl_power $(tbl)"
echo 0 > $U/online; echo Discharging > /sys/class/power_supply/qcom-battmgr-bat/status; sleep 1.5
[ "$(tbl)" = 44 ] && [ "$(gstate)" = T ] && ok "the charger pulled out: still dark" || bad "charger out: bl_power $(tbl), game $(gstate)"
ev $EV_KEY 304 1; ev $EV_KEY 304 0; sleep 0.8
[ "$(tbl)" = 44 ] && ok "a button: dark" || bad "a button woke it: bl_power $(tbl)"
echo 0 > /run/test/lid; sleep 1.5
[ "$(tbl)" = 00 ] && [ "$(gstate)" != T ] && ok "only the lid opening brings it back" || bad "after the lid opened: bl_power $(tbl), game $(gstate)"
stop

echo "thor 4. stand-by: Power off after sleeping by the clock (no RTC wake needed)"
start "poweroff_after_sleep_minutes = 0.02"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
for i in $(seq 60); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "shut down after its time" || bad "no shutdown in stand-by"
# (gone, or ended and not yet reaped by this shell: a zombie still answers kill -0; up to 5 s under load)
ended() { for i in $(seq 50); do st=$(awk '{print $3}' /proc/$1/stat 2>/dev/null); [ -z "$st" ] || [ "$st" = Z ] && return 0; sleep 0.1; done; return 1; }
ended $GAME && ok "the game told to quit first" || bad "the game wasn't told to quit"
stop; POWEROFF=0; echo 0 > /run/test/lid
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid

echo "thor 5. stand-by: the battery looked at while dark, a clean shutdown when it is nearly empty"
echo 3 > /sys/class/power_supply/qcom-battmgr-bat/capacity
start "sleep_poweroff_percent = 5"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
for i in $(seq 40); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "shut down at 3%" || bad "no shutdown at 3% in stand-by"
grep -q 'dark in stand-by, but the battery is down to 3%' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop; POWEROFF=0; echo 0 > /run/test/lid
echo 72 > /sys/class/power_supply/qcom-battmgr-bat/capacity
kill $GAME 2>/dev/null || :
setsid sleep 600 & GAME=$!; sleep 0.1; rm -f /run/banana/game.pid      # (as before this file: a game, none named)
unset BANANA_STANDBY

echo "thor 6. another board (the RG DS): no battery samples from bananad during a game (the page is the Thor's)"
echo rgds > /etc/banana/board; : > /run/test/battery.log
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
start; sleep 1
[ ! -s /run/test/battery.log ] && ok "no sample on the RG DS" || bad "a battery sample on the RG DS: $(cat /run/test/battery.log)"
stop; kill $GAME 2>/dev/null || :; rm -f /run/banana/game.pid
setsid sleep 600 & GAME=$!; sleep 0.1

# the RG DS's world back for the scenarios after this one
[ -f /run/banana/fan.pid ] && kill "$(cat /run/banana/fan.pid)" 2>/dev/null || :; rm -f /run/banana/fan.pid
unset BANANA_BACKLIGHT_TOP BANANA_BACKLIGHT_BOTTOM
mv /run/test/thor-hooks/* /etc/banana/sleep.d/ 2>/dev/null || :
rm -f /etc/banana/board
if [ -f /run/test/hw.conf.rgds ]; then cp /run/test/hw.conf.rgds /etc/banana/hw.conf; else rm -f /etc/banana/hw.conf; fi
rm -f /data/banana/settings.conf
rm -f /run/banana/wpa.pid /run/banana/wifi-was-up; umount /usr/libexec; umount /sys/devices; umount /sys/class
