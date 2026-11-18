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
