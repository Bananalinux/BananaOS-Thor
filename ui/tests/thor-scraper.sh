# The AYN Thor's ScreenScraper work (docs/superpowers/specs/2026-11-30-scraper-design.md). Sourced by run.sh once
# ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh scraper. PNGs and logs: $OUT/thor-scraper-*.

# ---- the game page's About: a game whose gamelist.xml entry has a description and who made it (as ScreenScraper
# writes them through ROCKNIX's EmulationStation) opens on an About row; the description pages with LEFT/RIGHT; a game
# with no such entry has no About row ----
Ts=$OUT/thor-scraper-fx
rm -rf "$Ts"; "$HERE/tests/fixture.sh" "$Ts" >/dev/null
[ ! -f "$Ts/data/settings.conf" ] || sed -i '/^theme *=/d' "$Ts/data/settings.conf"
echo "setup 2" > "$Ts/data/setup-done"
words="Banana Kart DS follows a small banana on a long trip across seven islands to bring the lost peel crown home."
desc="$words $words $words $words $words $words $words $words $words $words"
cat > "$Ts/roms/nds/gamelist.xml" <<XML
<?xml version="1.0"?>
<gameList>
	<game>
		<path>./Banana Kart DS.nds</path>
		<name>Banana Kart DS</name>
		<desc>$desc</desc>
		<releasedate>20080812T000000</releasedate>
		<developer>Yellow Leaf Studio</developer>
		<players>1-4</players>
	</game>
</gameList>
XML
ts_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_CHECK=0 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-scraper-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Ts/roms" --data "$Ts/data" --script "$scr" 2> "$OUT/thor-scraper-$n.log" || { echo "FAIL thor-scraper: banana-ui ($n) exited $?"; fail=1; }
}
ts_check() { grep -qF -- "$2" "$OUT/thor-scraper-$1.log" || { echo "FAIL thor-scraper ($1): no '$2' ($(grep -E 'aboutstate|picked' "$OUT/thor-scraper-$1.log" | tr '\n' ' '))"; fail=1; }; }
# (the pages are counted as the page is drawn: a shot before the first state)
ts_run about "home 0; wait 2400; picked; press x; shot about1; aboutstate; press right; shot about2; aboutstate; press right; aboutstate; press right; aboutstate; press left; aboutstate; press b; press right; wait 1200; picked; press x; shot other; aboutstate"
ts_check about "picked: nds $Ts/roms/nds/Banana Kart DS.nds"
st() { grep 'aboutstate:' "$OUT/thor-scraper-about.log" | sed -n "${1}p" | sed 's/.*aboutstate: //'; }
[ "$(st 1)" = "first=about page=1/3 line=Yellow Leaf Studio · 2008 · 1-4 players" ] || { echo "FAIL thor-scraper (about): opened as '$(st 1)'"; fail=1; }
[ "$(st 2)" = "first=about page=2/3 line=Yellow Leaf Studio · 2008 · 1-4 players" ] || { echo "FAIL thor-scraper (about): RIGHT gave '$(st 2)'"; fail=1; }
[ "$(st 3)" = "$(st 4)" ] && [ "$(st 3 | cut -d' ' -f2)" = page=3/3 ] || { echo "FAIL thor-scraper (about): RIGHT past the last page: '$(st 3)' then '$(st 4)'"; fail=1; }
[ "$(st 5 | cut -d' ' -f2)" = page=2/3 ] || { echo "FAIL thor-scraper (about): LEFT gave '$(st 5)'"; fail=1; }
[ "$(st 6)" = "first=other page=1/1 line=" ] || { echo "FAIL thor-scraper (about): a game with no gamelist entry: '$(st 6)'"; fail=1; }
# the description in the dim text colour, never the ink: no near-white pixel in the description's area (top panel,
# below the title); and the text is there (some lit pixels)
lit() { convert "$OUT/thor-scraper-about1-top.png" -crop 1300x420+150+390 +repage -fx "$1" -format '%[fx:int(100000*mean)]' info: 2>/dev/null; }
[ "$(lit 'max(r,max(g,b))>0.85 ? 1 : 0')" = 0 ] || { echo "FAIL thor-scraper (about): bright text in the description ($(lit 'max(r,max(g,b))>0.85 ? 1 : 0'))"; fail=1; }
[ "$(lit 'max(r,max(g,b))>0.3 ? 1 : 0')" -gt 500 ] || { echo "FAIL thor-scraper (about): no description drawn"; fail=1; }
