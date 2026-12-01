#!/bin/sh
# banana-netd against a fake wpa_supplicant (tests/fake-wpa.py: its control socket protocol and events, a radio
# world in a file), fake netlink (tests/nlsend.py: the kernel's RTM_NEWLINK/NEWADDR messages on a datagram socket)
# and a fake udhcpc. Covers: wlan0 appearing late, connecting, a wrong password, the network lost and back (within
# the DHCP grace: renewed; after: asked again), UTF-8 and odd-byte SSIDs (what reaches wpa_supplicant, and what
# banana-ui reads back), sleep and wake (module kept, module unloaded), wpa_supplicant dying, wpa_supplicant giving
# up, down; wpa_supplicant re-creating its control socket or dropping the monitor (ND-06); wifi.conf corner cases
# (priorities past wpa_supplicant's int, SETX-10's wrapped one, long lines, P"" escapes) and reload of an unchanged
# file (ND-12); bounded clients against a stopped daemon, sleep answered at once (ND-05); then
# usr/libexec/banana/wifi forwarding to it, and (as root, in a private mount namespace for /run/banana) the script
# starting the daemon, sleep.d/10-wifi around a sleep, also with the daemon stopped, and the kernel's netlink in a
# private network namespace, messages lost included (ND-11).
#
#   sh system/banana-netd/tests/run.sh [banana-netd]       (built from the source when not given)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$HERE/.." && pwd)
ROOTFS=$(cd "$SRC/../rootfs" && pwd)
UI=$(cd "$SRC/../../ui/src" 2>/dev/null && pwd)
if [ "$(id -u)" = 0 ] && [ -z "${NETD_TEST_NS:-}" ] && command -v unshare >/dev/null && unshare -m true 2>/dev/null; then
    # /run/banana of its own: the scripts' lock and marker files, the daemon the wifi script starts
    NETD_TEST_NS=1 exec unshare -m sh -c 'mkdir -p /run/banana && mount -t tmpfs netd-test /run/banana && exec sh "$0" "$@"' "$0" "$@"
