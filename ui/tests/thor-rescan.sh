# The Thor's tabs home reads the card again when its games change (sourced by run.sh, or alone by tests/thor-run.sh
# rescan; $OUT, $HERE and $fail are its). Its home is a system's games (the LIBRARY view), and the card was read again
# only on the HOME view: a ROM copied in while the menu ran never appeared until the menu restarted (stress sweep,
# 2026-11-19). A ROM copied into the shown system's folder mid-run: the menu logs the change, the list grows by one,
# and the game that was picked stays picked. The PNGs and logs are $OUT/thor-rescan-*.
Trs=$OUT/thor-rescan-fx
rm -rf "$Trs"; "$HERE/tests/fixture.sh" "$Trs" >/dev/null
mkdir -p "$Trs/run" "$Trs/ds"
[ ! -f "$Trs/data/settings.conf" ] || sed -i '/^theme *=/d' "$Trs/data/settings.conf"
echo "theme = user:thor-oled" >> "$Trs/data/settings.conf"	# (the tabs home is Thor OLED's; Peel is the default since E14)
touch "$Trs/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Trs/handheld"; chmod +x "$Trs/handheld"
for g in "Bravo" "Delta" "Foxtrot"; do : > "$Trs/roms/gba/$g.gba"; done
trs_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Trs/data/wifi.conf" BANANA_RUN="$Trs/run" BANANA_DS_ROOT="$Trs/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Trs/handheld" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-rescan-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Trs/roms" --data "$Trs/data" --script "$scr" 2> "$OUT/thor-rescan-$n.log" || { echo "FAIL thor rescan: banana-ui ($n) exited $?"; fail=1; }
}
# (a second ROM copied in, sorted before the picked one, so a list that kept the index and not the game would pick the
# wrong one; cardchanged: what the main loop does when its watcher sees the change - the watcher isn't run headless)
# (the shown system's list and the game picked in it; a ROM, Alpha, copied in before it in the list - a
# list that kept the index and not the game would pick the game before; cardchanged: what the main loop does when its
# watcher sees the change, the watcher not run headless)
( sleep 2; cp "$Trs/roms/nds/Banana Kart DS.nds" "$Trs/roms/nds/Alpha.nds" ) &
trs_run copy "home nds; picked; where; shot before; sleep 4000; cardchanged; wait 800; picked; where; shot after"
wait
grep -q 'the games on the card changed' "$OUT/thor-rescan-copy.log" || { echo "FAIL thor rescan: the tabs home didn't read the card again after a copy"; fail=1; }
b=$(grep -m1 '^banana-ui: picked:' "$OUT/thor-rescan-copy.log" | sed 's/.*picked: //'); a=$(grep '^banana-ui: picked:' "$OUT/thor-rescan-copy.log" | tail -n 1 | sed 's/.*picked: //')
# (the same file picked after, one place further down: Alpha sorts before every DS game of the fixture's)
[ -n "$b" ] && [ "$a" = "$b" ] || { echo "FAIL thor rescan: the picked game not kept after the copy [$b] -> [$a]"; fail=1; }
gb_=$(grep -m1 '^banana-ui: where:' "$OUT/thor-rescan-copy.log" | sed 's/.* game //'); ga_=$(grep '^banana-ui: where:' "$OUT/thor-rescan-copy.log" | tail -n 1 | sed 's/.* game //')
[ "$ga_" = $((gb_ + 1)) ] || { echo "FAIL thor rescan: Alpha not in the list before the picked game (game $gb_ -> $ga_)"; fail=1; }
grep -c '^banana-ui: where: view 1 ' "$OUT/thor-rescan-copy.log" | grep -qx 2 || { echo "FAIL thor rescan: not in the tabs home's list throughout"; fail=1; }
