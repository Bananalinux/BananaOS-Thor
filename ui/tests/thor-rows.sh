# Settings rows that do nothing on ROCKNIX (the AYN Thor's sideload: no bananad, no update slots, PipeWire, sway)
# left out there, and the rows that are the Thor's own; the RG DS keeps all of its (sourced by run.sh after
# setup-thor.sh: ts_run, ts_check and ts_not are its, BANANA_BOARD=thor by default)
# tr_rows <name> <env...>: every page this file looks at, one "rows <page>: ..." line each
# (Network > USB's stand-in for usr/libexec/banana/usb-debug: "mode" prints $TS/usbmode, none there is no usbgadget;
# "mode <m>" keeps it; each call in $TS/usb-debug.log)
printf '#!/bin/sh\necho "$*" >> "%s/usb-debug.log"\n[ "$1" = mode ] || exit 0\nif [ -z "$2" ]; then cat "%s/usbmode" 2>/dev/null || exit 1; else echo "$2" > "%s/usbmode"; fi\n' \
    "$TS" "$TS" "$TS" > "$TS/usb-debug"; chmod +x "$TS/usb-debug"
echo network > "$TS/usbmode"
tr_rows() {
    n=$1; shift
    ts_run "$n" "home 0; rows Hotkeys; rows Updates; rows Sleep & power; rows Display & sound; rows Bluetooth; rows Nintendo DS; rows Network" BANANA_USB_DEBUG="$TS/usb-debug" "$@"
}
tr_rows rows-rx BANANA_ROCKNIX=1
tr_rows rows-rgds BANANA_BOARD=rgds
tr_rows rows-thor
# System > Hotkeys on ROCKNIX: the Thor button (the menu's own), ROCKNIX's keys (input_sense: volume, the power key's
# fake sleep, L1 + SELECT + START's quit) and the menu's; none of the RG DS's F key or its held power key
ts_check rows-rx "rows Hotkeys: Thor button=Quick menu|Hold the Thor button=The menu|Volume keys=Volume|Power=Sleep|L1 + SELECT + START=Quit game|Menu: START=Settings|Menu: SELECT=Search|Menu: X=Resume, options|Menu: L / R=A page$"
ts_check rows-rgds "rows Hotkeys: Volume keys=Volume|F + volume=Brightness|Power=Sleep|Hold power=Shut down|Menu: START=Settings|Menu: SELECT=Search|Menu: X=Resume, options|Menu: L / R=A page$"
ts_check rows-thor "rows Hotkeys: Volume keys=Volume|F + volume=Brightness|"
# rows left out on ROCKNIX, where nothing reads what they set: Updates > Previous version (no A/B slots), the LEDs
# (bananad.conf, no bananad), Screen colours (no colour table under sway), Speaker EQ (the ALSA chain; ROCKNIX plays
# through PipeWire) and Bluetooth audio (bluealsa's codecs; ROCKNIX's is WirePlumber's). The RG DS and the Buildroot
# Thor keep them
for r in "Updates: .*Previous version" "Sleep & power: .*LEDs=" "Display & sound: .*Screen colours" "Display & sound: .*Speaker EQ" "Bluetooth: .*Bluetooth audio="; do
    ts_not rows-rx "rows $r"
    ts_check rows-rgds "rows $r"
    ts_check rows-thor "rows $r"
