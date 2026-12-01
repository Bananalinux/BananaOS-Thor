#!/bin/sh
# usr/libexec/banana/datetime against stand-ins for date, hwclock and ntpd (on PATH): a date and time set by hand goes to
# the system clock and then the chip, a malformed one is refused before date sees it; a sync writes the chip and
# time-synced only when ntpd answered; status reads time_auto; on ROCKNIX (services mode) nothing is touched.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/datetime
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL datetime: $*"; fail=1; }
mkdir -p "$T/bin" "$T/data" "$T/run"
printf '#!/bin/sh\necho "date $*" >> "%s/log"\n[ "$1" = +%%s ] && echo 1767225600\nexit 0\n' "$T" > "$T/bin/date"
printf '#!/bin/sh\necho "hwclock $*" >> "%s/log"\n' "$T" > "$T/bin/hwclock"
printf '#!/bin/sh\necho "ntpd $*" >> "%s/log"\n[ -f "%s/ntp-ok" ]\n' "$T" "$T" > "$T/bin/ntpd"
chmod +x "$T/bin/"*
: > "$T/own.conf"; printf 'HW_SERVICES=systemd\n' > "$T/rocknix.conf"
dt() { env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_HW_CONF="${CONF:-$T/own.conf}" sh "$X" "$@"; }

: > "$T/log"; touch "$T/run/time-synced"
[ "$(dt set "2026-03-04 05:06")" = "set 2026-03-04 05:06" ] || bad "set didn't say so"
[ "$(cat "$T/log")" = "$(printf 'date -s 2026-03-04 05:06:00\nhwclock -w')" ] || bad "set: $(tr '\n' '|' < "$T/log")"
[ -e "$T/run/time-synced" ] && bad "set left time-synced (the clock isn't the network's now)"
for v in "2026-13-01 00:00" "2026-03-04 24:00" "2026-03-04" "now; reboot" ""; do
	: > "$T/log"
	dt set "$v" 2>/dev/null && bad "set took '$v'"
	[ -s "$T/log" ] && bad "set ran something for '$v': $(tr '\n' '|' < "$T/log")"
done
: > "$T/log"
dt sync 2>/dev/null && bad "sync said yes with no answer"
grep -q "^hwclock" "$T/log" && bad "sync wrote the chip with no answer"
touch "$T/ntp-ok"; : > "$T/log"
[ "$(dt sync)" = synced ] || bad "sync with an answer"
grep -q "^ntpd -q -n -p pool.ntp.org" "$T/log" && grep -qx "hwclock -w" "$T/log" || bad "sync: $(tr '\n' '|' < "$T/log")"
[ "$(cat "$T/run/time-synced")" = 1767225600 ] || bad "sync didn't mark time-synced"
[ "$(dt status | tr '\n' ' ')" = "auto=on synced=1 " ] || bad "status: $(dt status | tr '\n' ' ')"
echo "time_auto = off" > "$T/data/settings.conf"
[ "$(dt status | head -n 1)" = "auto=off" ] || bad "status with time_auto off: $(dt status | head -n 1)"
: > "$T/log"
CONF=$T/rocknix.conf dt set "2026-03-04 05:06" >/dev/null; CONF=$T/rocknix.conf dt sync >/dev/null
[ -s "$T/log" ] && bad "ROCKNIX's clock touched: $(tr '\n' '|' < "$T/log")"
# net (wifi's, at a connect): nothing while the time is set by hand, a sync otherwise; and wifi asks through it only
echo "time_auto = off" > "$T/data/settings.conf"; rm -f "$T/run/time-synced"; : > "$T/log"
dt net >/dev/null; [ -s "$T/log" ] && bad "net with time_auto off ran: $(tr '\n' '|' < "$T/log")"
echo "time_auto = on" > "$T/data/settings.conf"; : > "$T/log"
dt net >/dev/null; grep -q "^ntpd" "$T/log" && [ -f "$T/run/time-synced" ] || bad "net with time_auto on: $(tr '\n' '|' < "$T/log")"
W=$HERE/rootfs/usr/libexec/banana/wifi
# (three places: wifi test's retry, the script's own connect, banana-netd's online hook)
[ "$(grep -c 'banana/datetime net' "$W")" = 3 ] || bad "wifi doesn't take the clock through datetime net at every place"
grep -v '^ *#' "$W" | grep -q 'ntpd -q' && bad "wifi still runs ntpd itself"
[ $fail = 0 ] && echo "datetime: all checks passed"
exit $fail
