#!/bin/sh
# usr/bin/banana-ui-session's safe start, with a stand-in banana-ui (it crashes, or quits cleanly, as asked): three
# crashes as it starts make the next start a safe one (BANANA_SAFE=1 for the menu, the flight recorder on, a notice),
# a clean run sets the count back, a crash after the menu ran a while isn't counted, and Restart in safe mode's
# one-shot flag makes one safe start.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/bin/banana-ui-session
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL safe-start: $*"; fail=1; }
mkdir -p "$T/data" "$T/run" "$T/lib"
: > "$T/hw-env"; : > "$T/cmdline"
printf '#!/bin/sh\n:\n' > "$T/lib/systems-merge"
cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"
cat > "$T/ui" <<SH
#!/bin/sh
echo "safe=\${BANANA_SAFE:-0}" >> "$T/starts"
case \$(cat "$T/mode") in crash) kill -SEGV \$\$ ;; fail) exit 1 ;; *) exit 0 ;; esac
SH
chmod +x "$T/ui" "$T/lib/"*
run() { env BANANA_HW_ENV="$T/hw-env" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_UI="$T/ui" \
	BANANA_CMDLINE="$T/cmdline" BANANA_SAFE_SECONDS=${SECS:-60} sh "$X" 2>/dev/null; }
last() { tail -n 1 "$T/starts"; }
echo crash > "$T/mode"
for i in 1 2 3; do run; done
[ "$(cat "$T/data/crashes")" = 3 ] || bad "three crashes counted as $(cat "$T/data/crashes")"
[ "$(grep -c 'safe=0' "$T/starts")" = 3 ] || bad "a safe start before the third crash"
echo ok > "$T/mode"; run
[ "$(last)" = safe=1 ] || bad "the start after three crashes wasn't safe: $(last)"
grep -qx 'recorder = on' "$T/data/bananad.conf" || bad "the flight recorder wasn't switched on"
grep -qx 'title=Safe start' "$T/run/notices/"*.n 2>/dev/null || bad "no notice about the safe start"
[ "$(cat "$T/data/crashes")" = 0 ] || bad "the count after a clean run: $(cat "$T/data/crashes")"
run; [ "$(last)" = safe=0 ] || bad "safe again after a clean run"
# two crashes, then a clean run: back to 0, no safe start
echo fail > "$T/mode"; run; run; echo ok > "$T/mode"; run; echo crash > "$T/mode"; run
[ "$(cat "$T/data/crashes")" = 1 ] || bad "the count wasn't set back by a clean run: $(cat "$T/data/crashes")"
# a crash after the menu ran a while: not a start-up crash
echo 0 > "$T/data/crashes"; SECS=0 run
[ "$(cat "$T/data/crashes")" = 0 ] || bad "a crash after a while was counted"
# Restart in safe mode's flag: one safe start, then gone
echo ok > "$T/mode"; : > "$T/data/safe-next"; run
[ "$(last)" = safe=1 ] || bad "the safe-next flag didn't make a safe start"
[ -e "$T/data/safe-next" ] && bad "the flag stayed"
run; [ "$(last)" = safe=0 ] || bad "the flag made more than one safe start"
# a menu that ended during a game: the game hooks told "end" before the next menu starts
printf '#!/bin/sh\necho "game-hook $*" >> "%s/hooks"\n' "$T" > "$T/lib/game-hook"; chmod +x "$T/lib/game-hook"
echo 1234 > "$T/run/game.pid"; echo ok > "$T/mode"; run
grep -qx "game-hook end  " "$T/hooks" 2>/dev/null || bad "the hooks weren't told the game ended: $(cat "$T/hooks" 2>/dev/null)"
[ -e "$T/run/game.pid" ] && bad "game.pid stayed"
: > "$T/hooks"; run; [ -s "$T/hooks" ] && bad "the hooks told again with no game"
[ $fail = 0 ] && echo "safe-start: all checks passed"
exit $fail
