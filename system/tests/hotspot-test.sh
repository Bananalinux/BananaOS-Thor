#!/bin/sh
# usr/libexec/banana/hotspot against stand-ins for hostapd, udhcpd, ip and wifi: up makes a name and a password once
# (kept on the card, the same the next time), takes Wi-Fi's client down when it ran, gives hostapd a WPA2 network on
# wlan0 at 10.56.0.1 with DHCP, says name and password in a notice; down stops both and brings Wi-Fi back.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/hotspot
T=$(mktemp -d); trap 'kill $(cat "$T/hp" 2>/dev/null) 2>/dev/null; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL hotspot: $*"; fail=1; }
mkdir -p "$T/bin" "$T/lib" "$T/data" "$T/run"
cat > "$T/bin/hostapd" <<SH
#!/bin/sh
echo "hostapd \$*" >> "$T/log"; cp "\$4" "$T/given.conf"
sleep 30 & echo \$! > "\$3"; echo \$! > "$T/hp"
SH
for c in udhcpd ip; do printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$c" "$T" > "$T/bin/$c"; done
printf '#!/bin/sh\necho "wifi $*" >> "%s/log"\n' "$T" > "$T/lib/wifi"
cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/bin/"* "$T/lib/"*
hs() { env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" sh "$X" "$@"; }
: > "$T/run/wpa.pid"; : > "$T/log"
hs up >/dev/null || bad "up failed"
name=$(sed -n 's/^name = //p' "$T/data/hotspot.conf"); pass=$(sed -n 's/^password = //p' "$T/data/hotspot.conf")
echo "$name" | grep -Eqx 'BananaOS-[A-Za-z0-9]{4}' && echo "$pass" | grep -Eqx '[A-Za-z0-9]{12}' || bad "name and password: $name / $pass"
grep -qx "wifi down" "$T/log" || bad "Wi-Fi's client wasn't taken down"
grep -qx "ssid=$name" "$T/given.conf" && grep -qx "wpa_passphrase=$pass" "$T/given.conf" && grep -qx "wpa=2" "$T/given.conf" && grep -qx "interface=wlan0" "$T/given.conf" || bad "hostapd's file: $(tr '\n' '|' < "$T/given.conf")"
grep -qx "ip address add 10.56.0.1/24 dev wlan0" "$T/log" || bad "the address"
grep -q "^udhcpd " "$T/log" || bad "no DHCP"
grep -qx "title=Hotspot $name" "$T/run/notices/"*.n 2>/dev/null || bad "no notice with the name"
[ "$(hs status)" = "up $name" ] || bad "status: $(hs status)"
[ "$(hs up)" = "already up" ] || bad "a second up"
: > "$T/log"; hs down >/dev/null
[ "$(hs status)" = down ] || bad "still up after down"
for i in 1 2 3 4 5 6 7 8 9 10; do grep -q "^wifi up" "$T/log" && break; sleep 0.1; done
grep -qx "wifi up" "$T/log" || bad "Wi-Fi didn't come back: $(tr '\n' '|' < "$T/log")"
# again: the same name and password; Wi-Fi off before: not started after
rm -f "$T/run/wpa.pid"; : > "$T/log"; hs up >/dev/null
grep -qx "ssid=$name" "$T/given.conf" || bad "a new name the second time"
grep -q "^wifi" "$T/log" && bad "Wi-Fi touched while it was off"
hs down >/dev/null; sleep 0.3; grep -q "^wifi up" "$T/log" && bad "Wi-Fi started after, though it was off before"
[ $fail = 0 ] && echo "hotspot: all checks passed"
exit $fail
