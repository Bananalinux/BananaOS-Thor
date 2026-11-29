#!/bin/sh
# usr/libexec/banana/bluetooth's power path per board, against stand-ins (modprobe, bluetoothctl, bluetoothd, killall,
# pidof on PATH; a made-up /sys): the AYN Thor's profile (HW_BT_RFKILL=yes, PipeWire) unblocks Bluetooth's rfkill at up
# and blocks it at down and at "off" (rcS, switched off: what udev loaded unloaded), leaving the Wi-Fi's radio alone and
# starting no D-Bus of its own; the RG DS's profile loads and unloads the same modules and never touches rfkill.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/bluetooth
T=$(mktemp -d); trap 'pkill -f "$T/bin/bluetoothd" 2>/dev/null; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL bluetooth: $*"; fail=1; }
mkdir -p "$T/bin" "$T/data"
for c in modprobe killall pidof dbus-daemon dbus-uuidgen bluealsa bluealsa-cli; do
	printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n[ "%s" = pidof ] && exit 1\nexit 0\n' "$c" "$T" "$c" > "$T/bin/$c"
done
printf '#!/bin/sh\ncase "$*" in *show*) echo "Powered: yes" ;; esac\n' > "$T/bin/bluetoothctl"
printf '#!/bin/sh\necho "bluetoothd $*" >> "%s/log"\nexec sleep 30\n' "$T" > "$T/bin/bluetoothd"
chmod +x "$T/bin/"*
# sys <name>: a /sys with hci0, a Bluetooth rfkill and the Wi-Fi's, both soft-blocked
sys() {
	s=$T/$1/sys; mkdir -p "$s/class/bluetooth/hci0" "$s/class/rfkill/rfkill0" "$s/class/rfkill/rfkill1"
	echo wlan > "$s/class/rfkill/rfkill0/type"; echo 1 > "$s/class/rfkill/rfkill0/soft"
	echo bluetooth > "$s/class/rfkill/rfkill1/type"; echo 1 > "$s/class/rfkill/rfkill1/soft"
}
bt() { n=$1; shift; env PATH="$T/bin:$PATH" BANANA_SYS="$T/$n/sys" BANANA_RUN="$T/$n/run" BANANA_DATA="$T/data" \
	BANANA_HW_CONF="$T/$n.conf" BANANA_BLUETOOTHD="$T/bin/bluetoothd" sh "$X" "$@"; }
soft() { cat "$T/$1/sys/class/rfkill/rfkill$2/soft"; }

# ---- the Thor ----
sys thor; mkdir -p "$T/thor/run"
printf 'HW_SOUND=pipewire\nHW_BT_MODULES="hci_uart hidp"\nHW_BT_RFKILL=yes\n' > "$T/thor.conf"
: > "$T/log"
bt thor up || bad "thor: up failed"
grep -qx "modprobe -a hci_uart hidp" "$T/log" || bad "thor: up didn't load the modules: $(tr '\n' '|' < "$T/log")"
[ "$(soft thor 1)" = 0 ] || bad "thor: up left Bluetooth's radio blocked"
[ "$(soft thor 0)" = 1 ] || bad "thor: up touched the Wi-Fi's radio"
grep -q "^bluetoothd -n" "$T/log" || bad "thor: no bluetoothd"
grep -q "^dbus-daemon" "$T/log" && bad "thor: a D-Bus of its own on a sound-server board"
[ "$(bt thor status)" = on ] || bad "thor: status after up: $(bt thor status)"
: > "$T/log"
bt thor down
[ "$(soft thor 1)" = 1 ] || bad "thor: down left Bluetooth's radio on"
[ "$(soft thor 0)" = 1 ] || bad "thor: down touched the Wi-Fi's radio"
grep -qx "modprobe -r hci_uart hidp" "$T/log" || bad "thor: down didn't unload the driver: $(tr '\n' '|' < "$T/log")"
[ "$(bt thor status)" = off ] || bad "thor: status after down: $(bt thor status)"
# off (rcS: switched off, udev loaded the driver): blocked and unloaded, no daemon started
echo 0 > "$T/thor/sys/class/rfkill/rfkill1/soft"; : > "$T/log"
bt thor off
[ "$(soft thor 1)" = 1 ] || bad "thor: off left Bluetooth's radio on"
grep -qx "modprobe -r hci_uart hidp" "$T/log" || bad "thor: off didn't unload the driver"
grep -q "^bluetoothd" "$T/log" && bad "thor: off started bluetoothd"

# ---- the RG DS: the same modules, rfkill never touched ----
sys rgds; mkdir -p "$T/rgds/run"; echo 0 > "$T/rgds/sys/class/rfkill/rfkill1/soft"
# (PipeWire's profile too, so no D-Bus of the test's own is started on this machine's /run)
printf 'HW_SOUND=pipewire\n' > "$T/rgds.conf"
: > "$T/log"
bt rgds up || bad "rgds: up failed"
grep -qx "modprobe -a hci_uart hidp" "$T/log" || bad "rgds: up didn't load the modules: $(tr '\n' '|' < "$T/log")"
bt rgds down
grep -qx "modprobe -r hci_uart hidp" "$T/log" && grep -qx "modprobe -r btrtl btqca bluetooth" "$T/log" || bad "rgds: down didn't unload: $(tr '\n' '|' < "$T/log")"
[ "$(soft rgds 1)" = 0 ] || bad "rgds: rfkill was touched"
# down waits its turn (3 s at most) with busybox's flock, which has no -w (ROCKNIX's /usr/bin/flock is busybox: the
# lock was skipped and a down could cut a pairing short): a stand-in flock that refuses -w, a holder of the lock for
# 1 s, and the down's unloading after the holder's end
REAL_FLOCK=$(command -v flock)
if [ -n "$REAL_FLOCK" ]; then
	printf '#!/bin/sh
for a in "$@"; do case $a in -w*) echo "flock: unrecognized option -w" >&2; exit 1 ;; esac; done
exec %s "$@"
' "$REAL_FLOCK" > "$T/bin/flock"
	chmod +x "$T/bin/flock"
	bt thor up >/dev/null 2>&1; : > "$T/log"
	( exec 9>"$T/thor/run/bluetooth.lock"; "$REAL_FLOCK" 9; sleep 1; echo "holder end" >> "$T/log" ) &
	sleep 0.3
	bt thor down
	wait
	[ "$(grep -n -m1 -e 'holder end' -e 'modprobe -r' "$T/log" | head -n 1 | cut -d: -f2-)" = "holder end" ] ||
		bad "thor: down didn't wait for the lock with busybox's flock: $(tr '\n' '|' < "$T/log")"
	rm -f "$T/bin/flock"
fi
[ $fail = 0 ] && echo "bluetooth: all checks passed"
exit $fail
