# sleep-test.sh scenario: the AYN Thor (BananaOS's own image). Its /sys from system/tests/thor-sys.sh mounted over the
# RG DS's for the length of this file: the panels' backlights named after their DSI hosts (thor.conf, given to bananad
# as rcS does, BANANA_BACKLIGHT_TOP/_BOTTOM), the fan, the rings, cpu0's idle state kept off. The real sleep.d hooks
# for it (30-handheld, 80-cpuidle) run with the real tools (usr/libexec/banana mounted at its place).
# (sourced by sleep-test.sh, after its own: its helpers start, stop, ev, wake, asleep, ok and bad; ROOTFS, HERE)

mount -t tmpfs none /sys/class
mount -t tmpfs none /sys/devices
sh "$HERE/../tests/thor-sys.sh" /sys
mkdir -p /run/test/thor-hooks /usr/libexec
mount -t tmpfs none /usr/libexec; mkdir -p /usr/libexec/banana; mount --bind "$ROOTFS/usr/libexec/banana" /usr/libexec/banana
for h in /etc/banana/sleep.d/*; do case $h in */30-handheld|*/80-cpuidle) ;; *) mv "$h" /run/test/thor-hooks/ ;; esac; done
cp /etc/banana/hw.conf /run/test/hw.conf.rgds 2>/dev/null || :
cp "$ROOTFS/etc/banana/hw/thor.conf" /etc/banana/hw.conf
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

# the RG DS's world back for the scenarios after this one
[ -f /run/banana/fan.pid ] && kill "$(cat /run/banana/fan.pid)" 2>/dev/null || :; rm -f /run/banana/fan.pid
unset BANANA_BACKLIGHT_TOP BANANA_BACKLIGHT_BOTTOM
mv /run/test/thor-hooks/* /etc/banana/sleep.d/ 2>/dev/null || :
if [ -f /run/test/hw.conf.rgds ]; then cp /run/test/hw.conf.rgds /etc/banana/hw.conf; else rm -f /etc/banana/hw.conf; fi
rm -f /data/banana/settings.conf
umount /usr/libexec/banana; umount /usr/libexec; umount /sys/devices; umount /sys/class
