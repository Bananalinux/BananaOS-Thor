# Settings rows that do nothing on ROCKNIX (the AYN Thor's sideload: no bananad, no update slots, PipeWire, sway)
# left out there, and the rows that are the Thor's own; the RG DS keeps all of its (sourced by run.sh after
# setup-thor.sh: ts_run, ts_check and ts_not are its, BANANA_BOARD=thor by default)
# tr_rows <name> <env...>: every page this file looks at, one "rows <page>: ..." line each
tr_rows() {
    n=$1; shift
    ts_run "$n" "home 0; rows Hotkeys; rows Updates; rows Sleep & power; rows Display & sound; rows Bluetooth; rows Nintendo DS" "$@"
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
ts_check rows-rx "rows Sleep & power: Power off after sleeping=Never,15 minutes,30 minutes,1 hour,2 hours|Fan, lights & speed$"
