# The AYN Thor's ScreenScraper work (docs/superpowers/specs/2026-11-30-scraper-design.md). Sourced by run.sh once
# ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh scraper. PNGs and logs: $OUT/thor-scraper-*.

# ---- the game page's About: a game whose gamelist.xml entry has a description and who made it (as ScreenScraper
# writes them through ROCKNIX's EmulationStation) opens on an About row; the description pages with LEFT/RIGHT; a game
# with no such entry has no About row ----
Sc=$OUT/thor-scraper-fx
rm -rf "$Sc"; "$HERE/tests/fixture.sh" "$Sc" >/dev/null
[ ! -f "$Sc/data/settings.conf" ] || sed -i '/^theme *=/d' "$Sc/data/settings.conf"
echo "setup 2" > "$Sc/data/setup-done"
words="Banana Kart DS follows a small banana on a long trip across seven islands to bring the lost peel crown home."
desc="Banana Kart DS

follows. $words $words $words $words $words $words $words $words $words $words"
cat > "$Sc/roms/nds/gamelist.xml" <<XML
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
sc_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_CHECK=0 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-scraper-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Sc/roms" --data "$Sc/data" --script "$scr" 2> "$OUT/thor-scraper-$n.log" || { echo "FAIL thor-scraper: banana-ui ($n) exited $?"; fail=1; }
}
sc_check() { grep -qF -- "$2" "$OUT/thor-scraper-$1.log" || { echo "FAIL thor-scraper ($1): no '$2' ($(grep -E 'aboutstate|picked' "$OUT/thor-scraper-$1.log" | tr '\n' ' '))"; fail=1; }; }
# (the pages are counted as the page is drawn: a shot before the first state)
sc_run about "home 0; wait 2400; picked; press x; shot about1; aboutstate; press right; shot about2; aboutstate; press right; aboutstate; press right; aboutstate; press left; aboutstate; press b; press right; wait 1200; picked; press x; shot other; aboutstate"
sc_check about "picked: nds $Sc/roms/nds/Banana Kart DS.nds"
st() { grep 'aboutstate:' "$OUT/thor-scraper-about.log" | sed -n "${1}p" | sed 's/.*aboutstate: //'; }
[ "$(st 1 | sed 's/ desc=.*//')" = "first=about page=1/3 line=Yellow Leaf Studio · 2008 · 1-4 players" ] || { echo "FAIL thor-scraper (about): opened as '$(st 1)'"; fail=1; }
[ "$(st 2 | sed 's/ desc=.*//')" = "first=about page=2/3 line=Yellow Leaf Studio · 2008 · 1-4 players" ] || { echo "FAIL thor-scraper (about): RIGHT gave '$(st 2)'"; fail=1; }
# (line breaks in the description are one space: drawn as glyphs they showed as boxes on the Thor)
st 1 | grep -q "desc=Banana Kart DS follows\. Banana Kart DS follows a small" || { echo "FAIL thor-scraper (about): the description's text: $(st 1)"; fail=1; }
[ "$(st 3)" = "$(st 4)" ] && [ "$(st 3 | cut -d' ' -f2)" = page=3/3 ] || { echo "FAIL thor-scraper (about): RIGHT past the last page: '$(st 3)' then '$(st 4)'"; fail=1; }
[ "$(st 5 | cut -d' ' -f2)" = page=2/3 ] || { echo "FAIL thor-scraper (about): LEFT gave '$(st 5)'"; fail=1; }
[ "$(st 6)" = "first=other page=1/1 line= desc=" ] || { echo "FAIL thor-scraper (about): a game with no gamelist entry: '$(st 6)'"; fail=1; }
# the description in the dim text colour, never the ink: no near-white pixel in the description's area (top panel,
# below the title); and the text is there (some lit pixels)
lit() { convert "$OUT/thor-scraper-about1-top.png" -crop 1300x420+150+390 +repage -fx "$1" -format '%[fx:int(100000*mean)]' info: 2>/dev/null; }
[ "$(lit 'max(r,max(g,b))>0.85 ? 1 : 0')" = 0 ] || { echo "FAIL thor-scraper (about): bright text in the description ($(lit 'max(r,max(g,b))>0.85 ? 1 : 0'))"; fail=1; }
[ "$(lit 'max(r,max(g,b))>0.3 ? 1 : 0')" -gt 500 ] || { echo "FAIL thor-scraper (about): no description drawn"; fail=1; }

