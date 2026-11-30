#!/bin/sh
# usr/libexec/banana/rocknix-scrape on stand-ins: offered only on ROCKNIX's route with its EmulationStation there; start
# hands over through one systemd-run unit that stops the menu, runs EmulationStation and starts the menu again, also
# when EmulationStation fails.
cd "$(dirname "$0")/../.." || exit 1
X=$PWD/system/rootfs/usr/libexec/banana/rocknix-scrape
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL rocknix-scrape: $*"; fail=1; }
mkdir -p "$T/bin"
printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"; : > "$T/hw-own.conf"
printf '#!/bin/sh\necho "es" >> "%s/log"\nexit ${FAKE_ES_EXIT:-0}\n' "$T" > "$T/start_es.sh"; chmod +x "$T/start_es.sh"
# systemd-run's stand-in: its options logged, the command after -- run with a systemctl that logs
printf '#!/bin/sh\necho "systemctl $*" >> "%s/log"\n' "$T" > "$T/bin/systemctl"
# (and, as systemd does, the unit's ExecStopPost after the command, whatever its exit status; /usr/bin/systemctl there
# is the stand-in here)
cat > "$T/bin/systemd-run" <<SH
#!/bin/sh
echo "systemd-run \$*" >> "$T/log"
post=
while [ \$# -gt 0 ] && [ "\$1" != -- ]; do case \$1 in ExecStopPost=*) post=\${1#ExecStopPost=} ;; esac; shift; done; shift
PATH="$T/bin:\$PATH" "\$@"
[ -n "\$post" ] && PATH="$T/bin:\$PATH" sh -c "\$(echo "\$post" | sed 's|^/usr/bin/systemctl|systemctl|')"
exit 0
SH
chmod +x "$T/bin/"*
mkdir -p "$T/escfg"
rs() { env BANANA_ES_CONFIG="$T/escfg" BANANA_HW_CONF="${HWC:-$T/hw.conf}" BANANA_START_ES="${ESX:-$T/start_es.sh}" BANANA_SYSTEMD_RUN="$T/bin/systemd-run" \
    BANANA_ES_KEYS="$T/none.conf" sh "$X" "$@"; }
[ "$(rs caps)" = es ] || bad "caps on ROCKNIX: '$(rs caps)'"
[ -z "$(HWC=$T/hw-own.conf rs caps)" ] || bad "caps on BananaOS's own image"
[ -z "$(ESX=$T/none rs caps)" ] || bad "caps without EmulationStation"
: > "$T/log"; rs start || bad "start failed"
grep -q '^systemd-run --unit=banana-es-scrape .* -- /bin/sh -c ' "$T/log" || bad "not started as a unit of its own: $(tr '\n' '|' < "$T/log")"
[ "$(grep -v '^systemd-run' "$T/log" | tr '\n' '|')" = "systemctl stop bananasway.service|es|systemctl --no-block start bananasway.service|" ] ||
    bad "the hand-over's order: $(grep -v '^systemd-run' "$T/log" | tr '\n' '|')"
: > "$T/log"; FAKE_ES_EXIT=1 rs start
grep -qx "systemctl --no-block start bananasway.service" "$T/log" || bad "the menu isn't started again after EmulationStation failed: $(tr '\n' '|' < "$T/log")"
: > "$T/log"; HWC=$T/hw-own.conf rs start 2>/dev/null && bad "start on BananaOS's own image said yes"
[ -s "$T/log" ] && bad "start on BananaOS's own image ran something"
# an emptied list of the owner's own systems is put aside (EmulationStation finds no system at all with it); one with
# a system in it is left
printf '<systemList>\n\t</systemList>\n' > "$T/escfg/es_systems_custom.cfg"; rs start
[ ! -e "$T/escfg/es_systems_custom.cfg" ] && [ -f "$T/escfg/es_systems_custom.cfg.empty" ] || bad "an empty es_systems_custom.cfg wasn't put aside"
printf '<systemList><system><name>x</name></system></systemList>\n' > "$T/escfg/es_systems_custom.cfg"; rs start
[ -f "$T/escfg/es_systems_custom.cfg" ] || bad "the owner's own systems list was taken away"

# ---- the page's way: rocknix-scrape-pilot with a stand-in EmulationStation (system/tests/fake-es-scraper.py) --------
P=$PWD/system/rootfs/usr/libexec/banana/rocknix-scrape-pilot
FAKE=$PWD/system/tests/fake-es-scraper.py
command -v python3 >/dev/null || { echo "rocknix-scrape: no python3, pilot checks skipped"; [ $fail = 0 ] && echo "rocknix-scrape: all checks passed"; exit $fail; }
port=$((18300 + $$ % 500))
setup() {
    rm -rf "$T/p"; mkdir -p "$T/p/escfg/themes" "$T/p/roms/nds/images" "$T/p/roms/nds/videos" "$T/p/roms/gba" "$T/p/run" "$T/p/sysconf"
    cat > "$T/p/escfg/es_settings.cfg" <<XML
<?xml version="1.0"?>
<config>
	<string name="ScreenScraperUser" value="tester" />
	<string name="ScreenScraperPass" value="pw-not-to-be-seen" />
	<bool name="ScrapeVideos" value="false" />
</config>
XML
    cat > "$T/p/escfg/es_systems.cfg" <<XML
<?xml version="1.0"?>
<systemList>
	<system><name>nds</name><fullname>Nintendo DS</fullname><path>$T/p/roms/nds</path><extension>.nds .zip</extension><command>x</command><platform>nds</platform></system>
	<system><name>gba</name><fullname>Game Boy Advance</fullname><path>$T/p/roms/gba</path><extension>.gba</extension><command>x</command><platform>gba</platform></system>
	<system><name>snes</name><fullname>SNES</fullname><path>$T/p/roms/snes</path><extension>.sfc</extension><command>x</command><platform>snes</platform></system>
</systemList>
XML
    echo "global.x=1" > "$T/p/sysconf/system.cfg"
    for g in Alpha Beta "Gamma nomatch"; do echo rom > "$T/p/roms/nds/$g.nds"; done
    echo rom > "$T/p/roms/gba/Delta.gba"
    echo old > "$T/p/roms/nds/images/Alpha-thumb.png"; echo old > "$T/p/roms/nds/videos/Alpha-video.mp4"
    cat > "$T/p/roms/nds/gamelist.xml" <<XML
<?xml version="1.0"?>
<gameList>
	<game><path>./Beta.nds</path><name>Beta custom</name><genre>Old</genre></game>
	<game><path>./Alpha.nds</path><name>Alpha</name></game>
</gameList>
XML
    printf '#!/bin/sh\nexec python3 -I "%s" "$@"\n' "$FAKE" > "$T/p/es"; chmod +x "$T/p/es"
    m=$(md5sum "$T/p/es" | cut -d' ' -f1); mkdir -p "$T/p/refs"
    printf '# test\n%s refs\n' "$m" > "$T/p/keys.conf"
    # (the two screens recorded for this build: its menu with SCRAPER picked, its Scraper page with SCRAPE NOW)
    python3 -I "$FAKE" --state "${REFMENU:-menu 7}" > "$T/p/m.ppm"; python3 -I "$FAKE" --state "page 5" > "$T/p/pg.ppm"
    python3 -I "$P" sig "$T/p/m.ppm" "$T/p/refs/$m-menu.pgm"; python3 -I "$P" sig "$T/p/pg.ppm" "$T/p/refs/$m-page.pgm"
    : > "$T/p/record"; rm -f "$T/p/pad"
}
pl() {
    env BANANA_ES_CONFIG="$T/p/escfg" BANANA_ES_BIN="$T/p/es" BANANA_ES_SYSTEMS="$T/p/escfg/es_systems.cfg" BANANA_ES_KEYS="${KEYS:-$T/p/keys.conf}" \
        BANANA_RUN="$T/p/run" BANANA_ES_STAGE="$T/p/stage" BANANA_ES_SYSCONF="$T/p/sysconf" BANANA_ES_NS=0 BANANA_ES_PAD="file:$T/p/pad" \
        BANANA_ES_HTTP="http://127.0.0.1:$port" FAKE_ES_PORT=$port FAKE_ES_STATE="$T/p/state" FAKE_ES_RECORD="$T/p/record" \
        BANANA_ES_REFS="$T/p/refs" BANANA_ES_SWAY=none BANANA_ES_GRAB="python3 -I $FAKE --grab $T/p/state" BANANA_ES_STEP=0.15 \
        BANANA_ES_LOG="$T/p/es_log.txt" BANANA_GAME_PID="${GPID:-$T/p/none}" BANANA_PROC=none BANANA_ES_START_WAIT=4 BANANA_NOW=1764500000 python3 -I "$P" "$@"
}
st() { cat "$T/p/run/es-scrape.status" 2>/dev/null; }
setup
[ "$(pl count --systems nds,gba)" = 3 ] || bad "count, missing art with videos: $(pl count --systems nds,gba) (Beta, Gamma, Delta)"
[ "$(pl count --systems nds,gba --videos off)" = 3 ] || bad "count with videos off: $(pl count --systems nds,gba --videos off)"
[ "$(pl count --systems nds,gba --games all)" = 4 ] || bad "count, all: $(pl count --systems nds,gba --games all)"
[ "$(pl count --systems snes)" = 0 ] || bad "count of a system with no folder"
[ "$(pl known)" = yes ] || bad "known for a listed build: $(pl known)"
[ "$(KEYS=$T/none pl known)" = no ] || bad "known with no list"
# a recorded screen whose pixels begin with bytes that look like whitespace (a dark menu: 0x09, 0x0a, 0x20) still reads
m=$(md5sum "$T/p/es" | cut -d' ' -f1); cp "$T/p/refs/$m-menu.pgm" "$T/p/menu.keep"
python3 -I -c 'import sys; open(sys.argv[1], "wb").write(b"P5\n85 57\n255\n" + bytes([32, 10, 9]) + bytes([40]) * (85 * 57 - 3))' "$T/p/refs/$m-menu.pgm"
[ "$(pl known)" = yes ] || bad "a recorded screen starting with whitespace-like bytes isn't read"
cp "$T/p/menu.keep" "$T/p/refs/$m-menu.pgm"
[ "$(pl account)" = "user tester" ] || bad "account: $(pl account)"
[ "$(pl systems | tr '\t' '|' | tr '\n' ' ')" = "nds|Nintendo DS|3|2 gba|Game Boy Advance|1|1 " ] || bad "systems: $(pl systems | tr '\t\n' '| ')"
sum0=$(md5sum < "$T/p/escfg/es_settings.cfg"); sys0=$(md5sum < "$T/p/sysconf/system.cfg")
# a run: the missing ones fetched, moved into the real folder, merged; the old entry's own fields kept
pl run --systems nds,gba || bad "run failed: $(st)"
[ "$(st)" = "done 2 3" ] || bad "run's status: '$(st)'"
[ "$(tr '\n' ' ' < "$T/p/pad")" = "start down down down down down down down a down down down down down a " ] || bad "presses: $(tr '\n' ' ' < "$T/p/pad")"
grep -q "SDL_VIDEODRIVER=wayland SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x1209/0xba5c" "$T/p/record" || bad "EmulationStation's environment: $(head -n 1 "$T/p/record")"
grep -q 'ScrapperThumbSrc" value="box-2D"' "$T/p/record" && grep -q 'ScrapeVideos" value="true"' "$T/p/record" || bad "the private settings: $(sed -n 3p "$T/p/record")"
grep -q "^args .*--no-splash" "$T/p/record" || bad "EmulationStation's arguments weren't recorded"
grep -q -- "--debug" "$T/p/record" && bad "EmulationStation started with --debug (the login is in those lines)"
[ "$(cat "$T/p/roms/nds/images/Beta-thumb.png")" = box ] && [ -f "$T/p/roms/nds/videos/Beta-video.mp4" ] && [ -f "$T/p/roms/gba/images/Delta-thumb.png" ] || bad "the pictures weren't moved into the game folders"
[ "$(cat "$T/p/roms/nds/images/Alpha-thumb.png")" = old ] || bad "a game with art was fetched again"
[ ! -e "$T/p/roms/nds/images/Gamma nomatch-thumb.png" ] || bad "a game not found got a picture"
python3 -I - "$T/p/roms/nds/gamelist.xml" <<'PY' || bad "the merged gamelist.xml"
import sys, xml.etree.ElementTree as ET
g = {e.findtext("path"): e for e in ET.parse(sys.argv[1]).getroot()}
b = g["./Beta.nds"]
assert b.findtext("name") == "Beta custom" and b.findtext("genre") == "Old", "Beta's own fields"
assert b.findtext("desc") == "About Beta." and b.findtext("thumbnail") == "./images/Beta-thumb.png", "Beta's new fields"
assert b.find("scrap").get("name") == "ScreenScraper"
assert "./Alpha.nds" in g and "./Gamma nomatch.nds" not in g
PY
[ -f "$T/p/roms/nds/gamelist.xml.bak-scrape-$(date -d @1764500000 +%Y%m%d)" ] || bad "no backup of the old gamelist.xml"
grep -q "^notfound	nds	Gamma nomatch	" "$T/p/run/es-scrape.games" && grep -q "^found	nds	Beta (scraped)	cover, video" "$T/p/run/es-scrape.games" || bad "the games list: $(tr '\n' '|' < "$T/p/run/es-scrape.games")"
grep -qx "covers=2" "$T/p/run/es-scrape.result" && grep -qx "notfound=1" "$T/p/run/es-scrape.result" && grep -qx "descs=2" "$T/p/run/es-scrape.result" || bad "the result: $(tr '\n' ' ' < "$T/p/run/es-scrape.result")"
[ ! -e "$T/p/stage" ] && [ ! -e "$T/p/run/es-scrape-cfg" ] || bad "staging or the private config left behind"
[ "$(md5sum < "$T/p/escfg/es_settings.cfg")" = "$sum0" ] && [ "$(md5sum < "$T/p/sysconf/system.cfg")" = "$sys0" ] || bad "the owner's EmulationStation settings or system.cfg changed"
grep -rq "pw-not-to-be-seen" "$T/p/run" "$T/p/roms" "$T/p/record" && bad "the password got out of es_settings.cfg"
# again: nothing missing any more but the game not found
[ "$(pl count --systems nds,gba)" = 1 ] || bad "count after the run: $(pl count --systems nds,gba)"
# EmulationStation killed before it saved: what it kept in recovery is used (one picked game)
setup; printf 'nds\tBeta.nds\n' > "$T/p/pick"
FAKE_ES_NOSAVE=1 pl run --systems nds --games "list:$T/p/pick"; [ "$(st)" = "done 1 1" ] || bad "a picked game, no save: '$(st)'"
grep -q "<desc>About Beta.</desc>" "$T/p/roms/nds/gamelist.xml" || bad "recovery's entry not merged"
# a game running: no pad is made (emulators read every pad), EmulationStation not started
setup; echo $$ > "$T/p/game.pid"; GPID=$T/p/game.pid pl run --systems nds; [ "$(st)" = "error busy" ] || bad "a game running: '$(st)'"
[ ! -s "$T/p/record" ] && [ ! -e "$T/p/pad" ] || bad "EmulationStation or the pad started while a game runs"
# a build not listed: never pressed blind, EmulationStation not started
setup; KEYS=$T/none pl run --systems nds; [ "$(st)" = "error unknown-es" ] || bad "unknown build: '$(st)'"
[ ! -s "$T/p/record" ] || bad "EmulationStation started for an unknown build"
# ScreenScraper refusing before it begins (a message over its Scraper page: the login, most often): "refused", the
# message closed, nothing in the folders changed
setup; g0=$(md5sum < "$T/p/roms/nds/gamelist.xml")
FAKE_ES_FAIL=refused pl run --systems nds; [ "$(st)" = "error refused" ] || bad "refused: '$(st)'"
[ "$(md5sum < "$T/p/roms/nds/gamelist.xml")" = "$g0" ] && [ ! -e "$T/p/roms/nds/images/Beta-thumb.png" ] || bad "a refused scrape changed the folder"
[ "$(cat "$T/p/state")" != dialog ] || bad "the message was left open"
# stopped part way (a message over its menu at the end: its daily limit): "stopped", what came is kept
setup; FAKE_ES_FAIL=stopped pl run --systems nds; [ "$(st)" = "error stopped" ] || bad "stopped: '$(st)'"
[ -f "$T/p/roms/nds/images/Beta-thumb.png" ] && grep -q "About Beta." "$T/p/roms/nds/gamelist.xml" || bad "what came before the stop wasn't kept"
# progress while it runs: the games found so far, from its web API
setup; FAKE_ES_SLOW=1.2 pl run --systems nds,gba & pid=$!
n=0; while [ $n -lt 80 ] && ! grep -q '^running [12] 3 ' "$T/p/run/es-scrape.status" 2>/dev/null; do sleep 0.1; n=$((n + 1)); done
grep -q '^running [12] 3 ' "$T/p/run/es-scrape.status" || bad "no progress while it ran: '$(st)'"
wait $pid; [ "$(st)" = "done 2 3" ] || bad "the slow run's end: '$(st)'"
# the pad is made once EmulationStation is up (made before, the Thor's EmulationStation opened it twice: every press
# counted twice)
grep -qx "pad at start: no" "$T/p/record" || bad "the pad was there before EmulationStation started: $(grep 'pad at start' "$T/p/record")"
# a menu that never shows the recorded screen (another menu order): no A pressed, B out, "didnt-start"
setup; REFMENU="menu 20" setup; pl run --systems nds; [ "$(st)" = "error didnt-start" ] || bad "a screen never seen: '$(st)'"
grep -qx a "$T/p/pad" && bad "A pressed on a screen that wasn't the recorded one"
[ "$(cat "$T/p/state")" = home ] || bad "not backed out to its start: $(cat "$T/p/state")"
# no account; nothing to fetch
setup; sed -i '/ScreenScraperPass/d' "$T/p/escfg/es_settings.cfg"; pl run --systems nds; [ "$(st)" = "error account" ] || bad "no account: '$(st)'"
[ "$(pl account)" = none ] || bad "account with no password: $(pl account)"
printf 'newuser\nnew pw & <x>\n' | pl account-set || bad "account-set failed"
[ "$(pl account)" = "user newuser" ] || bad "account after account-set: $(pl account)"
grep -q 'name="ScreenScraperPass" value="new pw &amp; &lt;x&gt;"' "$T/p/escfg/es_settings.cfg" || bad "the password isn't kept escaped"
[ "$(stat -c %a "$T/p/escfg/es_settings.cfg")" = 600 ] || bad "es_settings.cfg isn't 600 after account-set"
setup; pl run --systems snes; [ "$(st)" = "error no-games" ] || bad "nothing to fetch: '$(st)'"
# merge (the one-time import of an old scrape's recovery folder): twice is the same as once
setup; mkdir -p "$T/p/rec"; printf '<?xml version="1.0"?>\n<gameList><game><path>./Alpha.nds</path><name>A2</name><desc>D</desc></game><game><path>./Gone.nds</path><name>G</name></game></gameList>\n' > "$T/p/rec/Alpha.xml"
pl merge "$T/p/rec" "$T/p/roms/nds" > /dev/null; m1=$(md5sum < "$T/p/roms/nds/gamelist.xml"); pl merge "$T/p/rec" "$T/p/roms/nds" > /dev/null
[ "$(md5sum < "$T/p/roms/nds/gamelist.xml")" = "$m1" ] || bad "merge twice differs from once"
grep -q "<desc>D</desc>" "$T/p/roms/nds/gamelist.xml" && ! grep -q "Gone.nds" "$T/p/roms/nds/gamelist.xml" && grep -q "<name>Alpha</name>" "$T/p/roms/nds/gamelist.xml" || bad "merge: $(tr -d '\n\t' < "$T/p/roms/nds/gamelist.xml")"
# rocknix-scrape run: a unit of its own, the pilot as ROCKNIX's view sees it
: > "$T/log"; BANANA_ROOT_VIEW=/rv rs run --systems nds 2>/dev/null
grep -q "^systemd-run --unit=banana-es-scrape-run .* -- /usr/bin/python3 -I /rv$PWD/system/rootfs/usr/libexec/banana/rocknix-scrape-pilot run --systems nds" "$T/log" || bad "run's unit: $(tr '\n' '|' < "$T/log")"
[ $fail = 0 ] && echo "rocknix-scrape: all checks passed"
exit $fail
