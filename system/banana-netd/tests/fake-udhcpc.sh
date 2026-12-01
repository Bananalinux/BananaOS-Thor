#!/bin/sh
# A stand-in udhcpc for banana-netd's host tests: started as the daemon starts the real one (-f -i wlan0 -p pidfile
# -s script), it "gets" 192.168.1.23 at once, as the image's default.script would set it: the address in
# $FAKE_IP_FILE (the fake wpa_supplicant's STATUS reads it) and an RTM_NEWADDR on the fake netlink socket.
# SIGUSR1 (renew) and SIGTERM are logged to $FAKE_DHCP_LOG. As BusyBox's: a deconfig when it starts (an address
# left on wlan0 goes: RTM_DELADDR), none on SIGTERM (that needs -R), so the address stays after it is stopped.
HERE=$(dirname "$0")
i=; p=
while [ $# -gt 0 ]; do case $1 in -i) i=$2; shift ;; -p) p=$2; shift ;; esac; shift; done
echo "start $i" >> "$FAKE_DHCP_LOG"
[ -f "$FAKE_IP_FILE" ] && { rm -f "$FAKE_IP_FILE"; python3 "$HERE/nlsend.py" "$BANANA_NETD_FAKE_NETLINK" deladdr "$i" 7 192.168.1.23; }
[ -n "$p" ] && echo $$ > "$p"
trap 'echo renew >> "$FAKE_DHCP_LOG"' USR1
trap 'echo stop >> "$FAKE_DHCP_LOG"; exit 0' TERM
sleep 0.2
echo 192.168.1.23 > "$FAKE_IP_FILE"
echo bound >> "$FAKE_DHCP_LOG"	# (before the RTM_NEWADDR: the online hook, which logs there too, comes after it)
python3 "$HERE/nlsend.py" "$BANANA_NETD_FAKE_NETLINK" newaddr "$i" 7 192.168.1.23
while :; do sleep 0.1; done
