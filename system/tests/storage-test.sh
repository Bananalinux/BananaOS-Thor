#!/bin/sh
# usr/libexec/banana/storage on a made-up card: each system's games without its box art, the box art together, saves,
# the caches; usage answers at once and counts in the background; clear-cache empties only the cache named.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/storage
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL storage: $*"; fail=1; }
C=$T/card
mkdir -p "$C/roms/nds/media/box" "$C/roms/gba" "$C/saves" "$C/banana/cache/ra-badges" "$C/browser/cache" "$T/run"
mk() { dd if=/dev/zero of="$1" bs=1024 count="$2" 2>/dev/null; }
mk "$C/roms/nds/game.nds" 2048; mk "$C/roms/nds/media/box/game.png" 512; mk "$C/roms/gba/a.gba" 256
mk "$C/saves/a.sav" 64; mk "$C/banana/cache/ra-badges/b.png" 128; mk "$C/browser/cache/x" 32; mk "$C/banana/settings.keep" 4
st() { env BANANA_CARD="$C" BANANA_RUN="$T/run" BANANA_NOW=${NOW:-1767225600} sh "$X" "$@"; }
val() { sed -n "s/^$1=//p" "$T/run/storage.usage"; }
near() { [ "${1:-0}" -ge "$2" ] && [ "${1:-0}" -le $(($2 + 16)) ]; }	# (du counts the folders' own blocks too)
# usage with nothing counted: answers at once, the count comes in the background
st usage > "$T/u1"
for i in $(seq 100); do [ -f "$T/run/storage.usage" ] && [ ! -f "$T/run/storage.pid" ] && break; sleep 0.1; done
[ -f "$T/run/storage.usage" ] || bad "usage started no count"
near "$(val roms.nds)" 2048 || bad "roms.nds: $(val roms.nds) (its box art counted with the games?)"
near "$(val roms.gba)" 256 || bad "roms.gba: $(val roms.gba)"
near "$(val art)" 512 || bad "art: $(val art)"
near "$(val saves)" 64 || bad "saves: $(val saves)"
near "$(val cache.menu)" 128 || bad "cache.menu: $(val cache.menu)"
near "$(val cache.browser)" 32 || bad "cache.browser: $(val cache.browser)"
grep -q "^big=[0-9]* nds/game.nds$" "$T/run/storage.usage" && grep -q "^big=[0-9]* gba/a.gba$" "$T/run/storage.usage" || bad "the largest games: $(grep ^big= "$T/run/storage.usage" | tr '\n' '|')"
[ "$(grep ^big= "$T/run/storage.usage" | head -n 1 | cut -d' ' -f2)" = nds/game.nds ] || bad "the largest game isn't first"
grep -q "^big=.* nds/media$" "$T/run/storage.usage" && bad "a media folder counted as a game"
[ "$(val states)" = 0 ] || bad "states with no folder: $(val states)"
[ -n "$(val free)" ] && [ -n "$(val total)" ] || bad "no free or total"
# a fresh count is shown, not started again
rm -f "$T/run/storage.pid"; touch "$T/marker"
NOW=1767225700 st usage | grep -q '^roms.nds=' || bad "usage didn't show the count"
[ -f "$T/run/storage.pid" ] && bad "a count less than 10 minutes old was started again"
# clear-cache: the menu's emptied (the folder kept), the browser's and the settings untouched
[ "$(st clear-cache menu)" = "cleared menu" ] || bad "clear-cache menu"
[ -d "$C/banana/cache" ] && [ -z "$(ls -A "$C/banana/cache")" ] || bad "the menu's cache isn't empty: $(ls -A "$C/banana/cache")"
[ -f "$C/browser/cache/x" ] && [ -f "$C/banana/settings.keep" ] || bad "clear-cache menu took more than the cache"
[ "$(val cache.menu)" = 0 ] || bad "the count still shows the cleared cache: $(val cache.menu)"
st clear-cache ../banana 2>/dev/null; [ $? = 2 ] || bad "clear-cache took a name it doesn't know"
[ -f "$C/banana/settings.keep" ] || bad "a bad name removed something"
# a cache folder that is a link (ext4 allows one): not followed, nothing behind it removed
mkdir -p "$T/precious"; echo keep > "$T/precious/f"; rm -rf "$C/browser/cache"; ln -s "$T/precious" "$C/browser/cache"
st clear-cache browser 2>/dev/null && bad "clear-cache through a link said yes"
[ -f "$T/precious/f" ] || bad "clear-cache removed what a link pointed at"
# the games on a file system of their own (ROCKNIX's sideload on the AYN Thor: /data is on the handheld's own storage,
# /data/roms the SD card mounted there - the page said 64.7 GB free of 79.7 with 65 GB of games listed, 2026-11-23):
# total= and free= are the games', the other one's as sys.total= and sys.free=. (/dev/shm here: another file system
# than the temporary folder's, when it is one)
if SH=$(mktemp -d /dev/shm/storage-test.XXXXXX 2>/dev/null) && [ "$(stat -c %d "$SH")" != "$(stat -c %d "$T")" ]; then
    C2=$T/card2; mkdir -p "$C2/banana" "$SH/nds"; ln -s "$SH" "$C2/roms"; head -c 4096 /dev/zero > "$SH/nds/a.nds"
    o=$(BANANA_CARD="$C2" BANANA_RUN="$T/run2" sh "$X" scan; cat "$T/run2/storage.usage")
    [ "$(echo "$o" | sed -n 's/^total=//p')" = "$(df -kP "$SH/" | awk 'NR == 2 { print $2 }')" ] || bad "games on their own file system: total isn't theirs: $(echo "$o" | grep -E '^(total|sys)' | tr '\n' ' ')"
    [ "$(echo "$o" | sed -n 's/^sys.total=//p')" = "$(df -kP "$C2/" | awk 'NR == 2 { print $2 }')" ] || bad "games on their own file system: no sys.total of the other: $(echo "$o" | grep -E '^(total|sys)' | tr '\n' ' ')"
    echo "$o" | grep -q '^sys.free=[0-9]' || bad "games on their own file system: no sys.free"
fi
rm -rf "$SH"
# (one file system for both, BananaOS's own card: no sys. lines)
val sys.total | grep -q . && bad "one file system: a sys.total line"
[ $fail = 0 ] && echo "storage: all checks passed"
exit $fail
