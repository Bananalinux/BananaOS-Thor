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
ts_check rows-rx "rows Hotkeys: Thor button=Quick menu|Hold the Thor button=The menu|Volume keys=Volume|Power=Sleep|L1 + SELECT + START=Quit game|Menu: START=Settings|Menu: SELECT=Search|Menu: X=Resume, options|Menu: L / R=A page|Home + Up=Nothing,Brighter,"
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
ts_check rows-rx "rows Sleep & power: Sleep when idle=Never,5 minutes,10 minutes,15 minutes,30 minutes|Dim when idle=Never,1 minute,2 minutes,5 minutes|Power off after sleeping=Never,15 minutes,30 minutes,1 hour,2 hours|Fan, lights & speed|Monitor strip in games=Off,On|"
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
# System > Controls (ROCKNIX): the face buttons' layout (handheld face-buttons: an InputPlumber profile, offered where
# handheld caps says faceswap) and Calibrate sticks (ROCKNIX's own GPcal tool in /storage/.config/modules, started as
# its Tools tile starts it: through the shelf). Each row only where it does something, the page only with one of them;
# none of it on the RG DS or BananaOS's own Thor image
# System > Box art > ScreenScraper: on ROCKNIX's route where its EmulationStation is (the scrape is ROCKNIX's own,
# usr/libexec/banana/rocknix-scrape: BananaOS has no ScreenScraper developer id); A twice hands over. Not on the RG DS
# or the Thor's own image
mkdir -p "$TS/sslx"; printf '#!/bin/sh\necho "$*" >> "%s/scrape.log"\n' "$TS" > "$TS/sslx/rocknix-scrape"; printf '#!/bin/sh\n' > "$TS/sslx/start_es.sh"; chmod +x "$TS/sslx/"*; rm -f "$TS/scrape.log"
ts_run ss-rx "home 0; rows Box art; section Box art; rowkey es_scrape; rowstate; press a; press right; press a; sleep 300" BANANA_ROCKNIX=1 BANANA_LIBEXEC="$TS/sslx" BANANA_START_ES="$TS/sslx/start_es.sh"
ts_check ss-rx "rows Box art: Box art|Box art from=libretro,libretro + Twilight,Twilight first|ScreenScraper$"
ts_check ss-rx "rowstate: row sel=[0-9]* Box art|ScreenScraper|es_scrape|"
ts_check ss-rx "es scrape: handing over to EmulationStation"
grep -qx start "$TS/scrape.log" 2>/dev/null || { echo "FAIL thor rows: ScreenScraper's A twice didn't run rocknix-scrape start: $(cat "$TS/scrape.log" 2>/dev/null)"; fail=1; }
rm -f "$TS/scrape.log"
ts_run ss-rx-once "home 0; section Box art; rowkey es_scrape; press a; sleep 300" BANANA_ROCKNIX=1 BANANA_LIBEXEC="$TS/sslx" BANANA_START_ES="$TS/sslx/start_es.sh"
[ ! -s "$TS/scrape.log" ] || { echo "FAIL thor rows: one press of ScreenScraper already handed over"; fail=1; }
ts_run ss-noes "home 0; rows Box art" BANANA_ROCKNIX=1 BANANA_LIBEXEC="$TS/sslx" BANANA_START_ES="$TS/none"
ts_not ss-noes "ScreenScraper"
ts_run ss-own "home 0; rows Box art" BANANA_LIBEXEC="$TS/sslx" BANANA_START_ES="$TS/sslx/start_es.sh"
ts_not ss-own "ScreenScraper"
mkdir -p "$TS/modules"; printf '#!/bin/bash\n' > "$TS/modules/GPcal.sh"
ts_run ctl-rx "home 0; rows System; rows Controls" BANANA_ROCKNIX=1 HH_CAPS=faceswap BANANA_ROCKNIX_MODULES="$TS/modules"
ts_check ctl-rx "rows System: .*|Controls|"
ts_check ctl-rx "rows Controls: Face buttons=As labelled,Swapped|Calibrate sticks|Test the pad$"
ts_run ctl-nocal "home 0; rows Controls" BANANA_ROCKNIX=1 HH_CAPS=faceswap BANANA_ROCKNIX_MODULES="$TS/none"
ts_check ctl-nocal "rows Controls: Face buttons=As labelled,Swapped|Test the pad$"
ts_run ctl-noip "home 0; rows Controls" BANANA_ROCKNIX=1 BANANA_ROCKNIX_MODULES="$TS/modules"
ts_check ctl-noip "rows Controls: Calibrate sticks|Test the pad$"
ts_run ctl-none "home 0; rows System" BANANA_ROCKNIX=1 BANANA_ROCKNIX_MODULES="$TS/none"
# (neither of ROCKNIX's two there: the Thor's Controls row is the pad test alone, settings_controls.cpp, as on its own
# image; the RG DS has no Controls row)
ts_check ctl-none "rows System: .*|Controls|"
ts_run ctl-none-page "home 0; rows Controls" BANANA_ROCKNIX=1 BANANA_ROCKNIX_MODULES="$TS/none"
ts_not ctl-none-page "rows Controls: .*Face buttons"
for b in rgds thor; do
    ts_run "ctl-$b" "home 0; rows System" BANANA_BOARD=$b HH_CAPS=faceswap BANANA_ROCKNIX_MODULES="$TS/modules"
    ts_check "ctl-$b" "rows System: "
