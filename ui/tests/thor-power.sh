# The AYN Thor's battery page under ROCKNIX (Settings > Sleep & power > Battery), from `handheld battery` (a stand-in
# here, its readings one after another as the page asks for them, every 2 s): the state, the level, the power, the time
# left smoothed over a minute (nothing shown for its first 10 s), health and cycles only where the kernel gives them,
# the controllers' batteries. Sourced by run.sh after thor-rows.sh: ts_run, ts_check, ts_not and $TS are setup-thor.sh's
# tp_fake <dir> <reading>...: a handheld stand-in answering `battery` with the next reading (the last one again at the
# end), its other commands logged in <dir>/log; a reading is its lines with ";" between them
tp_fake() {
    d=$1; shift
    rm -rf "$d"; mkdir -p "$d"
    i=0; for r in "$@"; do printf '%s\n' "$r" | tr ';' '\n' > "$d/r$i"; i=$((i + 1)); done
    cp "$d/r$((i - 1))" "$d/last"
    cat > "$d/handheld" <<EOF
#!/bin/sh
if [ "\$1" = battery ]; then
    n=\$(cat "$d/n" 2>/dev/null || echo 0); echo \$((n + 1)) > "$d/n"
    if [ -f "$d/r\$n" ]; then cat "$d/r\$n"; else cat "$d/last"; fi
    exit 0
fi
echo "\$*" >> "$d/log"
exit 0
EOF
    chmod +x "$d/handheld"
}
TP=$OUT/thor-power
# discharging, the kernel's own time to empty swinging between 1 and 3 hours a reading and the power between 3 and 5 W:
# the page shows their means (about 2 hours, about 4 W: never the last reading's 1 or 3 hours); Health from the kernel, no cycle count (0 is
# left out by the tool), a paired DualSense
d1="status=Discharging;capacity=63;power_mw=-3000;health=Good;tte_s=3600;controller=80 DualSense Wireless Controller"
d2="status=Discharging;capacity=63;power_mw=-5000;health=Good;tte_s=10800;controller=80 DualSense Wireless Controller"
tp_fake "$TP/dis" "$d1" "$d2" "$d1" "$d2" "$d1" "$d2" "$d1" "$d2"
ts_run bat-dis "home 0; section Battery; sleep 2000; sleep 10; rows Battery; sleep 2000; sleep 2000; sleep 2000; sleep 2000; sleep 2000; sleep 10; rows Battery" \
    BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/dis/handheld"
ts_check bat-dis "rows Battery: Status=On battery|Charge=63%|Power=[345]\.[0-9] W|Time left=Measuring\.\.\.|Health=Good|Controllers=80%$"
ts_check bat-dis "rows Battery: Status=On battery|Charge=63%|Power=[34]\.[0-9] W|Time left=About 2 h\( [0-9]* min\)\{0,1\}|Health=Good|Controllers=80%$"
ts_not bat-dis "Charge cycles"
# no kernel estimate: what is left in it (energy_mwh) over the minute's mean power, 10 Wh at 4 and 6 W: about 2 hours
e1="status=Discharging;capacity=40;power_mw=-4000;energy_mwh=10000;cycles=41"
e2="status=Discharging;capacity=40;power_mw=-6000;energy_mwh=10000;cycles=41"
tp_fake "$TP/energy" "$e1" "$e2" "$e1" "$e2" "$e1" "$e2" "$e1"
ts_run bat-energy "home 0; section Battery; sleep 2000; sleep 2000; sleep 2000; sleep 2000; sleep 2000; sleep 2000; sleep 10; rows Battery" \
    BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/energy/handheld"
