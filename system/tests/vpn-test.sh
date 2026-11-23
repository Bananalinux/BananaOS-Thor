#!/bin/sh
# usr/libexec/banana/vpn against stand-ins for ip, wg and modprobe: up hands wg only the lines it knows (the private
# key kept out of the log and out of /run afterwards), adds the addresses, routes everything through the tunnel but the
# endpoint, sets the DNS server; down takes it all back, resolv.conf included. No file: nothing done.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/vpn
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL vpn: $*"; fail=1; }
mkdir -p "$T/bin" "$T/data" "$T/run"
cat > "$T/bin/ip" <<SH
#!/bin/sh
echo "ip \$*" >> "$T/log"
case "\$*" in
"link show wg0") [ -f "$T/wg0" ] ;;
"link add wg0 type wireguard") : > "$T/wg0" ;;
"link del wg0") rm -f "$T/wg0" ;;
"route show default") echo "default via 192.168.1.1 dev wlan0" ;;
esac
SH
printf '#!/bin/sh\necho "wg $*" >> "%s/log"\ncp "$3" "%s/wg-given"\n' "$T" "$T" > "$T/bin/wg"
printf '#!/bin/sh\necho "modprobe $*" >> "%s/log"\n' "$T" > "$T/bin/modprobe"
chmod +x "$T/bin/"*
echo "nameserver 192.168.1.1" > "$T/resolv.conf"
v() { env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_RESOLV="$T/resolv.conf" sh "$X" "$@"; }
: > "$T/log"; v up 2>/dev/null && bad "up with no file said yes"
[ -s "$T/log" ] && bad "up with no file ran something: $(tr '\n' '|' < "$T/log")"
cat > "$T/data/wireguard.conf" <<'CONF'
[Interface]
PrivateKey = cHJpdmF0ZWtleXByaXZhdGVrZXlwcml2YXRla2V5MDA=
Address = 10.8.0.2/24, fd00::2/64
DNS = 10.8.0.1

[Peer]
PublicKey = cHVibGlja2V5cHVibGlja2V5cHVibGlja2V5cHViMDA=
Endpoint = 203.0.113.5:51820
AllowedIPs = 0.0.0.0/0, ::/0
PersistentKeepalive = 25
CONF
: > "$T/log"; [ "$(v up)" = up ] || bad "up"
grep -qx "ip link add wg0 type wireguard" "$T/log" || bad "no wg0: $(tr '\n' '|' < "$T/log")"
grep -q "^wg setconf wg0 " "$T/log" || bad "wg setconf not run"
grep -Eqi '^(Address|DNS)' "$T/wg-given" && bad "wg was given wg-quick's own lines: $(tr '\n' '|' < "$T/wg-given")"
grep -q '^PrivateKey' "$T/wg-given" && grep -q '^Endpoint' "$T/wg-given" || bad "wg wasn't given the keys and the peer"
[ -e "$T/run/wg0.conf" ] && bad "the private key stayed in /run"
grep -qx "ip address add 10.8.0.2/24 dev wg0" "$T/log" && grep -qx "ip address add fd00::2/64 dev wg0" "$T/log" || bad "the addresses: $(grep address "$T/log" | tr '\n' '|')"
grep -qx "ip route add 203.0.113.5/32 via 192.168.1.1" "$T/log" || bad "the endpoint's route: $(grep route "$T/log" | tr '\n' '|')"
grep -qx "ip route add 0.0.0.0/1 dev wg0" "$T/log" && grep -qx "ip route add 128.0.0.0/1 dev wg0" "$T/log" || bad "all traffic through the tunnel"
[ "$(cat "$T/resolv.conf")" = "nameserver 10.8.0.1" ] || bad "the DNS server: $(cat "$T/resolv.conf")"
[ "$(v up)" = "already up" ] || bad "a second up"
[ "$(v status)" = up ] || bad "status up"
: > "$T/log"; v down >/dev/null
grep -qx "ip link del wg0" "$T/log" && grep -qx "ip route del 203.0.113.5/32" "$T/log" || bad "down: $(tr '\n' '|' < "$T/log")"
[ "$(cat "$T/resolv.conf")" = "nameserver 192.168.1.1" ] || bad "resolv.conf not put back: $(cat "$T/resolv.conf")"
[ "$(v status)" = down ] || bad "status down"
[ $fail = 0 ] && echo "vpn: all checks passed"
exit $fail