# ---- Settings > System > Box art > ScreenScraper: the page over a stand-in rocknix-scrape (the tool itself:
# system/tests/rocknix-scrape-test.sh). The account typed goes to the tool's stdin, never its arguments; Scrape now runs
# it with the page's choices; the status file's lines become the row's value and the top screen's words; done: the
# library is asked again and Not found lists the games ----
TL=$Sc/libexec; TR=$Sc/run; mkdir -p "$TL" "$TR"; : > "$Sc/es.log"
cat > "$TL/rocknix-scrape" <<SH
#!/bin/sh
echo "\$*" >> "$Sc/es.log"
case \$1 in
caps) echo "es pilot" ;;
account) if [ -f "$Sc/es.acct" ]; then echo "user \$(head -n 1 "$Sc/es.acct")"; else echo none; fi ;;
account-set) cat > "$Sc/es.acct" ;;
systems) printf 'nds\tNintendo DS\t5\t3\ngba\tGame Boy Advance\t2\t2\n' ;;
run) printf 'running 3 10 nds|Peel Quest\n' > "$TR/es-scrape.status"
     ( sleep 1; printf 'found\tnds\tPeel Quest\tcover, video\nnotfound\tnds\tMystery Cart\t\n' > "$TR/es-scrape.games"
       printf 'found=9\nnotfound=1\ncovers=8\nvideos=7\ndescs=9\ntotal=10\n' > "$TR/es-scrape.result"
       printf 'done 9 10\n' > "$TR/es-scrape.status" ) >/dev/null 2>&1 & ;;
stop) echo stopped >> "$Sc/es.log" ;;
esac
exit 0
SH
chmod +x "$TL/rocknix-scrape"
printf '#!/bin/sh\n' > "$Sc/start_es.sh"; chmod +x "$Sc/start_es.sh"
sc_run page "home 0; wait 300; section Box art; rowkey es_page; press a; settle; esstate; shot page; rowkey es_account; press a; type banana_fan; press start; type pw secret; press start; esstate; \
rowkey es_systems; press a; settle; shot systems; press down; press right; esstate; press b; rowkey es_run; press a; wait 600; esstate; shot running; sleep 1600; wait 600; esstate; shot done; rowkey es_notfound; press a; rows Not found; shot notfound" \
    BANANA_LIBEXEC="$TL" BANANA_RUN="$TR" BANANA_ROCKNIX=1 BANANA_START_ES="$Sc/start_es.sh"
sc_check page "esstate: line= user= pilot=1 short=Not yet systems=nds,gba"
sc_check page "esstate: line= user=banana_fan pilot=1"
[ "$(sed -n 2p "$Sc/es.acct")" = "pw secret" ] && [ "$(head -n 1 "$Sc/es.acct")" = banana_fan ] || { echo "FAIL thor-scraper (page): the account didn't reach the tool's stdin"; fail=1; }
grep -q "secret" "$Sc/es.log" && { echo "FAIL thor-scraper (page): the password was on the tool's command line"; fail=1; }
sc_check page "systems=nds msg="
grep -qx "run --systems nds --games missing --videos on --box 2d --replace off" "$Sc/es.log" || { echo "FAIL thor-scraper (page): the run's arguments: $(grep '^run' "$Sc/es.log")"; fail=1; }
sc_check page "esstate: line=running 3 10 nds|Peel Quest user=banana_fan pilot=1 short=3 / 10"
sc_check page "esstate: line=done 9 10 user=banana_fan pilot=1 short=9 of 10 found"
sc_check page "rows Not found: Mystery Cart=Nintendo DS"
# ScreenScraper refusing (the login, most often): the row says so, the top screen says what to do
printf 'error refused\n' > "$TR/es-scrape.status"
sc_run refused "home 0; wait 300; section Box art; rowkey es_page; press a; rowkey es_run; wait 600; esstate; shot refused" \
    BANANA_LIBEXEC="$TL" BANANA_RUN="$TR" BANANA_ROCKNIX=1 BANANA_START_ES="$Sc/start_es.sh"
sc_check refused "short=Check the account"