ts_check bat-energy "rows Battery: Status=On battery|Charge=40%|Power=[456]\.[0-9] W|Time left=About \(1 h [45][05] min\|2 h\( [0-9]* min\)\{0,1\}\)|Charge cycles=41|Controllers=None$"
ts_not bat-energy "Health"
# on the charger: the charger named, no time left (it isn't emptying), the power going in
tp_fake "$TP/chg" "status=Charging;capacity=70;power_mw=12500;charger=usb"
ts_run bat-chg "home 0; rows Sleep & power; section Battery; sleep 2000; sleep 10; rows Battery" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/chg/handheld"
ts_check bat-chg "rows Sleep & power: Battery|Sleep when idle=.*|Dim when idle=.*|Power off after sleeping="
ts_check bat-chg "rows Battery: Status=Charging (USB)|Charge=70%|Power=12.5 W|Time left=Not on battery|Controllers=None$"
# the charge limit (Battery's last row) where the kernel's threshold can be written: off, 80% or 90%, kept in
# settings.conf and handed to handheld charge-limit; none where it can't (or there is none)
tp_fake "$TP/lim" "status=Full;capacity=100;power_mw=0;limit=0;limit_w=1;charger=usb"
ts_run bat-lim "home 0; rows Battery; section Battery; press up; rowstate; press right; sleep 300; rowstate" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/lim/handheld"
ts_check bat-lim "rows Battery: Status|Charge|Power|Time left|Controllers|Charge limit=Off,80%,90%$"
ts_check bat-lim "rowstate: row sel=[0-9]* Battery|Charge limit|charge_limit|.*|Off|choice"
ts_check bat-lim "rowstate: row sel=[0-9]* Battery|Charge limit|charge_limit|.*|80%|choice"
sleep 0.3
grep -qx 'charge-limit 80' "$TP/lim/log" 2>/dev/null || { echo "FAIL thor battery: no handheld charge-limit 80: $(cat "$TP/lim/log" 2>/dev/null)"; fail=1; }
grep -q '^charge_limit = 80$' "$TS/data/settings.conf" || { echo "FAIL thor battery: charge_limit not kept"; fail=1; }
sed -i '/^charge_limit *=/d' "$TS/data/settings.conf"
tp_fake "$TP/limro" "status=Full;capacity=100;power_mw=0;limit=0;limit_w=0"
ts_run bat-limro "home 0; rows Battery" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/limro/handheld"
ts_not bat-limro "Charge limit"
ts_run bat-limnone "home 0; rows Battery" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/chg/handheld"
ts_not bat-limnone "Charge limit"
# the menu's idle dim and sleep on ROCKNIX (no bananad): Dim when idle (idle_dim_minutes) through the backlight tool's
# dim 30 / undim, Sleep when idle (idle_sleep_minutes) through handheld sleep-now, the screens back up first; a press
# undims and starts both timers again; asleep, no second sleep-now (ROCKNIX's power toggle would wake it) until a press
printf '#!/bin/sh\necho "$*" >> "%s/bl.log"\n' "$TP" > "$TP/backlight"; chmod +x "$TP/backlight"; : > "$TP/bl.log"
tp_fake "$TP/idle" ""
sed -i '/^idle_\(dim\|sleep\)_minutes *=/d' "$TS/data/settings.conf"; printf 'idle_dim_minutes = 1\nidle_sleep_minutes = 5\n' >> "$TS/data/settings.conf"
ts_run idle "home 0; idleconf; idle 59000; idle 2000; idle 1000; idleinput; idle 61000; idle 240000; idle 1000; idle 600000; idleinput; idle 30000" \
    BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/idle/handheld" BANANA_BACKLIGHT_TOOL="$TP/backlight"
sleep 0.3
[ "$(grep -c 'idle: ' "$OUT/thor-st-idle.log")" = 5 ] || { echo "FAIL thor idle: $(grep 'idle: ' "$OUT/thor-st-idle.log" | tr '\n' ' ')"; fail=1; }
[ "$(grep 'idle: ' "$OUT/thor-st-idle.log" | sed 's/.*idle: //' | cut -d' ' -f1 | tr '\n' ' ')" = "dim undim dim undim sleep " ] ||
    { echo "FAIL thor idle: the order: $(grep 'idle: ' "$OUT/thor-st-idle.log" | tr '\n' ' ')"; fail=1; }
[ "$(tr '\n' ' ' < "$TP/bl.log")" = "dim 30 undim dim 30 undim " ] || { echo "FAIL thor idle: backlight $(tr '\n' ' ' < "$TP/bl.log")"; fail=1; }
[ "$(grep -c '^sleep-now$' "$TP/idle/log" 2>/dev/null)" = 1 ] || { echo "FAIL thor idle: sleep-now: $(cat "$TP/idle/log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
# off (as it ships), and on the RG DS (bananad's own timers): nothing however long
sed -i '/^idle_\(dim\|sleep\)_minutes *=/d' "$TS/data/settings.conf"; : > "$TP/bl.log"
ts_run idle-off "home 0; idleconf; idle 4000000" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/idle/handheld" BANANA_BACKLIGHT_TOOL="$TP/backlight"
ts_not idle-off "idle: "
printf 'idle_dim_minutes = 1\nidle_sleep_minutes = 5\n' >> "$TS/data/settings.conf"
ts_run idle-rgds "home 0; idleconf; idle 4000000" BANANA_BOARD=rgds BANANA_HANDHELD="$TP/idle/handheld" BANANA_BACKLIGHT_TOOL="$TP/backlight"
ts_not idle-rgds "idle: "
sed -i '/^idle_\(dim\|sleep\)_minutes *=/d' "$TS/data/settings.conf"
[ -s "$TP/bl.log" ] && { echo "FAIL thor idle: the backlight touched with idle off: $(cat "$TP/bl.log")"; fail=1; }
# the RG DS (bananad's battery) and the Thor's own image: no Battery page
ts_run bat-rgds "home 0; rows Sleep & power" BANANA_BOARD=rgds BANANA_HANDHELD="$TP/chg/handheld"
ts_not bat-rgds "Battery"
ts_run bat-thor "home 0; rows Sleep & power" BANANA_HANDHELD="$TP/chg/handheld"
ts_not bat-thor "Battery"
# a handheld with no battery the tool can read: no page either
tp_fake "$TP/none" ""
ts_run bat-none "home 0; rows Sleep & power" BANANA_ROCKNIX=1 BANANA_HANDHELD="$TP/none/handheld"
ts_not bat-none "Battery"
