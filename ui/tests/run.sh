#!/bin/sh
# banana-ui's headless test: a test library, then the menu's three views at both panel sizes, checked for what
# must hold (the right view after each button, a game launched from the ready screen, frames rendered) and
# timed. The PNGs are left in $OUT for a look.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=${OUT:-$HERE/tests/out}
FX=$OUT/fixture
rm -rf "$OUT"; mkdir -p "$OUT"
"$HERE/tests/fixture.sh" "$FX" >/dev/null
fail=0
# the systems list: the card's systems.conf merged over the image's per system (systems-merge), and the history of old
# defaults it uses up to date with git (tools/systems-history.sh)
sh "$HERE/tests/systems-merge.sh" || fail=1
sh "$HERE/../tools/systems-history.sh" --check || fail=1
# the Pokémon companion's decoder (on data made from the documented layouts), and the made-up game and replies it
# leaves in $OUT for the game panel's run below
make -s -C "$HERE" tests/pokemon-test >/dev/null && "$HERE/tests/pokemon-test" "$OUT" 2> "$OUT/pokemon-test.log" || { echo "FAIL the Pokémon companion's decoder: $(grep FAIL "$OUT/pokemon-test.log" | head -3)"; fail=1; }
# the game companion's engine (matching, reads, values), and the made-up ROMs and replies for the game panel's run below
make -s -C "$HERE" tests/gamecomp-test >/dev/null && "$HERE/tests/gamecomp-test" "$OUT" "$HERE/tests/companions" "$HERE/../system/rootfs/usr/share/banana/companions" 2> "$OUT/gamecomp-test.log" || { echo "FAIL the game companion's engine: $(grep FAIL "$OUT/gamecomp-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/complink-test >/dev/null && TMPDIR="$OUT" "$HERE/tests/complink-test" 2> "$OUT/complink-test.log" || { echo "FAIL the companion's shared-memory link: $(grep FAIL "$OUT/complink-test.log" | head -3)"; fail=1; }
# the DS Pokémon companion's ROM reader: containers and text on data made from the documented layouts (the player's
# own ROMs: tests/nds-rom-test <roms dir> [cache dir], on a PC that has them)
make -s -C "$HERE" tests/nds-rom-test >/dev/null && "$HERE/tests/nds-rom-test" 2> "$OUT/nds-rom-test.log" || { echo "FAIL the DS companion's ROM reader: $(grep FAIL "$OUT/nds-rom-test.log" | head -3)"; fail=1; }
# the DS Pokémon companion's region maps: the marker and the cache on made-up data (with NDS_ROMS=<the player's own ROMs>
# set, every game's town map too; tests/nds-townmap-test <roms dir> <out dir> writes them with the spots outlined)
make -s -C "$HERE" tests/nds-townmap-test >/dev/null && "$HERE/tests/nds-townmap-test" 2> "$OUT/nds-townmap-test.log" || { echo "FAIL the DS companion's region maps: $(grep FAIL "$OUT/nds-townmap-test.log" | head -3)"; fail=1; }
# the DS Pokémon companion's guide: the validator on the shipped data, then the loader on a made-up file and on the data
GD="$HERE/../system/rootfs/usr/share/banana/companions/nds-pokemon"
python3 -I "$HERE/../tools/companions/nds-validate.py" -q > "$OUT/nds-validate.log" 2>&1 || { echo "FAIL the DS Pokémon guide data: $(grep -m3 error "$OUT/nds-validate.log")"; fail=1; }
make -s -C "$HERE" tests/guide-test >/dev/null && "$HERE/tests/guide-test" "$HERE/tests/nds-guide" "$GD" > "$OUT/guide-test.log" 2>&1 || { echo "FAIL the DS Pokémon guide's loader: $(grep -m3 FAIL "$OUT/guide-test.log")"; fail=1; }
# the DS Pokémon companion's pages on made-up games: every page at both sizes and in a few themes as PNGs
# ($OUT/nds-pages/, for a look), and their touches (tabs, rows, dragging, Normal/Shiny, Back to game)
make -s -C "$HERE" tests/nds-pages-test >/dev/null && "$HERE/tests/nds-pages-test" "$OUT" "$HERE/assets/rnds" "$HERE/../system/rootfs/usr/share/banana/themes" 2> "$OUT/nds-pages-test.log" || { echo "FAIL the DS companion's pages: $(grep FAIL "$OUT/nds-pages-test.log" | head -3)"; fail=1; }
# the DS Pokémon companion's RAM reader (synthetic RAM in every game's layout)
make -s -C "$HERE" tests/nds-ram-test >/dev/null && "$HERE/tests/nds-ram-test" 2> "$OUT/nds-ram-test.log" || { echo "FAIL the DS companion's RAM reader: $(grep FAIL "$OUT/nds-ram-test.log" | head -3)"; fail=1; }
# the GBA Pokémon games' ROM data for the DS companion's pages (src/gba/gen3rom.*): header checks, and on the player's own
# ROMs when GBA_ROMS names a folder of them (tests/gba-rom-test <roms dir> [png dir] on a PC that has them)
# (and each ROM's guide: every place a zone of it, every milestone's foe one of its trainers)
make -s -C "$HERE" tests/gba-rom-test >/dev/null && BANANA_GBA_GUIDE="$HERE/../system/rootfs/usr/share/banana/companions/gba-pokemon" "$HERE/tests/gba-rom-test" 2> "$OUT/gba-rom-test.log" || { echo "FAIL the GBA companion's ROM reader: $(grep FAIL "$OUT/gba-rom-test.log" | head -3)"; fail=1; }
# the pokeemerald-expansion ROM hacks (src/gba/expansion.*): the smol decoder, and the owner's four hacks when GBA_HACKS
# (default ~/gba-companion/hacks) has them
make -s -C "$HERE" tests/gba-exp-test >/dev/null && "$HERE/tests/gba-exp-test" 2> "$OUT/gba-exp-test.log" || { echo "FAIL the GBA companion's expansion hacks: $(grep FAIL "$OUT/gba-exp-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/nds-romfile-test >/dev/null && "$HERE/tests/nds-romfile-test" 2> "$OUT/nds-romfile-test.log" || { echo "FAIL the DS companion's zipped games: $(grep FAIL "$OUT/nds-romfile-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/nds-logic-test >/dev/null && "$HERE/tests/nds-logic-test" 2> "$OUT/nds-logic-test.log" || { echo "FAIL the DS companion's advice: $(grep FAIL "$OUT/nds-logic-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/raster-test >/dev/null && "$HERE/tests/raster-test" 2> "$OUT/raster-test.log" || { echo "FAIL rnds' picture fitting: $(grep FAIL "$OUT/raster-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/soft-keep-test >/dev/null && "$HERE/tests/soft-keep-test" 2> "$OUT/soft-keep-test.log" || { echo "FAIL the software backend's kept rows: $(grep FAIL "$OUT/soft-keep-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/soft-base-test >/dev/null && "$HERE/tests/soft-base-test" 2> "$OUT/soft-base-test.log" || { echo "FAIL the software backend's background copy: $(grep FAIL "$OUT/soft-base-test.log" | head -3)"; fail=1; }
# the layer over a video (the draws over a playing video composed once): within rounding of drawing them each frame,
# exact under one see-through draw, never stale when a draw over the video changes
make -s -C "$HERE" tests/soft-layer-test >/dev/null && "$HERE/tests/soft-layer-test" 2> "$OUT/soft-layer-test.log" || { echo "FAIL the software backend's layer over a video: $(grep FAIL "$OUT/soft-layer-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/gba-live-test >/dev/null && "$HERE/tests/gba-live-test" 2> "$OUT/gba-live-test.log" || { echo "FAIL the GBA companion's state: $(grep FAIL "$OUT/gba-live-test.log" | head -3)"; fail=1; }
# a compositor window's present whole on a new surface and after an expose or the wake from under an app (presentfull.h)
make -s -C "$HERE" tests/presentfull-test >/dev/null && "$HERE/tests/presentfull-test" 2> "$OUT/presentfull-test.log" || { echo "FAIL the windows' whole presents: $(grep FAIL "$OUT/presentfull-test.log" | head -3)"; fail=1; }
# the left stick as a d-pad: its deadzone and hysteresis
make -s -C "$HERE" tests/sheet-test >/dev/null && "$HERE/tests/sheet-test" > /dev/null 2> "$OUT/sheet-test.log" || { echo "FAIL the quick menu's sheet: $(head -3 "$OUT/sheet-test.log")"; fail=1; }
make -s -C "$HERE" tests/input-test >/dev/null && "$HERE/tests/input-test" 2> "$OUT/input-test.log" || { echo "FAIL the stick: $(grep FAIL "$OUT/input-test.log" | head -3)"; fail=1; }
# the canvas on panels of another size or way round (the AYN Thor's two portrait panels)
make -s -C "$HERE" tests/panelfit-test >/dev/null && "$HERE/tests/panelfit-test" 2> "$OUT/panelfit-test.log" || { echo "FAIL the panels' fit: $(grep FAIL "$OUT/panelfit-test.log" | head -3)"; fail=1; }
# the AYN Thor's two screens (1920x1080 top, 1240x1080 bottom): the 4:3 menu staged in each, the backgrounds filling
# them (no black bars), the PNGs at the screens' own sizes ($OUT/thor-*.png, for a look)
TD=$OUT/thor-data; rm -rf "$TD"; cp -r "$FX/data" "$TD"; echo "setup 2" > "$TD/setup-done"
"$HERE/banana-ui" --headless "$OUT/thor-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$FX/roms" --data "$TD" --script "home 0; wait 2400; shot home; press a; wait 2400; shot lib; press b; press start; shot settings" \
    2> "$OUT/thor.log" || { echo "FAIL thor: banana-ui exited $?"; fail=1; }
if command -v identify >/dev/null; then
    for v in home lib settings; do
        [ "$(identify -format '%wx%h' "$OUT/thor-$v-top.png" 2>/dev/null)" = 1920x1080 ] || { echo "FAIL thor: $v's top isn't 1920x1080"; fail=1; }
        [ "$(identify -format '%wx%h' "$OUT/thor-$v-bot.png" 2>/dev/null)" = 1240x1080 ] || { echo "FAIL thor: $v's bottom isn't 1240x1080"; fail=1; }
        for c in "top 4 540" "top 1915 540" "bot 620 4" "bot 620 1075"; do
            set -- $c
            [ "$(convert "$OUT/thor-$v-$1.png" -format "%[pixel:p{$2,$3}]" info: 2>/dev/null)" != "srgb(0,0,0)" ] ||
                { echo "FAIL thor: $v's $1 is black at $2,$3 (not filled)"; fail=1; }
        done
    done
fi
# the AYN Thor's default theme is Peel (BANANA_BOARD=thor and no theme chosen: settings.conf without its line): it loads
# (not Dark instead) and, unlike Thor OLED, keeps the systems home rather than the tabs home (docs/design, E14)
TP=$OUT/thor-peel-data; rm -rf "$TP"; cp -r "$FX/data" "$TP"; echo "setup 2" > "$TP/setup-done"
[ ! -f "$TP/settings.conf" ] || sed -i '/^theme *=/d' "$TP/settings.conf"
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
"$HERE/banana-ui" --headless "$OUT/thor-peel-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$FX/roms" --data "$TP" --script "home 0; wait 1200; shot home" 2> "$OUT/thor-peel.log" || { echo "FAIL thor-peel: banana-ui exited $?"; fail=1; }
grep -q 'dark instead' "$OUT/thor-peel.log" && { echo "FAIL thor-peel: the Thor's default theme fell back to Dark"; fail=1; }
grep -q 'menu: tabs home off' "$OUT/thor-peel.log" || { echo "FAIL thor-peel: the Thor's default isn't Peel (the tabs home is on, or not logged)"; fail=1; }
# a system with a card (rnds/icons/sys, tools/system-icons) is its whole tile in Peel ("the new icons should cover the
# entire box": the owner, 2026-12-01): the first tile (the DS, at 36,24, 280 px) shows the card's light edge down its
# left side and the card's dark foot where the neon tile had its colour and its short name
if command -v convert >/dev/null; then
    for c in "37,164 srgb(196,199,204)" "46,262 srgb(21,22,25)"; do
        set -- $c
        got=$(convert "$OUT/thor-peel-home-bot.png" -format "%[pixel:p{$1}]" info: 2>/dev/null)
        [ "$got" = "$2" ] || { echo "FAIL thor-peel: the DS tile isn't its card at $1 ($got, not $2)"; fail=1; }
    done
fi
# the Thor OLED theme on a Thor, chosen in Settings (theme = user:thor-oled),
# laid out on the screens' own sizes ("stage": "screen"): it loads (no theme errors, not Dark instead: its black corner),
# both screens drawn (the accent's plate under the selected system), Settings and the game panel black, and the OLED
# boot animation drawn at these shapes (no pictures for them). The PNGs are $OUT/thor-oled-*.png
TO=$OUT/thor-oled-data; rm -rf "$TO"; cp -r "$FX/data" "$TO"; echo "setup 2" > "$TO/setup-done"
[ ! -f "$TO/settings.conf" ] || sed -i '/^theme *=/d' "$TO/settings.conf"; echo "theme = user:thor-oled" >> "$TO/settings.conf"
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
"$HERE/banana-ui" --headless "$OUT/thor-oled-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$FX/roms" --data "$TO" --script "splash boot 1390 1; home 0; wait 2400; shot home; press a; wait 2400; shot lib; press b; press start; shot settings; press b; gamepanel 1 $FX/roms/nds/Peel Quest.nds; gshot panel; gdown 340 280; gshot panel-quit; section Display & sound; rowkey theme; settle; shot split" \
    2> "$OUT/thor-oled.log" || { echo "FAIL thor-oled: banana-ui exited $?"; fail=1; }
# the tabs home: on with the Thor OLED theme on a Thor; the same theme on any other board keeps the home view (the RG DS
# never gets it)
grep -q 'menu: tabs home on' "$OUT/thor-oled.log" || { echo "FAIL thor-oled: the Thor's tabs home isn't on"; fail=1; }
TR=$OUT/thor-rgds-data; rm -rf "$TR"; cp -r "$FX/data" "$TR"; echo "setup 2" > "$TR/setup-done"; echo "theme = user:thor-oled" >> "$TR/settings.conf"
BANANA_BOARD=rgds BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
"$HERE/banana-ui" --headless "$OUT/thor-rgds-" --size 640x480 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" \
    --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$TR" \
    --script "home 0; wait 1200; shot home" 2> "$OUT/thor-rgds.log" || { echo "FAIL thor-rgds: banana-ui exited $?"; fail=1; }
grep -q 'menu: tabs home off' "$OUT/thor-rgds.log" || { echo "FAIL thor-rgds: the tabs home is on (or not logged) on an RG DS board"; fail=1; }
# the systems' cards (tools/system-icons), the owner's 2026-12-01 decisions, on the Thor's screens and its systems.conf:
# (1) one table of systems' years, the cards' (map.tsv -> systems.cfg's year=, sys.year): Thor OLED's top screen with the
# tabs home off (ROCKNIX: no /etc/banana/board) prints "maker · year" from it - Master System and GameCube have one (the
# theme's own table had them as sms and gc only), Arcade none (the theme's said 1978). (2) a card drawn under 100 px is
# its small variant (sys/small: no words): Thor OLED's "last played" box (97 px) and Peel's game-list badge (40 px).
# The PNGs are $OUT/cards-*.png
CR=$OUT/cards; rm -rf "$CR"; mkdir -p "$CR/data"
for s in nes:nes mastersystem:sms arcade:zip gamecube:iso; do mkdir -p "$CR/roms/${s%%:*}"; head -c 1024 /dev/zero > "$CR/roms/${s%%:*}/Test Game.${s##*:}"; done
echo "setup 2" > "$CR/data/setup-done"
cards() {	# cards <name> <theme ("" Peel)> <board> <script>
    rm -rf "$CR/d-$1"; cp -r "$CR/data" "$CR/d-$1"; [ -z "$2" ] || echo "theme = $2" > "$CR/d-$1/settings.conf"
    BANANA_BOARD=$3 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
    "$HERE/banana-ui" --headless "$OUT/cards-$1-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../buildroot/board/thor/systems.conf" \
        --roms "$CR/roms" --data "$CR/d-$1" --script "$4" 2> "$OUT/cards-$1.log" || { echo "FAIL cards-$1: banana-ui exited $?"; fail=1; }
}
cards oled user:thor-oled rocknix "home 0; homeid mastersystem; wait 1500; shot sms; homeid gamecube; wait 1500; shot gc; homeid arcade; wait 1500; shot arcade; homeid nes; wait 1500; shot nes"
cards peel "" thor "home 0; homeid nes; wait 1500; press a; wait 1500; shot lib"
grep -q 'menu: tabs home off' "$OUT/cards-oled.log" || { echo "FAIL cards-oled: the tabs home is on (ROCKNIX's Thor has it off)"; fail=1; }
if command -v convert >/dev/null && command -v compare >/dev/null; then
    # the "maker · year" line's ink (Inter 34 px at 160,256): its width with a year, much less without one
    ink() { convert "$OUT/cards-oled-$1-top.png" -crop 880x41+160+256 +repage -threshold 30% -trim -format '%w' info: 2>/dev/null || echo 0; }
    for c in "sms 150 Sega · 1985" "gc 200 Nintendo · 2001"; do
        set -- $c; w=$(ink $1)
        [ "$w" -gt "$2" ] || { echo "FAIL cards-oled: $1's top screen has no year from the cards' table (ink $w px wide; \"$3 $4 $5\" is wider than $2)"; fail=1; }
    done
    w=$(ink arcade)
    [ "$w" -lt 130 ] || { echo "FAIL cards-oled: Arcade's top screen has a year ($w px wide): its card has none"; fail=1; }
    # a card drawn small: its crop nearer the small variant than the card, both made the drawn size (RMSE, the middle)
    small() {	# small <what> <shot> <size> <x> <y> <card's file>
        k=$(( $3 * 7 / 10 )); o=$(( ($3 - k) / 2 ))
        convert "$OUT/cards-$2.png" -crop "${k}x${k}+$(($4 + o))+$(($5 + o))" +repage "$CR/got.png"
        for v in small/$6 $6; do
            convert "$HERE/assets/rnds/icons/sys/$v.png" -resize "$3x$3" -background black -flatten -crop "${k}x${k}+$o+$o" +repage "$CR/want.png"
            { compare -metric RMSE "$CR/got.png" "$CR/want.png" null: 2>&1; echo; } | sed -n 's/.*(\(.*\))/\1/p'
        done | { read s; read c; awk -v s="$s" -v c="$c" 'BEGIN { exit !(s < c) }'; } ||
            { echo "FAIL cards: $1 isn't the small card (no words) at $3 px"; fail=1; }
    }
    small "Thor OLED's last played box" oled-nes-top 97 196 722 nes
    small "Peel's game-list badge" peel-lib-top 40 112 171 nes
fi
# a game's tile takes its box art's shape (item.artAspect from the file's header): a tall PNG cover a narrow window, a
# wide JPEG one a lower window, on the same plate (where a square window would show the cover, the plate shows).
# (home 2: the DS tab, after E6's Home and Favourites tabs)
TA=$OUT/thor-art; rm -rf "$TA"; mkdir -p "$TA/data"; cp -r "$FX/roms" "$TA/"; cp -r "$FX/data/." "$TA/data/"
echo "setup 2" > "$TA/data/setup-done"; { [ ! -f "$TA/data/settings.conf" ] || sed -i '/^theme *=/d' "$TA/data/settings.conf"; }; echo "theme = user:thor-oled" >> "$TA/data/settings.conf"
convert -size 140x200 xc:'#c82828' "$TA/roms/nds/media/box/Banana Kart DS.png" 2>/dev/null
convert -size 300x200 xc:'#2828c8' -quality 90 "$TA/roms/nds/media/box/Monkey Puzzle League.jpg" 2>/dev/null
# (and the box over a title screen: a gamelist.xml whose <thumbnail> is the title screen, in label/, and <image> the box,
# as ROCKNIX's 3DS list has them: the tall red box must be the one shown)
mkdir -p "$TA/roms/nds/media/label"; convert -size 320x192 xc:'#2828c8' "$TA/roms/nds/media/label/Banana Kart DS.png" 2>/dev/null
printf '<gameList><game><path>./Banana Kart DS.nds</path><name>Banana Kart DS</name><image>./media/box/Banana Kart DS.png</image><thumbnail>./media/label/Banana Kart DS.png</thumbnail></game></gameList>\n' > "$TA/roms/nds/gamelist.xml"
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
"$HERE/banana-ui" --headless "$OUT/thor-art-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$TA/roms" --data "$TA/data" --script "home 2; wait 2400; shot tall; press right; wait 1200; shot wide" 2> "$OUT/thor-art.log" ||
    { echo "FAIL thor-art: banana-ui exited $?"; fail=1; }
artpx() { convert "$OUT/thor-art-$1-bot.png" -format "%[fx:int(255*p{$2,$3}.r)] %[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }
set -- $(artpx tall 620 540); [ "${1:-0}" -gt 150 ] && [ "${2:-255}" -lt 90 ] || { echo "FAIL thor-art: the tall cover isn't in the tile's middle ($*)"; fail=1; }
# (a tile is its system's box's shape, the same for every game of the list, the cover fitted to it - not the cover's own
# shape, which made the tiles change size at every step, the owner's Thor 2026-11-23: the tall cover fills the tile's
# whole width, and the wide one's window below is as tall as the tall one's)
set -- $(artpx tall 530 540); [ "${1:-0}" -gt 150 ] && [ "${2:-255}" -lt 90 ] || { echo "FAIL thor-art: a tall cover doesn't fill its tile's width, the system's box's ($*)"; fail=1; }
set -- $(artpx tall 620 470); [ "${1:-0}" -gt 150 ] && [ "${2:-255}" -lt 90 ] || { echo "FAIL thor-art: the tall cover's window doesn't start where the system's box's does ($*)"; fail=1; }
# a game's start lets go of what the menu can make again (letGoForGame, the "trim" op): the boxes and texts, and the
# pictures not on the screens (those on them stay: the menu comes back as it was, not with its covers popping in) - so
# the screens drawn after it are the same pixels as before it
# (the resting game's box sways from poses a worker draws: three real seconds and a frame first, so every pose is made
# before the first picture; otherwise one finished between the two pictures and the top screen changed, about one run in six)
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
"$HERE/banana-ui" --headless "$OUT/thor-trim-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$TA/roms" --data "$TA/data" --script "home 0; wait 2400; frame; press right; wait 1200; frame; press right; wait 1200; sleep 3000; frame; shot pre; mem; trim; mem; shot post" \
    2> "$OUT/thor-trim.log" || { echo "FAIL thor-trim: banana-ui exited $?"; fail=1; }
trimmed=$(grep -o 'layout images [0-9]*.*texts [0-9]*' "$OUT/thor-trim.log" | sed -E 's/layout images ([0-9]+).*shapes ([0-9]+).*texts ([0-9]+)/\1 \2 \3/' | tr '\n' ' ')
set -- $trimmed
[ $# -eq 6 ] && [ "$4" -lt "$1" ] && [ "$4" -gt 0 ] && [ "$5" -eq 0 ] && [ "$6" -eq 0 ] ||
    { echo "FAIL thor-trim: images/shapes/texts before and after: $trimmed"; fail=1; }
# (and that memory back to the system, not kept free in the allocator's arenas: the process' own memory drops - 69 to
# 40 MB here when it's given back, 69 to 69 when it was kept)
anon=$(grep -o 'anon [0-9]* MB' "$OUT/thor-trim.log" | sed 's/[^0-9]//g' | tr '\n' ' ')
set -- $anon
[ $# -eq 2 ] && [ "$2" -le $(($1 - 10)) ] || { echo "FAIL thor-trim: the memory let go of wasn't given back (anon MB before and after: $anon)"; fail=1; }
for sc in top bot; do
    [ "$(compare -metric AE "$OUT/thor-trim-pre-$sc.png" "$OUT/thor-trim-post-$sc.png" null: 2>&1 | cut -d" " -f1)" = 0 ] ||
        { echo "FAIL thor-trim: the $sc screen changed after letting go"; fail=1; }
done
# the top screen behind the selected game (the tabs home): its screenshot, dimmed, over the whole screen (Banana Kart DS
# has one: green in media/screenshot), where a game without one has black
mkdir -p "$TA/roms/nds/media/screenshot"; convert -size 256x192 xc:'#20c040' "$TA/roms/nds/media/screenshot/Banana Kart DS.png" 2>/dev/null
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/thor-shot-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
    --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$TA/roms" --data "$TA/data" --script "home 0; wait 2400; shot sel" 2> "$OUT/thor-shot.log" || { echo "FAIL thor-shot: banana-ui exited $?"; fail=1; }
set -- $(convert "$OUT/thor-shot-sel-top.png" -format "%[fx:int(255*p{1800,540}.r)] %[fx:int(255*p{1800,540}.g)]" info: 2>/dev/null)
[ "${2:-0}" -gt 40 ] && [ "${2:-0}" -gt $(( ${1:-0} + 20 )) ] || { echo "FAIL thor-shot: the screenshot isn't behind the selected game ($*)"; fail=1; }
# (EmulationStation's scraper's own names, before its gamelist.xml is written: images/X-image.png the screenshot,
# images/X-marquee.png the game's logo, never taken for the box)
TE=$OUT/thor-es; rm -rf "$TE"; mkdir -p "$TE/data"; cp -r "$FX/roms" "$TE/"; cp -r "$FX/data/." "$TE/data/"
echo "setup 2" > "$TE/data/setup-done"; { [ ! -f "$TE/data/settings.conf" ] || sed -i '/^theme *=/d' "$TE/data/settings.conf"; }; echo "theme = user:thor-oled" >> "$TE/data/settings.conf"
rm -f "$TE/roms/nds/media/box/Banana Kart DS.png"; mkdir -p "$TE/roms/nds/images"
convert -size 256x192 xc:'#20c040' "$TE/roms/nds/images/Banana Kart DS-image.png" 2>/dev/null
convert -size 400x150 xc:'#c82828' "$TE/roms/nds/images/Banana Kart DS-marquee.png" 2>/dev/null
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/thor-es-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$TE/roms" --data "$TE/data" --script "home 0; wait 2400; shot sel" 2> "$OUT/thor-es.log" ||
    { echo "FAIL thor-es: banana-ui exited $?"; fail=1; }
set -- $(convert "$OUT/thor-es-sel-top.png" -format "%[fx:int(255*p{1800,540}.r)] %[fx:int(255*p{1800,540}.g)]" info: 2>/dev/null)
[ "${2:-0}" -gt 40 ] && [ "${2:-0}" -gt $(( ${1:-0} + 20 )) ] || { echo "FAIL thor-es: EmulationStation's -image screenshot isn't behind the game ($*)"; fail=1; }
set -- $(convert "$OUT/thor-es-sel-bot.png" -format "%[fx:int(255*p{620,480}.r)] %[fx:int(255*p{620,480}.g)]" info: 2>/dev/null)
[ "${1:-0}" -gt 150 ] && [ "${2:-0}" -lt 80 ] && { echo "FAIL thor-es: the -marquee logo was taken for the box ($*)"; fail=1; }
# the selected game's box in 3D (Thor OLED's box3d element, box3d.cpp): a DS game's blue cover (a DS case's front is
# wider than tall) on a DS case, its black plastic frame round it (a few per cent of the case's area dark grey); a
# system with no case known (Commodore 64): the flat cover, no frame; a ready-made render (images/X-box3d.png, transparent round it) drawn as it is
TB=$OUT/thor-box; rm -rf "$TB"; mkdir -p "$TB/data" "$TB/roms/nds/media/box" "$TB/roms/c64/media/box" "$TB/roms/nds/images"
cp -r "$FX/data/." "$TB/data/"; echo "setup 2" > "$TB/data/setup-done"; { [ ! -f "$TB/data/settings.conf" ] || sed -i '/^theme *=/d' "$TB/data/settings.conf"; }; echo "theme = user:thor-oled" >> "$TB/data/settings.conf"
head -c 4096 /dev/zero > "$TB/roms/nds/A Blue Case.nds"; head -c 4096 /dev/zero > "$TB/roms/nds/B Ready Box.nds"; head -c 1024 /dev/zero > "$TB/roms/c64/Flat Disk.d64"
convert -size 566x500 xc:'#2828c8' "$TB/roms/nds/media/box/A Blue Case.png" 2>/dev/null
convert -size 500x566 xc:'#2828c8' "$TB/roms/c64/media/box/Flat Disk.png" 2>/dev/null
convert -size 400x400 xc:none -fill '#20c040' -draw 'rectangle 100,60 300,340' "$TB/roms/nds/images/B Ready Box-box3d.png" 2>/dev/null
# (each shot twice, 400 ms apart: a box3d element holds the last game's box and fades the new one in)
BANANA_BOARD=thor BANANA_THEMES="${THOR_BOX_THEMES:-$HERE/../system/rootfs/usr/share/banana/themes}" "$HERE/banana-ui" --headless "$OUT/thor-box-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$TB/roms" --data "$TB/data" \
    --script "home nds; wait 2400; shot case; press right; wait 1200; shot pre; wait 400; shot ready; press r; wait 1200; shot pre2; wait 400; shot flat" 2> "$OUT/thor-box.log" ||
    { echo "FAIL thor-box: banana-ui exited $?"; fail=1; }
boxgrey() { convert "$OUT/thor-box-$1-top.png" -crop 600x616+160+176 +repage -fx "(r>0.45 && abs(r-b)<0.1) ? 1 : 0" -format '%[fx:int(1000*mean)]' info: 2>/dev/null; }
boxblue() { convert "$OUT/thor-box-$1-top.png" -crop 600x616+160+176 +repage -fx "(b>0.4 && b>r+0.25) ? 1 : 0" -format '%[fx:int(1000*mean)]' info: 2>/dev/null; }
boxframe() { convert "$OUT/thor-box-$1-top.png" -crop 600x616+160+176 +repage -fx "(max(r,max(g,b))<0.2 && abs(r-b)<0.05 && abs(r-g)<0.05) ? 1 : 0" -format '%[fx:int(1000*mean)]' info: 2>/dev/null; }
g=$(boxframe case); [ "${g:-0}" -ge 15 ] && [ "${g:-0}" -le 120 ] && [ "$(boxblue case)" -ge 500 ] ||
    { echo "FAIL thor-box: the DS game's cover isn't on a 3D DS case (frame $g/1000, blue $(boxblue case)/1000)"; fail=1; }
[ "$(boxgrey flat)" -le 2 ] && [ "$(boxframe flat)" -le 2 ] && [ "$(boxblue flat)" -ge 600 ] || { echo "FAIL thor-box: a Commodore 64 cover isn't the flat one ($(boxgrey flat) $(boxframe flat) $(boxblue flat))"; fail=1; }
set -- $(convert "$OUT/thor-box-ready-top.png" -format "%[fx:int(255*p{460,620}.r)] %[fx:int(255*p{460,620}.g)]" info: 2>/dev/null)
[ "${2:-0}" -gt 150 ] && [ "${1:-255}" -lt 80 ] || { echo "FAIL thor-box: the ready-made images/X-box3d.png isn't drawn ($*)"; fail=1; }
# the box's sway (Thor OLED's box3d "sway" / "bob"): resting on the DS game its 6 poses are made (4 degrees each way, 1.4
# apart) and the box moves (two moments a second and a half apart differ in its area, a little: it is still the blue
# case); a ready-made render doesn't sway, and the last game's poses are let go of when the selection leaves it
# (Thor OLED's own box no longer sways - a turned box is another width, the owner's GBA list seemed to change size,
# 2026-11-23 -: the sway is checked on a copy of the theme with it on, 4 degrees over 7 s, so a theme can still have it)
SWT=$OUT/sway-themes; rm -rf "$SWT"; cp -r "${THOR_BOX_THEMES:-$HERE/../system/rootfs/usr/share/banana/themes}" "$SWT"
sed -i 's/"sway": 0, "bob"/"sway": 4, "swayPeriod": 7000, "bob"/' "$SWT/thor-oled.json"
grep -q '"sway": 4' "$SWT/thor-oled.json" || echo "FAIL thor-sway: the theme copy has no sway to check (Thor OLED's box3d line changed?)"
S=""; for i in $(seq 15); do S="$S wait 100; frame;"; done
BANANA_BOARD=thor BANANA_THEMES="$SWT" "$HERE/banana-ui" --headless "$OUT/thor-sway-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$TB/roms" --data "$TB/data" \
    --script "home nds; wait 2400; frame; $S mem; shot s1; $S shot s2; press right; wait 1200; frame; wait 1200; frame; $S mem" 2> "$OUT/thor-sway.log" ||
    { echo "FAIL thor-sway: banana-ui exited $?"; fail=1; }
poses=$(grep -o 'sway poses [0-9]*' "$OUT/thor-sway.log" | awk '{print $3}' | tr '\n' ' ')
set -- $poses; [ "${1:-}" = 6 ] && [ "${2:-}" = 0 ] || { echo "FAIL thor-sway: sway poses resting on the case, then on the ready-made render: $poses (want 6, 0)"; fail=1; }
moved=$(compare -metric AE -fuzz 6% "$OUT/thor-sway-s1-top.png[600x616+160+176]" "$OUT/thor-sway-s2-top.png[600x616+160+176]" null: 2>&1 | sed 's/ .*//')
swblue() { convert "$OUT/thor-sway-$1-top.png" -crop 600x616+160+176 +repage -fx "(b>0.4 && b>r+0.25) ? 1 : 0" -format '%[fx:int(1000*mean)]' info: 2>/dev/null; }
[ "${moved%.*}" -gt 2000 ] 2>/dev/null && [ "$(swblue s2)" -ge 450 ] && [ "$(swblue s1)" -ge 450 ] ||
    { echo "FAIL thor-sway: the box doesn't sway, or isn't the case any more ($moved px moved, blue $(swblue s1) $(swblue s2)/1000)"; fail=1; }
set -- $(artpx wide 620 470); [ "${2:-0}" -gt 150 ] || { echo "FAIL thor-art: a wide cover's window is lower than the tall cover's: one list, two tile sizes ($*)"; fail=1; }
set -- $(artpx wide 620 440); [ "${2:-255}" -lt 120 ] || { echo "FAIL thor-art: the window reaches above the system's box's shape ($*)"; fail=1; }
set -- $(artpx wide 620 560); [ "${2:-0}" -gt 150 ] || { echo "FAIL thor-art: the wide JPEG cover isn't in its window ($*)"; fail=1; }
# the screensaver (the Thor's OLED panels): Thor OLED has saver screens, the logos fall (two moments differ), and the
# RG DS's own theme has none (the main loop then never starts it)
# (compare prints a count of a million or more as "2.0736e+06": awk reads it whole, where cutting at the dot left "2")
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/thor-saver-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$TA/roms" --data "$TA/data" \
    --script "home 0; wait 300; saver on; wait 16; shot a; wait 1500; shot b; saver off; wait 16; shot c" 2> "$OUT/thor-saver.log" || { echo "FAIL thor-saver: banana-ui exited $?"; fail=1; }
grep -q 'saver on: shown' "$OUT/thor-saver.log" || { echo "FAIL thor-saver: Thor OLED's saver screens weren't shown"; fail=1; }
for sc in top bot; do
    [ "$(compare -metric AE "$OUT/thor-saver-a-$sc.png" "$OUT/thor-saver-b-$sc.png" null: 2>&1 | awk '{printf "%d", $1}')" -gt 5000 ] 2>/dev/null ||
        { echo "FAIL thor-saver: the $sc screen's logos don't move"; fail=1; }
    awk "BEGIN { exit !($(convert "$OUT/thor-saver-a-$sc.png" -fill white +opaque black -format '%[fx:mean]' info: 2>/dev/null || echo 0) > 0.01) }" ||
        { echo "FAIL thor-saver: the $sc screen has no logos"; fail=1; }
done
[ "$(compare -metric AE "$OUT/thor-saver-c-top.png" "$OUT/thor-saver-a-top.png" null: 2>&1 | awk '{printf "%d", $1}')" -gt 5000 ] 2>/dev/null ||
    { echo "FAIL thor-saver: the menu didn't come back after it"; fail=1; }
"$HERE/banana-ui" --headless "$OUT/rgds-saver-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$FX/roms" --data "$FX/data" --script "home 0; saver on" 2> "$OUT/rgds-saver.log"
grep -q 'saver on: no saver screens' "$OUT/rgds-saver.log" || { echo "FAIL rgds-saver: the RG DS theme took a screensaver"; fail=1; }
# E10, the idle dim (Peel, the Thor's default): untouched, a frame at behavior.idleMs (20 s) and the 2 s fade's, none
# between; a shot at 20.1 s idle is dimmed, any button restores the same frame; Settings dims too; the saver at 10 fps
idle10() { BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/idle-$1-" \
    --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$FX/roms" --data "$TP" --script "$2" 2> "$OUT/idle-$1.log" || { echo "FAIL idle $1: banana-ui exited $?"; fail=1; }; }
idle10 bench "home 0; wait 1200; press right; wait 1000; idlebench 30000"
grep -qE ': (17-17 ms \(1\), )?1900[0-9]?-2100[0-9]? ms \(6[01]\)$' "$OUT/idle-bench.log" ||
    { echo "FAIL idle: frames between the dim's ($(grep idlebench "$OUT/idle-bench.log"))"; fail=1; }
idle10 shots "home 0; wait 1200; press right; wait 1000; shot active; wait 19100; shot dim; press b; shot back; press start; shot setactive; wait 22100; shot set; press down; shot setback; press b; wait 1000; saver on; frame; wakein"
lum() { convert "$OUT/idle-$1-top.png" -format '%[fx:int(mean*100000)]' info: 2>/dev/null || echo 0; }
[ "$(lum shots-dim)" -lt "$(lum shots-active)" ] || { echo "FAIL idle: the top isn't dimmed at 20.1 s idle"; fail=1; }
[ "$(compare -metric AE "$OUT/idle-shots-active-top.png" "$OUT/idle-shots-back-top.png" null: 2>&1 | awk '{printf "%d", $1}')" = 0 ] ||
    { echo "FAIL idle: a button didn't restore the screen in its frame"; fail=1; }
[ "$(lum shots-set)" -lt $(( $(lum shots-setactive) * 6 / 10 )) ] && [ "$(lum shots-setback)" -gt "$(lum shots-set)" ] || { echo "FAIL idle: Settings isn't dimmed after 22 s, or a press doesn't restore it"; fail=1; }
grep -q 'wakein 100' "$OUT/idle-shots.log" || { echo "FAIL idle: the saver doesn't draw at 10 fps ($(grep wakein "$OUT/idle-shots.log"))"; fail=1; }
# RetroAchievements while browsing: the game identification (rcheevos' hashes, the names), on files made here
RT=$OUT/ra-test; mkdir -p "$RT"
${CXX:-g++} -O1 -I"$HERE/src" -o "$RT/ra_test" "$HERE/tests/ra_test.cpp" "$HERE/src/ra_browse.cpp" "$HERE/src/json.cpp" -ldl -lpthread 2> "$RT/build.log" &&
    "$RT/ra_test" "$RT" > "$RT/out.log" 2>&1 && grep -q 'ra-test: all passed' "$RT/out.log" ||
    { echo "FAIL ra-test: $(tail -2 "$RT/build.log" "$RT/out.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
# ...and on the top screen (Thor OLED), from the server's answers as the menu keeps them (made here: an account, the
# DS's list of hashes with this game's, its progress, 14 badges; nothing asked over the network): 5 of 14, the earned
# badges first (newest first: "4" orange), then the locked (grey)
RU=$OUT/ra-ui; rm -rf "$RU"; mkdir -p "$RU/data/ra/badges"; cp -r "$FX/roms" "$RU/"; cp -r "$FX/data/." "$RU/data/"
echo "setup 2" > "$RU/data/setup-done"; { [ ! -f "$RU/data/settings.conf" ] || sed -i '/^theme *=/d' "$RU/data/settings.conf"; }; echo "theme = user:thor-oled" >> "$RU/data/settings.conf"; printf 'ra_user=tester\nra_webkey=fake\n' > "$RU/data/accounts.conf"
if [ -x "$RT/ra_test" ] && HS=$("$RT/ra_test" hash "$RU/roms/nds/Banana Kart DS.nds" nds) && [ -n "$HS" ]; then
    python3 - "$RU" "$HS" <<'PY'
import json, sys, subprocess
ru, hs = sys.argv[1], sys.argv[2]
json.dump([{"ID": 777, "Title": "Banana Kart DS", "Hashes": [hs]}], open(ru + "/data/ra/list-18.json", "w"))
cols = ["#c85a3c", "#5a8cf0", "#f27fb2", "#4cc38a", "#f0b429"]
ach = {}
for i in range(14):
    name = "9%04d" % i
    a = {"BadgeName": name, "Title": "Lap %d" % i, "DisplayOrder": i, "Points": 5 + i,
         "Description": "Finish lap %d of the Peel Cup without touching a wall, in first place, before the banana timer runs out." % i}
    if i < 5: a["DateEarned"] = "2026-11-%02d 10:00:00" % (i + 1)
    if i == 4: a["DateEarnedHardcore"] = a["DateEarned"]
    ach[str(1000 + i)] = a
    subprocess.run(["convert", "-size", "64x64", "xc:" + cols[(4 - i) % 5] if i < 5 else "xc:#3c3c3c", ru + "/data/ra/badges/%s.png" % name], stderr=subprocess.DEVNULL)
    subprocess.run(["convert", "-size", "64x64", "xc:#3c3c3c", ru + "/data/ra/badges/%s_lock.png" % name], stderr=subprocess.DEVNULL)
json.dump({"ID": 777, "Title": "Banana Kart DS", "Achievements": ach}, open(ru + "/data/ra/game-777.json", "w"))
PY
    BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/ra-ui-" --size 1440x1080 \
        --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$RU/roms" --data "$RU/data" \
        --script "home 0; wait 300; shot a; sleep 500; wait 2000; shot b" 2> "$OUT/ra-ui.log" || { echo "FAIL ra-ui: banana-ui exited $?"; fail=1; }
    px() { convert "$OUT/ra-ui-b-top.png" -format "%[fx:int(255*p{$1,$2}.r)] %[fx:int(255*p{$1,$2}.g)] %[fx:int(255*p{$1,$2}.b)]" info: 2>/dev/null; }
    set -- $(px 856 850); [ "${1:-0}" -gt 150 ] && [ "${3:-255}" -lt 100 ] || { echo "FAIL ra-ui: the newest earned badge isn't first ($*)"; fail=1; }
    set -- $(px 1608 850); [ "${1:-0}" -lt 90 ] && [ "${1:-0}" -gt 10 ] || { echo "FAIL ra-ui: a locked badge isn't grey after the earned ones ($*)"; fail=1; }
    # (the badges pop in 1 s after the selection rests, left to right: none yet at 0.3 s)
    pxa() { convert "$OUT/ra-ui-a-top.png" -format "%[fx:int(255*p{$1,$2}.r)] %[fx:int(255*p{$1,$2}.g)] %[fx:int(255*p{$1,$2}.b)]" info: 2>/dev/null; }
    set -- $(pxa 856 850); [ "${1:-255}" -lt 100 ] || { echo "FAIL ra-ui: the badges are up at once, not 2 s in ($*)"; fail=1; }
    # the whole list (the Achievements page, from the same answers): X on the game, its first row Achievements, A opens
    # it: 5 of 14, the unlocked newest first, then the locked in the set's order, as many rows a page as fit down to the
    # button hints on the Thor's bottom screen (7: the owner, 2026-11-19 - it showed five over a third of it empty);
    # DOWN, L / R a page (the last page ends on the last row), a tap on a row picks it, the seventh's too (under where
    # a touch is kept above the hints); B back to the game page, B again closed; and from the home screen, a tap on the
    # trophy button under the shelf opens it straight away (shots: $OUT/ra-page-*.png)
    ra_run() {
        n=$1; scr=$2; shift 2
        env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_MEDIA=http://127.0.0.1:9 "$@" "$HERE/banana-ui" --headless "$OUT/ra-$n-" --size 1440x1080 \
            --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
            --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$RD/roms" --data "$RD/data" --script "$scr" 2> "$OUT/ra-$n.log" ||
            { echo "FAIL ra-$n: banana-ui exited $?"; fail=1; }
    }
    ra_check() { grep -qF -- "$2" "$OUT/ra-$1.log" || { echo "FAIL ra-$1: no '$2' ($(grep -E 'achstate|achievements' "$OUT/ra-$1.log" | tr '\n' ' ' | cut -c1-400))"; fail=1; }; }
    RD=$RU; touch "$RD"/data/ra/*.json	# (the answers kept just now: no asking again)
    ra_run page "home 0; wait 300; sleep 500; wait 2000; press x; shot game; press a; achstate 3000; shot list; press down; press r; achstate; shot locked; \
        press r; achstate; press r; achstate; press l; achstate; shot back; touch 1 320 190; achstate; shot tap; touch 1 320 400; achstate; \
        press b; achstate; press b; achstate; \
        shot home2; touch 1 322 478; achstate 3000; shot touch"
    ra_check page "achstate: ok 14 5 0 0 rows=Lap 4*|Lap 3*|Lap 2*|Lap 1*|Lap 0*|Lap 5|Lap 6"
    ra_check page "achstate: ok 14 5 8 7 rows=Lap 7|Lap 8|Lap 9|Lap 10|Lap 11|Lap 12|Lap 13"
    ra_check page "achstate: ok 14 5 13 7 rows="
    ra_check page "achstate: ok 14 5 6 0 rows=Lap 4*|Lap 3*|Lap 2*|Lap 1*|Lap 0*|Lap 5|Lap 6"
    ra_check page "achstate: ok 14 5 2 0 rows="
    [ "$(grep -c 'achstate: ok 14 5 6 0 ' "$OUT/ra-page.log")" = 2 ] || { echo "FAIL ra-page: a tap on the seventh row didn't pick it"; fail=1; }
    [ "$(grep -c 'achstate: closed' "$OUT/ra-page.log")" = 2 ] || { echo "FAIL ra-page: B didn't go back to the game page, then out"; fail=1; }
    ra_check page "achievements 0: ok 14 5 0 0"
    pxp() { convert "$OUT/ra-$1.png" -format "%[fx:int(255*p{$2,$3}.r)] %[fx:int(255*p{$2,$3}.g)] %[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }
    # (the newest one's badge, orange, on the first row and in full on the top screen; a locked row's grey _lock badge)
    set -- $(pxp page-list-bot 122 188); [ "${1:-0}" -gt 150 ] && [ "${3:-255}" -lt 100 ] || { echo "FAIL ra-page: the first row isn't the newest unlocked ($*)"; fail=1; }
    set -- $(pxp page-list-top 232 527); [ "${1:-0}" -gt 150 ] && [ "${3:-255}" -lt 100 ] || { echo "FAIL ra-page: the picked one's badge isn't on the top screen ($*)"; fail=1; }
    set -- $(pxp page-locked-bot 122 306); [ "${1:-0}" -gt 20 ] && [ "${1:-0}" -lt 90 ] && [ "${1:-0}" = "${3:-x}" ] || { echo "FAIL ra-page: a locked row's badge isn't grey ($*)"; fail=1; }
    # the list down to the button hints: under its last row (x 620, the rows' middle) no room for another (a row and
    # its gap: 118 px of the 1080) before the hints' top (x 150, the Back chip), and a gap between them
    python3 - "$OUT/ra-page-list-bot.png" <<'PY' || { echo "FAIL ra-page: the list doesn't reach down to the button hints"; fail=1; }
import subprocess, sys
w, h = 1240, 1080
raw = subprocess.run(["convert", sys.argv[1], "-depth", "8", "rgb:-"], capture_output=True).stdout
assert len(raw) == w * h * 3, len(raw)
lit = lambda x, y: max(raw[(y * w + x) * 3:(y * w + x) * 3 + 3]) > 8
bottom = next(y for y in range(h - 1, 0, -1) if lit(150, y))
chips = next(y for y in range(bottom, 0, -1) if not lit(150, y)) + 1
last = max(y for y in range(140, chips) if lit(620, y))
print("list ends", last, "hints at", chips, file=sys.stderr)
assert 8 <= chips - last < 118, (last, chips)
PY
    # a game RetroAchievements doesn't know (no hash or name in the console's list): the page says so
    RN=$OUT/ra-noset; rm -rf "$RN"; cp -r "$RU" "$RN"; rm -f "$RN"/data/ra/game-*.json "$RN"/data/ra/hashes.tsv
    echo '[{"ID": 778, "Title": "Another Game", "Hashes": ["00000000000000000000000000000000"]}]' > "$RN/data/ra/list-18.json"
    RD=$RN; ra_run noset "home 0; wait 300; press x; press a; achstate 3000; shot none"
    ra_check noset "achstate: noset 0 0 0 0"
    # the badges load as their rows show, never the whole list's: 30 achievements, none of their badges on the card, a
    # stand-in for the badge server (BANANA_RA_MEDIA; a cyan picture for every one). The top screen's 12 come with the
    # game's answer; on the page's third page (the Thor's 7 rows a page: rows 14-20) 14 to 20 are fetched and drawn,
    # 21-29 never asked for (the pages drawn before a key, as on the handheld: the rows a page as the screen has them)
    RL=$OUT/ra-lazy; rm -rf "$RL"; cp -r "$RU" "$RL"; rm -f "$RL"/data/ra/badges/*
    python3 - "$RL" <<'PY'
import json, sys
ach = {}
for i in range(30):
    a = {"BadgeName": "8%04d" % i, "Title": "Peel %d" % i, "DisplayOrder": i, "Points": 5, "Description": "Peel number %d." % i}
    if i < 3: a["DateEarned"] = "2026-11-%02d 10:00:00" % (i + 1)
    ach[str(2000 + i)] = a
json.dump({"ID": 777, "Title": "Banana Kart DS", "Achievements": ach}, open(sys.argv[1] + "/data/ra/game-777.json", "w"))
PY
    convert -size 64x64 xc:'#00c8c8' "$RL/badge.png" 2>/dev/null
    python3 -I -c '
import http.server, sys
png = open(sys.argv[1], "rb").read()
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        open(sys.argv[2], "a").write(self.path + "\n")
        self.send_response(200 if self.path.startswith("/Badge/") else 404); self.end_headers()
        if self.path.startswith("/Badge/"): self.wfile.write(png)
    def log_message(self, *a): pass
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
open(sys.argv[3], "w").write(str(s.server_address[1]))
s.serve_forever()' "$RL/badge.png" "$RL/asked.log" "$RL/port" & RLPID=$!
    for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$RL/port" ] && break; sleep 0.2; done
    # (page 3 drawn once as it opens - page3a - so its badges are asked for then: a headless sleep doesn't draw, and the
    # badges were only asked for after it, at the picture, the last one racing it)
    RD=$RL; ra_run lazy "home 0; wait 300; sleep 500; wait 2000; sleep 1500; press x; shot game; press a; achstate 3000; shot page1; press r; shot page2; press r; achstate; shot page3a; sleep 1500; achstate; shot page3" \
        BANANA_RA_MEDIA="http://127.0.0.1:$(cat "$RL/port" 2>/dev/null)"
    kill $RLPID 2>/dev/null; wait $RLPID 2>/dev/null || true	# (killed: 143, not a failure under set -e)
    ra_check lazy "achstate: ok 30 3 14 14 rows=Peel 14|Peel 15|Peel 16|Peel 17|Peel 18|Peel 19|Peel 20"
    for i in 14 17 20; do [ -s "$RL/data/ra/badges/8$(printf %04d $i)_lock.png" ] || { echo "FAIL ra-lazy: row $i's badge wasn't fetched as it showed"; fail=1; }; done
    for i in 21 22 25 29; do [ -e "$RL/data/ra/badges/8$(printf %04d $i)_lock.png" ] && { echo "FAIL ra-lazy: badge $i was fetched without its row showing"; fail=1; }; done
    grep -qv '^/Badge/8[0-9]*\(_lock\)\?\.png$' "$RL/asked.log" && { echo "FAIL ra-lazy: asked the stand-in for $(grep -v '^/Badge/' "$RL/asked.log" | head -2)"; fail=1; }
    set -- $(pxp lazy-page3-bot 122 306); [ "${1:-255}" -lt 60 ] && [ "${2:-0}" -gt 150 ] || { echo "FAIL ra-lazy: a fetched badge isn't drawn on its row ($*)"; fail=1; }
else echo "FAIL ra-ui: no hash for the fixture's DS game"; fail=1; fi
grep -qx 'theme = user:thor-oled' "$TO/settings.conf" || { echo "FAIL thor-oled: the Thor's settings.conf has $(grep '^theme' "$TO/settings.conf")"; fail=1; }
grep -v 'rowkey theme: selected' "$OUT/thor-oled.log" | grep -q 'theme' && { echo "FAIL thor-oled: $(grep -v 'rowkey theme: selected' "$OUT/thor-oled.log" | grep -m2 theme)"; fail=1; }
grep -q 'splash boot at 1390 ms' "$OUT/thor-oled.log" || { echo "FAIL thor-oled: no boot animation at the Thor's shapes ($(grep -m1 splash "$OUT/thor-oled.log"))"; fail=1; }
if command -v identify >/dev/null; then
    for v in home lib settings panel boot; do
        [ "$(identify -format '%wx%h' "$OUT/thor-oled-$v-top.png" 2>/dev/null)" = 1920x1080 ] || { echo "FAIL thor-oled: $v's top isn't 1920x1080"; fail=1; }
        [ "$(identify -format '%wx%h' "$OUT/thor-oled-$v-bot.png" 2>/dev/null)" = 1240x1080 ] || { echo "FAIL thor-oled: $v's bottom isn't 1240x1080"; fail=1; }
    done
    # (the Thor's home is its tabs home, a system's games: its top screen's backdrop fades out to the right, as the
    # library's, so its black corner is the right one)
    for c in "home-top 1915 1075" "home-bot 4 4" "lib-top 1915 1075" "settings-bot 4 540" "panel-bot 4 540" "boot-top 4 4"; do
        set -- $c
        [ "$(convert "$OUT/thor-oled-$1.png" -format "%[pixel:p{$2,$3}]" info: 2>/dev/null)" = "srgb(0,0,0)" ] ||
            { echo "FAIL thor-oled: $1 isn't true black at $2,$3"; fail=1; }
    done
    for v in home-top home-bot lib-top lib-bot; do
        awk "BEGIN { exit !($(convert "$OUT/thor-oled-$v.png" -fill white +opaque black -format '%[fx:mean]' info: 2>/dev/null || echo 0) > 0.01) }" ||
            { echo "FAIL thor-oled: $v is (nearly) all black: not drawn"; fail=1; }
    done
    # the boot is the bunch (144 px, in the middle), BananaOS under it and the accent's line, on black
    [ "$(convert "$OUT/thor-oled-boot-top.png" -crop 144x144+888+382 -format '%[fx:maxima>0.5]' info: 2>/dev/null)" = 1 ] || { echo "FAIL thor-oled: no bunch in the boot"; fail=1; }
    [ "$(convert "$OUT/thor-oled-boot-top.png" -crop 400x60+760+580 -format '%[fx:maxima>0.5]' info: 2>/dev/null)" = 1 ] || { echo "FAIL thor-oled: no BananaOS in the boot"; fail=1; }
    convert "$OUT/thor-oled-home-bot.png" -format '%[fx:int(255*p{520,690}.r)] %[fx:int(255*p{520,690}.g)] %[fx:int(255*p{520,690}.b)]' info: 2>/dev/null |
        awk '{ exit !($1 > 150 && $2 > 100 && $3 < 80) }' || { echo "FAIL thor-oled: no accent plate under the selected system"; fail=1; }
    # the game panel is the design's grid (six tiles of 320 px in two rows, black between them), Quit under a finger the
    # danger's red; the Theme row's page has the small preview (its plate in the accent) right of the help
    rgb() { convert "$OUT/thor-oled-$1.png" -format "%[fx:int(255*p{$2,$3}.r)] %[fx:int(255*p{$2,$3}.g)] %[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }
    for at in "240 300" "620 300" "1000 300" "240 640" "620 640" "1000 640"; do
        rgb panel-bot $at | awk '{ exit !($1 + $2 + $3 > 30) }' || { echo "FAIL thor-oled: no game panel tile at $at"; fail=1; }
    done
    rgb panel-bot 620 460 | awk '{ exit !($1 + $2 + $3 == 0) }' || { echo "FAIL thor-oled: the game panel's rows of tiles aren't apart"; fail=1; }
    rgb panel-quit-bot 1000 560 | awk '{ exit !($1 > 150 && $2 < 110 && $3 < 110) }' || { echo "FAIL thor-oled: Quit pressed isn't the danger's red ($(rgb panel-quit-bot 1000 560))"; fail=1; }
    rgb split-top 1410 322 | awk '{ exit !($1 > 150 && $2 > 100 && $3 < 130) }' || { echo "FAIL thor-oled: no preview with its plate on the Theme row's page ($(rgb split-top 1410 322))"; fail=1; }
fi
# Thor OLED's three variants (thor-white, thor-purple, thor-rainbow: "extends": "thor-oled"): each loads without a
# theme error under its own name, in its own accent ("accent = theme"), with its plate under the selected system (the
# white shell, Board's mint, the alabaster); the Theme row sets a theme's own accent when it is chosen and yellow again
# for a theme without one; a theme extending one that isn't there says so
thorVariant() {	# <stem> <name> <awk test on the plate's r g b>
    TV=$OUT/$1-data; rm -rf "$TV"; cp -r "$FX/data" "$TV"; echo "setup 2" > "$TV/setup-done"
    [ ! -f "$TV/settings.conf" ] || sed -i '/^theme *=/d; /^accent *=/d' "$TV/settings.conf"
    printf 'theme = user:%s\naccent = theme\n' "$1" >> "$TV/settings.conf"
    BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
    "$HERE/banana-ui" --headless "$OUT/$1-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$TV" --script "home 0; wait 2400; shot home; press start; shot settings" \
        2> "$OUT/$1.log" || { echo "FAIL $1: banana-ui exited $?"; fail=1; }
    grep -q 'theme' "$OUT/$1.log" && { echo "FAIL $1: $(grep -m2 theme "$OUT/$1.log")"; fail=1; }
    grep -q "\"name\": \"$2\"" "$HERE/../system/rootfs/usr/share/banana/themes/$1.json" || { echo "FAIL $1: its name isn't $2"; fail=1; }
    if command -v convert >/dev/null 2>&1; then
        [ "$(convert "$OUT/$1-home-top.png" -format "%[pixel:p{1915,1076}]" info: 2>/dev/null)" = "srgb(0,0,0)" ] || { echo "FAIL $1: the home's corner isn't true black"; fail=1; }
        convert "$OUT/$1-home-bot.png" -format '%[fx:int(255*p{520,690}.r)] %[fx:int(255*p{520,690}.g)] %[fx:int(255*p{520,690}.b)]' info: 2>/dev/null |
            awk "{ exit !($3) }" || { echo "FAIL $1: its plate under the selected system is $(convert "$OUT/$1-home-bot.png" -format '%[pixel:p{520,690}]' info: 2>/dev/null)"; fail=1; }
    fi
}
thorVariant thor-white "Thor White" '$1 > 215 && $2 > 215 && $3 > 210'
thorVariant thor-purple "Thor Clear Purple" '$1 < 170 && $2 > 190 && $3 > 130 && $3 < 220'
thorVariant thor-rainbow "Thor Rainbow" '$1 > 195 && $2 > 185 && $3 > 150 && $3 < 225 && $1 > $3 + 20'
TV=$OUT/thor-accent-data; rm -rf "$TV"; cp -r "$FX/data" "$TV"; echo "setup 2" > "$TV/setup-done"
[ ! -f "$TV/settings.conf" ] || sed -i '/^theme *=/d; /^accent *=/d' "$TV/settings.conf"
printf 'theme = user:thor-rainbow\naccent = blue\n' >> "$TV/settings.conf"
thorAccent() {	# <script>: the Theme row (found by its key: the rows above it differ by board) moved
    BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" \
    "$HERE/banana-ui" --headless "$OUT/thor-accent-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$TV" --script "home 0; section Display & sound; rowkey theme; $1" 2>> "$OUT/thor-accent.log" || { echo "FAIL thor accent: banana-ui exited $?"; fail=1; }
}
: > "$OUT/thor-accent.log"
thorAccent "press right"
grep -qx 'theme = user:thor-white' "$TV/settings.conf" && grep -qx 'accent = theme' "$TV/settings.conf" ||
    { echo "FAIL thor accent: Thor White chosen: $(grep -E '^(theme|accent) ' "$TV/settings.conf" | tr '\n' ' ')"; fail=1; }
thorAccent "press down; press right; shot accent"
grep -qx 'accent = yellow' "$TV/settings.conf" || { echo "FAIL thor accent: after Celadon comes $(grep '^accent ' "$TV/settings.conf") (Banana: yellow)"; fail=1; }
# (the Thor's list is Peel, Peel Light and the thor-* themes since the filter holds after Settings opens: from Thor
# White, Thor OLED - no accent of its own - is three steps back)
thorAccent "press down; press left; press up; press left; press left; press left"
grep -qx 'theme = user:thor-oled' "$TV/settings.conf" && grep -qx 'accent = yellow' "$TV/settings.conf" ||
    { echo "FAIL thor accent: a theme without its own accent after Thor White in Celadon: $(grep -E '^(theme|accent) ' "$TV/settings.conf" | tr '\n' ' ')"; fail=1; }
# Peel's cover on the top screen in the first frame after a step: until its own size is made the engine stands in the
# same cover made for the bottom screen's tile, which was stretched to the hero's frame - squeezed (312 px wide for a
# 444 px cover), then a snap: "the top screen boxart is being resized whenever you scroll past games" (the owner's
# Thor, 2026-12-01). In its own shape now: the same width from the first frame
PZ=$OUT/peel-standin; rm -rf "$PZ"; "$HERE/tests/fixture.sh" "$PZ" >/dev/null; echo "setup 2" > "$PZ/data/setup-done"
[ ! -f "$PZ/data/settings.conf" ] || sed -i '/^theme *=/d' "$PZ/data/settings.conf"; echo "theme = user:peel" >> "$PZ/data/settings.conf"
mkdir -p "$PZ/roms/gba/media/box"
convert -size 600x600 xc:'#ff00ff' "$PZ/roms/gba/media/box/Orchard Tactics.png" 2>/dev/null
convert -size 420x600 xc:'#00ffff' "$PZ/roms/gba/media/box/Tiny Fruit Advance.png" 2>/dev/null
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/peel-standin-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$PZ/roms" --data "$PZ/data" \
    --script "lib gba 0; wait 3000; frame; wait 600; frame; press right; rawframe first 99; wait 600; shot rest" 2> "$OUT/peel-standin.log" || { echo "FAIL peel stand-in: banana-ui exited $?"; fail=1; }
cyanW() { convert "$1" -crop 800x760+1100+250 +repage -fuzz 3% -fill white -opaque '#00ffff' -fill black +opaque white -format '%@' info: 2>/dev/null | cut -dx -f1; }
w1=$(cyanW "$OUT/peel-standin-first-top.png"); w9=$(cyanW "$OUT/peel-standin-rest-top.png")
# (not there yet in the first frame - nothing made in time to stand in - is no resize: 0 passes)
[ "${w9:-0}" -gt 100 ] && { [ "${w1:-0}" = 0 ] || { [ "$w1" -ge $(( w9 - 4 )) ] && [ "$w1" -le $(( w9 + 4 )) ]; }; } ||
    { echo "FAIL peel stand-in: the cover is $w1 px wide in the first frame, $w9 at rest"; fail=1; }
# back from a game list to Peel's systems grid: the grid is at the system's row in the first frame, not eased down from
# the top ("it should just immediately go to the console that the user was previously in": the owner's Thor, 2026-12-01)
PB=$OUT/peel-back; rm -rf "$PB"; "$HERE/tests/fixture.sh" "$PB" >/dev/null; echo "setup 2" > "$PB/data/setup-done"
[ ! -f "$PB/data/settings.conf" ] || sed -i '/^theme *=/d' "$PB/data/settings.conf"; echo "theme = user:peel" >> "$PB/data/settings.conf"
# (more systems than the grid's three rows show, each with a game of its own extension)
for sy in n64 psx megadrive c64 gbc nes zxspectrum gameandwatch pico-8; do
    ext=$(awk -v s="[$sy]" '$0 == s { f = 1; next } /^\[/ { f = 0 } f && /^ext/ { print $3; exit }' "$HERE/../system/rootfs/etc/banana/systems.conf")
    [ -n "$ext" ] && mkdir -p "$PB/roms/$sy" && : > "$PB/roms/$sy/Game.$ext"
done
BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/peel-back-" --size 1440x1080 \
    --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$PB/roms" --data "$PB/data" \
    --script "home 0; wait 1500; frame; press down; press down; press down; press right; wait 800; frame; press a; wait 1200; frame; press b; rawframe first 99; wait 1000; shot rest" \
    2> "$OUT/peel-back.log" || { echo "FAIL peel back: banana-ui exited $?"; fail=1; }
grep -q 'press b: used, view 0 sys 13' "$OUT/peel-back.log" || { echo "FAIL peel back: not back on PICO-8 (sys 13, row 4): $(grep 'press [ab]' "$OUT/peel-back.log" | tail -2 | tr '\n' ' ')"; fail=1; }
d=$(compare -metric AE "$OUT/peel-back-first-bot.png" "$OUT/peel-back-rest-bot.png" null: 2>&1 | cut -d' ' -f1)
[ "${d%.*}" -lt 2000 ] 2>/dev/null || { echo "FAIL peel back: the systems grid moves after coming back ($d pixels differ from a second later)"; fail=1; }
TX=$OUT/thor-extends; rm -rf "$TX"; mkdir -p "$TX"
printf '{ "name": "Lost", "extends": "not-there", "colors": { "ink": "#ff0000" } }\n' > "$TX/lost.json"
printf '{ "name": "Base", "base": "light", "colors": { "ink": "#112233", "muted": "#445566" } }\n' > "$TX/base.json"
printf '{ "name": "Over", "extends": "base", "colors": { "muted": "#778899" } }\n' > "$TX/over.json"
for t in lost over; do
    rm -rf "$TV"; cp -r "$FX/data" "$TV"; echo "setup 2" > "$TV/setup-done"; [ ! -f "$TV/settings.conf" ] || sed -i '/^theme *=/d' "$TV/settings.conf"; echo "theme = user:$t" >> "$TV/settings.conf"
    BANANA_THEMES="$TX" "$HERE/banana-ui" --headless "$OUT/thor-extends-$t-" --size 640x480 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$TV" --script "home 0; shot home" 2> "$OUT/thor-extends-$t.log" || { echo "FAIL extends: banana-ui exited $? with $t.json"; fail=1; }
done
grep -q "the theme it extends, \"not-there\", isn't there" "$OUT/thor-extends-lost.log" || { echo "FAIL extends: a missing base isn't reported ($(head -2 "$OUT/thor-extends-lost.log"))"; fail=1; }
grep -q 'theme' "$OUT/thor-extends-over.log" && { echo "FAIL extends: $(grep -m2 theme "$OUT/thor-extends-over.log")"; fail=1; }
if command -v convert >/dev/null 2>&1; then
    # (the base's light palette came through: the screen isn't Dark's)
    cmp -s "$OUT/thor-extends-over-home-top.png" "$OUT/thor-extends-lost-home-top.png" && { echo "FAIL extends: the theme on base.json looks like Dark"; fail=1; }
fi
# the AYN Thor's own setup slides (Controls, Home server, Steam), Settings > System > Accounts, the quick menu and the
# Thor OLED theme's fades
. "$HERE/tests/setup-thor.sh"
# the background apps (Discord while a game is played): the apps tool on its own, then the quick menu's Running tile
sh "$HERE/tests/apps-test.sh" "$OUT" || fail=1
. "$HERE/tests/thor-apps.sh"
# Settings rows on ROCKNIX (the Thor's sideload): the ones that do nothing there left out, the Thor's own hotkeys
. "$HERE/tests/thor-rows.sh"
# Settings > System > Updates there: packages from the card, Previous version
. "$HERE/tests/thor-updates.sh"
. "$HERE/tests/thor-power.sh"
# the game launch animation on the Thor (on, skipped, off)
. "$HERE/tests/thor-launch.sh"
# the Friends page (Steam friends, the sign-in from it, Discord's row) and the status bar's friends icon
. "$HERE/tests/thor-friends.sh"
. "$HERE/tests/thor-rescan.sh"
# the Thor against Android (docs/THOR-VS-ANDROID.md): each stream's checks in a script of its own
for thorx in a b c d smoke; do . "$HERE/tests/thor-$thorx.sh"; done
# a 3DS game in AzaharPlus: its screen rows changed while it plays (the quick menu's 3DS screen, the running game's page)
. "$HERE/tests/thor-azahar.sh"
# a ROCKNIX game's page (BANANA_ROCKNIX, its run line through run-rocknix): the For row, the emulator and the options
# rocknix-options lists from es_systems.cfg / es_features.cfg; a game's emulator and ratio, then the system's emulator,
# kept in ROCKNIX's settings as EmulationStation keeps them
RX=$OUT/rx; rm -rf "$RX"; mkdir -p "$RX/roms/gba" "$RX/data"; : > "$RX/roms/gba/Zelda.gba"; echo "setup 2" > "$RX/data/setup-done"
printf '[gba]\nname = Game Boy Advance\nfolder = %s\next = gba\nrun = /usr/libexec/banana/run-rocknix gba %%ROM%% --core=mgba --emulator=retroarch --controllers=""\n' \
    "$RX/roms/gba" > "$RX/systems.conf"
rxrun() {
    env BANANA_ROCKNIX=1 BANANA_ROCKNIX_OPTIONS="$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" ROCKNIX_SETTINGS="$RX/system.cfg" \
        ROCKNIX_LOCK="$RX/lock" ROCKNIX_ES_SYSTEMS="$HERE/../rocknix/tests/es_systems.cfg" ROCKNIX_ES_FEATURES="$HERE/../rocknix/tests/es_features.cfg" \
        "$HERE/banana-ui" --headless "$OUT/rx-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$RX/systems.conf" \
        --roms "$RX/roms" --data "$RX/data" --script "$1" 2>> "$OUT/rx.log" || { echo "FAIL rocknix game page: banana-ui exited $?"; fail=1; }
}
: > "$OUT/rx.log"
rxrun "lib 0 0; press x; press down; shot emu; press right; press down; press right; shot ratio; press a"
grep -qxF 'gba["Zelda.gba"].emulator=retroarch' "$RX/system.cfg" && grep -qxF 'gba["Zelda.gba"].core=gpsp' "$RX/system.cfg" \
    && grep -qxF 'gba["Zelda.gba"].ratio=core' "$RX/system.cfg" || { echo "FAIL rocknix game page: the game's choices: $(tr '\n' ' ' < "$RX/system.cfg" 2>/dev/null)"; fail=1; }
rxrun "lib 0 0; press x; press right; press down; press left; shot system; press a"
grep -qxF 'gba.emulator=retroarch' "$RX/system.cfg" && grep -qxF 'gba.core=mgba' "$RX/system.cfg" \
    || { echo "FAIL rocknix game page: the system's emulator: $(tr '\n' ' ' < "$RX/system.cfg" 2>/dev/null)"; fail=1; }
# Settings > Other systems as ROCKNIX's frontend (BANANA_ROCKNIX): the rows ROCKNIX has an equal of (RetroAchievements,
# Quick resume, and Picture & sound's Shader, Screen border and Audio latency) show and set its global settings in
# system.cfg (rocknix-options set global -), which setsettings.sh turns into RetroArch's at each game's start; the rows
# only BananaOS's own launchers read (Screen, Frontend, Emulators, Buttons, VSync) are hidden there and only there
printf 'global.autosave=1\nglobal.retroachievements.hardcore=0\nglobal.shaderset=zfast_crt_standard.glslp\nglobal.bezel=thebezelproject\nsnes.ratio=4/3\n' > "$RX/system.cfg"
# rxo <name> <rocknix 1|0> <script>: banana-ui on the ROCKNIX fixtures, with BANANA_ROCKNIX or without; its log in $OUT/rxo-<name>.log
rxo() {
    if [ "$2" = 1 ]; then rxe="BANANA_ROCKNIX=1"; else rxe="-u BANANA_ROCKNIX"; fi
    env $rxe BANANA_ROCKNIX_OPTIONS="$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" ROCKNIX_SETTINGS="$RX/system.cfg" \
        ROCKNIX_LOCK="$RX/lock" ROCKNIX_ES_SYSTEMS="$HERE/../rocknix/tests/es_systems.cfg" ROCKNIX_ES_FEATURES="$HERE/../rocknix/tests/es_features.cfg" \
        "$HERE/banana-ui" --headless "$OUT/rxo-$1-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$RX/systems.conf" \
        --roms "$RX/roms" --data "$RX/data" --script "$3" 2> "$OUT/rxo-$1.log" || { echo "FAIL rocknix other systems: banana-ui exited $? ($1)"; fail=1; }
}
# rxorows <name> <rocknix 1|0> <section>: the section's rows, "label|key|file|value" a line, in $OUT/rxo-<name>.rows
rxorows() {
    s="section $3"; i=0
    while [ $i -lt 16 ]; do s="$s; rowstate; press down"; i=$((i + 1)); done
    rxo "$1" "$2" "$s"
    sed -n 's/.*rowstate: row sel=[0-9]* [^|]*|//p' "$OUT/rxo-$1.log" | awk '!seen[$0]++' > "$OUT/rxo-$1.rows"
}
rxorows ros 1 "Other systems"; rxorows rps 1 "Picture & sound"; rxorows dos 0 "Other systems"; rxorows dps 0 "Picture & sound"
rxohas() { grep -q "^$2|" "$OUT/rxo-$1.rows" || { echo "FAIL rocknix other systems: no $2 row in $1: $(cut -d'|' -f1 "$OUT/rxo-$1.rows" | tr '\n' ',')"; fail=1; }; }
rxonot() { if grep -q "^$2|" "$OUT/rxo-$1.rows"; then echo "FAIL rocknix other systems: a $2 row in $1 (hidden on ROCKNIX)"; fail=1; fi; }
for r in Screen Frontend Emulators Buttons; do rxonot ros "$r"; done
rxonot rps VSync
for r in Screen Frontend Buttons RetroAchievements "Quick resume"; do rxohas dos "$r"; done
for r in Shader "Screen border" VSync "Audio latency"; do rxohas dps "$r"; done
# (the RG DS's rows as before: Banana's own files)
grep -q '^Shader|ra_shader|.*settings.conf|' "$OUT/rxo-dps.rows" && grep -q '^Quick resume|savestate_auto_save|/data/retroarch/retroarch.cfg|' "$OUT/rxo-dos.rows" ||
    { echo "FAIL rocknix other systems: the RG DS's rows changed: $(tr '\n' ' ' < "$OUT/rxo-dos.rows") $(tr '\n' ' ' < "$OUT/rxo-dps.rows")"; fail=1; }
# ROCKNIX's values read back: "label|value"
rxoval() { v=$(grep "^$2|" "$OUT/rxo-$1.rows" | head -n 1 | cut -d'|' -f4); [ "$v" = "$3" ] || { echo "FAIL rocknix other systems: $2 shows '$v' (system.cfg: $3)"; fail=1; }; }
rxoval ros "Quick resume" On; rxoval ros RetroAchievements Softcore
rxoval rps Shader CRT; rxoval rps "Screen border" On; rxoval rps "Audio latency" "Default (64 ms)"
# Settings > Other systems > Nintendo 3DS on the Thor as ROCKNIX's frontend: the game page's rows for the whole 3DS
# system, no game (openSystemRx): the emulator (AzaharPlus, the menu's own default) and AzaharPlus' screen rows from
# rocknix/sideload/es_features-extra.cfg, kept as 3ds.<key> in system.cfg; no For row; B back to Settings' list
printf '3ds azaharplus azaharplus-sa default\n' > "$RX/az.conf"; : > "$RX/az.cfg"
az3() {
    env BANANA_BOARD="$2" BANANA_ROCKNIX=1 BANANA_ROCKNIX_OPTIONS="$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" \
        ROCKNIX_SETTINGS="$RX/az.cfg" ROCKNIX_LOCK="$RX/lock" ROCKNIX_ES_SYSTEMS="$HERE/../rocknix/tests/es_systems.cfg" \
        ROCKNIX_ES_FEATURES="$HERE/../rocknix/tests/es_features.cfg" ROCKNIX_ES_EXTRA="$RX/az.conf" \
        ROCKNIX_ES_FEATURES_EXTRA="$HERE/../rocknix/sideload/es_features-extra.cfg" \
        "$HERE/banana-ui" --headless "$OUT/az3-$2-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$RX/systems.conf" \
        --roms "$RX/roms" --data "$RX/data" --script "$1" 2> "$OUT/az3-$2.log" || { echo "FAIL 3DS settings page: banana-ui exited $? ($2)"; fail=1; }
}
s="section Other systems"; i=0; while [ $i -lt 16 ]; do s="$s; rowstate; press down"; i=$((i + 1)); done
az3 "$s" thor
n3=$(sed -n 's/.*rowstate: row sel=[0-9]* [^|]*|//p' "$OUT/az3-thor.log" | awk '!seen[$0]++' | grep -n '^Nintendo 3DS|' | cut -d: -f1)
if [ -z "$n3" ]; then echo "FAIL 3DS settings page: no Nintendo 3DS row in Other systems on the Thor"; fail=1
else
    s="section Other systems"; i=1; while [ $i -lt "$n3" ]; do s="$s; press down"; i=$((i + 1)); done
    az3 "$s; press a; shot page; press down; press right; press down; press right; shot set; press b; rowstate" thor
    grep -qx '3ds.internal_resolution=auto' "$RX/az.cfg" && grep -qx '3ds.screen_layout=large' "$RX/az.cfg" ||
        { echo "FAIL 3DS settings page: the system's rows not kept: $(tr '\n' ' ' < "$RX/az.cfg")"; fail=1; }
    grep -q '\["' "$RX/az.cfg" && { echo "FAIL 3DS settings page: a game's key written: $(tr '\n' ' ' < "$RX/az.cfg")"; fail=1; }
    tail -n 1 "$OUT/az3-thor.log" | grep -q 'rowstate: row sel=.*|Nintendo 3DS|' || { echo "FAIL 3DS settings page: B didn't go back to the list: $(tail -n 1 "$OUT/az3-thor.log")"; fail=1; }
fi
# not on the RG DS
az3 "section Other systems; rowstate" rgds
s="section Other systems"; i=0; while [ $i -lt 16 ]; do s="$s; rowstate; press down"; i=$((i + 1)); done
az3 "$s" rgds
grep -q 'rowstate: row sel=[0-9]* [^|]*|Nintendo 3DS|' "$OUT/az3-rgds.log" && { echo "FAIL 3DS settings page: the row on the RG DS"; fail=1; }
# each one changed (right): its global key in system.cfg
# rxoset <rows name> <section> <label> <expected line>
rxoset() {
    n=$(grep -n "^$3|" "$OUT/rxo-$1.rows" | head -n 1 | cut -d: -f1)
    [ -n "$n" ] || return 0	# (reported above)
    s="section $2"; i=1
    while [ $i -lt "$n" ]; do s="$s; press down"; i=$((i + 1)); done
    rxo set 1 "$s; rowstate; press right; rowstate"
    grep -qxF "$4" "$RX/system.cfg" || { echo "FAIL rocknix other systems: $3 changed, no '$4' in system.cfg: $(tr '\n' ' ' < "$RX/system.cfg")"; fail=1; }
}
rxoset ros "Other systems" "Quick resume" 'global.autosave=0'
rxoset ros "Other systems" RetroAchievements 'global.retroachievements.hardcore=1'
rxoset rps "Picture & sound" Shader 'global.shaderset=sharp-bilinear-simple.glslp'
rxoset rps "Picture & sound" "Screen border" 'global.bezel=none'
rxoset rps "Picture & sound" "Audio latency" 'global.audiolatency=128'
grep -qxF 'snes.ratio=4/3' "$RX/system.cfg" || { echo "FAIL rocknix other systems: a system's own setting was lost"; fail=1; }
# (a shader picked in EmulationStation, not one of the row's: shown as it is, and kept while the row isn't changed)
printf 'global.shaderset=crt-pi.glslp\n' > "$RX/system.cfg"
rxorows rps2 1 "Picture & sound"; rxoval rps2 Shader crt-pi.glslp
grep -qxF 'global.shaderset=crt-pi.glslp' "$RX/system.cfg" || { echo "FAIL rocknix other systems: EmulationStation's shader lost by opening the page"; fail=1; }
# banana-ui as ROCKNIX's frontend: the systems from its es_systems.cfg, and the menu under sway on the Thor's two
# outputs (the SDL display; skipped without sway, grim or a banana-ui built with SDL=1)
sh "$HERE/../rocknix/tests/run.sh" || fail=1
sh "$HERE/tests/sway-test.sh" || fail=1
# the Thor button under sway: the menu over the frozen game and back, the quick menu over the bottom while it plays
sh "$HERE/../rocknix/tests/home-sway.sh" || fail=1
# the Thor's boot animation while ROCKNIX starts (banana-bootsplash): a frame as the bottom panel's memory holds it,
# turned clockwise as the kernel console is (fbcon rotate=1): the bunch (seen at 620, 454 of 1240x1080) lands at
# 625, 620 of the 1080x1240 memory, the corners true black
if make -s -C "$HERE" banana-bootsplash >/dev/null 2>&1 && "$HERE/banana-bootsplash" --root "$HERE/assets" --test "$OUT/bootsplash.raw" 2000; then
    python3 - "$OUT/bootsplash.raw" <<'PY' || { echo "FAIL banana-bootsplash: the frame isn't the banana, turned as the console"; fail=1; }
import sys
b = open(sys.argv[1], 'rb').read()
W, H = 1080, 1240
assert len(b) == W * H * 4
px = lambda x, y: b[(y * W + x) * 4:(y * W + x) * 4 + 3]   # B, G, R
lit = sum(1 for y in range(580, 660) for x in range(585, 665) if px(x, y)[2] > 150 and px(x, y)[0] < 120)
assert lit > 200, lit
assert all(px(x, y) == b'\0\0\0' for x, y in ((0, 0), (W - 1, 0), (0, H - 1), (W - 1, H - 1)))
PY
else echo "FAIL banana-bootsplash: not built or no frame"; fail=1; fi
# the Thor's top panel dark while the banana is on the bottom (it shows the same framebuffer; the owner, 2026-11-19):
# a level given its backlight (the kernel's full one, ROCKNIX's autostart's) kept in the mark in thousandths and the
# backlight put back to 0; a dark panel leaves the mark as it is
D=$OUT/bootsplash-dark; rm -rf "$D"; mkdir -p "$D/bl"; echo 3413 > "$D/bl/max_brightness"; echo 3413 > "$D/bl/brightness"
if "$HERE/banana-bootsplash" --dark "$D/bl" --dark-mark "$D/run/boot-dark-0" --dark-once 2>/dev/null &&
   [ "$(cat "$D/bl/brightness")" = 0 ] && [ "$(cat "$D/run/boot-dark-0" 2>/dev/null)" = 1000 ] &&
   echo 1706 > "$D/bl/brightness" && "$HERE/banana-bootsplash" --dark "$D/bl" --dark-mark "$D/run/boot-dark-0" --dark-once &&
   [ "$(cat "$D/bl/brightness")" = 0 ] && [ "$(cat "$D/run/boot-dark-0")" = 500 ] &&
   "$HERE/banana-bootsplash" --dark "$D/bl" --dark-mark "$D/run/boot-dark-0" --dark-once && [ "$(cat "$D/run/boot-dark-0")" = 500 ]; then :
else echo "FAIL banana-bootsplash: the top panel not kept dark (backlight $(cat "$D/bl/brightness"), mark $(cat "$D/run/boot-dark-0" 2>/dev/null))"; fail=1; fi
# the video background: its frames opaque 0xffRRGGBB words, dimmed, handed to the software backend as upload() would
# make them (where FFmpeg's libraries and program are; 77: skipped)
if pkg-config --exists libavformat libavcodec libswscale libavutil 2>/dev/null && make -s -C "$HERE" tests/video-test >/dev/null 2>&1; then
    "$HERE/tests/video-test" "$OUT" 2> "$OUT/video-test.log"; r=$?
    [ $r = 0 ] || [ $r = 77 ] || { echo "FAIL the video background: $(grep FAIL "$OUT/video-test.log" | head -3)"; fail=1; }
fi
# the card's banana/themes following the image's themes (a copy as given follows, the owner's own stays)
make -s -C "$HERE" tests/themesync-test >/dev/null && "$HERE/tests/themesync-test" "$OUT" 2> "$OUT/themesync-test.log" || { echo "FAIL themesync: $(grep FAIL "$OUT/themesync-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/box3d-size-test >/dev/null && "$HERE/tests/box3d-size-test" 2> "$OUT/box3d-size-test.log" || { echo "FAIL box3d-size: $(grep FAIL "$OUT/box3d-size-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/box3d-print-test >/dev/null && "$HERE/tests/box3d-print-test" "$HERE/assets/banana/fonts/Inter-SemiBold.ttf" 2> "$OUT/box3d-print-test.log" || { echo "FAIL box3d-print: $(grep FAIL "$OUT/box3d-print-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/box3d-shape-test >/dev/null && "$HERE/tests/box3d-shape-test" "$HERE/assets/banana/fonts/Inter-SemiBold.ttf" 2> "$OUT/box3d-shape-test.log" || { echo "FAIL box3d-shape: $(grep FAIL "$OUT/box3d-shape-test.log" | head -5)"; fail=1; }
# the translations: a line's %d takes a number only, not a game's or a file's name
make -s -C "$HERE" tests/lang-raw-test >/dev/null && "$HERE/tests/lang-raw-test" "$OUT" 2> "$OUT/lang-raw-test.log" || { echo "FAIL the translations: $(grep FAIL "$OUT/lang-raw-test.log" | head -3)"; fail=1; }
# the speaker EQ: profiles parsed as Equalizer APO's, the curves against reference values, headroom, no clipping, stability
make -s -C "$HERE" tests/eq-test >/dev/null && "$HERE/tests/eq-test" > "$OUT/eq-test.log" || { echo "FAIL the speaker EQ: $(grep FAIL "$OUT/eq-test.log" | head -3)"; fail=1; }
# the menu's WAV reader: a theme's broken sample rate is refused, not divided by
make -s -C "$HERE" tests/wav-test >/dev/null && "$HERE/tests/wav-test" "$OUT" 2> "$OUT/wav-test.log" || { echo "FAIL the menu's WAV reader: $(grep FAIL "$OUT/wav-test.log" | head -3)"; fail=1; }
# the Friends page's data: friends.tsv read, the Online / Offline rows, the words for each state
make -s -C "$HERE" tests/friends-test >/dev/null && "$HERE/tests/friends-test" 2> "$OUT/friends-test.log" || { echo "FAIL the Friends page's data: $(grep FAIL "$OUT/friends-test.log" | head -3)"; fail=1; }
make -s -C "$HERE" tests/lang-test >/dev/null && "$HERE/tests/lang-test" "$HERE/assets/lang" 2> "$OUT/lang-test.log" || { echo "FAIL the menu's languages: $(grep FAIL "$OUT/lang-test.log" | head -3)"; fail=1; }
# every icon the theme's systems.cfg names is there (Poketool's tile pointed at the old Bank & Trade logo)
awk '!/^#/ && NF >= 3 && $2 != "-" { print $2 }' "$HERE/assets/rnds/systems.cfg" | while read -r ic; do
    [ -f "$HERE/assets/rnds/icons/$ic" ] || { echo "FAIL systems.cfg: no icons/$ic"; exit 1; }
done || fail=1
grep -q '^rocknixdsbank .* poketool\.png ' "$HERE/assets/rnds/systems.cfg" || { echo "FAIL systems.cfg: Poketool's tile isn't its own logo"; fail=1; }
# fileops' job on its own thread, as on the handheld (the runs below do it in sync mode): Stop in a file, a move between
# file systems stopped, quitting in the middle, long names; with ThreadSanitizer where the compiler and kernel have it.
# And on the cards' own file systems where this machine lets us make them (root, losetup, mkfs.vfat and mkfs.exfat: a
# privileged container will do): an exFAT image mounted as rcS mounts the data card and a FAT32 one as the sd2 script
# mounts the second, with those scripts' own options, for what tmpfs can't show (fileops-test's card())
FT=$OUT/fileops-test FTLOG=$OUT/fileops-test.log
# (a folder of its own in /dev/shm: two worktrees' tests at once shared /dev/shm/fo and emptied each other's)
O2=$OUT O2OWN=""; [ -w /dev/shm ] && [ "$(stat -c %d /dev/shm)" != "$(stat -c %d "$OUT")" ] && O2OWN=$(mktemp -d /dev/shm/banana-fileops.XXXXXX) && O2=$O2OWN
CD="" LF="" LE=""
cards_up()
{
    why="not root"; [ "$(id -u)" = 0 ] || return 1
    for t in losetup mkfs.vfat mkfs.exfat; do why="no $t"; command -v $t >/dev/null || return 1; done
    exopt=$(sed -n 's|.*mount -t exfat -o \([^ ]*\) .* /data .*|\1|p' "$HERE/../system/rootfs/etc/init.d/rcS" | head -n 1)
    fatopt=$(sed -n 's|.*mount -t vfat -o \([^ ]*\) .*|\1|p' "$HERE/../system/rootfs/usr/libexec/banana/sd2" | head -n 1)
    why="rcS's or sd2's mount options not found"; [ -n "$exopt" ] && [ -n "$fatopt" ] || return 1
    why="the images couldn't be made"
    CD=$(mktemp -d) && mkdir "$CD/fat" "$CD/ex" && truncate -s 128M "$CD/fat.img" "$CD/ex.img" &&
        mkfs.vfat -F 32 "$CD/fat.img" >/dev/null 2>&1 && mkfs.exfat "$CD/ex.img" >/dev/null 2>&1 || return 1
    why="no loop device (not a privileged container?)"
    LF=$(losetup -f --show "$CD/fat.img" 2>/dev/null) && LE=$(losetup -f --show "$CD/ex.img" 2>/dev/null) || return 1
    why="vfat or exfat can't be mounted"
    mount -t vfat -o "$fatopt" "$LF" "$CD/fat" 2>/dev/null && mount -t exfat -o "$exopt" "$LE" "$CD/ex" 2>/dev/null
}
cards_down()
{
    [ -n "$CD" ] || return 0
    umount "$CD/fat" "$CD/ex" 2>/dev/null || true
    for l in $LF $LE; do losetup -d $l 2>/dev/null || true; done
    rm -rf "$CD" || true
    CD="" LF="" LE=""
}
trap cards_down EXIT; trap 'exit 1' INT TERM
cards_up || { cards_down; echo "note: fileops on FAT32 and exFAT skipped: $why"; }
TSAN=-fsanitize=thread
echo 'int main() { return 0; }' | ${CXX:-g++} -x c++ $TSAN -o "$OUT/tsan-probe" - 2>/dev/null && "$OUT/tsan-probe" 2>/dev/null || TSAN=
if ${CXX:-g++} -std=c++17 -O1 -g $TSAN -o "$FT" "$HERE/tests/fileops-test.cpp" "$HERE/src/fileops.cpp" -lpthread; then
    "$FT" "$OUT" "$O2" ${CD:+"$CD/fat" "$CD/ex"} > "$FTLOG" 2>&1 || { echo "FAIL: fileops-test (see $FTLOG)"; fail=1; }
    grep -q "WARNING: ThreadSanitizer" "$FTLOG" && { echo "FAIL: fileops-test: a data race (see $FTLOG)"; fail=1; }
    [ -n "$O2OWN" ] && rm -rf -- "$O2OWN"
else echo "FAIL: fileops-test doesn't build"; fail=1; fi
cards_down; trap - EXIT INT TERM
for size in 640x480 1024x768; do
    log=$OUT/$size.log
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "splash boot-drop 200; splash boot-word 700; splash boot-click 1100 1; home 0; wait 2400; shot home; bench 120; press a; wait 2400; shot lib; press right; wait 2400; shot lib2; bench 120; press a; wait 3000; shot ready; press b; press b; press start; shot settings; press a; press down; shot settings-list; press r; shot settings-page; press b; press r; press r; press r; press r; press r; press a; shot settings-system; press down; press down; press right; shot settings-tz; press b; press b; romicon $FX/roms/nds/Yellow Planet [!].zip; romicon $FX/roms/nds/Peel Quest.nds; battery 50; battery 19; shot battery-low; press left; battery 18; battery 4; wait 2400; shot battery-empty; battery 4 charging; shot battery-charging; battery 19; \
            outro bye-start 0; outro bye-eject 330; outro bye-word 520; outro bye-fall 820; outro bye-crt 1030; outro bye-end 1300" \
        2> "$log" || { echo "FAIL $size: banana-ui exited $?"; fail=1; continue; }
    check() { grep -q "$1" "$log" || { echo "FAIL $size: no '$1'"; fail=1; }; }
    check "press a: used, view 1"          # home -> the DS library
    check "press right: used, view 1 sys 0 game 1"
    check "press a: used, view 2"          # library -> ready screen
    check "launch 1: .*Monkey Puzzle League.nds"
    check "splash boot-click at 1100 ms"
    check "press start: settings open"
    check "press b: settings closed"
    check "romicon .*Yellow Planet \[!\].zip: 32x32, middle #ffe721"     # the icon from inside the zip
    check "romicon .*Peel Quest.nds: none"                             # no banner
    grep -q '^timezone = [^U]' "$FX/data/settings.conf" || { echo "FAIL $size: the time zone wasn't saved"; fail=1; }
    check "battery 19%: notice Battery low: 19%"
    check "press left: notice hidden"
    check "battery 4%: notice Battery nearly empty: 4%"
    check "battery 4%: notice hidden"      # the charger on
    check "outro cue eject"                 # the shutdown animation: the cartridge popped out
    for s in bye-start bye-eject bye-word bye-fall bye-crt; do
        for p in top bot; do
            f=$OUT/$size-$s-$p.png
            [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
            [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
        done
    done
    for p in top bot; do     # the shutdown ends on black panels
        [ "$(convert "$OUT/$size-bye-end-$p.png" -format '%[fx:maxima]' info:)" = 0 ] || { echo "FAIL $size: the shutdown's last frame isn't black ($p)"; fail=1; }
    done
    [ "$(grep -c 'notice Battery low: 19%' "$log")" = 2 ] || { echo "FAIL $size: the notice didn't come back after charging"; fail=1; }
    grep -q "battery 18%" "$log" && { echo "FAIL $size: a second notice in the same step"; fail=1; }
    for s in boot-drop boot-word boot-click home lib lib2 ready settings settings-list settings-system settings-tz battery-low battery-empty battery-charging; do
        for p in top bot; do
            f=$OUT/$size-$s-$p.png
            [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
            # a frame that is one flat colour means nothing was drawn
            [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
        done
    done
    # Wi-Fi: Settings > Network, the networks from a stand-in wifi script, a password typed by touch, joining,
    # forgetting, an open network and a WPA3-only one (Settings opens on its groups: R four times is Network; capitals with
    # the Shift key, 4,0: X shows the password since E9)
    wlog=$OUT/$size-wifi.log
    rm -f "$FX/data/wifi.conf"
    key() { for rc in "$@"; do awk -v rc=$rc 'BEGIN { split(rc, a, ","); printf "touch 1 %.0f %.0f; ", 18 + a[2] * 60.4 + 27, 80 + a[1] * 66 + 29 }'; done; }
    BANANA_WIFI="$HERE/tests/fake-wifi.sh" FAKE_WIFI_CONF="$FX/data/wifi.conf" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size \
        --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; press start; press r; press r; press r; press a; press down; shot wifi-row; press down; shot share-row; press up; press a; shot wifi-list; press a; \
            $(key 3,4 2,0 3,5) press start; shot wifi-short; $(key 2,0 3,5 2,0 0,0 0,1) shot wifi-keys; press start; wait 2500; shot wifi-joined; \
            press y; press down; press down; press a; wait 2500; press up; press a; $(key 4,0 1,0 1,1 1,2 1,3 1,4 1,5 4,0 1,6 1,7) press start; \
            wait 2500; shot wifi-end" 2> "$wlog" || { echo "FAIL $size: banana-ui (Wi-Fi) exited $?"; fail=1; }
    conf=$FX/data/wifi.conf
    [ "$(sed -n 's/^[[:space:]]*ssid=//p' "$conf" | tr '\n' '|')" = '"Neighbour 5G"|"Cafe Free"|' ] || { echo "FAIL $size: wifi.conf networks: $(grep ssid= "$conf" | tr -d '\t' | tr '\n' ' ')"; fail=1; }
    grep -q 'psk="QWERTYui"' "$conf" && grep -q 'key_mgmt=SAE' "$conf" && grep -q 'ieee80211w=2' "$conf" || { echo "FAIL $size: the WPA3 network's block"; fail=1; }
    grep -q 'key_mgmt=NONE' "$conf" || { echo "FAIL $size: the open network's block"; fail=1; }
    grep -q 'priority=2' "$conf" || { echo "FAIL $size: the last network joined isn't first"; fail=1; }
    for s in wifi-row wifi-list wifi-short wifi-keys wifi-joined wifi-end; do
        [ -s "$OUT/$size-$s-top.png" ] && [ -s "$OUT/$size-$s-bot.png" ] || { echo "FAIL $size: no $s shot"; fail=1; }
    done
    # a saved network (#40): A joins it with the password wifi.conf already has, no keyboard; its block moves first
    # with the highest priority, its psk as it was
    nlog=$OUT/$size-wifi-saved.log
    printf 'ctrl_interface=/run/wpa\nnetwork={\n\tssid="Cafe Free"\n\tkey_mgmt=NONE\n\tpriority=2\n}\nnetwork={\n\tssid="Banana Home"\n\tpsk="oldpassw"\n\tpriority=1\n}\n' > "$conf"
    BANANA_WIFI="$HERE/tests/fake-wifi.sh" FAKE_WIFI_CONF="$conf" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size \
        --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; press start; press r; press r; press r; press a; press down; press a; wait 2500; shot wifi-saved-list; press a; shot wifi-saved; wait 2500; shot wifi-saved-joined" 2> "$nlog" || { echo "FAIL $size: banana-ui (saved Wi-Fi) exited $?"; fail=1; }
    [ "$(sed -n 's/^[[:space:]]*ssid=//p' "$conf" | tr '\n' '|')" = '"Banana Home"|"Cafe Free"|' ] || { echo "FAIL $size: saved network not moved first: $(grep ssid= "$conf" | tr -d '\t' | tr '\n' ' ')"; fail=1; }
    grep -q 'psk="oldpassw"' "$conf" && grep -q 'priority=3' "$conf" && [ "$(grep -c priority= "$conf")" = 2 ] || { echo "FAIL $size: the saved block: $(tr -d '\t' < "$conf" | tr '\n' ' ')"; fail=1; }
    rm -f "$conf"
    # Bluetooth: Settings > Network > Bluetooth (its page) > Bluetooth switched on (the script's up), Bluetooth devices: a search (a stand-in
    # bluetooth script: headphones, a pad, an 8BitDo that refuses), the headphones paired (and connected), forgotten,
    # the 8BitDo's refusal, the headphones paired again, then Bluetooth off (down); settings.conf keeps it off
    blog=$OUT/$size-bt.log; BT=$OUT/$size-bt; rm -rf "$BT"
    BANANA_BLUETOOTH="$HERE/tests/fake-bluetooth.sh" FAKE_BT="$BT" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size \
        --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; press start; press r; press r; press r; press a; press down; press down; shot bt-row; press a; press right; wait 300; \
            press down; shot bt-devices-row; press a; shot bt-list; press down; press a; shot bt-paired; press y; shot bt-forgot; press up; press a; shot bt-refused; \
            press down; press a; press b; press up; press left; wait 300; shot bt-off; press down; press down; press right; wait 300; shot bt-audio" 2> "$blog" || { echo "FAIL $size: banana-ui (Bluetooth) exited $?"; fail=1; }
    [ "$(grep -v '^devices$' "$BT/log" 2>/dev/null | tr '\n' '|')" = "up|up|scan|pair AA:BB:CC:DD:EE:01|forget AA:BB:CC:DD:EE:01|pair AA:BB:CC:DD:EE:03|pair AA:BB:CC:DD:EE:01|down|audio|" ] \
        || { echo "FAIL $size: the bluetooth script's calls: $(tr '\n' '|' < "$BT/log" 2>/dev/null)"; fail=1; }
    [ "$(cat "$BT/paired" 2>/dev/null)" = AA:BB:CC:DD:EE:01 ] || { echo "FAIL $size: paired at the end: $(cat "$BT/paired" 2>/dev/null)"; fail=1; }
    grep -q '^bluetooth = off$' "$FX/data/settings.conf" && grep -q '^bt_audio = quality$' "$FX/data/settings.conf" || { echo "FAIL $size: settings.conf: $(grep -E 'bluetooth|bt_audio' "$FX/data/settings.conf" | tr '\n' ' ')"; fail=1; }
    sed -i '/^bt_audio = /d' "$FX/data/settings.conf"	# (the next size starts at the default again)
    for s in bt-row bt-devices-row bt-list bt-paired bt-forgot bt-refused bt-off bt-audio; do
        [ -s "$OUT/$size-$s-top.png" ] && [ -s "$OUT/$size-$s-bot.png" ] || { echo "FAIL $size: no $s shot"; fail=1; }
    done
    # the file sharing login (#24): Network > File sharing (two up from the first row) > Sharing name and password, the keyboard on the name (banana), START, then
    # on the password (linux), START: both in accounts.conf, where the share script reads them
    alog=$OUT/$size-smb.log
    rm -f "$FX/data/accounts.conf"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; press start; press r; press r; press r; press a; press up; press a; press down; press down; press a; shot smb-name; \
            press b; press start; shot smb-pass; press start; wait 300; shot smb-done" 2> "$alog" || { echo "FAIL $size: banana-ui (sharing login) exited $?"; fail=1; }
    grep -qx 'smb_user=banan' "$FX/data/accounts.conf" && grep -qx 'smb_password=linux' "$FX/data/accounts.conf" || { echo "FAIL $size: accounts.conf: $(tr '\n' ' ' < "$FX/data/accounts.conf" 2>/dev/null)"; fail=1; }
    rm -f "$FX/data/accounts.conf"
    # Favorites starred itself (first on the shelf, ahead of every system): a GBA favourite launches with GBA's
    # emulator, not the shelf's one along (its systems' places moved when Favorites went in before them)
    flog=$OUT/$size-favorites.log
    cp "$FX/data/favorites.txt" "$OUT/favorites.txt.keep"
    echo "gba/Orchard Tactics.gba" > "$FX/data/favorites.txt"; echo favorites > "$FX/data/favorite-systems.txt"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "lib 0 0; press a; wait 3000; wait 1" 2> "$flog" || { echo "FAIL $size: banana-ui (favorites) exited $?"; fail=1; }
    grep -q "launch 0: .*Orchard Tactics.gba (system gba)" "$flog" || { echo "FAIL $size: the favourite: $(grep launch "$flog")"; fail=1; }
    mv "$OUT/favorites.txt.keep" "$FX/data/favorites.txt"; rm -f "$FX/data/favorite-systems.txt"
    # a game's own name and sort title (#29): X on the last DS game (Yellow Planet), down to Sort title, "a" typed by
    # touch, START; up to Name, one letter deleted, START: both in game-titles.tsv, and the game first on the shelf
    tlog=$OUT/$size-titles.log; T="$FX/data/game-titles.tsv"; rm -f "$T"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 4; press x; press down; press down; press down; press down; press down; press down; press down; press down; press down; shot titles-page; press a; $(key 2,0) press start; \
            press up; press a; press b; press start; wait 300; shot titles-done" 2> "$tlog" || { echo "FAIL $size: banana-ui (titles) exited $?"; fail=1; }
    [ "$(cat "$T" 2>/dev/null)" = "$(printf 'nds/Yellow Planet [!].zip\tYellow Plane\ta')" ] || { echo "FAIL $size: game-titles.tsv: $(cat "$T" 2>/dev/null)"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press a; wait 3000; wait 1" 2>> "$tlog" || { echo "FAIL $size: banana-ui (titles 2) exited $?"; fail=1; }
    grep -q "launch 0: .*Yellow Planet" "$tlog" || { echo "FAIL $size: the sort title didn't put it first: $(grep launch "$tlog")"; fail=1; }
    rm -f "$T"
    # Power off after sleeping: bananad's banana/resume-boot names the game it saved; at the next start it is launched
    # once (on its own shelf, not Favorites) and the marker is gone; one naming a game no longer there launches nothing
    rlog=$OUT/$size-resume.log
    printf 'rom=%s\nemulator=superdrastic\n' "$FX/roms/nds/Peel Quest.nds" > "$FX/data/resume-boot"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; resumeboot; wait 100; resumeboot; wait 100" 2> "$rlog" || { echo "FAIL $size: banana-ui (resume) exited $?"; fail=1; }
    grep -q "launch [0-9]*: .*/nds/Peel Quest.nds (system nds)" "$rlog" || { echo "FAIL $size: the game wasn't resumed at boot: $(grep -i 'launch\|resume' "$rlog")"; fail=1; }
    [ "$(grep -c 'launch [0-9]*:' "$rlog")" = 1 ] || { echo "FAIL $size: resume-boot launched more than once"; fail=1; }
    [ -e "$FX/data/resume-boot" ] && { echo "FAIL $size: resume-boot not consumed"; fail=1; }
    printf 'rom=%s\nemulator=retroarch\n' "$FX/roms/gba/Gone.gba" > "$FX/data/resume-boot"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; resumeboot; wait 100" 2>> "$rlog" || { echo "FAIL $size: banana-ui (resume 2) exited $?"; fail=1; }
    grep -q "resume after power-off: no game at .*Gone.gba" "$rlog" || { echo "FAIL $size: a missing game: $(tail -n 3 "$rlog")"; fail=1; }
    rm -f "$FX/data/resume-boot"
    # one on the second SD card, which isn't mounted yet at boot (QA #8): waited for, not given up at once
    printf 'rom=%s\nemulator=retroarch\n' "/run/sd2/roms/gba/Later.gba" > "$FX/data/resume-boot"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; resumeboot; wait 100" 2>> "$rlog" || { echo "FAIL $size: banana-ui (resume 3) exited $?"; fail=1; }
    grep -q "resume after power-off: /run/sd2/roms/gba/Later.gba is on the second SD card, waiting" "$rlog" || { echo "FAIL $size: second card game: $(tail -n 3 "$rlog")"; fail=1; }
    [ -e "$FX/data/resume-boot" ] && { echo "FAIL $size: resume-boot (second card) not consumed"; fail=1; }
    rm -f "$FX/data/resume-boot"
    # Screen colours (N3): Display & sound > Screen colours (the ninth row), Red down 10 steps, A: the bottom screen corrected, red 0.90
    # in screen-colors.conf; then X (no correction) and A: "none"
    clog=$OUT/$size-colors.log; CF="$FX/data/screen-colors.conf"; rm -f "$CF"
    L10="press left; press left; press left; press left; press left; press left; press left; press left; press left; press left;"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; press start; press r; press r; press a; press down; press down; press down; press down; press down; press down; press down; press down; press a; press down; $L10 shot colors; press a" 2> "$clog" \
        || { echo "FAIL $size: banana-ui (screen colours) exited $?"; fail=1; }
    grep -qx 'screen = bottom' "$CF" && grep -qx 'red = 0.90' "$CF" || { echo "FAIL $size: screen-colors.conf: $(tr '\n' ' ' < "$CF" 2>/dev/null)"; fail=1; }
    # X is no correction on the Screen row too: from the bottom kept, X then Right is None -> the bottom again (it
    # stayed "Correct the bottom" and Right went to the top); Red one step (0.99) and A keep that
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; press start; press r; press r; press a; press down; press down; press down; press down; press down; press down; press down; press down; press a; press x; press right; press down; press left; press a" 2>> "$clog" \
        || { echo "FAIL $size: banana-ui (screen colours X) exited $?"; fail=1; }
    grep -qx 'screen = bottom' "$CF" && grep -qx 'red = 0.99' "$CF" || { echo "FAIL $size: X didn't set the Screen row to None: $(grep -v '^#' "$CF" | tr '\n' ' ')"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; press start; press r; press r; press a; press down; press down; press down; press down; press down; press down; press down; press down; press a; press x; press a" 2>> "$clog" \
        || { echo "FAIL $size: banana-ui (screen colours 2) exited $?"; fail=1; }
    grep -qx 'screen = none' "$CF" && grep -qx 'red = 1.00' "$CF" || { echo "FAIL $size: X then A didn't take the correction away: $(tr '\n' ' ' < "$CF")"; fail=1; }
    # a file edited by hand (review M1/L1): a capital, an empty value, a letter O for a zero, an indented key: the page
    # opens on them read as meant (empty and wrong: the default, not the bottom of the range), and A keeps that
    printf 'screen = Bottom\nred =\ngreen = O.9\n  blue = 0.8\n' > "$CF"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; press start; press r; press r; press a; press down; press down; press down; press down; press down; press down; press down; press down; press a; press a" 2>> "$clog" \
        || { echo "FAIL $size: banana-ui (screen colours 3) exited $?"; fail=1; }
    [ "$(grep -E '^(screen|red|green|blue) ' "$CF" | tr '\n' ' ')" = "screen = bottom red = 1.00 green = 1.00 blue = 0.80 " ] || { echo "FAIL $size: a hand-edited file: $(grep -v '^#' "$CF" | tr '\n' ' ')"; fail=1; }
    rm -f "$CF"
    # Speaker EQ: Display & sound > Speaker EQ (the second row). The page writes what the speakers' ALSA plugin plays
    # (BANANA_SPEAKER_EQ stands in for /run/banana/speaker-eq): the RG DS Plus's tuned profile from the start; 8 kHz
    # down 3 dB and A keeps it in settings.conf and the file; B puts back what was kept; Off and A: no file; a profile of
    # the player's own in banana/speaker-eq (comments dropped, its preamp kept), picked with Right twice from Tuned
    elog=$OUT/$size-speaker-eq.log; EQF=$OUT/$size-speaker-eq; S="$FX/data/settings.conf"; rm -f "$EQF"
    EQ_OPEN="home 0; press start; press r; press r; press a; press down; press a;"
    eqrun() { BANANA_BOARD=rgds-plus BANANA_SPEAKER_EQ="$EQF" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --script "$1" 2>> "$elog" \
        || { echo "FAIL $size: banana-ui (speaker EQ: $2) exited $?"; fail=1; }; }
    eqrun "$EQ_OPEN shot speaker-eq; press b" "open"
    [ "$(grep -c '^Filter [0-9]*: ON ' "$EQF" 2>/dev/null)" = 7 ] && grep -q '^Preamp: -3.00 dB' "$EQF" \
        || { echo "FAIL $size: the tuned profile isn't what the plugin is given: $(tr '\n' ' ' < "$EQF" 2>/dev/null)"; fail=1; }
    eqrun "$EQ_OPEN press down; press down; press down; press down; press down; press down; press down; press left; press left; press left; shot speaker-eq-8k; press a" "8 kHz"
    grep -qx 'speaker_eq_bands = 0,0,0,0,0,-3,0' "$S" && grep -q '^Filter 8: ON PK Fc 8000.00 Hz Gain -3.00 dB Q 1.4100' "$EQF" \
        || { echo "FAIL $size: 8 kHz -3 dB not kept: $(grep '^speaker_eq' "$S" | tr '\n' ' ') / $(tail -n 1 "$EQF" 2>/dev/null)"; fail=1; }
    eqrun "$EQ_OPEN press right; press b" "cancel"
    grep -qx 'speaker_eq = on' "$S" && [ "$(grep -c '^Filter' "$EQF" 2>/dev/null)" = 8 ] || { echo "FAIL $size: B didn't put back what was kept"; fail=1; }
    eqrun "$EQ_OPEN press right; shot speaker-eq-off; press a" "off"
    grep -qx 'speaker_eq = off' "$S" && [ ! -e "$EQF" ] || { echo "FAIL $size: Off kept a file for the plugin"; fail=1; }
    mkdir -p "$FX/data/speaker-eq"
    printf '# from AutoEq\nPreamp: -2 dB\nFilter 1: ON PK Fc 3000 Hz Gain -4 dB Q 2   # the shrill one\nFilter 2: OFF PK Fc 100 Hz Gain 5 dB Q 1\n' > "$FX/data/speaker-eq/Mine.txt"
    eqrun "$EQ_OPEN press right; press down; press right; press right; press x; shot speaker-eq-mine; press a" "own profile"
    grep -qx 'speaker_eq_profile = Mine.txt' "$S" && grep -qx 'speaker_eq_bands = 0,0,0,0,0,0,0' "$S" && grep -q '^Preamp: -2.00 dB' "$EQF" \
        && [ "$(grep -c '^Filter' "$EQF")" = 1 ] && grep -q '^Filter 1: ON PK Fc 3000.00 Hz Gain -4.00 dB Q 2.0000$' "$EQF" \
        || { echo "FAIL $size: the card's profile: $(grep '^speaker_eq' "$S" | tr '\n' ' ') / $(tr '\n' ' ' < "$EQF" 2>/dev/null)"; fail=1; }
    rm -rf "$FX/data/speaker-eq" "$EQF"; sed -i '/^speaker_eq/d' "$S"
    # a DS game's own Threaded 3D and microphone (#27): X on the first DS game, down to Threaded 3D, right (On), down to
    # Microphone, right (Low), A: both kept per game; then both back to "As in Settings": no lines (and no files) left
    plog3=$OUT/$size-pergame-opts.log; F3="$FX/data/nds-per-game-3d.conf"; FM="$FX/data/nds-per-game-mic.conf"; rm -f "$F3" "$FM"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press right; press down; press right; shot pergame-opts; press a" 2> "$plog3" \
        || { echo "FAIL $size: banana-ui (game options) exited $?"; fail=1; }
    [ "$(cat "$F3" 2>/dev/null)" = "Banana Kart DS.nds = 1" ] && [ "$(cat "$FM" 2>/dev/null)" = "Banana Kart DS.nds = low" ] \
        || { echo "FAIL $size: game options: $(cat "$F3" "$FM" 2>&1 | tr '\n' ' ')"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press left; press down; press left; press a" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game options 2) exited $?"; fail=1; }
    [ -e "$F3" ] || [ -e "$FM" ] && { echo "FAIL $size: back to As in Settings left $(ls "$F3" "$FM" 2>/dev/null)"; fail=1; }
    # kept at once, B too (B, every page's way out, used to drop the changes without a word): right on Threaded 3D, B
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press right; press b" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game options 3) exited $?"; fail=1; }
    [ "$(cat "$F3" 2>/dev/null)" = "Banana Kart DS.nds = 1" ] || { echo "FAIL $size: game options, B: $(cat "$F3" 2>&1)"; fail=1; }
    rm -f "$F3"
    # 4x asked first (it runs hot): left from "As in Settings" on 3D resolution is 4x; B keeps it as it was (nothing
    # written), Use 4x (down, A) writes it; right from 4x (leaving it) asks nothing
    FR="$FX/data/nds-per-game-res.conf"; rm -f "$FR"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press left; shot hot4x; press b" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (4x prompt) exited $?"; fail=1; }
    [ -e "$FR" ] && { echo "FAIL $size: 4x kept without Use 4x: $(cat "$FR")"; fail=1; }
    [ "$(convert "$OUT/$size-hot4x-top.png" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: no 4x prompt drawn"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press left; press down; press a" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (4x prompt 2) exited $?"; fail=1; }
    [ "$(cat "$FR" 2>/dev/null)" = "Banana Kart DS.nds = 4" ] || { echo "FAIL $size: Use 4x: $(cat "$FR" 2>&1)"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press right" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (4x prompt 3) exited $?"; fail=1; }
    [ -e "$FR" ] && { echo "FAIL $size: leaving 4x asked or kept it: $(cat "$FR")"; fail=1; }
    # a DS game's own BananaDS timing (Origin HeartGold's Fast while Golden Sun stays Accurate): down to Timing (the row
    # after Microphone), right (Accurate), right (Fast): kept at once; left twice back to "As in Settings": no file left
    FT="$FX/data/nds-per-game-timing.conf"; rm -f "$FT"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press down; press down; press right; press right; shot pergame-timing; press b" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game timing) exited $?"; fail=1; }
    [ "$(cat "$FT" 2>/dev/null)" = "Banana Kart DS.nds = fast" ] || { echo "FAIL $size: game timing: $(cat "$FT" 2>&1)"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press down; press down; press left; press left; press a" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game timing 2) exited $?"; fail=1; }
    [ -e "$FT" ] && { echo "FAIL $size: timing back to As in Settings left $(cat "$FT")"; fail=1; }
    # a DS game's own DS CPU speed (Origin HeartGold's 1066 MHz while another stays as in Settings): down to the row after
    # Timing, right to 67 MHz, right to 133: kept at once; left twice back to "As in Settings": no file left
    FC="$FX/data/nds-per-game-cpu.conf"; rm -f "$FC"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press down; press down; press down; press right; press right; shot pergame-cpu; press b" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game CPU speed) exited $?"; fail=1; }
    [ "$(cat "$FC" 2>/dev/null)" = "Banana Kart DS.nds = 133" ] || { echo "FAIL $size: game CPU speed: $(cat "$FC" 2>&1)"; fail=1; }
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "lib 0 0; press x; press down; press down; press down; press down; press down; press down; press left; press left; press a" 2>> "$plog3" \
        || { echo "FAIL $size: banana-ui (game CPU speed 2) exited $?"; fail=1; }
    [ -e "$FC" ] && { echo "FAIL $size: CPU speed back to As in Settings left $(cat "$FC")"; fail=1; }
    # review fixes on the game page and the keyboard: m7 a pre-filled "Café" loses its whole é to one B (not half of it);
    # m4 a name of its own deleted, then the scraped one typed again: no name of its own; m6 a sharing name with the
    # password step left by B: nothing written
    rlog=$OUT/$size-review.log; TT="$FX/data/game-titles.tsv"
    printf 'nds/Yellow Planet [!].zip\tCafé\t\n' > "$TT"
    run_r() { "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "$1" 2>> "$rlog" || { echo "FAIL $size: banana-ui (review) exited $?"; fail=1; }; }
    run_r "lib 0 1; press x; press down; press down; press down; press down; press down; press down; press down; press down; press a; press b; press start"
    [ "$(cat "$TT")" = "$(printf 'nds/Yellow Planet [!].zip\tCaf\t')" ] || { echo "FAIL $size: m7 UTF-8 delete: $(od -c "$TT" | head -2 | tr -s ' ')"; fail=1; }
    printf 'nds/Yellow Planet [!].zip\tCustom\t\n' > "$TT"
    run_r "lib 0 1; press x; press down; press down; press down; press down; press down; press down; press down; press down; press a; press b; press b; press b; press b; press b; press b; press start; press a; shot review-m4; press start"
    [ -s "$TT" ] && { echo "FAIL $size: m4 the scraped name typed again kept a name: $(cat "$TT")"; fail=1; }
    rm -f "$TT" "$FX/data/accounts.conf"
    run_r "home 0; press start; press r; press r; press r; press a; press up; press a; press down; press down; press a; press b; press start; press b"
    [ -e "$FX/data/accounts.conf" ] && grep -q smb_user "$FX/data/accounts.conf" && { echo "FAIL $size: m6 the name was written without the password"; fail=1; }
    rm -f "$FX/data/accounts.conf"
    # Box art by name (#28): X on the last DS game, up to Box art (the last row but Delete game), A types (its name, as it is), START
    # looks (a stand-in banana-scrape: two names), down to the second, A fetches it: banana-scrape --match with the
    # game's system, file and that name; B closes the page and the library is read again
    alog2=$OUT/$size-boxart.log; SL=$OUT/$size-fake-scrape.txt; rm -f "$SL"
    BANANA_SCRAPE="$HERE/tests/fake-scrape.sh" FAKE_SCRAPE_LOG="$SL" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "lib 0 4; press x; press up; press up; shot boxart-row; press a; press start; shot boxart-list; press down; press a; shot boxart-done; press b" 2> "$alog2" \
        || { echo "FAIL $size: banana-ui (box art) exited $?"; fail=1; }
    [ "$(cat "$SL" 2>/dev/null)" = "nds|$FX/roms/nds/Yellow Planet [!].zip|Yellow Planet - Second Orbit (Europe)" ] || { echo "FAIL $size: --match: $(cat "$SL" 2>/dev/null)"; fail=1; }
    grep -q 'titles nds/Yellow Planet' "$alog2" || { echo "FAIL $size: closing the page didn't read the library again"; fail=1; }
    [ -e "$FX/data/game-titles.tsv" ] && { echo "FAIL $size: a cover alone wrote game-titles.tsv"; fail=1; }
    rm -f "$FX/data/game-titles.tsv"
    # the game page (X on a DS game): its own shader, Down to the Shader row, Right to None, A keeps it in
    # nds-per-game-shader.conf; then Left back to "As in Settings" and the file goes (nothing chosen: no file)
    plog=$OUT/$size-pergame.log; G="$FX/data/nds-per-game-shader.conf"; rm -f "$G"
    run_pg() { "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --script "$1" 2>> "$plog" ||
        { echo "FAIL $size: banana-ui (game page) exited $?"; fail=1; }; }
    run_pg "lib 0 0; press x; wait 300; shot pergame; press down; press right; wait 300; shot pergame-shader; press a; wait 300; wait 1"
    grep -q ' = none$' "$G" 2>/dev/null || { echo "FAIL $size: the game's shader wasn't kept: $(cat "$G" 2>&1)"; fail=1; }
    run_pg "lib 0 0; press x; wait 300; press down; shot pergame-none; press left; press a; wait 300; wait 1"
    [ -e "$G" ] && { echo "FAIL $size: back to As in Settings left $G"; fail=1; }
    for s in pergame pergame-shader pergame-none; do
        [ -s "$OUT/$size-$s-top.png" ] && [ -s "$OUT/$size-$s-bot.png" ] || { echo "FAIL $size: no $s shot"; fail=1; }
    done
    # Settings > System's two resets: the system one puts the menu's own keys back (theme, sounds, ...) and leaves
    # the emulator's (core.gba, ra_shader) alone; then the emulator one puts those back and leaves the menu's alone
    rlog=$OUT/$size-reset.log
    # (ra_vsync = lcd: a value from another key's list, which the start (normalizeSettings) must put back; the system
    # reset leaves ra_vsync alone)
    # (a system's own RetroArch button, ra_btn_l2.snes, an emulator key the system reset keeps; ra_btn_r3.gba = bogus
    # a value its list hasn't, which the start drops: no line is the template's or the game's own)
    for kv in "theme = light" "sounds = off" "core.gba = mgba" "ra_shader = crt" "ra_vsync = lcd" "ra_btn_l2.snes = load" "ra_btn_r3.gba = bogus"; do
        k=${kv%% *}
        grep -q "^$k = " "$FX/data/settings.conf" && sed -i "s/^$k = .*/$kv/" "$FX/data/settings.conf" || printf '%s\n' "$kv" >> "$FX/data/settings.conf"
    done
    # groups: Nintendo DS, Other systems, Display & sound, Network, Sleep & power, System (five R's); System's rows
    # from the first (Language, Time zone, Updates, Box art, First-time setup): down five to Reset system settings, A, Right, A (E9)
    run_reset() { "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --script "$1" 2>> "$rlog" ||
        { echo "FAIL $size: banana-ui (reset) exited $?"; fail=1; }; }
    run_reset "home 0; press start; press r; press r; press r; press r; press r; press a; press up; press up; press a; press right; press a; wait 300; shot reset-system"
    grep -q '^theme = dark' "$FX/data/settings.conf" || { echo "FAIL $size: system reset didn't restore theme: $(grep '^theme' "$FX/data/settings.conf")"; fail=1; }
    grep -q '^sounds = on' "$FX/data/settings.conf" || { echo "FAIL $size: system reset didn't restore sounds"; fail=1; }
    grep -q '^ra_vsync = on' "$FX/data/settings.conf" || { echo "FAIL $size: an invalid ra_vsync was kept: $(grep '^ra_vsync' "$FX/data/settings.conf")"; fail=1; }
    grep -q '^core.gba = mgba' "$FX/data/settings.conf" || { echo "FAIL $size: system reset wiped an emulator core: $(grep '^core.gba' "$FX/data/settings.conf")"; fail=1; }
    grep -q '^ra_shader = crt' "$FX/data/settings.conf" || { echo "FAIL $size: system reset wiped ra_shader"; fail=1; }
    grep -q '^ra_btn_l2.snes = load' "$FX/data/settings.conf" || { echo "FAIL $size: a system's own RetroArch button was lost: $(grep '^ra_btn_l2' "$FX/data/settings.conf" | tr '\n' ' ')"; fail=1; }
    grep -q '^ra_btn_r3.gba' "$FX/data/settings.conf" && { echo "FAIL $size: an invalid ra_btn_r3.gba was kept"; fail=1; }
    # down six from the first row to Reset emulator settings, A, Right, A (theme and sounds are already back)
    run_reset "home 0; press start; press r; press r; press r; press r; press r; press a; press up; press a; press right; press a; wait 300; shot reset-emulator"
    grep -q '^core.gba = gpsp' "$FX/data/settings.conf" || { echo "FAIL $size: emulator reset didn't restore core.gba: $(grep '^core.gba' "$FX/data/settings.conf")"; fail=1; }
    grep -q '^ra_shader = off' "$FX/data/settings.conf" || { echo "FAIL $size: emulator reset didn't restore ra_shader"; fail=1; }
    grep -q '^ra_btn_l2.snes' "$FX/data/settings.conf" && { echo "FAIL $size: emulator reset left a system's own RetroArch button"; fail=1; }
    grep -q '^theme = dark' "$FX/data/settings.conf" || { echo "FAIL $size: emulator reset wiped a system key"; fail=1; }
    for s in reset-system reset-emulator; do
        [ -s "$OUT/$size-$s-top.png" ] && [ -s "$OUT/$size-$s-bot.png" ] || { echo "FAIL $size: no $s shot"; fail=1; }
    done
    # an action is A's alone: on Shut down (Power, Y on the groups: up from Sleep, its first row), RIGHT twice (as a held
    # RIGHT repeats) does nothing; A asks (E9's confirm dialog, Cancel picked), Right picks Shut down, A does it (result 6)
    alog=$OUT/$size-action.log
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; press start; press y; press up; press right; press right; press a; press right; press a" \
        2> "$alog" || { echo "FAIL $size: banana-ui (action) exited $?"; fail=1; }
    [ "$(grep -c 'press right: settings result 0' "$alog")" = 2 ] && grep -q 'press a: settings result 6' "$alog" ||
        { echo "FAIL $size: Shut down by RIGHT, or not by A: $(grep 'press [ar]' "$alog" | tail -4 | tr '\n' ' ')"; fail=1; }
    # a layout theme (the image's canvas.json): every screen drawn from its JSON, home -> library -> a launch, a
    # tap on a system, and no complaint about the theme in the log
    llog=$OUT/$size-layout.log
    "$HERE/banana-ui" --headless "$OUT/$size-layout-" --size $size --assets "$HERE/assets/rnds" --banana "$HERE/assets/banana" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --theme "$HERE/../system/rootfs/usr/share/banana/themes/canvas.json" \
        --script "home 0; wait 1000; shot home; press right; wait 1000; shot home2; touch 1 160 250; wait 1000; press a; wait 1000; shot lib; \
            press down; wait 600; shot lib2; press a; wait 350; shot launch; wait 1000; wait 1" 2> "$llog" || { echo "FAIL $size: banana-ui (layout) exited $?"; fail=1; }
    grep -q "theme:" "$llog" && { echo "FAIL $size: the layout theme: $(grep 'theme:' "$llog" | head -3)"; fail=1; }
    grep -q "touch 160 250: used" "$llog" || { echo "FAIL $size: the layout theme's tap on a system"; fail=1; }
    grep -q "press down: used, view 1 sys 0 game 1" "$llog" || { echo "FAIL $size: the layout theme's own buttons (down: the next game)"; fail=1; }
    grep -q "launch 1: .*Monkey Puzzle League.nds" "$llog" || { echo "FAIL $size: the layout theme's launch: $(grep launch "$llog")"; fail=1; }
    for s in home home2 lib lib2 launch; do
        for p in top bot; do
            f=$OUT/$size-layout-$s-$p.png
            [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
            [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
        done
    done
    # the game panel with the Pokémon companion (a made-up Emerald with made-up icons, RetroArch's replies from the
    # decoder's test): its pages from the start - the made-up ROM is none of the games the pages read, so "Not
    # supported" alone, as for a ROM hack not in the list -, Back to game (the tiles, no tabs of the pages), a battle
    # (the tiles stay);
    # then the same in the light theme and in Chinese
    klog=$OUT/$size-pokemon.log
    pkscript="home 0; gamepanel 1 $OUT/poke.gba; gshot pk-wait; gbahost; pokefeed $OUT/poke-party.txt; gshot pk-party; gtouch 600 28; gshot pk-game; \
        gtouch 185 447; gshot pk-team; wait 300; pokefeed $OUT/poke-battle.txt; wait 300; pokefeed $OUT/poke-battle.txt; gshot pk-battle; \
        gbutton back; gbutton back; gbutton back; gbutton f; gbutton f; gbutton l3"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "$pkscript; gamepanel 1 $FX/roms/nds/Peel Quest.nds; gshot pk-none" 2> "$klog" ||
        { echo "FAIL $size: banana-ui (Pokémon companion) exited $?"; fail=1; }
    kcheck() { grep -q "$1" "$klog" || { echo "FAIL $size: no '$1' (Pokémon companion)"; fail=1; }; }
    kcheck "gamepanel .*poke.gba: companion Pokémon Emerald"
    kcheck "413 icons (413 palette numbers, 3 palettes), 6 growth rates"
    kcheck "gbahost: unsupported .*view pages:Party"
    kcheck "pokefeed .*poke-party.txt: asked [0-9]*, party 4, battle 0, foes 0, view pages:Party"
    kcheck "gtouch 600 28: action 0 keys 0 view game"
    kcheck "gtouch 185 447: action 0 keys 0 view game"
    kcheck "pokefeed .*poke-battle.txt: asked [0-9]*, party 4, battle 1, foes 1, view game"
    # the switch: Back (its job Companion, the template's) the companion and the menu again; F the menu, and nothing on
    # it; L3 (the game's own) nothing
    kcheck "gbutton back: switched view pages:"
    kcheck "gbutton back: switched view game"
    kcheck "gbutton f: switched view game"
    kcheck "gbutton f: nothing view game"
    kcheck "gbutton l3: nothing view game"
    kcheck "gamepanel .*Peel Quest.nds: companion none"
    # the GBA companion's pages (gba/panel.h) on the player's own Emerald (GBA_ROMS, default ~/gba-companion/roms): its
    # data read, Back to game shows the tiles with the pages' own tabs, and each of those opens its page
    EM=$(ls "${GBA_ROMS:-$HOME/gba-companion/roms}"/*Emerald*.gba 2>/dev/null | head -n 1)
    if [ -n "$EM" ]; then
        GL=$OUT/$size-gba-pages.log
        gs="home 0; gamepanel 1 $EM; pokefeed $OUT/poke-party.txt; gbahost; gshot gba-pages"
        # Menu (the pages' corner) shows the menu, the icon in the same corner the pages again; then each page by the
        # pages' own tabs (eight across the dock, x 12..628)
        gs="$gs; gtouch 600 28; gshot gba-game; gtouch 600 28; gshot gba-again"
        i=0
        for page in Battle Party Team Here Map Guide Dex Log; do
            gs="$gs; gtouch $((12 + i * 604 / 8 + 604 / 16)) 447; gshot gba-tab-$page"
            i=$((i + 1))
        done
        # a battle starting shows the Battle page (the made-up battle's replies on the player's Emerald)
        gs="$gs; wait 300; pokefeed $OUT/poke-battle.txt; wait 300; pokefeed $OUT/poke-battle.txt; gshot gba-battle"
        "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
            --roms "$FX/roms" --data "$FX/data" --script "$gs" 2> "$GL" || { echo "FAIL $size: banana-ui (GBA pages) exited $?"; fail=1; }
        grep -q "gbahost: ready Emerald view pages:" "$GL" || { echo "FAIL $size: the GBA pages didn't take the panel: $(grep gbahost "$GL")"; fail=1; }
        grep -q "pokefeed .*poke-battle.txt: asked [0-9]*, party 4, battle 1, foes 1, view pages:Battle" "$GL" || { echo "FAIL $size: a battle didn't show the Battle page: $(grep poke-battle "$GL" | tail -1)"; fail=1; }
        # a Spanish release (#181: Esmeralda, BPES, the English one's tables) is read as its game, not "unsupported"
        # (#209's new pages knew the English codes only): the player's Emerald with the Spanish code
        ES=$OUT/esmeralda.gba; cp "$EM" "$ES"; printf 'BPES' | dd of="$ES" bs=1 seek=172 conv=notrunc 2>/dev/null
        EL=$OUT/$size-gba-es.log
        "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
            --roms "$FX/roms" --data "$FX/data" --script "home 0; gamepanel 1 $ES; pokefeed $OUT/poke-party.txt; gbahost; gshot gba-es" 2> "$EL" ||
            { echo "FAIL $size: banana-ui (Esmeralda) exited $?"; fail=1; }
        grep -q "gbahost: ready Esmeralda view pages:" "$EL" || { echo "FAIL $size: the Spanish Emerald: $(grep gbahost "$EL")"; fail=1; }
        rm -f "$ES"
        grep -q "gtouch 600 28: action 0 keys 0 view game" "$GL" || { echo "FAIL $size: Menu didn't show the menu: $(grep -m1 'gtouch 600' "$GL")"; fail=1; }
        grep -q "gtouch 600 28: action 0 keys 0 view pages:" "$GL" || { echo "FAIL $size: the menu's icon didn't show the pages: $(grep 'gtouch 600' "$GL" | tail -1)"; fail=1; }
        cmp -s "$OUT/$size-gba-pages-bot.png" "$OUT/$size-gba-game-bot.png" && { echo "FAIL $size: the menu is the pages' picture"; fail=1; }
        i=0
        for page in Battle Party Team Here Map Guide Dex Log; do
            # (Battle: dimmed outside a battle, the tap stays on the page before)
            x=$((12 + i * 604 / 8 + 604 / 16))
            if [ $page = Battle ]; then want="pages:"; else want="pages:$page\$"; fi
            grep -q "gtouch $x 447: action 0 keys 0 view $want" "$GL" || { echo "FAIL $size: the pages' $page tab: $(grep "gtouch $x 447" "$GL")"; fail=1; }
            i=$((i + 1))
        done
    else
        echo "the GBA pages' panel test skipped (no Emerald ROM in GBA_ROMS)"
    fi
    # Pokémon Unbound (CFRU; GBA_HACKS, default ~/gba-companion/hacks): its pages take the panel too (2026-11-04: it
    # had only the old views), and switch with the menu
    UB=$(find "${GBA_HACKS:-$HOME/gba-companion/hacks}" -maxdepth 2 -name '*Unbound*.gba' 2>/dev/null | head -n 1)
    if [ -n "$UB" ]; then
        UL=$OUT/$size-gba-unbound.log
        "$HERE/banana-ui" --headless "$OUT/$size-ub-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
            --roms "$FX/roms" --data "$FX/data" --script "home 0; gamepanel 1 $UB; gbahost; gshot ub-pages; gtouch 600 28; gshot ub-game; gtouch 600 28; gshot ub-again" 2> "$UL" ||
            { echo "FAIL $size: banana-ui (Unbound's pages) exited $?"; fail=1; }
        grep -q "gbahost: ready Unbound view pages:" "$UL" || { echo "FAIL $size: Unbound's pages: $(grep -E 'gbahost|gba companion' "$UL" | head -n 3 | tr '\n' ' ')"; fail=1; }
        # (no save fed: the pages wait for it, their tabs not yet usable - the switch both ways)
        grep -q "gtouch 600 28: action 0 keys 0 view game" "$UL" || { echo "FAIL $size: Unbound's Menu: $(grep 'gtouch 600' "$UL" | head -1)"; fail=1; }
        grep -q "gtouch 600 28: action 0 keys 0 view pages:" "$UL" || { echo "FAIL $size: Unbound's icon: $(grep 'gtouch 600' "$UL" | tail -1)"; fail=1; }
    else
        echo "the Unbound panel test skipped (no Unbound ROM in GBA_HACKS)"
    fi
    # the game panel's on-screen keyboard (a computer's game: C64, ZX Spectrum): the Keys tile opens it, a key types,
    # Done brings the tiles back (BANANA_TEST_VKBD: the tile without a /dev/uinput device)
    KK=$OUT/$size-keys.log
    BANANA_TEST_VKBD=1 "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; gamepanel 1 /nonexistent.gba; gshot keys-tile; gtouch 576 360; gshot keys-page; gtouch 43 92; gshot keys-typed; gtouch 590 350; gshot keys-back" 2> "$KK" ||
        { echo "FAIL $size: banana-ui (panel keyboard) exited $?"; fail=1; }
    for s in keys-tile keys-page keys-typed keys-back; do
        [ -s "$OUT/$size-$s-bot.png" ] || { echo "FAIL $size: no $s picture"; fail=1; }
    done
    grep -q "gtouch 576 360: action 0 keys 1" "$KK" || { echo "FAIL $size: the Keys tile didn't open the keyboard"; fail=1; }
    grep -q "gtouch 590 350: action 0 keys 0" "$KK" || { echo "FAIL $size: Done didn't close the keyboard"; fail=1; }
    LX=$OUT/fixture-light; rm -rf "$LX"; cp -r "$FX/data" "$LX"; printf 'theme = light\nlanguage = zh-cn\n' >> "$LX/settings.conf"
    "$HERE/banana-ui" --headless "$OUT/$size-zh-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$LX" --script "$pkscript" 2> "$OUT/$size-pokemon-zh.log" || { echo "FAIL $size: banana-ui (Pokémon companion, light, zh-cn) exited $?"; fail=1; }
    for s in pk-wait pk-party pk-game pk-team pk-battle pk-none zh-pk-party zh-pk-game zh-pk-team zh-pk-battle; do
        f=$OUT/$size-$s-bot.png
        [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
        [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info: 2>/dev/null)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
    done
    # the game panel with the game companion (gamecomp.h; definitions from the companion data in tests/companions):
    # Castlevania's seven pages by their tabs with RetroArch's replies for each, a list row opened and closed, Menu (the
    # corner) to the menu, its icon and Back back to the companion, F to the menu; Golden Sun's party list; Tetris
    # Worlds (reference pages: nothing read); Emerald (the Pokémon companion's)
    glog=$OUT/$size-gamecomp.log
    tab() { echo "gtouch $((18 + 604 * $1 / $2 + 302 / $2)) 447"; }
    gcs="home 0; gcpanel 1 $HERE/tests/companions $OUT/gc-castlevania.gba; gshot gc-wait; gcfeed $OUT/gc-cv-status.txt; gshot gc-status"
    i=1; for pg in detail battle map bag collection progress; do
        gcs="$gcs; $(tab $i 7); gcfeed $OUT/gc-cv-$pg.txt; gshot gc-$pg"; i=$((i + 1))
    done
    gcs="$gcs; $(tab 4 7); gcfeed $OUT/gc-cv-bag.txt; gshot gc-bag2; gtouch 200 175; gshot gc-row; gtouch 200 175; gshot gc-row-back; gtouch 600 28; gshot gc-game"
    gcs="$gcs; gtouch 600 28; gbutton back; gbutton back; gbutton f; gbutton f"
    gcs="$gcs; gcpanel 1 $HERE/tests/companions $OUT/gc-goldensun.gba; gcfeed $OUT/gc-gs-status.txt; gshot gc-gs-status; $(tab 1 7); gcfeed $OUT/gc-gs-detail.txt; gshot gc-gs-detail"
    gcs="$gcs; gcpanel 1 $HERE/tests/companions $OUT/gc-tetris.gba; gcfeed -; gshot gc-tetris; gcpanel 1 $HERE/tests/companions $OUT/gc-emerald.gba"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "$gcs" 2> "$glog" || { echo "FAIL $size: banana-ui (game companion) exited $?"; fail=1; }
    gcheck() { grep -q "$1" "$glog" || { echo "FAIL $size: no '$1' (game companion)"; fail=1; }; }
    gcheck "gcpanel .*gc-castlevania.gba: companion Castlevania"
    gcheck "gcfeed .*gc-cv-status.txt: asked [1-6] .* seen 1"
    gcheck "gcpanel .*gc-goldensun.gba: companion Golden Sun"
    gcheck "gcfeed -: asked 0 () seen 1"
    gcheck "gcpanel .*gc-emerald.gba: companion none"
    gcheck "gtouch 600 28: action 0 keys 0 view game"
    gcheck "gtouch 600 28: action 0 keys 0 view gc:bag"
    gcheck "gbutton back: switched view game"
    gcheck "gbutton back: switched view gc:bag"
    gcheck "gbutton f: switched view game"
    gcheck "gbutton f: nothing view game"
    for s in gc-wait gc-status gc-detail gc-battle gc-map gc-bag gc-collection gc-progress gc-row gc-row-back gc-game gc-gs-status gc-gs-detail gc-tetris; do
        f=$OUT/$size-$s-bot.png
        [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
        [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info: 2>/dev/null)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
    done
    for pair in "gc-wait gc-status" "gc-status gc-detail" "gc-detail gc-map" "gc-map gc-bag" "gc-bag gc-row" "gc-row gc-row-back" "gc-collection gc-progress" "gc-progress gc-game" "gc-gs-status gc-gs-detail"; do
        a=${pair% *}; b=${pair#* }
        cmp -s "$OUT/$size-$a-bot.png" "$OUT/$size-$b-bot.png" && { echo "FAIL $size: $a and $b are the same picture (game companion)"; fail=1; }
    done
    # the menu's UX checks (the row's ends, the box art's frame, text on the accent, ...)
    . "$HERE/tests/ux.sh"
    # the first-time setup's slides and the first boot's arrival
    . "$HERE/tests/setup.sh"
    # each view drew something of its own (not the same frame again)
    # (a ROM not supported: the tiles have no tabs and a battle leaves them be, so pk-game, pk-team and pk-battle match)
    for pair in "pk-party pk-game" "pk-party zh-pk-party"; do
        a=${pair% *}; b=${pair#* }
        cmp -s "$OUT/$size-$a-bot.png" "$OUT/$size-$b-bot.png" && { echo "FAIL $size: $a and $b are the same picture"; fail=1; }
    done
    # Files (the shelf's tile): a card of its own (the fixture again) and a second card in /dev/shm when that is a
    # file system of its own (a move between the two then copies and deletes, as between the RG DS Plus's cards).
    # Copy to the second card, move back into gba, folders made and renamed by touch (a name refused), a paste over
    # names already there (Replace, Keep both, Skip), a copy beside itself, a card's own folder offered no Move or
    # Delete, a folder pasted into itself refused, a folder deleted with what is in it, a file too big for the room
    # refused before a byte, and a folder of 200 long names scrolled through within the settings' cache budget
    FM=$OUT/fm-$size; mlog=$OUT/$size-files.log; : > "$mlog"
    "$HERE/tests/fixture.sh" "$FM" >/dev/null
    SD2=$(mktemp -d /dev/shm/banana-sd2.XXXXXX 2>/dev/null || true)
    if [ -z "$SD2" ] || [ "$(stat -c %d "$SD2")" = "$(stat -c %d "$FM")" ]; then
        [ -n "$SD2" ] && rmdir "$SD2"
        SD2=$OUT/sd2-$size; rm -rf "$SD2"; mkdir -p "$SD2"
        echo "note $size: /dev/shm isn't a file system of its own here: the move between cards is a rename"
    fi
    run_fm() { BANANA_SD2="$SD2" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FM/roms" \
        --data "$FM/data" --script "$1" 2>> "$mlog" || { echo "FAIL $size: banana-ui (files) exited $?"; fail=1; }; }
    fcheck() { grep -q "$1" "$mlog" || { echo "FAIL $size: files: no '$1'"; fail=1; }; }
    fsame() { cmp -s "$1" "$2" || { echo "FAIL $size: files: $1 isn't $2"; fail=1; }; }
    fhas() { [ -e "$1" ] || { echo "FAIL $size: files: no $1"; fail=1; }; }
    fnot() { [ -e "$1" ] && { echo "FAIL $size: files: $1 is there"; fail=1; }; true; }
    N=$FM/roms/nds G=$FM/roms/gba
    # the cards; This card's root (data, roms) > roms (gb, gba, nds, snes) > nds; two games marked, copied, pasted on the second card
    run_fm "homeid files; press a; shot files-cards; press a; press down; press a; press down; press down; press a; shot files-folder; \
        press down; press y; press down; press y; press x; shot files-actions; press a; press b; press b; press b; press down; press a; \
        press x; press a; shot files-pasted"
    fcheck "press a: banana:files open"
    fcheck "files: Copied 2 files (8.0 KB) into Second SD card."
    fsame "$SD2/Banana Kart DS.nds" "$N/Banana Kart DS.nds"; fsame "$SD2/Monkey Puzzle League.nds" "$N/Monkey Puzzle League.nds"
    # both moved from the second card into gba (a file at a time between two file systems)
    run_fm "homeid files; press a; press down; press a; press y; press down; press y; press x; press down; press a; press b; press up; \
        press a; press down; press a; press down; press a; press x; press a; shot files-moved"
    fcheck "files: Moved 2 files (8.0 KB) into This card/roms/gba."
    fnot "$SD2/Banana Kart DS.nds"; fnot "$SD2/Monkey Puzzle League.nds"
    fsame "$G/Banana Kart DS.nds" "$N/Banana Kart DS.nds"; fsame "$G/Monkey Puzzle League.nds" "$N/Monkey Puzzle League.nds"
    # in gba: New folder "a:b" refused, then "rpg"; "x"; rpg renamed to x (taken: refused), then to y; a game renamed (.NDS)
    run_fm "homeid files; press a; press a; press down; press a; press down; press a; press x; press down; press down; press down; \
        press down; press a; $(key 2,0) press x; $(key 2,9) press x; $(key 3,4) press start; shot files-badname; press b; press b; press b; \
        $(key 1,3 1,9 2,4) press start; press x; press down; press down; press down; press down; press a; $(key 3,1) press start; \
        press up; press x; press down; press down; press a; press b; press b; press b; $(key 3,1) press start; press b; $(key 1,5) press start; \
        press down; press x; press down; press down; press a; press b; press b; press b; press x; $(key 3,5 2,2 2,1) press start"
    fcheck "files: new folder refused: A name can't have : in it"
    fcheck "files: Made the folder rpg."
    fcheck "files: rename refused: There is already something called x here."
    fcheck "files: Renamed rpg to y."
    fcheck "files: Renamed Banana Kart DS.nds to Banana Kart DS.NDS."
    fhas "$G/x"; fhas "$G/y"; fnot "$G/rpg"; fnot "$G/a:b"; fhas "$G/Banana Kart DS.NDS"
    # Peel Quest from nds into gba, where an older one is: Replace (A twice), then Keep both, then Skip
    echo old > "$G/Peel Quest.nds"
    run_fm "homeid files; press a; press a; press down; press a; press down; press down; press a; press down; press down; press down; \
        press x; press a; press b; press up; press a; press x; press a; shot files-clash; press down; press a; press a; \
        press x; press a; press a; press x; press a; press down; press down; press a"
    fsame "$G/Peel Quest.nds" "$N/Peel Quest.nds"; fsame "$G/Peel Quest (2).nds" "$N/Peel Quest.nds"; fnot "$G/Peel Quest (3).nds"
    fcheck "files: Nothing was pasted. 1 left as it was."
    # roms: gb (a system's folder) offered no Move, Rename or Delete; gba copied and pasted into itself: refused; in gba
    # the folder old deleted with what is in it; Orchard Tactics copied beside itself
    mkdir -p "$G/old/sub"; echo f > "$G/old/sub/f"; echo g > "$G/old/g"
    run_fm "homeid files; press a; press a; press down; press a; press x; press b; press down; press x; press a; press a; press x; press a; \
        press x; press down; press down; press down; press down; press a; press a; press down; press down; press down; press down; press x; \
        press down; press a; press x; press a"
    fcheck "files: actions for gb: Copy, New folder, Mark all"
    fcheck "files: paste refused: A folder can't go into itself"
    fcheck "files: Deleted 1 folder."
    fnot "$G/old"; fhas "$N/Peel Quest.nds"
    fsame "$G/Orchard Tactics (2).gba" "$G/Orchard Tactics.gba"
    # a file bigger than the second card's room: refused before a byte is written
    truncate -s 1T "$FM/roms/gb/big.gb"
    run_fm "homeid files; press a; press a; press down; press a; press a; press x; press a; press b; press b; press b; press down; press a; \
        press x; press a"
    fcheck "files: Not enough room: "
    fnot "$SD2/big.gb"; [ -z "$(ls -A "$SD2")" ] || { echo "FAIL $size: files: left on the second card: $(ls -A "$SD2")"; fail=1; }
    rm -f "$FM/roms/gb/big.gb"
    # 200 long names: the settings' cache stays within its budget, banana-ui's memory within 64 MB of where it was
    mkdir -p "$FM/long"
    for i in $(seq 100 299); do : > "$FM/long/$i Some Rather Long Game Title With A Subtitle - The Revenge of the Long File Names (Europe) (En,Fr,De,Es,It) (Rev 1).nds"; done
    steps=""; for i in $(seq 200); do steps="$steps press down; frame;"; done
    run_fm "homeid files; press a; press a; press down; press a; mem; $steps mem; shot files-long"
    awk '/mem: RSS/ { rss[++n] = $3; for (i = 1; i <= NF; i++) if ($i == "settings") { used = $(i + 4); budget = $(i + 8) } }
        END { if (n < 2 || used == "" || used + 0 > budget + 0 || rss[2] - rss[1] > 65536) { print "FAIL: files: cache " used " of " budget " MB, RSS " rss[1] " -> " rss[2] " kB"; exit 1 } }' "$mlog" \
        || { echo "FAIL $size: files: memory, see $mlog"; fail=1; }
    # a fresh card for the rest (fm2): a job on its thread, its page shot while it works and Y twice stopping it; RIGHT
    # never choosing an action; a 244-byte name copied; an empty folder copied and a folder merged said as one folder;
    # Mark all in roms moving or deleting only the user's own folder; SELECT leaving a rename; a Windows device name
    FM=$OUT/fm2-$size; mlog=$OUT/$size-files2.log; : > "$mlog"
    "$HERE/tests/fixture.sh" "$FM" >/dev/null
    rm -rf "$SD2"/* 2>/dev/null || true
    N=$FM/roms/nds G=$FM/roms/gba
    # in gba: X, down to Delete, RIGHT twice (as a held RIGHT repeats: a page down, to Mark all); B, RIGHT twice in the
    # folder (pages too): nothing deleted or copied
    run_fm "homeid files; press a; press a; press down; press a; press down; press a; press x; press down; press down; press down; \
        press right; press right; press b; press right; press right"
    fhas "$G/Orchard Tactics.gba"; grep -q "files: Deleted\|files: copy" "$mlog" && { echo "FAIL $size: files: RIGHT chose an action"; fail=1; }
    # Big.gba (256 MB, sparse) copied beside itself on its thread, slower than a card (100 ms a MiB: 25 s, longer than
    # a shot takes even in a sanitizer's build; Stop ends it within a block): its page shot while it works (the page
    # comes 300 ms after the first update since the paste: frame, then wait), Y twice
    truncate -s 256M "$G/Big.gba"
    BANANA_FILES_ASYNC=1 BANANA_FILES_PACE=100 run_fm "homeid files; press a; press a; press down; press a; press down; press a; press x; press a; \
        press x; press a; frame; wait 400; sleep 30; shot files-job; press y; press y; filesdone"
    fcheck "files: Stopped: 0 of 1 done."
    fnot "$G/Big (2).gba"; [ -z "$(ls -A "$G" | grep '^\.banana-')" ] || { echo "FAIL $size: files: a hidden copy left in gba"; fail=1; }
    rm -f "$G/Big.gba"
    long=$(printf 'A%.0s' $(seq 241)).gb; : > "$FM/roms/gb/$long"
    run_fm "homeid files; press a; press a; press down; press a; press a; press x; press a; press b; press b; press b; press down; press a; \
        press x; press a"
    fcheck "files: Copied 1 file into Second SD card."; fhas "$SD2/$long"
    mkdir "$G/empty"; mkdir -p "$N/pack" "$G/pack"; : > "$N/pack/a.nds"; : > "$N/pack/b.nds"
    run_fm "homeid files; press a; press a; press down; press a; press down; press a; press x; press a; press b; press b; press b; \
        press down; press a; press x; press a"
    fcheck "files: Copied 1 folder into Second SD card."; fhas "$SD2/empty"
    run_fm "homeid files; press a; press a; press down; press a; press down; press down; press a; press down; press x; press down; press a; \
        press b; press up; press a; press x; press a; press down; press a; press a"
    fcheck "files: Moved 1 folder into This card/roms/gba."; fhas "$G/pack/a.nds"; fnot "$N/pack"
    mkdir "$FM/roms/my-stuff"
    run_fm "homeid files; press a; press a; press down; press a; press x; press down; press down; press a; press x; press down; press down; \
        press a; press a"
    fcheck "files: actions for 5 items: Copy, Move, Delete, New folder, Unmark all"
    fcheck "files: Deleted 1 folder."; fnot "$FM/roms/my-stuff"; fhas "$FM/roms/gb"
    # (SELECT on the keyboard: back to the actions, the cursor on Rename; two down is New folder)
    run_fm "homeid files; press a; press a; press down; press a; press down; press a; press x; press down; press down; press a; press select; \
        press down; press down; press a; $(key 3,5 1,6 2,8) press start"
    fhas "$G/empty"; grep -q "files: Renamed" "$mlog" && { echo "FAIL $size: files: SELECT renamed"; fail=1; }
    fcheck "files: new folder refused: Windows keeps the name nul"
    # a swipe up that starts on a row (the fourth) scrolls a page (the sixth chosen), not a tap on that row
    mkdir -p "$FM/swipe"; for i in 00 01 02 03 04 05 06 07 08 09 10 11; do : > "$FM/swipe/f$i"; done
    run_fm "homeid files; press a; press a; press down; press down; press a; swipe 300 300 300 100; press x"
    fcheck "files: actions for f05:"
    # LEFT and RIGHT turn a page (5 rows), L and R go to the first and last rows: in swipe, from f00, RIGHT twice is f10,
    # R f11, LEFT f06, L f00 (X on each: its actions)
    run_fm "homeid files; press a; press a; press down; press down; press a; press right; press right; press x; press b; press r; press x; \
        press b; press left; press x; press b; press l; press x"
    for f in f10 f11 f06 f00; do fcheck "files: actions for $f:"; done
    # a systems.conf of the user's made before Files (no [files]): the tile is there all the same
    awk '/^\[files\]/ { skip = 1; next } /^\[/ { skip = 0 } !skip' "$HERE/../system/rootfs/etc/banana/systems.conf" > "$OUT/systems-nofiles.conf"
    nlog=$OUT/$size-nofiles.log
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --banana "$HERE/assets/banana" \
        --systems "$OUT/systems-nofiles.conf" --roms "$FM/roms" --data "$FM/data" --script "homeid files; press a" 2> "$nlog" \
        || { echo "FAIL $size: banana-ui (no [files]) exited $?"; fail=1; }
    grep -q "press a: banana:files open" "$nlog" || { echo "FAIL $size: no Files tile without [files] in systems.conf"; fail=1; }
    for s in files-cards files-folder files-actions files-pasted files-moved files-badname files-clash files-long files-job; do
        for p in top bot; do
            f=$OUT/$size-$s-$p.png
            [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
            [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
        done
    done
    case $SD2 in /dev/shm/*) rm -rf "$SD2" ;; esac
    # Files' servers (settings_servers.cpp), with banana-fetch itself (built when this computer has its libraries; the
    # top Makefile's test does it) and its test protocol, "dir", standing in for a server (a folder here; only with
    # BANANA_FETCH_TEST=1). Headless, the menu runs banana-fetch's runner to the end at once. A server's folder browsed,
    # two files marked and downloaded into the folder their type says (the zip unpacked, as asked; RIGHT on the server
    # logs in to nothing); a folder made and chosen through Files' own navigation (and a choice given up on); a file
    # copied on the server and pasted into a new folder of the card (not into banana/); an archive on the card unpacked
    # where it is; an option changed, a server added, a locked server's password typed; the connection lost with Wi-Fi
    # off (the folder back once it connects, B out of it meanwhile); a job's runner at work beside the menu (its
    # progress, the retry's countdown, X Stop and Y Cancel tapped); a server's folder of long names within the cache
    if [ -x "$HERE/banana-fetch" ]; then
        SV=$OUT/sv-$size; slog=$OUT/$size-servers.log; NAS=$OUT/nas-$size; SRUN=$OUT/srun-$size
        "$HERE/tests/fixture.sh" "$SV" >/dev/null
        rm -rf "$NAS" "$SRUN"; mkdir -p "$NAS/Games/nds" "$NAS/Games/gba" "$SRUN"; : > "$slog"
        head -c 70000 /dev/urandom > "$NAS/Games/nds/Alpha Quest.nds"
        head -c 1000 /dev/zero > "$NAS/Games/gba/Echo.gba"
        python3 - "$NAS/Games/nds/Beta Racer.zip" "$SV/Delta.zip" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('Beta Racer.nds', b'B' * 50000)
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('Delta/Delta.gba', b'D' * 30000)
PY
        printf '[locked]\nname = Locked\nprotocol = dir\nhost = %s\nuser = u\nremember = no\n\n[testnas]\nname = Test NAS\nprotocol = dir\nhost = %s\nguest = yes\nstart = /Games\n' \
            "$NAS" "$NAS" > "$SV/data/nas.conf"
        SV_SD2=""  # (the second card: set only where a scenario wants it)
        run_sv() { BANANA_SD2="$SV_SD2" BANANA_FETCH="$HERE/banana-fetch" BANANA_FETCH_TEST=1 BANANA_FETCH_TEST_FAST=1 BANANA_FETCH_TEST_PASSWORD=qwe BANANA_RUN="$SRUN" \
            "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --banana "$HERE/assets/banana" \
            --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$SV/roms" --data "$SV/data" --script "$1" 2>> "$slog" ||
            { echo "FAIL $size: banana-ui (servers) exited $?"; fail=1; }; }
        scheck() { grep -q "$1" "$slog" || { echo "FAIL $size: servers: no '$1'"; fail=1; }; }
        # (headless, a press the menu takes isn't followed by its update: "wait 1" lets banana-fetch's answer in)
        # one card: Files opens on its list all the same (the servers are in it), and B at the card's root comes back to
        # it; B there closes Files
        n=$(wc -l < "$slog")
        run_sv "homeid files; press a; shot sv-one-root; press a; shot sv-one-card; press b; shot sv-one-back; press b"
        tail -n +$((n + 1)) "$slog" | grep '^banana-ui: press b' | head -n 1 | grep -q 'settings result' &&
            tail -n +$((n + 1)) "$slog" | grep '^banana-ui: press b' | sed -n 2p | grep -q 'settings closed' ||
            { echo "FAIL $size: servers: with one card, B at its root didn't come back to Files' list"; fail=1; }
        # Files' list: This card, Locked, Test NAS (Add a server and Download options are START's). RIGHT on Test NAS twice
        # (a page down: it stays on the last row, and logs in to nothing), then A: its
        # /Games (gba, nds); in nds Alpha Quest.nds and Beta Racer.zip marked, X, Download: the folder by type (roms/nds),
        # Unpack archives (No: the DS plays zips) turned to Yes; START. B on the job's page comes back to nds, B up to
        # /Games, / and Files' list
        run_sv "homeid files; press a; shot sv-root; press down; press down; press right; press right; press a; wait 1; shot sv-browse; \
            press down; press a; wait 1; press y; press down; press y; press x; shot sv-actions; press a; press down; press right; shot sv-target; \
            press start; wait 1; wait 300; shot sv-status; fetchdone; shot sv-done; press b; wait 1; press b; wait 1; press b; wait 1; press b; shot sv-root-done"
        [ "$(grep -c 'servers: connected to Test NAS' "$slog")" = 1 ] || { echo "FAIL $size: servers: RIGHT on a server logged in"; fail=1; }
        scheck "servers: connected to Test NAS (DIR), home /"
        scheck "servers: /Games/nds: 2 entries"
        scheck "2 files from Test NAS into $SV/roms/nds$"
        scheck "notice: Downloaded: 2 files from Test NAS"
        scheck "servers: /: 1 entries"
        cmp -s "$NAS/Games/nds/Alpha Quest.nds" "$SV/roms/nds/Alpha Quest.nds" || { echo "FAIL $size: servers: Alpha Quest.nds wasn't downloaded"; fail=1; }
        [ -f "$SV/roms/nds/Beta Racer.nds" ] && cmp -s "$NAS/Games/nds/Beta Racer.zip" "$SV/roms/nds/Beta Racer.zip" ||
            { echo "FAIL $size: servers: Beta Racer.zip wasn't downloaded and unpacked, the zip kept"; fail=1; }
        printf 'target = /Games/nds\tdata:roms/nds\n' | grep -qxFf - "$SV/data/nas.conf" || { echo "FAIL $size: servers: the folder wasn't remembered"; fail=1; }
        # Files' list: Last download, This card, Locked, Test NAS... /Games/gba's Echo.gba, Download: the folder roms/gba;
        # A on it: Files on roms/gba, X makes Hacks (opened at once, empty), A chooses it; START. Then the same again: the folder
        # is Hacks (last time), and B from it up to the cards and once more gives the choice up
        run_sv "homeid files; press a; press down; press down; press down; press a; wait 1; press a; wait 1; press x; press a; press a; shot sv-pick; \
            press x; type Hacks; press start; shot sv-pick-new; press a; shot sv-picked; press start; wait 1; wait 300; fetchdone; press b; wait 1; \
            press x; press a; press a; press b; press b; press b; press b; press b; shot sv-pick-cancelled"
        scheck "files: Made the folder Hacks."
        scheck "files: folder chosen: $SV/roms/gba/Hacks$"
        scheck "1 files from Test NAS into $SV/roms/gba/Hacks$"
        scheck "files: no folder chosen"
        [ -f "$SV/roms/gba/Hacks/Echo.gba" ] || { echo "FAIL $size: servers: Echo.gba isn't in the folder chosen"; fail=1; }
        printf 'target = /Games/gba\tdata:roms/gba/Hacks\n' | grep -qxFf - "$SV/data/nas.conf" || { echo "FAIL $size: servers: the folder chosen wasn't remembered"; fail=1; }
        # the second card in (Files' list: Last download, This card, Second SD card, Locked, Test NAS...): Echo.gba again,
        # its folder Hacks as last time, chosen again in Files by A on its file (Echo.gba: A takes the folder shown, as Y),
        # and the Card row turned to the second card: the same folder there (made by the
        # download). The page's job done, START closes Files before the runner's word comes: its banner over the menu
        SV_SD2=$OUT/svsd2-$size; rm -rf "$SV_SD2"; mkdir -p "$SV_SD2"
        n=$(wc -l < "$slog")
        run_sv "homeid files; press a; press down; press down; press down; press down; press a; wait 1; press a; wait 1; press x; press a; \
            press a; press a; press down; press right; shot sv-card; press start; wait 1; wait 300; press start; shot sv-closed; fetchdone; shot sv-banner"
        scheck "1 files from Test NAS into $SV_SD2/roms/gba/Hacks$"
        tail -n +$((n + 1)) "$slog" | grep -q "files: folder chosen: $SV/roms/gba/Hacks$" ||
            { echo "FAIL $size: servers: A on a file didn't choose the folder shown"; fail=1; }
        [ -f "$SV_SD2/roms/gba/Hacks/Echo.gba" ] || { echo "FAIL $size: servers: Echo.gba isn't on the second card"; fail=1; }
        tail -n +$((n + 1)) "$slog" | grep -A 3 'press start: settings closed' | grep -q 'notice: Downloaded: Echo.gba' ||
            { echo "FAIL $size: servers: no banner for a job done with Files closed"; fail=1; }
        cmp -s "$OUT/$size-sv-closed-top.png" "$OUT/$size-sv-banner-top.png" && { echo "FAIL $size: servers: the banner isn't drawn over the menu"; fail=1; }
        printf 'target = /Games/gba\tsd2:roms/gba/Hacks\n' | grep -qxFf - "$SV/data/nas.conf" || { echo "FAIL $size: servers: the second card's folder wasn't remembered"; fail=1; }
        SV_SD2=""
        # Alpha Quest.nds copied (X, Copy) on the server; up and out to This card: Paste here in its banana folder (here
        # data) refused; on roms, X, New folder Downloads; in it, X, Paste here: the Download page on it, START
        run_sv "homeid files; press a; press down; press down; press down; press a; wait 1; press down; press a; wait 1; press a; press down; press a; \
            shot sv-copied; press b; wait 1; press b; wait 1; press b; wait 1; press up; press up; press a; press a; press x; press a; shot sv-banana; \
            press b; press down; press x; press down; press down; press a; type Downloads; press start; press a; press x; shot sv-paste; press a; \
            shot sv-paste-target; press start; wait 1; wait 300; fetchdone"
        scheck "servers: copy 1 from Test NAS /Games/nds"
        scheck "files: paste refused: Not into banana/"
        scheck "files: download 1 from Test NAS into $SV/Downloads$"
        cmp -s "$NAS/Games/nds/Alpha Quest.nds" "$SV/Downloads/Alpha Quest.nds" || { echo "FAIL $size: servers: the paste didn't download into Downloads"; fail=1; }
        ls "$SV/data" | grep -q 'Alpha' && { echo "FAIL $size: servers: something went into banana/"; fail=1; }
        # This card's root (data, Downloads, roms, Delta.zip): Delta.zip, X, Unpack...: the folder it is in, Delete the
        # archive after (Options' Ask) to Yes, START: its one folder unwrapped; B back to the card's folder, without it
        run_sv "homeid files; press a; press down; press a; press down; press down; press down; press x; press down; press down; press down; press down; \
            shot sv-unpack-action; press a; shot sv-unpack; press down; press right; press start; wait 1; wait 300; fetchdone; shot sv-unpacked; press b; shot sv-unpack-back"
        scheck "1 archive unpacked into $SV$"
        scheck "notice: Unpacked Delta.zip"
        [ "$(cat "$SV/Delta.gba" 2>/dev/null | wc -c)" = 30000 ] || { echo "FAIL $size: servers: Delta.zip wasn't unpacked on the card"; fail=1; }
        [ -e "$SV/Delta.zip" ] && { echo "FAIL $size: servers: Delta.zip wasn't deleted, as asked"; fail=1; }
        # two archives marked among other files (Packs: Notes.txt, One.zip, Two.zip): Unpack... takes the archives, one job
        mkdir -p "$SV/Packs"; echo notes > "$SV/Packs/Notes.txt"
        python3 - "$SV/Packs" <<'PY'
import sys, zipfile
for n in ('One', 'Two'):
    with zipfile.ZipFile(sys.argv[1] + '/' + n + '.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr(n + '.gba', n[0].encode() * 1000)
PY
        run_sv "homeid files; press a; press down; press a; press down; press down; press a; press down; press y; press down; press y; press x; \
            shot sv-multi-actions; press down; press down; press down; press a; shot sv-multi; press start; wait 1; wait 300; fetchdone; press b; shot sv-multi-back"
        scheck "files: actions for 2 items: Copy, Move, Delete, Unpack..., New folder, Mark all"
        scheck "2 archives unpacked into $SV/Packs$"
        scheck "notice: Unpacked 2 archives"
        [ "$(cat "$SV/Packs/One.gba" "$SV/Packs/Two.gba" 2>/dev/null | wc -c)" = 2000 ] || { echo "FAIL $size: servers: the two archives weren't unpacked"; fail=1; }
        # an archive with a password (7zz's): Unpack... looks into it, the keyboard asks; a wrong one asks again; the right
        # one unpacks it. Neither is in the log
        if command -v 7zz >/dev/null; then
            cp "$HERE/tests/archives/encrypted.7z" "$SV/Packs/"
            run_sv "homeid files; press a; press down; press a; press down; press down; press a; press x; press down; press down; press down; press down; \
                press a; press start; wait 1; shot sv-arcpw; type wrong; press start; wait 1; shot sv-arcpw-wrong; type Secret123; press start; wait 1; \
                wait 300; fetchdone; shot sv-arcpw-done"
            scheck "servers: inspect: password: "
            scheck "servers: inspect: wrong_password: "
            scheck "1 archive unpacked into $SV/Packs$"
            [ "$(cat "$SV/Packs/game.nds" 2>/dev/null | wc -c)" = 32768 ] || { echo "FAIL $size: servers: the archive with a password wasn't unpacked"; fail=1; }
            grep -q 'Secret123\|wrong$' "$slog" && { echo "FAIL $size: servers: a password is in the log"; fail=1; }
            ls "$SRUN"/*.apw >/dev/null 2>&1 && { echo "FAIL $size: servers: the archive's password file stayed in /run"; fail=1; }
            for s in sv-arcpw sv-arcpw-wrong sv-arcpw-done; do for p in top bot; do [ -s "$OUT/$size-$s-$p.png" ] || { echo "FAIL $size: no $s"; fail=1; }; done; done
        else
            echo "SKIP $size: servers: an archive with a password (no 7zz)"
        fi
        # START on Files' list: its settings (Add a server, Download options). Download options: Unpack after a download to
        # Always; B back to the settings, on Download options; Add a server: SFTP, its address typed (qwe), START saves it;
        # Locked: its password typed (qwe)
        run_sv "homeid files; press a; press start; shot sv-settings; press down; press a; press right; shot sv-options; press b; press up; press a; \
            press down; press right; press down; press a; type qwe; press start; shot sv-edit; press start; wait 1; shot sv-saved"
        grep -q '^files_unpack = always$' "$SV/data/settings.conf" || { echo "FAIL $size: servers: Download options didn't keep Unpack after a download"; fail=1; }
        grep -q '^host = qwe$' "$SV/data/nas.conf" && grep -q '^protocol = sftp$' "$SV/data/nas.conf" ||
            { echo "FAIL $size: servers: the server added isn't in nas.conf"; fail=1; }
        scheck "servers: server .* saved"
        run_sv "homeid files; press a; press down; press down; press a; shot sv-password; type qwe; press start; wait 1; shot sv-locked"
        scheck "servers: connected to Locked (DIR), home /"
        # the lid shut in a server's folder: Wi-Fi unloaded, back only a while after the lid opens. In nds the connection
        # is gone (the 3rd listing) and connecting again fails (the 2nd connection): SELECT reads the folder in vain, then
        # B connects again by itself and goes up to /Games. And with B first: Files' list, not nds for good
        export BANANA_FETCH_TEST_DROPLIST=3 BANANA_FETCH_TEST_OFFLINE=2
        n=$(wc -l < "$slog")
        run_sv "homeid files; press a; press down; press down; press down; press down; press a; wait 1; press down; press a; wait 1; \
            press select; wait 1; press b; wait 1; shot sv-reconnected"
        tail -n +$((n + 1)) "$slog" | grep -A 4 "servers: list: network: " | grep -q "servers: /Games: 2 entries" ||
            { echo "FAIL $size: servers: the folder didn't come back after connecting again failed"; fail=1; }
        n=$(wc -l < "$slog")
        run_sv "homeid files; press a; press down; press down; press down; press down; press a; wait 1; press down; press a; wait 1; \
            press b; wait 1; shot sv-unreachable; press b"
        tail -n +$((n + 1)) "$slog" | grep -A 2 "servers: list: network: " | grep -q "press b: settings closed" ||
            { echo "FAIL $size: servers: B didn't get out of the folder of a server that can't be reached"; fail=1; }
        unset BANANA_FETCH_TEST_DROPLIST BANANA_FETCH_TEST_OFFLINE
        # a job's runner at work beside the menu (started here, a piece every 100 ms, the connection cut at 1 MB): its row
        # first in Files' list; the job's page while it downloads (its two bars) and while it waits to try again; X Stop
        # tapped twice stops it, its part and its job kept (the part shown as downloading, nothing to do with it); then Y
        # Cancel tapped twice deletes both. ("sleep": real time, for the runner)
        head -c 3000000 /dev/urandom > "$NAS/Games/nds/Gamma Big.nds"
        JOB=$SV/data/downloads/20990101-000000-1.job
        printf 'title = Gamma Big.nds\nserver = testnas\nunpack = no\ntemp_root = %s\nget\t3000000\t/Games/nds/Gamma Big.nds\t%s\n' "$SV" "$SV/roms/nds/Gamma Big.nds" > "$JOB"
        BANANA_DATA="$SV/data" BANANA_RUN="$SRUN" BANANA_FETCH_TEST=1 BANANA_FETCH_TEST_DELAY=100 BANANA_FETCH_TEST_CUT=1000000 "$HERE/banana-fetch" run 2>> "$slog" & rp=$!
        upto() { i=0; until grep -q "^$1 " "$SRUN/fetch/status" 2>/dev/null || [ $i -ge 100 ]; do sleep 0.1; i=$((i + 1)); done; }
        upto get
        run_sv "homeid files; press a; shot sv-job-row; press a; shot sv-progress"
        upto retry
        run_sv "homeid files; press a; press a; shot sv-retry; touch 1 180 442; shot sv-stop; touch 1 180 442; sleep 1500; wait 600; shot sv-stopped"
        wait $rp || true
        grep -q '^stopped' "$SRUN/fetch/status" && [ -f "$JOB" ] && [ -s "$SV/roms/nds/Gamma Big.nds.part" ] ||
            { echo "FAIL $size: servers: X Stop (tapped) didn't stop the download, its part and job kept: $(cat "$SRUN/fetch/status")"; fail=1; }
        # (This card: data, Downloads, Packs, roms; roms: gb, gba, nds; nds: media, Alpha Quest.nds, Banana Kart DS.nds,
        # Beta Racer.nds, Beta Racer.zip, Gamma Big.nds.part)
        run_sv "homeid files; press a; press down; press a; press down; press down; press down; press a; press down; press down; press a; \
            press down; press down; press down; press down; press down; shot sv-part; press x"
        scheck "files: actions for This card/roms/nds: New folder, Mark all"
        run_sv "homeid files; press a; press a; touch 1 180 442; shot sv-cancel; touch 1 180 442; wait 1; shot sv-cancelled"
        scheck "servers: $JOB cancelled"
        [ ! -e "$JOB" ] && [ ! -e "$SV/roms/nds/Gamma Big.nds.part" ] || { echo "FAIL $size: servers: Y Cancel (tapped) left the job or its part"; fail=1; }
        cmp -s "$OUT/$size-sv-progress-top.png" "$OUT/$size-sv-retry-top.png" && { echo "FAIL $size: servers: the retry's countdown looks like the progress"; fail=1; }
        # a server's folder of long names scrolled through (DOWN, then a frame, as the device draws it), on a card of its
        # own: the settings' texture cache keeps to its budget, and banana-ui's memory with it
        NAMES=$OUT/names-$size; rm -rf "$NAMES"; mkdir -p "$NAMES/nas" "$NAMES/data" "$NAMES/run" "$NAMES/roms"
        i=1; while [ $i -le 200 ]; do : > "$NAMES/nas/$i - Mystery Dungeon - Explorers of the Long Name, Special Edition (Europe) (En,Fr,De,Es,It) (Rev 1).nds"; i=$((i + 1)); done
        printf '[names]\nname = Names\nprotocol = dir\nhost = %s\nguest = yes\n' "$NAMES/nas" > "$NAMES/data/nas.conf"
        S=""; i=1; while [ $i -lt 200 ]; do S="$S press down; frame;"; i=$((i + 1)); done
        n=$(wc -l < "$slog")
        BANANA_FETCH="$HERE/banana-fetch" BANANA_FETCH_TEST=1 BANANA_RUN="$NAMES/run" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size \
            --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$SV/roms" --data "$NAMES/data" \
            --script "homeid files; press a; press down; press a; wait 1; frame; mem; $S mem; shot sv-names" 2>> "$slog" ||
            { echo "FAIL $size: banana-ui (a server's folder of long names) exited $?"; fail=1; }
        scheck "servers: /: 200 entries"
        m0=$(tail -n +$((n + 1)) "$slog" | grep 'mem: RSS' | head -n 1); m1=$(tail -n +$((n + 1)) "$slog" | grep 'mem: RSS' | tail -n 1)
        if [ -z "$m0" ] || [ "$m0" = "$m1" ]; then echo "FAIL $size: servers: no mem lines from the folder of long names"; fail=1
        else
            kb() { echo "$1" | sed 's/.*RSS[^0-9]*\([0-9]*\) kB.*/\1/'; }
            grown=$(( ($(kb "$m1") - $(kb "$m0")) / 1024 ))
            [ $grown -lt 64 ] || { echo "FAIL $size: servers: 200 long names scrolled through took $grown MB more"; fail=1; }
            echo "$m1" | awk '{ sub(/.*settings cache /, ""); exit !($3 <= $7) }' ||
                { echo "FAIL $size: servers: the settings' texture cache went past its budget: ${m1##*settings cache }"; fail=1; }
        fi
        for s in sv-one-root sv-one-card sv-one-back sv-card sv-closed sv-banner sv-multi-actions sv-multi sv-multi-back sv-root sv-browse sv-actions sv-target sv-status sv-done sv-root-done sv-pick sv-pick-new sv-picked sv-pick-cancelled sv-copied \
            sv-banana sv-paste sv-paste-target sv-unpack-action sv-unpack sv-unpacked sv-unpack-back sv-settings sv-options sv-edit sv-saved sv-password \
            sv-locked sv-reconnected sv-unreachable sv-job-row sv-progress sv-retry sv-stop sv-stopped sv-part sv-cancel sv-cancelled sv-names; do
            for p in top bot; do
                f=$OUT/$size-$s-$p.png
                [ -s "$f" ] || { echo "FAIL $size: no $f"; fail=1; continue; }
                [ "$(convert "$f" -format '%[fx:standard_deviation>0.01]' info:)" = 1 ] || { echo "FAIL $size: $f is blank"; fail=1; }
            done
        done
    else
        echo "SKIP $size: Files' servers (no ui/banana-fetch: make -C ui banana-fetch, with libcurl, libssh2 and OpenSSL's dev packages)"
    fi
    # Bshare's pages (settings_bshare.cpp) against a stand-in helper (its arguments noted, a send's state written): a
    # device's request accepted into a folder chosen on the card (Location), a game in roms/gb (the first folder) sent
    # to a device seen, Options' Receive when closed turned to Ask
    blog=$OUT/$size-bshare.log; BRUN=$OUT/bsrun
    rm -rf "$BRUN"; mkdir -p "$BRUN"; : > "$blog"; sed -i '/^bshare_/d' "$FX/data/settings.conf"
    printf '#!/bin/sh\necho "$@" >> "%s/args"\n[ "$1" = send ] && printf "sending\\tMy Mac\\t1\\t2\\t500\\t1000\\n" > "%s/bshare-send"\nexit 0\n' "$BRUN" "$BRUN" > "$BRUN/helper"
    chmod +x "$BRUN/helper"
    printf 'id\tabc123\nfrom\tPixel 8\nmodel\tPixel\nfiles\t3\nbytes\t12400000\nfirst\tPokemon Emerald.gba\n' > "$BRUN/bshare-request"
    printf 'mac-fp\t10.0.0.5\t53317\thttps\tMy Mac\tMacBook\tdesktop\t1\nph-fp\t10.0.0.6\t53317\thttps\tPixel 8\tPixel\tmobile\t1\n' > "$BRUN/bshare-peers"
    run_bs() { BANANA_BSHARE="$BRUN/helper" BSHARE_RUN="$BRUN" "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --script "$1" 2>> "$blog" ||
        { echo "FAIL $size: banana-ui (bshare) exited $?"; fail=1; }; }
    # a request there as the app opens: its Receive page at Accept; Location: the card itself, chosen; then Accept
    run_bs "homeid bshare; shot bs-tile; press a; wait 1; shot bs-request; press down; press down; press a; shot bs-location; press a; shot bs-card; \
        press a; shot bs-located; press up; press up; press a; wait 1; shot bs-accepted"
    grep -q "press a: banana:bshare open" "$blog" || { echo "FAIL $size: bshare: the tile didn't open its page"; fail=1; }
    grep -q "^accept abc123 $FX$" "$BRUN/bshare-answer" 2>/dev/null || { echo "FAIL $size: bshare: no accept into the card ($(cat "$BRUN/bshare-answer" 2>/dev/null))"; fail=1; }
    rm -f "$BRUN/bshare-request"
    # Send: Device (My Mac), Files (roms/gb's game, A picks it), START done, START sends; then Options' Receive when
    # closed to Ask
    run_bs "homeid bshare; press a; wait 1; shot bs-home; press down; press a; shot bs-send; press a; shot bs-devices; press a; \
        press down; press a; press a; press down; press a; press a; press a; shot bs-files; press start; shot bs-send-ready; press start; wait 1; \
        shot bs-status; press b; press b; press down; press a; press right; shot bs-options; press down; press a; shot bs-options-pin"
    for i in $(seq 30); do grep -q "^send " "$BRUN/args" && break; sleep 0.1; done    # (the helper started on its own)
    grep -q "^send mac-fp $FX/roms/gb/Pocket Peel.gb$" "$BRUN/args" || { echo "FAIL $size: bshare: no send to My Mac: $(cat "$BRUN/args")"; fail=1; }
    grep -q '^bshare_receive = ask$' "$FX/data/settings.conf" || { echo "FAIL $size: bshare: Options' Receive when closed didn't turn to Ask"; fail=1; }
    grep -q '^bshare_require_pin = on$' "$FX/data/settings.conf" && grep -Eq '^bshare_pin = [0-9]{4}$' "$FX/data/settings.conf" ||
        { echo "FAIL $size: bshare: Options' Require PIN didn't turn on with a PIN: $(grep '^bshare_' "$FX/data/settings.conf")"; fail=1; }
    grep -q "^serve$" "$BRUN/args" || { echo "FAIL $size: bshare: the helper wasn't started to serve"; fail=1; }
    sed -i '/^bshare_/d' "$FX/data/settings.conf"
    # a device that asks for a PIN (LocalSend's Require PIN): the helper says "pin", the keyboard comes up on its own,
    # the PIN typed and START: the same file sent again with it
    : > "$BRUN/args"; rm -f "$BRUN/bshare-send"
    printf '#!/bin/sh\necho "$@" >> "%s/args"\nif [ "$1" = send ] && [ "$2" = --pin ]; then printf "done\\tMy Mac\\t1\\t1\\t1000\\t1000\\n" > "%s/bshare-send"; elif [ "$1" = send ]; then printf "pin\\tMy Mac\\t0\\t1\\t0\\t1000\\n" > "%s/bshare-send"; fi\nexit 0\n' "$BRUN" "$BRUN" "$BRUN" > "$BRUN/helper"
    run_bs "homeid bshare; press a; wait 1; shot bs-pin-home; press down; press a; shot bs-pin-send; press a; shot bs-pin-devices; press a; \
        press down; press a; press a; press down; press a; press a; press a; shot bs-pin-files; press start; shot bs-pin-ready; press start; wait 1; \
        shot bs-pin-status; sleep 800; shot bs-pin; type 4242; press start; sleep 800; shot bs-pin-sent"
    for i in $(seq 30); do grep -q "^send --pin" "$BRUN/args" && break; sleep 0.1; done
    grep -q "^send mac-fp $FX/roms/gb/Pocket Peel.gb$" "$BRUN/args" && grep -q "^send --pin 4242 mac-fp $FX/roms/gb/Pocket Peel.gb$" "$BRUN/args" ||
        { echo "FAIL $size: bshare: the PIN wasn't asked for and sent: $(cat "$BRUN/args")"; fail=1; }
    sed -i '/^bshare_/d' "$FX/data/settings.conf"
    # settings.conf values not in their lists are put back to the defaults at start (the lists of allowed values were
    # read on past their ends: "accent = on" or "nds_emulator = off" could pass, the next list's values, or the menu crash)
    vlog=$OUT/$size-values.log
    sed -i '/^accent = /d; /^nds_emulator = /d' "$FX/data/settings.conf"
    printf 'accent = on\nnds_emulator = off\n' >> "$FX/data/settings.conf"
    "$HERE/banana-ui" --headless "$OUT/$size-values-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --script "home 0" 2> "$vlog" ||
        { echo "FAIL $size: banana-ui (invalid settings) exited $?"; fail=1; }
    grep -q '^accent = yellow$' "$FX/data/settings.conf" || { echo "FAIL $size: an invalid accent kept: $(grep '^accent' "$FX/data/settings.conf")"; fail=1; }
    grep -q '^nds_emulator = superdrastic$' "$FX/data/settings.conf" || { echo "FAIL $size: an invalid DS emulator kept: $(grep '^nds_emulator' "$FX/data/settings.conf")"; fail=1; }
    grep 'bench:' "$log" | sed "s/^banana-ui: /$size /"
    # the game panel with an emulator's RetroAchievements block (the universal companion's tier 0: rich presence and the
    # achievements closest to done, from BananaFront's rcheevos through the shared memory)
    printf 'state 3\ngame 0\nrp Lv 23 Charmeleon, Viridian Forest, 3 badges\nnear 101 68 34/50 Collect 50 coins in World 1\nnear 102 40 2/5 Beat every boss without a hit\n' > "$OUT/ra1.txt"
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; gamepanel 1 /nonexistent.gba; rablock $OUT/ra1.txt; gshot ra-block" 2> "$OUT/$size-rablock.log" ||
        { echo "FAIL $size: banana-ui (RA block) exited $?"; fail=1; }
    # the game panel's save states (tier 0): a tap on the achievements box opens them, a slot tapped twice loads it
    SD=$OUT/states-$size; mkdir -p "$SD"; echo x > "$SD/test.state"; echo y > "$SD/test.state3"
    convert -size 240x160 xc:'#3a8a4a' "$SD/test.state3.png" 2>/dev/null
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$FX/roms" --data "$FX/data" --script "home 0; gstates $SD; gamepanel 1 /x.gba; gtouch 300 150; gtouch 400 150; gshot states-sel; gtouch 400 150" 2> "$OUT/$size-states.log" ||
        { echo "FAIL $size: banana-ui (save states) exited $?"; fail=1; }
    grep -q "gtouch 400 150: action 6" "$OUT/$size-states.log" || { echo "FAIL $size: slot 3 tapped twice didn't load it"; fail=1; }
    grep -q "rablock .*: state 3 rp 'Lv 23 Charmeleon, Viridian Forest, 3 badges' near 2" "$OUT/$size-rablock.log" || { echo "FAIL $size: the RA block wasn't read"; fail=1; }
    [ "$(convert "$OUT/$size-ra-block-bot.png" -format '%[fx:standard_deviation>0.01]' info: 2>/dev/null)" = 1 ] || { echo "FAIL $size: the RA block panel is blank"; fail=1; }
done
# updates over the air (#69): the update script against a stand-in for GitHub, and the Update page
OUT="$OUT" "$HERE/tests/ota.sh" || fail=1
OUT="$OUT" bash "$HERE/tests/update-apply.sh" || fail=1
# home server sync (banana-sync) against a stand-in RomM and, when its source is here, the real Romhost
OUT="$OUT" "$HERE/tests/sync.sh" || fail=1
# the flight recorder's part in banana-ui: with /run/banana/recording there, its events go to the recorder's socket
# (a stand-in for bananad here): Settings opened, a group, a setting changed (old -> new), closed, a library
# (Settings is a grid of tiles now: R and A open Other systems, Right its Buttons page; three B's close it, two left it
# open on the grid, so the recorder had nothing more to send: it lost no lines)
if [ -w /run ] || [ -w /run/banana ]; then
    mkdir -p /run/banana; rm -f /run/banana/recorder.sock; : > /run/banana/recording
    python3 -I - "$OUT/recorder.txt" <<'PY' &
import socket, sys, time
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); s.bind('/run/banana/recorder.sock'); s.settimeout(0.5)
out, end = open(sys.argv[1], 'w'), time.time() + 20
while time.time() < end:
    try: out.write(s.recv(400).decode() + '\n'); out.flush()
    except socket.timeout: pass
PY
    L=$!; sleep 0.5
    "$HERE/banana-ui" --headless "$OUT/rec-" --size 640x480 --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "home 0; press start; press r; press a; press right; press left; press b; press b; press b; press a; wait 300" 2> "$OUT/rec.log" ||
        { echo "FAIL: banana-ui (recorder) exited $?"; fail=1; }
    sleep 0.5; kill $L 2>/dev/null; rm -f /run/banana/recording /run/banana/recorder.sock
    R=$OUT/recorder.txt
    # (the Developer options page and Settings' own events are not in this port: the menu's screens, a game, Settings closed)
    for want in "settings	closed" "menu	library: "; do
        grep -qF "$want" "$R" || { echo "FAIL: the recorder: no '$want' ($(tr '\n' '|' < "$R"))"; fail=1; }
    done
fi
# an SVG gamelist picture (ROCKNIX's Tools list draws its tiles from SVGs): the first scan has ImageMagick draw it to
# <data>/cache/svg in the background, the next one shows it as the game's box (red with a white middle)
if command -v magick >/dev/null 2>&1; then
    VX=$OUT/svg-fx; rm -rf "$VX"; "$HERE/tests/fixture.sh" "$VX" >/dev/null; echo "setup 2" > "$VX/data/setup-done"
    mkdir -p "$VX/roms/gba/images"
    printf '<svg xmlns="http://www.w3.org/2000/svg" width="200" height="200"><rect width="200" height="200" fill="#c03"/><circle cx="100" cy="100" r="60" fill="#fff"/></svg>\n' > "$VX/roms/gba/images/t.svg"
    printf '<?xml version="1.0"?>\n<gameList><game><path>./Orchard Tactics.gba</path><name>SVG Test</name><image>./images/t.svg</image></game></gameList>\n' > "$VX/roms/gba/gamelist.xml"
    for pass in 1 2; do
        "$HERE/banana-ui" --headless "$OUT/svg$pass-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
            --roms "$VX/roms" --data "$VX/data" --script "home 0; search svg; press start; wait 1; shot box" 2> "$OUT/svg$pass.log" || { echo "FAIL svg: banana-ui exited $?"; fail=1; }
        [ $pass = 1 ] && for i in 1 2 3 4 5 6 7 8 9 10; do ls "$VX/data/cache/svg/"*.png >/dev/null 2>&1 && break; sleep 0.5; done
    done
    ls "$VX/data/cache/svg/"*.png >/dev/null 2>&1 || { echo "FAIL svg: no PNG drawn from the SVG in data/cache/svg"; fail=1; }
    reds=$(convert "$OUT/svg2-box-top.png" -fuzz 12% -fill black +opaque '#cc0033' -fill white -opaque '#cc0033' -format '%[fx:int(mean*1000)]' info: 2>/dev/null)
    [ "${reds:-0}" -gt 5 ] || { echo "FAIL svg: the SVG's picture isn't on the top screen (red share $reds/1000)"; fail=1; }
    # a run that only takes a picture (BANANA_NO_SVG: Settings' theme thumbnails, each with a data folder of its own)
    # draws no SVG: 24 themes each converting every Tools icon in the background put the Thor's load at 24 (2026-12-01)
    rm -rf "$VX/data/cache/svg"
    BANANA_NO_SVG=1 "$HERE/banana-ui" --headless "$OUT/svg3-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$VX/roms" --data "$VX/data" --script "home 0; search svg; press start; wait 1; shot box" 2> "$OUT/svg3.log" || { echo "FAIL svg: banana-ui (BANANA_NO_SVG) exited $?"; fail=1; }
    sleep 3
    ls "$VX/data/cache/svg/"*.png >/dev/null 2>&1 && { echo "FAIL svg: BANANA_NO_SVG still drew the SVG"; fail=1; }
else
    echo "svg test skipped (no magick)"
fi

# search: a word with a genre's spelling of its own ("rpg": role playing) finds the genre and a game with the word in its name
SX=$OUT/search-fx; "$HERE/tests/fixture.sh" "$SX" >/dev/null
cp "$SX/roms/snes/Super Smoothie World.sfc" "$SX/roms/snes/Super Mario RPG (USA).sfc"
printf '<gameList><game><path>./Super Smoothie World.sfc</path><name>Super Smoothie World</name><genre>Role Playing Game</genre></game></gameList>\n' > "$SX/roms/snes/gamelist.xml"
for qn in "rpg:2" "mario rpg:1" "smoothie rpg:1" "shmup:0" "nosuchgame rpg:0"; do
    q=${qn%:*}
    "$HERE/banana-ui" --headless "$OUT/search-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$SX/roms" --data "$SX/data" --script "home 0; search $q; press start" 2> "$OUT/search.log" || { echo "FAIL: banana-ui (search $q) exited $?"; fail=1; }
    grep -q "search \"$q\": shelf 0, ${qn##*:} games" "$OUT/search.log" || { echo "FAIL: search \"$q\" (wanted ${qn##*:}): $(grep 'search "' "$OUT/search.log")"; fail=1; }
done
# a running game found again (findGame, what the Home menu's "back to the game" and a game's end go by): by its shelf
# and its file after another shelf was opened and after the card was read again, and one started from the search's
# shelf on its own system's once the search is cleared
"$HERE/banana-ui" --headless "$OUT/findgame-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$SX/roms" --data "$SX/data" --script "lib 0 2; mark; lib 3 0; findgame; rescan; findgame; \
        search smoothie; press start; mark; findgame; rescan; findgame; search ; press start; findgame; rescan; findgame" 2> "$OUT/findgame.log" || { echo "FAIL: banana-ui (findgame) exited $?"; fail=1; }
FM1=$(grep -m1 '^banana-ui: mark: ' "$OUT/findgame.log" | sed 's/^banana-ui: mark: shelf \([^,]*\), \(.*\)$/\1|\2/')
case "$FM1" in search\|*|*\|) echo "FAIL: findgame: the script's first game is not one on a system's shelf ($FM1)"; fail=1 ;; esac
# (the third game of its shelf: an index that only its own shelf gives)
[ "$(grep -c "^banana-ui: findgame: shelf ${FM1%%|*}, game 2, ${FM1#*|}\$" "$OUT/findgame.log")" = 2 ] ||
    { echo "FAIL: findgame: not found again on its shelf after another was opened and after a rescan: $(grep -m2 'findgame: ' "$OUT/findgame.log" | tr '\n' '|')"; fail=1; }
[ "$(grep -c '^banana-ui: findgame: shelf search, game 0, .*/snes/Super Smoothie World\.sfc$' "$OUT/findgame.log")" = 2 ] ||
    { echo "FAIL: findgame: a game of the search's shelf not found there (and after a rescan)"; fail=1; }
[ "$(grep -c '^banana-ui: findgame: shelf snes, game [0-9]*, .*/snes/Super Smoothie World\.sfc$' "$OUT/findgame.log")" = 2 ] ||
    { echo "FAIL: findgame: the search cleared, its game not found on its system's shelf: $(grep 'findgame: ' "$OUT/findgame.log" | tail -2 | tr '\n' '|')"; fail=1; }
if grep -q 'findgame: gone' "$OUT/findgame.log"; then echo "FAIL: findgame: a game that is there counted as gone"; fail=1; fi
# a DS game's icon, cached per file: two games of one name in two folders each show their own, and a ROM replaced
# under its name gets its own again
IX=$OUT/icons-fx; "$HERE/tests/fixture.sh" "$IX" >/dev/null
mkdir -p "$IX/roms/nds/A" "$IX/roms/nds/B"
python3 -I -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); open(sys.argv[2], "wb").write(z.read([n for n in z.namelist() if n.endswith(".nds")][0]))' \
    "$IX/roms/nds/Yellow Planet [!].zip" "$IX/roms/nds/B/Game.nds"
mv "$IX/roms/nds/Peel Quest.nds" "$IX/roms/nds/A/Game.nds"
irun() { "$HERE/banana-ui" --headless "$OUT/icons-" --size 640x480 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$IX/roms" --data "$IX/data" --script "$1" 2>> "$OUT/icons.log" || { echo "FAIL: banana-ui (icons) exited $?"; fail=1; }; }
irun "homeid nds; press a; wait 2400; shot a; press right; wait 2400; shot b; press right; wait 2400; shot c; press right; wait 2400; shot d"
icn() { find "$IX/data/cache/icons" -name "Game.nds*" $1 | wc -l; }
[ "$(icn)" = 2 ] && [ "$(icn -empty)" = 1 ] || { echo "FAIL: icons: A/Game.nds and B/Game.nds share a cached icon: $(ls -s "$IX/data/cache/icons" | tr '\n' ' ')"; fail=1; }
cp "$IX/roms/nds/B/Game.nds" "$IX/roms/nds/A/Game.nds"; touch -d '2001-01-01' "$IX/roms/nds/A/Game.nds"
irun "homeid nds; press a; wait 2400; shot a; press right; wait 2400; shot b; press right; wait 2400; shot c; press right; wait 2400; shot d"
[ "$(icn '! -empty')" = 2 ] || { echo "FAIL: icons: a ROM replaced under its name kept the old one's (no) icon: $(ls -s "$IX/data/cache/icons" | tr '\n' ' ')"; fail=1; }
# a layout theme's absurd numbers (a text's size and spacing, its lines, a shadow's blur, a list's count) draw
# nothing much, and never take the menu down (a 1e6 px text asked for terabytes)
BT2=$OUT/bad-theme.json
sed -e 's/"text": "{sys.played}", "font": "inter-bold", "size": 20/"text": "{sys.played}", "font": "inter-bold", "size": 1e6/' \
    -e 's/"text": "{upper(sys.maker)}", "size": 13, "spacing": 2/"text": "{upper(sys.maker)}", "size": "=1e308", "spacing": 1e6, "maxLines": 1e300, "wrap": true/' \
    -e 's/"blur": 14/"blur": 1e300/' -e 's/"fit": "pixelContain", "x": 320, "y": 150, "w": 128, "h": 128/"fit": "pixelContain", "x": 320, "y": 150, "w": 1e6, "h": 1e6/' \
    -e 's/"text": "{clock}", "font": "inter-semibold", "size": 15/"text": "{clock}", "font": "inter-semibold", "size": -5/' "$HERE/../system/rootfs/usr/share/banana/themes/canvas.json" > "$BT2"
[ "$(grep -c '1e6\|1e300' "$BT2")" -ge 3 ] || { echo "FAIL: bad theme: the sed didn't apply"; fail=1; }
"$HERE/banana-ui" --headless "$OUT/badtheme-" --size 640x480 --assets "$HERE/assets/rnds" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --theme "$BT2" \
    --script "home 0; wait 300; shot home; press a; wait 300; shot lib; wait 1" 2> "$OUT/badtheme.log" ||
    { echo "FAIL: a theme's absurd numbers took the menu down (exit $?): $(grep -m1 -i 'terminate\|error' "$OUT/badtheme.log")"; fail=1; }
BT3=$OUT/bad-range.json
sed -e 's/"count": 12,/"count": 1e300, "loop": true,/' -e 's/"range": 64/"range": 1e9/' "$HERE/../system/rootfs/usr/share/banana/themes/swiss-poster.json" > "$BT3"
timeout 60 "$HERE/banana-ui" --headless "$OUT/badrange-" --size 640x480 --assets "$HERE/assets/rnds" --banana "$HERE/assets/banana" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" --theme "$BT3" \
    --script "home 0; wait 300; shot home; wait 1" 2> "$OUT/badrange.log" || { echo "FAIL: a theme's list of 1e300 items took the menu down (exit $?)"; fail=1; }
# what the player named is drawn as it is: a language whose lines match the fixture's game titles, file names, a
# network's and a Bluetooth device's names ("Peel %s", "Split %s", "Office", "Cafe Free", "Wireless Controller") must
# draw every one of these screens exactly as English does (the translator once made "Keep Calm" "Säilytä Calm")
VX=$OUT/verbatim; rm -rf "$VX"; mkdir -p "$VX/assets/lang" "$VX/assets/rnds"; ln -s "$HERE/assets/rnds/"* "$VX/assets/rnds/"	# (rnds/../lang: the test's)
printf '#: language = Test\n#: translated-by = nobody\nmenu\t\tPeel %%s\tZZ %%s\nmenu\t\tSplit %%s\tZZ %%s\nsettings\t\tPeel %%s\tZZ %%s\nsettings\t\tOffice\tZZ\nsettings\t\tCafe Free\tZZ\nsettings\t\tWireless Controller\tZZ\n' > "$VX/assets/lang/xx.tsv"
for l in en xx; do
    "$HERE/tests/fixture.sh" "$VX/fx-$l" >/dev/null
    printf 'language = %s\n' $l >> "$VX/fx-$l/data/settings.conf"
    # (one fixed time for both languages' runs: a minute turning between them changed the clock in the status bar)
    vrun() { BANANA_NOW=1767225600 BANANA_WIFI="$HERE/tests/fake-wifi.sh" FAKE_WIFI_CONF="$VX/wifi-$l.conf" BANANA_BLUETOOTH="$HERE/tests/fake-bluetooth.sh" FAKE_BT="$VX/bt-$l" \
        "$HERE/banana-ui" --headless "$VX/$l-" --size 640x480 --assets "$VX/assets/rnds" --banana "$HERE/assets/banana" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$VX/fx-$l/roms" --data "$VX/fx-$l/data" "$@" 2>> "$VX/$l.log" ||
        { echo "FAIL: banana-ui (verbatim, $l) exited $?"; fail=1; }; }
    vrun --script "homeid nds; press a; wait 2400; press right; press right; wait 2400; shot lib; press right; wait 2400; shot lib2; press x; shot page"
    vrun --theme "$HERE/../system/rootfs/usr/share/banana/themes/canvas.json" --script "homeid nds; press a; wait 1000; press down; press down; wait 1000; shot llib"
    vrun --script "homeid files; press a; press a; press down; press a; press down; press down; press a; shot folder"
    vrun --script "home 0; press start; press r; press r; press r; press a; press down; press a; wait 2500; shot wifi"
    vrun --script "home 0; press start; press r; press r; press r; press a; press down; press down; press a; press right; wait 300; press down; press a; shot bt"
done
grep -q "language: Test (xx)" "$VX/xx.log" || { echo "FAIL: verbatim: the test language wasn't loaded"; fail=1; }
for s in lib lib2 page llib folder wifi bt; do
    for p in top bot; do
        d=$(compare -metric AE "$VX/en-$s-$p.png" "$VX/xx-$s-$p.png" null: 2>&1) || true; d=${d%% *}
        [ "$d" = 0 ] || { echo "FAIL: verbatim: $s-$p differs from English ($d px): a name went through the translator"; fail=1; }
    done
done
# the DS companion's overlay (nds/overlay.h, COMPANION-SPEC section 10) end to end: banana-ui paints the test page
# while a child plays BananaDS's part (the icon, a tap open, a drag, the page's Back to game), at both panel sizes;
# the pictures it took are left as <size>-ndsoverlay-{icon,open,drag}.png
for size in 640x480 1024x768; do
    "$HERE/banana-ui" --headless "$OUT/$size-" --size $size --assets "$HERE/assets/rnds" \
        --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$FX/data" \
        --script "ndsoverlay" 2> "$OUT/$size-ndsoverlay.log" ||
        { echo "FAIL $size: the DS companion's overlay: $(grep -h 'FAIL\|ndsoverlay:' "$OUT/$size-ndsoverlay.log" | head -2)"; fail=1; }
done
[ $fail = 0 ] && echo "banana-ui: all checks passed ($OUT)"
exit $fail
