#!/bin/sh
# usr/libexec/banana/report on a made-up card: one archive in banana/reports with the logs, hw-probe's report (a
# stand-in), the settings without their secrets, the hardware profile; wifi.conf and accounts.conf never in it; a
# notice posted where it is; nothing left behind in /run.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/report
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL report: $*"; fail=1; }
D=$T/data; mkdir -p "$D/logs" "$T/run" "$T/lib"
echo "menu started" > "$D/logs/banana-ui.log"
printf 'theme = thor-oled\nboxart_twilight_key = s3cr3t-key\nhomesync_token=tok123\nwifi = on\n' > "$D/settings.conf"
echo 'network={ psk="wifipass" }' > "$D/wifi.conf"; echo "ra_password = rapass" > "$D/accounts.conf"
echo 'HW_NAME="AYN Thor"' > "$T/hw.conf"
printf '#!/bin/sh\necho "probe report" > "$1"\n' > "$T/lib/hw-probe"
cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/lib/"*
out=$(env BANANA_DATA="$D" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_HW_CONF="$T/hw.conf" BANANA_NOW=1767225600 sh "$X" make) || bad "make failed"
[ -f "$out" ] && case $out in "$D"/reports/report-*.tar.gz) ;; *) false ;; esac || bad "no archive in banana/reports: $out"
mkdir "$T/x"; tar -C "$T/x" -xzf "$out" 2>/dev/null || bad "the archive doesn't unpack"
R=$(ls -d "$T"/x/report-* 2>/dev/null | head -n 1)
[ "$(cat "$R/logs/banana-ui.log" 2>/dev/null)" = "menu started" ] || bad "the menu's log isn't in it"
[ "$(cat "$R/hw-probe.txt" 2>/dev/null)" = "probe report" ] || bad "hw-probe's report isn't in it"
grep -q "^theme = thor-oled" "$R/settings.conf" && grep -q "^wifi = on" "$R/settings.conf" || bad "the settings aren't in it"
grep -rq "s3cr3t-key\|tok123\|wifipass\|rapass" "$T/x" && bad "a secret went into the report: $(grep -rl 's3cr3t-key\|tok123\|wifipass\|rapass' "$T/x")"
grep -q 'AYN Thor' "$R/hw.conf" || bad "the hardware profile isn't in it"
grep -qx "title=Report saved" "$T/run/notices/"*.n 2>/dev/null || bad "no notice posted"
[ -z "$(ls "$T/run" | grep report)" ] || bad "left in /run: $(ls "$T/run")"
# a log that is a link to a file outside: left out of the report
echo "secret-outside" > "$T/outside"; ln -s "$T/outside" "$D/logs/evil.log"
out2=$(env BANANA_DATA="$D" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_HW_CONF="$T/hw.conf" BANANA_NOW=1767225700 sh "$X" make)
mkdir "$T/x2"; tar -C "$T/x2" -xzf "$out2" 2>/dev/null
grep -rq "secret-outside" "$T/x2" && bad "a linked log took a file from outside into the report"
# the processes by name, never their command lines (a token or a password can be in one)
mkdir -p "$T/proc/42"; echo "ra-standalone" > "$T/proc/42/comm"; printf 'ra-standalone\0--token\0tok-secret\0' > "$T/proc/42/cmdline"
out3=$(env BANANA_DATA="$D" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_HW_CONF="$T/hw.conf" BANANA_PROC="$T/proc" BANANA_NOW=1767225800 sh "$X" make)
mkdir "$T/x3"; tar -C "$T/x3" -xzf "$out3" 2>/dev/null
grep -rq "tok-secret" "$T/x3" && bad "a command line's token went into the report"
grep -rq "^42	ra-standalone$" "$T/x3" || bad "the processes aren't listed by name"
[ $fail = 0 ] && echo "report: all checks passed"
exit $fail