done
ts_not ctl-rgds "rows System: .*Controls"
ts_check ctl-thor "rows System: .*|Controls|"
# Face buttons: the choice to handheld face-buttons and into settings.conf (the menu's start loads it again)
: > "$TS/handheld.log"; sed -i '/^face_buttons *=/d' "$TS/data/settings.conf"
ts_run ctl-swap "home 0; section Controls; rowstate; press right; sleep 300; rowstate" BANANA_ROCKNIX=1 HH_CAPS=faceswap BANANA_ROCKNIX_MODULES="$TS/modules"
ts_check ctl-swap "rowstate: row sel=[0-9]* Controls|Face buttons|face_buttons|.*|As labelled|choice"
ts_check ctl-swap "rowstate: row sel=[0-9]* Controls|Face buttons|face_buttons|.*|Swapped|choice"
grep -qx "face-buttons swapped" "$TS/handheld.log" || { echo "FAIL thor rows: Swapped wasn't handed to the handheld tool: $(tr '\n' '|' < "$TS/handheld.log")"; fail=1; }
grep -q '^face_buttons = swapped$' "$TS/data/settings.conf" || { echo "FAIL thor rows: face_buttons wasn't kept"; fail=1; }
sed -i '/^face_buttons *=/d' "$TS/data/settings.conf"
# Calibrate sticks: Settings closes and the menu starts the tool's file as a game of the Tools shelf (its run line:
# ROCKNIX's foot %ROM%), the way a tap on its tile does
ts_run ctl-cal "home 0; section Controls; press down; rowstate; press a; sleep 300; quickstate" BANANA_ROCKNIX=1 HH_CAPS=faceswap BANANA_ROCKNIX_MODULES="$TS/modules"
ts_check ctl-cal "rowstate: row sel=[0-9]* Controls|Calibrate sticks|calibrate_sticks|"
ts_check ctl-cal "launch from Settings: $TS/modules/GPcal.sh"
# Display & sound > Top screen refresh (ROCKNIX): 120 or 60 Hz for the top output through sway (handheld refresh),
# offered where handheld caps says refresh (sway lists both modes for it); not on the RG DS or BananaOS's own Thor image
ts_run hz-rx "home 0; rows Display & sound" BANANA_ROCKNIX=1 HH_CAPS=refresh
ts_check hz-rx "rows Display & sound: Volume=[^|]*|Top brightness=[^|]*|Bottom brightness=[^|]*|Top screen refresh=120 Hz,60 Hz|"
ts_run hz-nocap "home 0; rows Display & sound" BANANA_ROCKNIX=1
ts_check hz-nocap "rows Display & sound: "
ts_not hz-nocap "rows Display & sound: .*Top screen refresh"
for b in rgds thor; do
    ts_run "hz-$b" "home 0; rows Display & sound" BANANA_BOARD=$b HH_CAPS=refresh
    ts_check "hz-$b" "rows Display & sound: "