done
# (the rows around them stay)
ts_check rows-rx "rows Updates: Update|Test versions=Included,Left out|Update check=When asked,Daily$"
ts_check rows-rx "rows Bluetooth: Bluetooth=Off,On|Bluetooth devices$"
ts_check rows-rx "rows Sleep & power: Sleep when idle=Never,5 minutes,10 minutes,15 minutes,30 minutes|Dim when idle=Never,1 minute,2 minutes,5 minutes|Power off after sleeping=Never,15 minutes,30 minutes,1 hour,2 hours|Fan, lights & speed$"
# the Thor's Nintendo DS > Emulator: no standalone melonDS (starting it wedged the top panel, QA 2026-11-14 #11); the
# RG DS's list is its own. A card that kept melonds from before is put back to the default (DraStic) at start
ts_check rows-thor "rows Nintendo DS: Emulator=BananaDS,DraStic|"
ts_check rows-rx "rows Nintendo DS: Emulator=BananaDS,DraStic|"
ts_check rows-rgds "rows Nintendo DS: Emulator=SuperDrastic,BananaDS|"
sed -i '/^nds_emulator *=/d' "$TS/data/settings.conf"; printf 'nds_emulator = melonds\n' >> "$TS/data/settings.conf"
ts_run rows-melonds "home 0; section Nintendo DS; rowstate" BANANA_ROCKNIX=1
ts_check rows-melonds "rowstate: row sel=[0-9]* Nintendo DS|Emulator|nds_emulator|.*|DraStic|choice"
grep -q '^nds_emulator = superdrastic$' "$TS/data/settings.conf" || { echo "FAIL thor rows: melonds kept: $(grep '^nds_emulator' "$TS/data/settings.conf")"; fail=1; }
sed -i '/^nds_emulator *=/d' "$TS/data/settings.conf"
# Network > USB on ROCKNIX: the port's mode as Android's USB prompt (usb-debug mode: ROCKNIX's usbgadget), after File
# sharing; not on the RG DS or BananaOS's own Thor image (their USB debugging is hw.conf's), and not where usb-debug
# has no mode to tell (no usbgadget)
ts_check rows-rx "rows Network: Wi-Fi=On,Off|Network|Bluetooth|Home server|File sharing|USB=File transfer,Network + SSH,Off$"
ts_not rows-rgds "rows Network: .*USB"
ts_not rows-thor "rows Network: .*USB"
rm -f "$TS/usbmode"
ts_run rows-rx-nousb "home 0; rows Network" BANANA_ROCKNIX=1 BANANA_USB_DEBUG="$TS/usb-debug"
ts_check rows-rx-nousb "rows Network: "
ts_not rows-rx-nousb "rows Network: .*USB"
# the mode read back as Settings opens (usbgadget's file transfer here), then each choice handed to usb-debug mode;
# Off also turns settings.conf's usb_debug off (the package's boot step, usb-debug up, would turn the network on
# again), Network + SSH turns it back on, File transfer leaves it as it is
# usb_row <name> <presses after reaching the row>: the USB row's rowstate before and after
usb_row() {
    s="home 0; section Network"; i=0
    while [ $i -lt 5 ]; do s="$s; press down"; i=$((i + 1)); done
    ts_run "$1" "$s; rowstate; $2; sleep 300; rowstate" BANANA_ROCKNIX=1 BANANA_USB_DEBUG="$TS/usb-debug"
}
echo file_transfer > "$TS/usbmode"; : > "$TS/usb-debug.log"; sed -i '/^usb_debug *=/d' "$TS/data/settings.conf"
usb_row usb-off "press right; press right"
ts_check usb-off "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|File transfer|choice"
ts_check usb-off "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|Off|choice"
grep -qx "mode disabled" "$TS/usb-debug.log" || { echo "FAIL thor rows: Off wasn't handed to usb-debug: $(tr '\n' '|' < "$TS/usb-debug.log")"; fail=1; }
[ "$(cat "$TS/usbmode")" = disabled ] || { echo "FAIL thor rows: the mode after Off: $(cat "$TS/usbmode")"; fail=1; }
grep -q '^usb_debug = off$' "$TS/data/settings.conf" || { echo "FAIL thor rows: Off left usb_debug: $(grep usb_debug "$TS/data/settings.conf")"; fail=1; }
echo network > "$TS/usbmode"; : > "$TS/usb-debug.log"
usb_row usb-ft "press left"
ts_check usb-ft "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|File transfer|choice"
grep -qx "mode file_transfer" "$TS/usb-debug.log" || { echo "FAIL thor rows: File transfer wasn't handed to usb-debug: $(tr '\n' '|' < "$TS/usb-debug.log")"; fail=1; }
grep -q '^usb_debug = off$' "$TS/data/settings.conf" || { echo "FAIL thor rows: File transfer changed usb_debug"; fail=1; }
[ "$(cat "$TS/usbmode")" = file_transfer ] || { echo "FAIL thor rows: the mode after File transfer: $(cat "$TS/usbmode")"; fail=1; }
usb_row usb-net "press right"
ts_check usb-net "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|Network + SSH|choice"
[ "$(cat "$TS/usbmode")" = network ] && grep -q '^usb_debug = on$' "$TS/data/settings.conf" ||
    { echo "FAIL thor rows: Network + SSH: mode $(cat "$TS/usbmode"), $(grep usb_debug "$TS/data/settings.conf")"; fail=1; }
sed -i '/^usb_debug *=/d' "$TS/data/settings.conf"; rm -f "$TS/usbmode"
# adb (usb-debug modes lists it where adbd is: the sideload's bundled one): a fourth choice before Off; read back and
# handed to usb-debug mode like the others, usb_debug left as it is
printf '#!/bin/sh\necho "$*" >> "%s/usb-debug.log"\n[ "$1" = modes ] && { echo "file_transfer network adb disabled"; exit 0; }\n[ "$1" = mode ] || exit 0\nif [ -z "$2" ]; then cat "%s/usbmode" 2>/dev/null || exit 1; else echo "$2" > "%s/usbmode"; fi\n' \
    "$TS" "$TS" "$TS" > "$TS/usb-debug-adb"; chmod +x "$TS/usb-debug-adb"
echo adb > "$TS/usbmode"; : > "$TS/usb-debug.log"
ts_run usb-adb "home 0; rows Network; section Network; press down; press down; press down; press down; press down; rowstate; press right; sleep 300; rowstate" \
    BANANA_ROCKNIX=1 BANANA_USB_DEBUG="$TS/usb-debug-adb"
ts_check usb-adb "rows Network: .*|USB=File transfer,Network + SSH,adb,Off$"
ts_check usb-adb "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|adb|choice"
ts_check usb-adb "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|Off|choice"
grep -qx "mode disabled" "$TS/usb-debug.log" || { echo "FAIL thor rows: Off after adb wasn't handed to usb-debug: $(tr '\n' '|' < "$TS/usb-debug.log")"; fail=1; }
echo disabled > "$TS/usbmode"; : > "$TS/usb-debug.log"; sed -i '/^usb_debug *=/d' "$TS/data/settings.conf"
ts_run usb-adb2 "home 0; section Network; press down; press down; press down; press down; press down; rowstate; press left; sleep 300; rowstate" \
    BANANA_ROCKNIX=1 BANANA_USB_DEBUG="$TS/usb-debug-adb"
ts_check usb-adb2 "rowstate: row sel=[0-9]* Network|USB|usb_mode|.*|adb|choice"
[ "$(cat "$TS/usbmode")" = adb ] && grep -qx "mode adb" "$TS/usb-debug.log" || { echo "FAIL thor rows: adb wasn't handed to usb-debug: $(tr '\n' '|' < "$TS/usb-debug.log")"; fail=1; }
grep -q '^usb_debug' "$TS/data/settings.conf" && { echo "FAIL thor rows: adb changed usb_debug"; fail=1; }
rm -f "$TS/usbmode"
