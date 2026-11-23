#!/bin/sh
# usr/libexec/banana/flight against stand-ins for wifi and bluetooth and a made-up /sys: on takes both down and blocks
# every radio; off unblocks them and brings back only what Settings has on (Wi-Fi with a network, Bluetooth on).
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/flight
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL flight: $*"; fail=1; }
mkdir -p "$T/lib" "$T/data" "$T/sys/class/rfkill/rfkill0" "$T/sys/class/rfkill/rfkill1"
for r in 0 1; do echo 0 > "$T/sys/class/rfkill/rfkill$r/soft"; done
for t in wifi bluetooth hotspot vpn; do printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$t" "$T" > "$T/lib/$t"; done
chmod +x "$T/lib/"*
fl() { env BANANA_DATA="$T/data" BANANA_SYS="$T/sys" BANANA_LIBEXEC="$T/lib" sh "$X" "$@"; }
: > "$T/log"; fl on >/dev/null
grep -qx "wifi down" "$T/log" && grep -qx "bluetooth down" "$T/log" || bad "on: $(tr '\n' '|' < "$T/log")"
grep -qx "hotspot down" "$T/log" && grep -qx "vpn down" "$T/log" || bad "on left the hotspot or the VPN: $(tr '\n' '|' < "$T/log")"
[ "$(cat "$T/sys/class/rfkill/rfkill0/soft")$(cat "$T/sys/class/rfkill/rfkill1/soft")" = 11 ] || bad "on didn't block every radio"
# off with Wi-Fi on and a network, Bluetooth off: Wi-Fi back only
printf 'wifi = on\nbluetooth = off\nflight = on\n' > "$T/data/settings.conf"; : > "$T/data/wifi.conf"; : > "$T/log"
[ "$(fl status)" = on ] || bad "status: $(fl status)"
fl off >/dev/null
[ "$(cat "$T/sys/class/rfkill/rfkill0/soft")$(cat "$T/sys/class/rfkill/rfkill1/soft")" = 00 ] || bad "off didn't unblock"
[ "$(cat "$T/log")" = "wifi up" ] || bad "off with Wi-Fi on, Bluetooth off: $(tr '\n' '|' < "$T/log")"
# off with Bluetooth on and no network known: Bluetooth back only
printf 'bluetooth = on\n' > "$T/data/settings.conf"; rm -f "$T/data/wifi.conf"; : > "$T/log"
fl off >/dev/null
[ "$(cat "$T/log")" = "bluetooth up" ] || bad "off with Bluetooth on, no network: $(tr '\n' '|' < "$T/log")"
[ $fail = 0 ] && echo "flight: all checks passed"
exit $fail
