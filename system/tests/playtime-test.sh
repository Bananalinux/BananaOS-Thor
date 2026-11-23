#!/bin/sh
# game.d/50-playtime (a child's handheld): nothing when off; the time a game plays added to today's count at its end
# (a held stretch not counted); with no time left, a notice and the game (game.pid, here a sleep) ended after the grace.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/game.d/50-playtime
T=$(mktemp -d); G=; trap 'kill $G 2>/dev/null; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL playtime: $*"; fail=1; }
mkdir -p "$T/data" "$T/run" "$T/lib"
cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/lib/notify"
pt() { n=$1; shift; env BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_NOW=$n BANANA_PLAYTIME_GRACE=0 TZ=UTC sh "$X" "$@" gba /roms/a.gba; }
pt 1767225600 start; pt 1767225900 end
[ -e "$T/data/playtime" ] && bad "counted while off"
[ -e "$T/run/playtime.timer" ] && bad "a timer while off"
printf 'child = on\nchild_minutes = 30\n' > "$T/data/settings.conf"
pt 1767225600 start; [ -s "$T/run/playtime.timer" ] || bad "no timer for a game"
pt 1767226200 held; pt 1767226800 resumed; pt 1767227100 end
[ "$(cat "$T/data/playtime")" = "20260101 900" ] || bad "today's count (600 s played, 600 held, 300 more): $(cat "$T/data/playtime")"
[ -e "$T/run/playtime.timer" ] && bad "the timer outlived the game"
# 30 minutes used: the next game gets a notice and is ended
echo "20260101 1800" > "$T/data/playtime"
sleep 30 & G=$!; echo $G > "$T/run/game.pid"
pt 1767229000 start
for i in $(seq 50); do kill -0 $G 2>/dev/null || break; sleep 0.1; done
kill -0 $G 2>/dev/null && bad "the game wasn't ended with no time left"
grep -qx "title=Play time is up" "$T/run/notices/"*.n 2>/dev/null || bad "no notice that the time is up"
grep -qx "game=1" "$T/run/notices/"*.n 2>/dev/null || bad "the notice isn't marked for over a game"
pt 1767229030 end
# another day: the count starts again
pt 1767312000 start; pt 1767312060 end
grep -qx "20260102 60" "$T/data/playtime" || bad "a new day's count: $(cat "$T/data/playtime")"
[ $fail = 0 ] && echo "playtime: all checks passed"
exit $fail