done
# (the RG DS has none; the Thor's own image has its own row, the menu's mode on KMS - refresh.h -, not sway's)
ts_not hz-rgds "rows Display & sound: .*Top screen refresh"
ts_check hz-thor "rows Display & sound: .*|Top screen refresh=The panel's,60 Hz,120 Hz|"
ts_not hz-thor "Top screen refresh=120 Hz,60 Hz"
# the choice to handheld refresh and into settings.conf (the menu's start and run-rocknix after a game set it again)
: > "$TS/handheld.log"; sed -i '/^top_refresh *=/d' "$TS/data/settings.conf"
ts_run hz-60 "home 0; section Display & sound; press down; press down; press down; rowstate; press right; sleep 300; rowstate" BANANA_ROCKNIX=1 HH_CAPS=refresh
ts_check hz-60 "rowstate: row sel=[0-9]* Display & sound|Top screen refresh|top_refresh|.*|120 Hz|choice"
ts_check hz-60 "rowstate: row sel=[0-9]* Display & sound|Top screen refresh|top_refresh|.*|60 Hz|choice"
grep -qx "refresh 60" "$TS/handheld.log" || { echo "FAIL thor rows: 60 Hz wasn't handed to the handheld tool: $(tr '\n' '|' < "$TS/handheld.log")"; fail=1; }
grep -q '^top_refresh = 60$' "$TS/data/settings.conf" || { echo "FAIL thor rows: top_refresh wasn't kept"; fail=1; }
sed -i '/^top_refresh *=/d' "$TS/data/settings.conf"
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

# the Thor offers only its own themes (Peel, its default since E14, and thor-*), and a theme from before goes back to
# Peel; the RG DS lists them all
ts_run themes-thor "home 0; rows Display & sound" BANANA_ROCKNIX=1
ts_check themes-thor "rows Display & sound: .*|Theme=Peel,Peel Light,Thor OLED[^|]*|"
ts_not themes-thor "rows Display & sound: .*Theme=[^|]*Dark"
# ...and after Settings has opened (its list made again from the card: the Theme gallery shows it). It listed every
# theme, and the gallery drew the others as Peel (the owner's Thor, 2026-12-01)
# Other systems: a page for each system with games on the card (its emulator and ROCKNIX's options for all its games:
# the owner, 2026-12-01, "make sure it easy to change settings for the emulators"); none for a system without games
mkdir -p "$TS/roms/n64" "$TS/roms/psx"; : > "$TS/roms/n64/Test.z64"
ts_run syspages "home 0; rows Other systems" BANANA_ROCKNIX=1
ts_check syspages "rows Other systems: .*|Nintendo 64\($\|[=|]\)"
ts_not syspages "rows Other systems: .*|PlayStation\($\|[=|]\)"
rm -rf "$TS/roms/n64" "$TS/roms/psx"
# the screensaver's look: black screens by default on the Thor (the owner, 2026-12-01), bananas a choice
ts_run saverlook "home 0; section Display & sound; rowkey screensaver_look; rowstate" BANANA_ROCKNIX=1
ts_check saverlook "rowstate: row .*|Screensaver look|screensaver_look|.*|Black screens|"
ts_run themes-open "home 0; press start; press b; rows Display & sound" BANANA_ROCKNIX=1
ts_check themes-open "rows Display & sound: .*|Theme=Peel,Peel Light,Thor OLED[^|]*|"
ts_not themes-open "rows Display & sound: .*Theme=[^|]*\\(Dark\\|Canvas\\|Sakura\\)"
ts_not themes-thor "rows Display & sound: .*Theme=[^|]*Canvas"
printf 'theme = user:canvas\n' >> "$TS/data/settings.conf"
ts_run themes-back "home 0" BANANA_ROCKNIX=1
ts_check themes-back "theme: user:canvas isn't one of the Thor's: Peel"
sed -i '/^theme = user:canvas$/d' "$TS/data/settings.conf"
ts_run themes-rgds "home 0; rows Display & sound" BANANA_BOARD=rgds
ts_check themes-rgds "rows Display & sound: .*Theme=Dark,Light,Carts"
