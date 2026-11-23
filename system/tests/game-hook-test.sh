#!/bin/sh
# game-hook: every executable of game.d run in name order with the menu's words, a failing or missing one changing
# nothing, anything else refused. Run from anywhere: sh system/tests/game-hook-test.sh
HERE=$(cd "$(dirname "$0")/../.." && pwd)
TOOL=$HERE/system/rootfs/usr/libexec/banana/game-hook
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
check() { if [ "$2" != "$3" ]; then echo "FAIL game-hook: $1: got '$2', wanted '$3'"; fail=1; fi; }
mkdir -p "$T/game.d"
printf '#!/bin/sh\necho "30 $*" >> "%s/log"\n' "$T" > "$T/game.d/30-b"
printf '#!/bin/sh\necho "20 $*" >> "%s/log"\nexit 3\n' "$T" > "$T/game.d/20-a"
printf '#!/bin/sh\necho "never" >> "%s/log"\n' "$T" > "$T/game.d/25-off"
chmod +x "$T/game.d/30-b" "$T/game.d/20-a"
mkdir "$T/game.d/40-dir"
BANANA_GAME_D=$T/game.d sh "$TOOL" start nds "/roms/nds/A Game (USA).nds"; check "start's status" $? 0
check "the order, the words, a failing hook, a file that isn't executable" "$(cat "$T/log")" "20 start nds /roms/nds/A Game (USA).nds
30 start nds /roms/nds/A Game (USA).nds"
: > "$T/log"
for w in end held resumed; do BANANA_GAME_D=$T/game.d sh "$TOOL" $w gba x.gba; done
check "end, held, resumed" "$(grep -c . "$T/log")" 6
BANANA_GAME_D=$T/game.d sh "$TOOL" stop gba x.gba 2>/dev/null; check "an unknown word" $? 1
BANANA_GAME_D=$T/none sh "$TOOL" start gba x.gba; check "no game.d at all" $? 0
# the image's own hooks parse, and are executable
for h in "$HERE"/system/rootfs/usr/libexec/banana/game.d/[0-9]*; do
    [ -f "$h" ] || continue
    sh -n "$h" || { echo "FAIL game-hook: $h doesn't parse"; fail=1; }
    [ -x "$h" ] || { echo "FAIL game-hook: $h isn't executable"; fail=1; }
done
[ $fail = 0 ] && echo "game-hook: all passed"
exit $fail
