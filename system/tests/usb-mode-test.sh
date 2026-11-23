#!/bin/sh
# usr/libexec/banana/usb-mode against a made-up configfs (plain folders, BANANA_USB_DRY: no kernel, umtprd never run):
# "auto" follows the board's profile (the Thor's bring-up: debugging, through the real usb-debug); files makes the MTP
# gadget (FunctionFS's ffs.mtp in its configuration) and umtprd's configuration with the card's folders, after taking
# the debugging gadget down; charge leaves no gadget at all; a board with no HW_USB_MODE charges only.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/usb-mode
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL usb-mode: $*"; fail=1; }
mkdir -p "$T/cfs/usb_gadget" "$T/sys/class/udc/a600000.usb" "$T/data" "$T/run" "$T/card/roms" "$T/card/saves"
export BANANA_CONFIGFS="$T/cfs" BANANA_SYS="$T/sys" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_USB_DRY=1 \
    BANANA_HW_CONF="$T/hw.conf" BANANA_LIBEXEC="$HERE/rootfs/usr/libexec/banana" BANANA_CARD="$T/card"
D=$T/cfs/usb_gadget/banana; M=$T/cfs/usb_gadget/banana-mtp
# (the attributes the kernel takes away with a gadget, as usb-debug-test.sh does: plain files here)
attrs_gone() { [ -d "$D" ] && find "$D" -type f -exec rm -f {} +; }
printf 'HW_NAME="AYN Thor"\nHW_USB_DEBUG=yes\nHW_USB_MODE=debug\n' > "$T/hw.conf"
# auto (no usb_mode): the profile's debugging
sh "$X" boot >/dev/null
[ -d "$D/functions/ncm.usb0" ] || bad "auto on the Thor's bring-up profile didn't bring debugging up"
[ -e "$M" ] && bad "a files gadget in debugging mode"
sh "$X" status | grep -qx "mode=debug" || bad "status: $(sh "$X" status | tr '\n' ' ')"
# files: debugging taken down, the MTP gadget made
echo "usb_mode = files" > "$T/data/settings.conf"
attrs_gone; sh "$X" apply >/dev/null
[ -e "$D" ] && bad "files left the debugging gadget up"
[ -d "$M/functions/ffs.mtp" ] && [ -L "$M/configs/c.1/ffs.mtp" ] || bad "no ffs.mtp in the files gadget's configuration"
[ "$(cat "$M/UDC.asked" 2>/dev/null)" = a600000.usb ] || bad "the files gadget's controller: $(cat "$M/UDC.asked" 2>/dev/null)"
grep -qx "storage \"$T/card/roms\" \"roms\" \"rw\"" "$T/run/umtprd.conf" && grep -q "storage \"$T/card/saves\"" "$T/run/umtprd.conf" ||
    bad "umtprd's storages: $(grep storage "$T/run/umtprd.conf" | tr '\n' '|')"
grep -q "states" "$T/run/umtprd.conf" && bad "a folder the card doesn't have offered to the computer"
grep -qx 'usb_epin_path "/dev/ffs-mtp/ep1"' "$T/run/umtprd.conf" || bad "umtprd's endpoints"
sh "$X" status | grep -qx "files=up" || bad "status in files mode: $(sh "$X" status | tr '\n' ' ')"
# charge: nothing at all
echo "usb_mode = charge" > "$T/data/settings.conf"
sh "$X" apply >/dev/null
[ -e "$M" ] || [ -e "$D" ] && bad "a gadget left in charge-only mode: $(ls "$T/cfs/usb_gadget")"
# debug chosen by hand, then back to charge: usb-debug's gadget comes and goes
echo "usb_mode = debug" > "$T/data/settings.conf"; sh "$X" apply >/dev/null
[ -d "$D" ] || bad "debug chosen didn't bring debugging up"
echo "usb_mode = charge" > "$T/data/settings.conf"; attrs_gone; sh "$X" apply >/dev/null
[ -e "$D" ] && bad "charge left debugging up"
# a board with no USB connection setting: auto is charge only
rm -f "$T/data/settings.conf"; printf 'HW_NAME="RG DS"\n' > "$T/hw.conf"
sh "$X" boot >/dev/null; [ -n "$(ls "$T/cfs/usb_gadget")" ] && bad "a gadget on a board with no HW_USB_MODE"
sh "$X" status | grep -qx "mode=charge" || bad "auto without HW_USB_MODE: $(sh "$X" status | head -n 1)"
# a cable in: a computer's port says what it gets, once per plug; a charger says nothing
mkdir -p "$T/lib" "$T/sys/class/power_supply/usb"; cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/lib/notify"
printf 'HW_NAME="AYN Thor"\nHW_USB_DEBUG=yes\nHW_USB_MODE=debug\n' > "$T/hw.conf"; echo "usb_mode = files" > "$T/data/settings.conf"
pl() { BANANA_LIBEXEC="$T/lib" sh "$X" "$@"; }
notes() { ls "$T/run/notices" 2>/dev/null | grep -c '\.n$'; }
echo "Unknown SDP CDP [DCP] C PD" > "$T/sys/class/power_supply/usb/usb_type"
pl plugged; [ "$(notes)" = 0 ] || bad "a charger got a notice"
pl unplugged; [ -e "$T/run/usb-plugged" ] && bad "unplugged left its mark"
echo "Unknown [SDP] CDP DCP" > "$T/sys/class/power_supply/usb/usb_type"
pl plugged; pl plugged
[ "$(notes)" = 1 ] || bad "a computer's port: $(notes) notices (one wanted)"
grep -qx "title=The card's files are on the computer" "$T/run/notices/"*.n 2>/dev/null || bad "the notice doesn't say files: $(grep title= "$T/run/notices/"*.n)"
[ $fail = 0 ] && echo "usb-mode: all checks passed"
exit $fail
