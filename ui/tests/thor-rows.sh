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