fi
T=$(mktemp -d)
BIN=${1:-}
if [ -z "$BIN" ]; then cc -O2 -Wall -Wextra -Wno-unused-parameter -o "$T/banana-netd" "$SRC/banana-netd.c" || exit 1; BIN=$T/banana-netd; fi
case $BIN in /*) ;; *) BIN=$(pwd)/$BIN ;; esac
export BANANA_NETD_RUN=$T/run BANANA_NETD_CTRL=$T/ctrl BANANA_NETD_CONF=$T/wifi.conf BANANA_NETD_WPA=$HERE/fake-wpa.py \
    BANANA_NETD_DHCP=$HERE/fake-udhcpc.sh BANANA_NETD_DHCP_SCRIPT=/nonexistent BANANA_NETD_ONLINE="echo online >> $T/online.log; echo online >> $T/dhcp.log" \
    BANANA_NETD_SYSNET=$T/sys BANANA_NETD_FAKE_NETLINK=$T/nl.sock BANANA_NETD_DHCP_GRACE=1500 BANANA_NETD_RECONNECT=600 \
    BANANA_NETD_BIN=$BIN FAKE_WPA_WORLD=$T/world FAKE_WPA_LOG=$T/wpa.log FAKE_IP_FILE=$T/ip FAKE_DHCP_LOG=$T/dhcp.log \
    FAKE_WPA_START_DELAY_FILE=$T/wpa-delay
mkdir -p "$T/run" "$T/sys" "$T/bin"
touch "$T/wpa.log" "$T/dhcp.log" "$T/online.log"
# what the wifi script's own path would run, as stubs that only log (so a check that it never runs beside the
# daemon can't touch the host's real wpa_supplicant or wlan0)
printf '#!/bin/sh\necho "$0 $*" >> %s/stub.log\n' "$T" > "$T/bin/udhcpc"; chmod +x "$T/bin/udhcpc"
for c in modprobe wpa_supplicant wpa_cli killall ip; do cp "$T/bin/udhcpc" "$T/bin/$c"; done
printf '#!/bin/sh\nexit 1\n' > "$T/bin/pidof"; chmod +x "$T/bin/pidof"
printf 'HW_WIFI_MODULE=\n' > "$T/hw.conf"
export BANANA_HW_CONF=$T/hw.conf
W=$ROOTFS/usr/libexec/banana/wifi
D=
# (only what this test started: its daemon, the one the wifi script started in the private /run/banana, each
# resumed first in case a check stopped it)
cleanup() {
    [ -n "$D" ] && { kill -CONT "$D"; kill "$D"; } 2>/dev/null
    [ -f /run/banana/netd.pid ] && [ -n "${NETD_TEST_NS:-}" ] && { p=$(cat /run/banana/netd.pid); kill -CONT "$p"; kill "$p"; } 2>/dev/null
    sleep 0.3; rm -rf "$T"
}
trap cleanup EXIT
fail=0
bad() { echo "FAIL banana-netd: $*"; fail=1; }
ok() { echo "  ok: $*"; }
ctl() { "$BIN" ctl "$@"; }
st() { ctl state | sed -n "s/^$1=//p"; }
waitfor() { n=$(($1 * 10)); shift; while [ $n -gt 0 ]; do eval "$*" && return 0; sleep 0.1; n=$((n - 1)); done; return 1; }
ms() { date +%s%3N; }
nl() { python3 "$HERE/nlsend.py" "$BANANA_NETD_FAKE_NETLINK" "$@"; }
hex() { printf "$1" | od -An -tx1 | tr -d ' \n'; }	# (printf's escapes: odd bytes as \ooo)
starts() { grep -c '^start' "$T/dhcp.log"; }
wpacmd() { python3 -c 'import socket,sys,os;s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);p=sys.argv[1]+".t";os.path.exists(p) and os.unlink(p);s.bind(p);s.connect(sys.argv[2]);s.send(sys.argv[3].encode());s.settimeout(2);print(s.recv(4096).decode(),end="");os.unlink(p)' "$T/wpacmd" "$T/ctrl/wlan0" "$1"; }

cat > "$T/wifi.conf" <<'EOF'
country=GB
# a comment
network={
	ssid="Banana Home"
	psk="hunter22#not"   # a comment (the # in the quotes is the password's)
	priority=1
}
EOF
printf '%s %s -40\n' "$(hex 'Banana Home')" 'hunter22#not' > "$T/world"

echo "late wlan0, connect"
"$BIN" -f 2> "$T/netd.log" &
D=$!
waitfor 5 '[ -S "$T/run/netd.sock" ]' || { bad "the daemon never listened"; cat "$T/netd.log"; exit 1; }
o=$(ctl up)
echo "$o" | grep -q 'waiting for wlan0' || bad "up with no wlan0: $o"
sleep 0.7
[ "$(st supplicant)" = stopped ] || bad "wpa_supplicant started with no wlan0"
[ "$(st desired)" = on ] || bad "up not kept while wlan0 isn't there"
t0=$(ms)
mkdir "$T/sys/wlan0"
nl newlink wlan0 7
waitfor 10 '[ "$(st connection)" = connected ]' || bad "no connection after wlan0 came: $(st supplicant) $(tail -3 "$T/wpa.log")"
t1=$(ms)
ok "wlan0 appeared late: connected $((t1 - t0)) ms after its RTM_NEWLINK"
waitfor 5 '[ "$(st address)" = yes ]' || bad "no address"
waitfor 3 'grep -q online "$T/online.log"' || bad "the online hook never ran"
s=$(ctl status)
echo "$s" | grep -qx 'wpa_state=COMPLETED' && echo "$s" | grep -qx 'ssid=Banana Home' && echo "$s" | grep -qx 'ip_address=192.168.1.23' ||
    bad "status: $s"
grep -q "SET_NETWORK 0 ssid $(hex 'Banana Home')" "$T/wpa.log" || bad "the SSID didn't reach wpa_supplicant as its bytes"
grep -q 'SET_NETWORK 0 psk \*\*\*' "$T/wpa.log" || bad "psk not set"
grep -q 'country=GB' "$T/run/wpa.conf" && grep -q 'autoscan=exponential:3:300' "$T/run/wpa.conf" || bad "wpa.conf: $(cat "$T/run/wpa.conf")"
grep -q 'network=' "$T/run/wpa.conf" && bad "network blocks in wpa.conf (they go over the socket)"
p=$(cat "$T/run/wpa.pid" 2>/dev/null); [ -n "$p" ] && kill -0 "$p" || bad "no wpa.pid for a running wpa_supplicant"
[ -f "$T/run/udhcpc.pid" ] || bad "no udhcpc.pid"
grep -q '^state=\|^connection=connected' "$T/run/wifi-state" || bad "wifi-state: $(cat "$T/run/wifi-state")"
[ "$(grep -c online "$T/online.log")" = 1 ] || bad "online hook ran $(grep -c online "$T/online.log") times"

echo "scan"
o=$(ctl scan)
echo "$o" | head -n 1 | grep -q '^bssid / frequency' && echo "$o" | grep -q '	Banana Home$' || bad "scan: $o"

echo "wrong password, then the right one"
cat > "$T/wifi.conf" <<'EOF'
network={
	ssid="Cafe 2"
	psk="wrongpass"
	priority=5
}
network={
	ssid="Banana Home"
	psk="hunter22#not"
	priority=1
}
EOF
printf '%s %s -40\n%s %s -45\n' "$(hex 'Banana Home')" 'hunter22#not' "$(hex 'Cafe 2')" 'rightpass' > "$T/world"
ctl restart >/dev/null
waitfor 2 'grep -q "^SELECT_NETWORK 0$" "$T/wpa.log"' || bad "restart didn't select the network just joined first"
waitfor 6 '[ "$(st error)" = wrong_key ]' || bad "wrong password not reported: $(ctl state | tr '\n' ' ')"
[ "$(st error_ssid)" = 'Cafe 2' ] || bad "error_ssid: $(st error_ssid)"
waitfor 6 '[ "$(st connection)" = connected ] && [ "$(st ssid)" = "Banana Home" ]' || bad "no fallback to the other network after a wrong password"
ok "wrong password: error=wrong_key, back on Banana Home"
sed -i 's/wrongpass/rightpass/' "$T/wifi.conf"
n0=$(starts)
ctl restart >/dev/null
waitfor 6 '[ "$(st ssid)" = "Cafe 2" ]' || bad "the right password didn't connect: $(ctl state | tr '\n' ' ')"
# (from Banana Home's lease, kept through the grace: not renewed on another network, asked again)
waitfor 3 '[ "$(starts)" -gt "$n0" ]' || bad "another network: the old lease renewed instead of a new udhcpc"
[ -z "$(st error)" ] || bad "error kept after connecting: $(st error)"

echo "network lost and back"
printf '%s %s -45\n' "$(hex 'Cafe 2')" 'rightpass' > "$T/world"
waitfor 5 '[ "$(st ssid)" = "Cafe 2" ] && [ "$(st address)" = yes ]' || bad "not on Cafe 2"
n0=$(starts)
: > "$T/world"
waitfor 3 '[ "$(st connection)" = disconnected ]' || bad "a lost network not seen"
sleep 0.5
printf '%s %s -45\n' "$(hex 'Cafe 2')" 'rightpass' > "$T/world"
waitfor 5 '[ "$(st connection)" = connected ]' || bad "not back after the network came back"
waitfor 2 'grep -q renew "$T/dhcp.log"' || bad "a short drop: the address wasn't renewed"
[ "$(starts)" = "$n0" ] || bad "a short drop: udhcpc started again ($(starts) starts)"
ok "back within the grace: renewed, same udhcpc"
: > "$T/world"
waitfor 3 '[ "$(st connection)" = disconnected ]' || bad "lost again not seen"
waitfor 4 'grep -q stop "$T/dhcp.log"' || bad "a long drop: udhcpc kept"
waitfor 2 '[ "$(st address)" = no ]' || bad "address kept after a long drop"
printf '%s %s -45\n' "$(hex 'Cafe 2')" 'rightpass' > "$T/world"
waitfor 5 '[ "$(st connection)" = connected ] && [ "$(st address)" = yes ]' || bad "not back after a long drop"
# (BusyBox's udhcpc leaves its address on SIGTERM: the hook must still wait for the new lease)
waitfor 2 'grep -q online "$T/dhcp.log"' || bad "a long drop: no online hook"
o=$(awk '/^stop/{s=1} s&&/^bound/{b=1} s&&/^online/{print b?"after":"before"; exit}' "$T/dhcp.log")
[ "$o" = after ] || bad "a long drop: the online hook ran before the new lease ($(tr '\n' ' ' < "$T/dhcp.log"))"
[ "$(starts)" -gt "$n0" ] || bad "a long drop: udhcpc not started again"
ok "back after the grace: asked again"

echo "UTF-8 and odd-byte SSIDs"
# raw UTF-8 with quotes inside quotes (as Settings writes "Café "Corner""), an emoji, hex with NUL/0xff/newline/quote/#,
# P"..." with escapes, and a # inside a quoted name
cat > "$T/wifi.conf" <<'EOF'
network={
	ssid="🍌 Banana"
	psk="bananas!"
	priority=9
}
network={
	ssid="Café "Corner""
	psk="cornercafe"
}
network={
	ssid=00ff0a22235c
	key_mgmt=NONE
}
network={
	ssid=P"tab\there\x01\\end\""
	key_mgmt=NONE
}
network={
	ssid="hash#tag"
	key_mgmt=NONE
}
EOF
printf '%s %s -30\n%s %s -60\n' "$(hex '\360\237\215\214 Banana')" 'bananas!' "$(hex 'Caf\303\251 "Corner"')" cornercafe > "$T/world"
: > "$T/wpa.log"
ctl restart >/dev/null	# (answered at once, the networks loaded after)
waitfor 3 'grep -q "ssid $(hex "hash#tag")\$" "$T/wpa.log"' || bad "restart: the networks never reached wpa_supplicant"
for want in "$(hex '\360\237\215\214 Banana')" "$(hex 'Caf\303\251 "Corner"')" 00ff0a22235c "$(hex 'tab\there\001\\end"')" "$(hex 'hash#tag')"; do
    grep -q "ssid $want\$" "$T/wpa.log" || bad "SSID bytes $want never reached wpa_supplicant: $(grep ssid "$T/wpa.log" | tr '\n' ' ')"
done
grep -q 'ssid BAD' "$T/wpa.log" && bad "an SSID wpa_supplicant couldn't read"
waitfor 6 '[ "$(st ssid)" = "\\xf0\\x9f\\x8d\\x8c Banana" ]' || bad "not connected to the emoji network: $(st ssid)"
waitfor 5 '[ "$(st address)" = yes ]' || bad "no address on the emoji network"
s=$(ctl status)
echo "$s" | grep -qxF 'ssid=\xf0\x9f\x8d\x8c Banana' || bad "status ssid not as wpa_cli prints it: $s"
sc=$(ctl scan)
echo "$sc" | grep -qF '	Caf\xc3\xa9 \"Corner\"' || bad "scan line for Café \"Corner\": $sc"
# what banana-ui makes of it: its own parser (ui/src/wifi.cpp), built against these outputs
if [ -n "$UI" ] && command -v g++ >/dev/null; then
    printf '%s' "$s" > "$T/status.txt"; printf '%s' "$sc" > "$T/scan.txt"
    cat > "$T/ui.cpp" <<'EOF'
#include "wifi.h"
#include <fstream>
#include <iostream>
#include <sstream>
static std::string rd(const char *p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
int main(int, char **v)
{
	using namespace banana::wifi;
	Status st = parseStatus(rd(v[1]));
	std::vector<Network> n = parseScan(rd(v[2]));
	bool cafe = false;
	for (auto &x : n) cafe |= x.ssid == "Caf\xc3\xa9 \"Corner\"";
	std::cout << (st.connected && st.ssid == "\xf0\x9f\x8d\x8c Banana" && st.ip == "192.168.1.23" && cafe ? "ui ok" : "ui bad") << "\n";
}
EOF
    if g++ -std=c++17 -O0 -I"$UI" -o "$T/ui" "$T/ui.cpp" "$UI/wifi.cpp" -pthread 2>"$T/ui.err"; then
        r=$("$T/ui" "$T/status.txt" "$T/scan.txt"); [ "$r" = "ui ok" ] && ok "banana-ui's parser reads the daemon's status and scan" || bad "banana-ui's parser: $r"
    else echo "  (banana-ui's parser not built: $(head -n 2 "$T/ui.err"))"; fi
fi

echo "sleep and wake, module kept (the Thor)"
waitfor 5 '[ "$(st address)" = yes ]' || bad "no address before sleep"
n0=$(starts); : > "$T/dhcp.log"; : > "$T/online.log"
ctl sleep
waitfor 2 'grep -q "^DISCONNECT$" "$T/wpa.log"' || bad "no clean disconnect before sleep"
waitfor 2 '[ "$(st asleep)" = yes ] && [ "$(st connection)" = disconnected ]' || bad "asleep: $(ctl state | tr '\n' ' ')"
[ "$(st supplicant)" = running ] || bad "wpa_supplicant stopped for a sleep that keeps the module"
sleep 2	# (longer than the DHCP grace: kept while asleep all the same)
grep -q stop "$T/dhcp.log" && bad "udhcpc stopped across a sleep"
t0=$(ms)
ctl wake
waitfor 5 '[ "$(st connection)" = connected ]' || bad "no reconnect after wake"
t1=$(ms)
grep -q '^RECONNECT$' "$T/wpa.log" || bad "no RECONNECT on wake"
waitfor 2 'grep -q renew "$T/dhcp.log"' || bad "no renew after wake"
grep -q '^start' "$T/dhcp.log" && bad "udhcpc started again after wake (should renew)"
waitfor 3 'grep -q online "$T/online.log"' || bad "online hook not run after wake"
ok "woke: connected $((t1 - t0)) ms after wake, address renewed"
# a wake with no sleep before (twice, or after a pre that didn't reach the daemon): nothing to do, and no busy loop
# once the DHCP grace it used to set (grace + 5 s) has passed while connected
ctl wake
sleep 7
c0=$(awk '{print $14 + $15}' /proc/$D/stat); sleep 1; c1=$(awk '{print $14 + $15}' /proc/$D/stat)
[ $((c1 - c0)) -lt 10 ] && ok "a wake while connected: idle after ($((c1 - c0)) ticks in 1 s)" || bad "a wake while connected: busy loop, $((c1 - c0)) ticks in 1 s"
[ "$(st connection)" = connected ] || bad "a wake while connected: $(st connection)"

echo "sleep and wake, module unloaded (the RG DS)"
: > "$T/dhcp.log"
ctl sleep unload	# (answered at once: wpa_supplicant stopped after; 10-wifi waits for it in wifi-state)
waitfor 3 '[ "$(st supplicant)" = stopped ] && grep -qx supplicant=stopped "$T/run/wifi-state"' || bad "wpa_supplicant still $(st supplicant) after sleep unload"
[ -f "$T/run/wpa.pid" ] && bad "wpa.pid left after sleep unload"
waitfor 2 'grep -q stop "$T/dhcp.log"' || bad "udhcpc kept across an unload"
rm -r "$T/sys/wlan0"; nl dellink wlan0 7
sleep 0.3
ctl wake
sleep 0.5
[ "$(st supplicant)" = stopped ] || bad "wpa_supplicant started with no wlan0 after wake"
t0=$(ms)
mkdir "$T/sys/wlan0"; nl newlink wlan0 7
waitfor 8 '[ "$(st connection)" = connected ]' || bad "no reconnect after the module came back"
t1=$(ms)
ok "module back: connected $((t1 - t0)) ms after wlan0 reappeared"

echo "wpa_supplicant dies"
kill -9 "$(cat "$T/run/wpa.pid")"
waitfor 3 '[ "$(st supplicant)" != running ]' || bad "a dead wpa_supplicant not noticed"
waitfor 8 '[ "$(st connection)" = connected ]' || bad "not restarted after it died"
grep -q 'again in 1 s' "$T/netd.log" || bad "no backoff logged: $(tail -3 "$T/netd.log")"
ok "restarted after 1 s and connected"

echo "wpa_supplicant stops trying"
wpacmd DISCONNECT >/dev/null	# (as a deauth it takes as final: DISCONNECTED and no retries of its own)
waitfor 4 '[ "$(st connection)" = disconnected ]' || bad "disconnect not seen"
waitfor 5 'grep -q "^RECONNECT$" "$T/wpa.log" && [ "$(st connection)" = connected ]' || bad "no reconnect from the backoff"
ok "asked to reconnect after the backoff"

echo "wpa_supplicant re-creates its control socket, or drops the monitor"
W0=$(cat "$T/world")
waitfor 5 '[ "$(st connection)" = connected ]' || bad "not connected before the control socket checks"
p=$(cat "$T/run/wpa.pid")
wpacmd REINIT >/dev/null	# (as after a send to some monitor failed with ENOBUFS: ours left on the old socket)
waitfor 3 'grep -q "re-created: opened again" "$T/netd.log"' || bad "a re-created control socket not noticed: $(tail -n 2 "$T/netd.log")"
: > "$T/world"
waitfor 3 '[ "$(st connection)" = disconnected ]' || bad "a re-created control socket: the next disconnect not heard"
printf '%s\n' "$W0" > "$T/world"
waitfor 5 '[ "$(st connection)" = connected ]' || bad "a re-created control socket: the next connect not heard"
[ "$(cat "$T/run/wpa.pid")" = "$p" ] || bad "wpa_supplicant restarted for a re-created control socket"
ok "a re-created control socket: opened again and re-ATTACHed, events heard, the same wpa_supplicant"
wpacmd DETACHALL >/dev/null	# (as after more than 10 failed sends: the monitor dropped without a word)
: > "$T/world"
sleep 0.8
[ "$(st connection)" = connected ] || echo "  (a disconnect heard with no monitor?)"
ctl status >/dev/null	# (Settings' poll: wpa_supplicant's state against what the events said)
waitfor 2 '[ "$(st connection)" = disconnected ]' || bad "a dropped monitor: status didn't find the disconnect"
printf '%s\n' "$W0" > "$T/world"
waitfor 5 '[ "$(st connection)" = connected ]' || bad "a dropped monitor: not ATTACHed again (no connect heard)"
ok "a dropped monitor: found by status, ATTACHed again, state read again"
wpacmd DETACHALL >/dev/null
ctl wake >/dev/null	# (a monitor dropped while asleep)
: > "$T/world"
waitfor 3 '[ "$(st connection)" = disconnected ]' || bad "wake didn't ATTACH a dropped monitor again"
printf '%s\n' "$W0" > "$T/world"
waitfor 5 '[ "$(st connection)" = connected ]' || bad "not connected again after the wake check"
ok "wake ATTACHes the monitor again"
[ "$(cat "$T/run/wpa.pid")" = "$p" ] || bad "wpa_supplicant restarted by the monitor checks"

echo "wifi.conf: priorities, a long line, P\"\" escapes; reload"
x=$(printf '%01022d' 0 | tr 0 x)
{
    printf 'network={\n\tssid="Cafe 2"\n\tpsk="rightpass"\n\tpriority=-2147483648\n'	# (SETX-10: Settings' top + 1, wrapped)
    printf '#%spriority=99\n' "$x"	# (1023 bytes of comment: its tail must not be read as a line)
    cat <<'EOF'
}
network={
	ssid="Banana Home"
	psk="hunter22#not"
	priority=2147483647
}
network={
	ssid=P"a\qb\x4\777\"
	key_mgmt=NONE
	priority=0x10
}
network={
	ssid="trailing"x
	key_mgmt=NONE
	priority=99999999999
}
network={
	ssid="neg"
	key_mgmt=NONE
	priority=-5
}
network={
	ssid="nan"
	key_mgmt=NONE
	priority=7x
}
EOF
} > "$T/wifi.conf"
printf '%s %s -40\n%s %s -45\n' "$(hex 'Banana Home')" 'hunter22#not' "$(hex 'Cafe 2')" 'rightpass' > "$T/world"
: > "$T/wpa.log"
ctl restart >/dev/null
waitfor 3 'grep -q "^SELECT_NETWORK" "$T/wpa.log"' || bad "restart: no SELECT_NETWORK"
grep -qx 'SELECT_NETWORK 0' "$T/wpa.log" || bad "priorities: restart selected $(grep '^SELECT_NETWORK' "$T/wpa.log") (want 0: Cafe 2, first of the equal tops)"
for want in '0 priority 1000000' '1 priority 1000000' '2 priority 16' '3 priority 1000000' '4 priority -5'; do
    grep -qx "SET_NETWORK $want" "$T/wpa.log" || bad "priorities: no SET_NETWORK $want: $(grep priority "$T/wpa.log" | tr '\n' ' ')"
done
grep -q '^SET_NETWORK 5 priority' "$T/wpa.log" && bad "priority=7x sent"
grep -q 'priority 99$' "$T/wpa.log" && bad "a long line's tail read as a line (priority=99)"
grep -q 'a line over 1022 bytes skipped' "$T/netd.log" || bad "a long line not reported"
grep -qx 'SET_NETWORK 2 ssid 61716204ff' "$T/wpa.log" || bad "P\"\" not decoded as printf_decode: $(grep '^SET_NETWORK 2 ssid' "$T/wpa.log")"
grep -q '^SET_NETWORK 3 ssid' "$T/wpa.log" && bad "an ssid with text after its closing quote sent"
waitfor 6 '[ "$(st ssid)" = "Cafe 2" ]' || bad "priorities: connected to $(st ssid), not the network Settings put first"
ok "priorities clamped (SETX-10's wrapped one first), long line skipped, P\"\" as wpa_supplicant decodes it"
waitfor 5 '[ "$(st address)" = yes ]'
: > "$T/wpa.log"
ctl reload >/dev/null
kill -HUP "$D"
sleep 0.5
grep -q 'REMOVE_NETWORK' "$T/wpa.log" && bad "reload of an unchanged wifi.conf dropped the networks (and the connection)"
[ "$(grep -c 'wifi.conf unchanged' "$T/netd.log")" -ge 2 ] || bad "reload and SIGHUP of an unchanged file: $(tail -n 2 "$T/netd.log")"
[ "$(st connection)" = connected ] || bad "unchanged reload: $(st connection)"
echo '# changed' >> "$T/wifi.conf"
ctl reload >/dev/null
waitfor 2 'grep -q "REMOVE_NETWORK" "$T/wpa.log"' || bad "reload of a changed wifi.conf did nothing"
waitfor 6 '[ "$(st connection)" = connected ]' || bad "not connected after a changed reload"
ok "reload: an unchanged wifi.conf keeps the connection, a changed one is loaded"

echo "wpa_supplicant hangs"
p=$(cat "$T/run/wpa.pid")
kill -STOP "$p"
t0=$(ms)
ctl restart >/dev/null	# (a dozen requests: each would wait 3 s; answered before the first)
t1=$(ms)
[ $((t1 - t0)) -lt 1500 ] || bad "restart against a hung wpa_supplicant took $((t1 - t0)) ms"
waitfor 5 '"$BIN" ping' || bad "the daemon doesn't answer with wpa_supplicant hung"
waitfor 12 '[ "$(st connection)" = connected ] && [ "$(cat "$T/run/wpa.pid" 2>/dev/null)" != "$p" ]' || bad "a hung wpa_supplicant not replaced: $(ctl state | tr '\n' ' ')"
grep -q 'stopped answering' "$T/netd.log" || bad "no hang logged: $(tail -3 "$T/netd.log")"
kill -9 "$p" 2>/dev/null
ok "a hung wpa_supplicant: restart answered in $((t1 - t0)) ms, replaced and connected"

echo "clients that never send a command"
python3 -c 'import socket,sys,time
s=[socket.socket(socket.AF_UNIX) for i in range(16)]
[x.connect(sys.argv[1]) for x in s]
time.sleep(8)' "$T/run/netd.sock" &
P=$!
sleep 6
"$BIN" ping && ok "16 idle connections: slots freed after 5 s" || bad "16 idle connections lock the daemon out"
kill $P 2>/dev/null; wait $P 2>/dev/null

echo "a stopped daemon: every client call bounded, and no second owner"
waitfor 8 '[ "$(st connection)" = connected ]' || bad "not connected before the stopped-daemon checks"
kill -STOP "$D"
t0=$(ms); "$BIN" ping; r1=$?; t1=$(ms)
o=$(ctl state 2>&1); r2=$?; t2=$(ms)
[ $r1 != 0 ] && [ $((t1 - t0)) -lt 3000 ] || bad "ping against a stopped daemon: exit $r1 after $((t1 - t0)) ms"
[ $r2 = 3 ] && [ $((t2 - t1)) -lt 3000 ] || bad "ctl against a stopped daemon: exit $r2 after $((t2 - t1)) ms: $o"
tp=$((t1 - t0)); tc=$((t2 - t1))
python3 -c 'import socket,sys,time
s=[]
for i in range(24):
    x=socket.socket(socket.AF_UNIX); x.setblocking(False)
    try: x.connect(sys.argv[1]); s.append(x)
    except OSError: pass
time.sleep(8)' "$T/run/netd.sock" &
P=$!
sleep 0.5
t0=$(ms); "$BIN" ping; r1=$?; t1=$(ms)
[ $r1 != 0 ] && [ $((t1 - t0)) -lt 3000 ] || bad "ping with the listen backlog full: exit $r1 after $((t1 - t0)) ms"
"$BIN" alive || bad "alive: a stopped daemon not seen as running"
rm -f "$T/stub.log"
t0=$(ms)
PATH=$T/bin:$PATH sh "$W" status >/dev/null 2>&1
PATH=$T/bin:$PATH sh "$W" wlan0 CONNECTED >/dev/null 2>&1
t1=$(ms)
[ -f "$T/stub.log" ] && bad "wifi beside a stopped daemon ran its own path: $(cat "$T/stub.log")"
[ $((t1 - t0)) -lt 5000 ] || bad "wifi status against a stopped daemon took $((t1 - t0)) ms"
kill $P 2>/dev/null; wait $P 2>/dev/null
kill -CONT "$D"
waitfor 3 '"$BIN" ping' || bad "the daemon doesn't answer once resumed"
[ "$(st connection)" = connected ] || bad "after the stopped-daemon checks: $(st connection)"
ok "a stopped daemon: ping gives up in $tp ms, ctl in $tc ms; the wifi script doesn't take over"

echo "sleep and wake answered at once, wpa_supplicant hung"
p=$(cat "$T/run/wpa.pid")
kill -STOP "$p"
t0=$(ms); ctl sleep; r=$?; t1=$(ms)
[ $r = 0 ] && [ $((t1 - t0)) -lt 1000 ] || bad "sleep with wpa_supplicant hung: exit $r after $((t1 - t0)) ms"
sleep 3.5	# (its DISCONNECT unanswered: replaced, SIGKILL if it must)
waitfor 10 '[ "$(st supplicant)" = running ] && [ "$(cat "$T/run/wpa.pid" 2>/dev/null)" != "$p" ]' || bad "a hung wpa_supplicant not replaced while asleep: $(ctl state | tr '\n' ' ')"
sleep 1
[ "$(st connection)" = disconnected ] && [ "$(st asleep)" = yes ] || bad "one started again while asleep connected: $(ctl state | tr '\n' ' ')"
t0=$(ms); ctl wake; r=$?; t1=$(ms)
[ $r = 0 ] && [ $((t1 - t0)) -lt 1000 ] || bad "wake: exit $r after $((t1 - t0)) ms"
waitfor 6 '[ "$(st connection)" = connected ]' || bad "no reconnect after wake: $(ctl state | tr '\n' ' ')"
waitfor 5 '[ "$(st address)" = yes ]' || bad "no address after wake"
ok "sleep and wake answered at once with wpa_supplicant hung; the one started while asleep stayed off"

echo "down"
: > "$T/dhcp.log"
ctl down
[ "$(st supplicant)" = stopped ] || bad "down left wpa_supplicant $(st supplicant)"
[ -f "$T/run/wpa.pid" ] && bad "down left wpa.pid"
[ -S "$T/ctrl/wlan0" ] && bad "down left the control socket"
[ -z "$(ctl status)" ] || bad "status after down: $(ctl status)"
waitfor 2 'grep -q stop "$T/dhcp.log"' || bad "down left udhcpc"
[ "$(st desired)" = off ] || bad "desired after down"

echo "restart while wpa_supplicant starts (3 s: the client kept by the daemon's dots)"
echo 3 > "$T/wpa-delay"
: > "$T/wpa.log"
t0=$(ms); o=$(ctl restart); r=$?; t1=$(ms)
rm -f "$T/wpa-delay"
[ $r = 0 ] && [ "$o" = OK ] || bad "restart while starting: exit $r, '$o' after $((t1 - t0)) ms"
[ $((t1 - t0)) -ge 2500 ] || bad "restart while starting answered before wpa_supplicant did ($((t1 - t0)) ms)"
waitfor 2 'grep -q "^SELECT_NETWORK" "$T/wpa.log"' || bad "restart while starting: no SELECT_NETWORK of the top network: $(tr '\n' ' ' < "$T/wpa.log")"
ok "restart while starting: answered OK after $((t1 - t0)) ms, the top network selected"
ctl down >/dev/null
[ "$(st supplicant)" = stopped ] || bad "down after the restart check: $(st supplicant)"

echo "paths too long for a socket"
L=$T/$(printf '%0120d' 0)
BANANA_NETD_RUN=$L timeout 3 "$BIN" -f 2> "$T/long.err"; r=$?
[ $r = 2 ] && grep -q 'over 107 bytes' "$T/long.err" || bad "a run directory too long: exit $r ($(cat "$T/long.err"))"
[ -e "$L" ] && bad "a run directory too long: created and used truncated"
BANANA_NETD_RUN=$L "$BIN" ctl state 2>/dev/null; [ $? = 2 ] || bad "ctl with a run directory too long"


echo "the wifi script forwarding"
rm -f "$T/stub.log"
PATH=$T/bin:$PATH sh "$W" up >/dev/null || bad "wifi up through the daemon failed"
waitfor 8 '[ "$(st connection)" = connected ]' || bad "wifi up: not connected"
[ "$(PATH=$T/bin:$PATH sh "$W" status)" = "$(ctl status)" ] || bad "wifi status isn't the daemon's"
PATH=$T/bin:$PATH sh "$W" scan | grep -q '^bssid / frequency' || bad "wifi scan through the daemon"
PATH=$T/bin:$PATH sh "$W" wlan0 CONNECTED || bad "wpa_cli's event with the daemon running failed"
[ -f "$T/stub.log" ] && bad "the script ran $(cat "$T/stub.log") beside the daemon"
PATH=$T/bin:$PATH sh "$W" down
[ "$(st supplicant)" = stopped ] || bad "wifi down through the daemon"
[ -z "$(BANANA_NETD=0 sh "$W" status 2>&1)" ] || bad "BANANA_NETD=0 status not the script's own"

kill "$D"; wait "$D" 2>/dev/null; D=
[ -S "$T/run/netd.sock" ] && bad "socket left after SIGTERM"
"$BIN" alive && bad "alive after the daemon left"

if [ -n "${NETD_TEST_NS:-}" ]; then
    echo "the wifi script starting the daemon; sleep.d/10-wifi (private /run/banana)"
    unset BANANA_NETD_RUN
    export BANANA_NETD_RUN=/run/banana
    : > "$T/wpa.log"
    PATH=$T/bin:$PATH sh "$W" up >/dev/null || bad "wifi up with no daemon running"
    "$BIN" ping || bad "wifi up didn't start the daemon"
    waitfor 8 '[ "$(st connection)" = connected ]' || bad "the daemon wifi up started didn't connect"
    H=$ROOTFS/etc/banana/sleep.d/10-wifi
    : > "$T/wpa.log"
    PATH=$T/bin:$PATH sh "$H" pre
    [ "$(st asleep)" = yes ] && [ "$(st supplicant)" = running ] || bad "10-wifi pre, no module: $(ctl state | tr '\n' ' ')"
    PATH=$T/bin:$PATH sh "$H" post
    waitfor 5 '[ "$(st connection)" = connected ]' || bad "10-wifi post: no reconnect"
    # a module to unload (one /sys/module always has, so the hook's check passes; modprobe is a stub)
    printf 'HW_WIFI_MODULE=printk\n' > "$T/hw.conf"
    : > "$T/stub.log"
    PATH=$T/bin:$PATH sh "$H" pre
    [ "$(st supplicant)" = stopped ] || bad "10-wifi pre with a module: wpa_supplicant $(st supplicant)"
    grep -q 'modprobe -r printk' "$T/stub.log" && [ -f /run/banana/wifi-unloaded ] || bad "10-wifi pre: module not unloaded: $(cat "$T/stub.log")"
    PATH=$T/bin:$PATH sh "$H" post
    grep -q 'modprobe printk' "$T/stub.log" || bad "10-wifi post: module not loaded"
    [ -f /run/banana/wifi-unloaded ] && bad "10-wifi post: marker left"
    [ "$(st asleep)" = no ] || bad "10-wifi post: still asleep"
    waitfor 5 '[ "$(st connection)" = connected ]' || bad "10-wifi post: no reconnect (wlan0 never went in the fake)"
    ok "wifi up started it; 10-wifi pre/post with and without a module"
    # the daemon stopped (it holds its lock, it doesn't answer): pre bounded, and never the script's own down beside it
    waitfor 8 '[ "$(st connection)" = connected ]' || bad "not connected before the stopped-daemon hook check"
    np=$(cat /run/banana/netd.pid)
    : > "$T/stub.log"
    kill -STOP "$np"
    t0=$(ms); PATH=$T/bin:$PATH sh "$H" pre 2>/dev/null; t1=$(ms)	# (its ctl: "no answer")
    kill -CONT "$np"
    [ $((t1 - t0)) -lt 10000 ] || bad "10-wifi pre with the daemon stopped took $((t1 - t0)) ms"
    grep -q 'killall\|wpa_cli\|ip link' "$T/stub.log" && bad "10-wifi pre ran the script's own down beside a stopped daemon: $(cat "$T/stub.log")"
    grep -q 'modprobe -r printk' "$T/stub.log" || bad "10-wifi pre (daemon stopped): module not unloaded"
    waitfor 5 '[ "$(st asleep)" = unload ] && [ "$(st supplicant)" = stopped ]' || bad "the sleep sent to a stopped daemon not taken once resumed: $(ctl state | tr '\n' ' ')"
    PATH=$T/bin:$PATH sh "$H" post
    waitfor 8 '[ "$(st connection)" = connected ]' || bad "10-wifi post after a stopped daemon: no reconnect"
    ok "10-wifi pre with the daemon stopped: $((t1 - t0)) ms, the script's own path never ran"
    PATH=$T/bin:$PATH sh "$W" down
    kill "$(cat /run/banana/netd.pid)" 2>/dev/null

    echo "the kernel's netlink (a private network namespace, a veth for wlan0)"
    mkdir -p "$T/run2" "$T/sys2"
    r=$(BANANA_NETD_RUN=$T/run2 BANANA_NETD_SYSNET=$T/sys2 BANANA_NETD_IFACE=ndtest0 BIN=$BIN HERE=$HERE \
        unshare -n sh -c '
        unset BANANA_NETD_FAKE_NETLINK
        "$BIN" -f 2>/dev/null & d=$!
        i=0; while [ $i -lt 50 ] && ! "$BIN" ping; do sleep 0.1; i=$((i + 1)); done
        s() { "$BIN" ctl state | sed -n "s/^interface=//p"; }
        python3 "$HERE/nlsend.py" netlink:$d newlink ndtest0 9; sleep 0.3; echo "forged=$(s)"
        ip link add ndtest0 type veth peer name ndtest1 && sleep 0.3 && echo "added=$(s)"
        ip link del ndtest0 && sleep 0.3 && echo "deleted=$(s)"
        kill $d; wait $d' 2>&1)
    echo "$r" | grep -qx 'forged=absent' || bad "a forged RTM_NEWLINK (not from the kernel) taken: $r"
    if echo "$r" | grep -q '^added='; then
        echo "$r" | grep -qx 'added=present' && echo "$r" | grep -qx 'deleted=absent' && ok "the kernel's RTM_NEWLINK/DELLINK heard, a forged one dropped" ||
            bad "the kernel's link messages: $r"
    else echo "  (no veth here: the kernel's own link messages not tested)"; fi

    echo "the kernel's netlink: messages lost (ENOBUFS), wlan0's index and address read again"
    mkdir -p "$T/run3" "$T/ctrl3" "$T/sysm"
    cat > "$T/dhcp-ip.sh" <<'EOF'
#!/bin/sh
# udhcpc as BusyBox's leaves it: an address on the interface, kept when it is stopped
ip addr add 10.77.0.2/24 dev ndtest0
trap 'exit 0' TERM
while :; do sleep 0.1; done
EOF
    chmod +x "$T/dhcp-ip.sh"
    printf '%s %s -40\n' "$(hex 'Banana Home')" 'hunter22#not' > "$T/world3"
    printf 'network={\n\tssid="Banana Home"\n\tpsk="hunter22#not"\n}\n' > "$T/wifi3.conf"
    r=$(BIN=$BIN T=$T unshare -n -m sh -c '
        mount -t sysfs sysfs "$T/sysm" || { echo nosysfs; exit 0; }
        ip link add ndtest0 type veth peer name ndtest1 || { echo noveth; exit 0; }
        unset BANANA_NETD_FAKE_NETLINK FAKE_WPA_START_DELAY_FILE
        export BANANA_NETD_RUN=$T/run3 BANANA_NETD_CTRL=$T/ctrl3 BANANA_NETD_SYSNET=$T/sysm/class/net BANANA_NETD_IFACE=ndtest0 \
            BANANA_NETD_CONF=$T/wifi3.conf BANANA_NETD_DHCP=$T/dhcp-ip.sh BANANA_NETD_NL_RCVBUF=1 FAKE_WPA_WORLD=$T/world3 \
            BANANA_NETD_ONLINE="echo online >> $T/online3.log"
        "$BIN" -f 2> "$T/netd3.log" & d=$!
        st() { "$BIN" ctl state | sed -n "s/^$1=//p"; }
        w() { n=$1; shift; while [ $n -gt 0 ]; do eval "$*" && return 0; sleep 0.1; n=$((n - 1)); done; return 1; }
        spam() { i=0; while [ $i -lt 40 ]; do ip link add "sp$i$1" type veth peer name "sq$i$1"; i=$((i + 1)); done; }
        w 50 "\"\$BIN\" ping"
        "$BIN" ctl up >/dev/null
        w 80 "[ \"\$(st address)\" = yes ]"; echo "connected=$(st connection) $(st address)"
        # its address gone while the message is lost (the queue already full)
        kill -STOP $d; spam a; ip addr flush dev ndtest0; kill -CONT $d
        w 30 "[ \"\$(st address)\" = no ]"; echo "flushed=$(st address)"
        # wlan0 replaced (a new index) and its address back, all of it lost
        kill -STOP $d; spam b; ip link del ndtest0; ip link add ndtest0 type veth peer name ndtest1; ip addr add 10.77.0.2/24 dev ndtest0; kill -CONT $d
        w 30 "[ \"\$(st address)\" = yes ]"; echo "readded=$(st address) $(st interface) index=$(cat "$T/sysm/class/net/ndtest0/ifindex")"
        "$BIN" ctl down >/dev/null
        kill $d; wait $d' 2>&1)
    if echo "$r" | grep -q '^no'; then echo "  (no sysfs or veth here: lost netlink messages not tested)"
    else
        idx=$(echo "$r" | sed -n 's/.* index=//p')
        echo "$r" | grep -qx 'connected=connected yes' || bad "netlink: not connected with an address from the kernel: $r"
        echo "$r" | grep -qx 'flushed=no' || bad "netlink: an address lost with ENOBUFS kept: $r"
        echo "$r" | grep -qx "readded=yes present index=$idx" || bad "netlink: address back and wlan0 replaced, lost: $r"
        grep -q "messages lost: read again: ndtest0 present, index $idx, address yes" "$T/netd3.log" || bad "netlink: the new index not read again: $(grep 'messages lost' "$T/netd3.log" | tail -n 2)"
        [ "$(grep -c online "$T/online3.log" 2>/dev/null)" = 1 ] || bad "netlink: online hook ran $(grep -c online "$T/online3.log" 2>/dev/null) times"
        ok "ENOBUFS: the address lost and back, wlan0's new index ($idx), read again from a dump"
    fi
else
    echo "  (not root: the wifi script starting the daemon and sleep.d/10-wifi not tested; they need /run/banana)"
fi

[ $fail = 0 ] && echo "banana-netd: all checks passed"
exit $fail
