# The AYN Thor's first-time setup, its accounts, its quick menu and its theme's fades (sourced by run.sh once: $OUT,
# $HERE and $fail are its). At the Thor's screens (1920x1080 top, 1240x1080 bottom) with BANANA_BOARD=thor and the
# Thor OLED theme, chosen (Peel is the Thor's default now; these checks read Thor OLED's colours); stand-ins for the Steam tool (fake-steam.sh), the home server (fake-sync.sh), the handheld
# tool's capabilities (a fan and stick lights) and Wi-Fi. The PNGs are $OUT/thor-st-*.png
TS=$OUT/thor-setup
rm -rf "$TS"; "$HERE/tests/fixture.sh" "$TS" >/dev/null
mkdir -p "$TS/run" "$TS/ds"
rm -f "$TS/data/setup-done" "$TS/data/setup-step" "$TS/data/accounts.conf" "$TS/data/wifi.conf"
[ ! -f "$TS/data/settings.conf" ] || sed -i '/^theme *=/d' "$TS/data/settings.conf"
printf 'theme = user:thor-oled\n' >> "$TS/data/settings.conf"
printf 'wifi = on\n' >> "$TS/data/settings.conf"
printf '#!/bin/sh\necho "$*" >> "%s/handheld.log"\n[ "$1" = caps ] && echo "fan leds gpuboost${HH_CAPS:+ $HH_CAPS}"\nexit 0\n' "$TS" > "$TS/handheld"; chmod +x "$TS/handheld"
# ts_run <name> <script>: the log in $OUT/thor-st-<name>.log
# (BANANA_NOW=0: the OLED pixel shift, on for the Thor, at its first place for the whole run - it moves every three
# minutes of the clock, and a run across one made two pictures of the same screen differ)
ts_run() {
    n=$1; scr=$2; shift 2
    env BANANA_NOW=0 BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$TS/data/wifi.conf" BANANA_RUN="$TS/run" BANANA_DS_ROOT="$TS/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$TS/handheld" BANANA_STEAM="$HERE/tests/fake-steam.sh" BANANA_SYNC="$HERE/tests/fake-sync.sh" FAKE_SYNC_LOG="$TS/sync.log" "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-st-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$TS/roms" --data "$TS/data" --script "$scr" 2> "$OUT/thor-st-$n.log" || { echo "FAIL thor setup: banana-ui ($n) exited $?"; fail=1; }
}
ts_check() { grep -q -- "$2" "$OUT/thor-st-$1.log" || { echo "FAIL thor setup ($1): no '$2'"; fail=1; }; }
ts_not() { if grep -q -- "$2" "$OUT/thor-st-$1.log"; then echo "FAIL thor setup ($1): '$2'"; fail=1; fi; }

# the slides: the RG DS's, and Controls (the fan, the lights), Home server and Steam; ten steps. Controls' rows change
# the settings themselves (the fan one to the right); Home server pairs with the stand-in (code 1)
ts_run slides "home 0; setup; setupstate; shot lang; setupat controls; setupstate; shot controls; press down; press right; setupat homeserver; setupstate; shot home; \
    press a; sleep 50; type 1; press start; sleep 300; wait 2500; setupstate; shot home-paired"
ts_check slides "setupstate: slide=language .* steps=10"
ts_check slides "setupstate: slide=controls pick=0 choices=Next|Fan|Stick lights|Light brightness|Confirm button "
ts_check slides "setupstate: slide=homeserver pick=0 choices=Pair|Skip for now "
ts_check slides "setupstate: slide=homeserver pick=0 choices=Next|Pair with another server "
grep -q '^fan = ' "$TS/data/settings.conf" || { echo "FAIL thor setup: the Controls slide's fan wasn't saved"; fail=1; }
grep -q '"token": "rh1_test"' "$TS/data/romsync.json" 2>/dev/null || { echo "FAIL thor setup: the Home server slide didn't pair"; fail=1; }
# the pairing code's keyboard left with B (nothing typed): not pairing any more, the slide offers Pair again and A
# starts it again (the keyboard is back); unpaired for this run, the pairing above put back after it
mv "$TS/data/romsync.json" "$TS/romsync.kept" 2>/dev/null
ts_run homeback "home 0; setupat homeserver; press a; sleep 50; press b; setupstate; press a; sleep 50; setupstate"
ts_check homeback "setupstate: slide=homeserver pick=0 choices=Pair|Skip for now "
ts_check homeback "setupstate: closed page="
if [ -f "$TS/data/romsync.json" ]; then echo "FAIL thor setup: B on the pairing code paired"; fail=1; fi
mv "$TS/romsync.kept" "$TS/data/romsync.json" 2>/dev/null
# the RG DS's setup is not the Thor's: no Steam step though its tool is in every image's files (no stand-in named:
# the real one, by BANANA_LIBEXEC), and no Home server step, on the universal card either
for b in rgds universal; do
    ts_run "board-$b" "home 0; setup; setupstate; setupat steam; setupstate; setupat homeserver; setupstate" BANANA_BOARD=$b BANANA_STEAM= \
        BANANA_LIBEXEC="$HERE/../system/rootfs/usr/libexec/banana"
    ts_check "board-$b" "setupstate: slide=language .* steps=8"
    ts_not "board-$b" "slide=steam"
    ts_not "board-$b" "slide=homeserver"
    ts_not "board-$b" " steam="
done
# Steam: the password straight through (logged in, the library read: 3 games), never in the tool's log
ts_run steam "home 0; setupat steam; setupstate; shot steam; press down; press a; type joar; press start; type right; press start; sleep 300; sleep 300; sleep 300; setupstate; \
    sleep 300; sleep 300; shot steam-ok; setupstate"
ts_check steam "setupstate: slide=steam pick=0 choices=Sign in with the Steam app|Type the name and password|Skip for now .*steam=0"
ts_check steam "setupstate: slide=steam pick=0 choices=Next|Log in with another account .*steam=1 steamuser=joar "
grep -q '^login joar$' "$TS/run/fake-steam.log" || { echo "FAIL thor setup: no steam login: $(cat "$TS/run/fake-steam.log")"; fail=1; }
grep -q '^library' "$TS/run/fake-steam.log" || { echo "FAIL thor setup: the library wasn't read after the login"; fail=1; }
if grep -q 'right' "$TS/run/fake-steam.log"; then echo "FAIL thor setup: the Steam password in the tool's arguments"; fail=1; fi
# Steam Guard: the app's code asked for (the entry opens by itself), a wrong one asked again, the right one logs in
rm -f "$TS/run/fake-steam.user"
ts_run guard "home 0; setupat steam; press down; press a; type joar; press start; type guard; press start; sleep 300; sleep 300; setupstate; shot steam-code; \
    type 11111; press start; sleep 300; sleep 300; setupstate; type 12345; press start; sleep 300; sleep 300; sleep 300; setupstate"
ts_check guard "setupstate: closed page=2"
ts_check guard "steam=1 steamuser=joar steamstate=ok joar"
grep -q '^code 11111$' "$TS/run/fake-steam.log" && grep -q '^code 12345$' "$TS/run/fake-steam.log" || { echo "FAIL thor setup: the Steam Guard codes weren't handed on"; fail=1; }
# the approval on the phone (nothing typed), then a wrong password: Try again
rm -f "$TS/run/fake-steam.user"
ts_run phone "home 0; setupat steam; press down; press a; type joar; press start; type phone; press start; sleep 300; setupstate; shot steam-confirm; sleep 300; sleep 300; sleep 300; setupstate"
ts_check phone "steamstate=confirm"
ts_check phone "steam=1 steamuser=joar"
rm -f "$TS/run/fake-steam.user"
ts_run wrong "home 0; setupat steam; press down; press a; type joar; press start; type nope; press start; sleep 300; sleep 300; setupstate; shot steam-wrong"
ts_check wrong "setupstate: slide=steam pick=0 choices=Try again|Sign in with the Steam app|Skip for now .*steam=2"
# the sign-in with the Steam app: its code (the stand-in's 25 x 25) drawn on the top screen in whole px a module, a new
# code (qr 2) read and drawn again, then ok as the account the app approved; B while it waits stops it (steam cancel)
# and the slide's choices come back; a sign-in that fails offers Try again and the password's way
rm -f "$TS/run/fake-steam.user"
st_q="home 0; setupat steam; press a; sleep 300; sleep 300; sleep 300; shot steam-qr; setupstate"
for i in 1 2 3 4 5 6 7 8; do st_q="$st_q; sleep 300; setupstate"; done
ts_run qr "$st_q; shot steam-qr-later; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; setupstate" FAKE_STEAM_QR_ROUNDS=3
ts_check qr "setupstate: slide=steam pick=0 choices=Waiting for the scan|Type the name and password instead|Skip for now .*steamstate=qr 1 qr=25x[0-9]* qrn=1"
ts_check qr "steamstate=qr 2 qr=25x[0-9]* qrn=2"
ts_check qr "steam=1 steamuser=scanned steamstate=ok scanned"
k=$(grep -o 'qr=25x[0-9]*' "$OUT/thor-st-qr.log" | grep -v 'x0$' | head -n 1 | cut -dx -f2)
[ -n "$k" ] && [ "$k" -ge 16 ] && [ "$k" -le 22 ] || { echo "FAIL thor setup: the code's modules are ${k:-?} px (16..22 for 400-560 px)"; fail=1; }
grep -q '^login-qr' "$TS/run/fake-steam.log" || { echo "FAIL thor setup: steam login-qr wasn't run"; fail=1; }
# (the new code is the one read: its dark modules aren't the first's)
d1=$(grep -o 'qrn=1 qrdark=[0-9]*' "$OUT/thor-st-qr.log" | head -n 1 | cut -d= -f3); d2=$(grep -o 'qrn=2 qrdark=[0-9]*' "$OUT/thor-st-qr.log" | head -n 1 | cut -d= -f3)
[ -n "$d1" ] && [ -n "$d2" ] && [ "$d1" != "$d2" ] || { echo "FAIL thor setup: the new code wasn't read (${d1:-?} / ${d2:-?} dark modules)"; fail=1; }
if command -v convert >/dev/null; then
    # the card: its light ground (Thor OLED's ink, #EFE9DE: the material look's code is on the ink, not on white) and
    # pure black right of the text column, both a good part of it
    hist=$(convert "$OUT/thor-st-steam-qr-top.png" -crop 600x900+1320+90 +repage -format %c histogram:info: 2>/dev/null)
    wpx=$(echo "$hist" | grep -i '#EFE9DE' | awk '{ print $1 }' | tr -d ':'); bpx=$(echo "$hist" | grep -i '#000000 ' | awk '{ print $1 }' | tr -d ':')
    [ "${wpx:-0}" -gt 60000 ] && [ "${bpx:-0}" -gt 40000 ] || { echo "FAIL thor setup: no code drawn on the top screen (light ${wpx:-0}, black ${bpx:-0})"; fail=1; }
fi
rm -f "$TS/run/fake-steam.user"
ts_run qrcancel "home 0; setupat steam; press a; sleep 300; sleep 300; sleep 300; press b; sleep 300; sleep 300; sleep 300; setupstate"
ts_check qrcancel "setupstate: slide=steam pick=0 choices=Sign in with the Steam app|Type the name and password|Skip for now .*steam=0"
grep -q '^cancel' "$TS/run/fake-steam.log" || { echo "FAIL thor setup: B didn't stop the sign-in (steam cancel)"; fail=1; }
# B while the downloader is still being fetched (the first sign-in: the tool's cancel has nothing to stop yet): the
# sign-in itself is ended, the choices come back, and it doesn't go on to show a code later
ts_run qrfetch "home 0; setupat steam; press a; sleep 300; setupstate; press b; sleep 300; sleep 300; setupstate" FAKE_STEAM_FETCH=5
ts_check qrfetch "setupstate: slide=steam pick=0 choices=Asking Steam for a code|"
ts_check qrfetch "setupstate: slide=steam pick=0 choices=Sign in with the Steam app|Type the name and password|Skip for now .*steam=0"
# (gone, or ended and not collected yet: Z)
case $(awk '{ print $3 }' "/proc/$(cat "$TS/run/fake-steam.fetching" 2>/dev/null)/stat" 2>/dev/null) in
""|Z) ;;
*) echo "FAIL thor setup: B left the sign-in running while it fetched"; fail=1 ;;
esac
rm -f "$TS/run/fake-steam.fetching" "$TS/run/steam.pid" "$TS/run/fake-steam.cancel"
ts_run qrfail "home 0; setupat steam; press a; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; sleep 300; setupstate; shot steam-qr-failed" FAKE_STEAM_QR=fail FAKE_STEAM_QR_ROUNDS=1
ts_check qrfail "setupstate: slide=steam pick=0 choices=Try again|Type the name and password|Skip for now .*steam=2"
# the summary lists the new steps
ts_run done "home 0; setupat done; setupstate; shot done"
ts_check done "setupstate: slide=done pick=0 choices=Finish"
# Settings > System > Accounts: Steam logged in, then out (A twice); SteamGridDB's key kept as the other accounts are
ts_run accounts "home 0; section Accounts; press down; press a; sleep 300; sleep 300; shot accounts-qr; press a; type joar; press start; type right; press start; sleep 300; sleep 300; sleep 300; shot accounts; \
    press a; press a; press down; press a; type KEY123; press start"
grep -q '^logout' "$TS/run/fake-steam.log" || { echo "FAIL thor accounts: Steam wasn't logged out"; fail=1; }
[ "$(grep -c '^login-qr' "$TS/run/fake-steam.log")" -ge 2 ] || { echo "FAIL thor accounts: A on Steam didn't start the sign-in with the app"; fail=1; }
grep -q '^sgdb_key=KEY123$' "$TS/data/accounts.conf" || { echo "FAIL thor accounts: no sgdb_key in accounts.conf"; fail=1; }
# the quick menu (Home held in a game), a board of tiles on the bottom screen: the sliders one under the other, then the
# choices three a row (down from the last slider is the game's mode, right of it the fan); A steps a choice and the
# game's mode is kept for the game; a tap on a slider sets its level; the meters show what the sysstat tool says; B closes
printf '#!/bin/sh\nprintf "cpu=20\\ncpu_mhz=2710\\ncpu_c=50\\ngpu=4\\ngpu_mhz=680\\ngpu_c=44\\nmem_used_mb=2048\\nmem_total_mb=7300\\nmem_pct=28\\npower_mw=3300\\npower_state=Charging\\nbattery=100\\nfan_pct=16\\n"\n' > "$TS/sysstat"; chmod +x "$TS/sysstat"
# (over a game, Quit game is the first tile: A on it asks the Home menu to end the game, main.cpp's homeMenu)
ts_run quick "home 0; quick $TS/roms/nds/Peel Quest.nds; quickstate; shot quick; press down; press down; press down; quickstate; press a; press right; press a; quickstate; press right; press a; quickstate; press up; quickstate; touch 1 435 130; quickstate; press b; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_check quick "quickstate: sel=0 top=[0-9]* bottom=[0-9]* volume=[0-9]* quit perf= fan=[a-z]* leds=[a-z]* leds_level=[a-z]* leds_effect=[a-z]*"
ts_check quick "quickstate: sel=3 .* quit perf= "
ts_check quick "press a: settings result 13"
ts_check quick "quickstate: sel=4 .* perf=powersave fan=moderate"
ts_check quick "quickstate: sel=5 .* perf=powersave fan=a"
ts_check quick "quickstate: sel=2 "
# (the tap at seven tenths of the Volume slider: 70; the old hit test, drawn and tested at two scales, made it 60 at a half)
ts_check quick "quickstate: sel=2 top=[0-9]* bottom=[0-9]* volume=70 "
ts_check quick "quickstate: closed"
# the battery the status bar shows: the handheld's, not a paired controller's (scope Device: the Thor's DualSense
# lists as ps-controller-battery-...; five of them here, so whichever order the directory gives, one comes first)
PS=$TS/power_supply; rm -rf "$PS"
for i in 1 2 3 4 5; do mkdir -p "$PS/ps-controller-battery-$i"; printf 'Battery\n' > "$PS/ps-controller-battery-$i/type"; printf 'Device\n' > "$PS/ps-controller-battery-$i/scope"; printf '37\n' > "$PS/ps-controller-battery-$i/capacity"; printf 'Discharging\n' > "$PS/ps-controller-battery-$i/status"; done
mkdir -p "$PS/battery"; printf 'Battery\n' > "$PS/battery/type"; printf '81\n' > "$PS/battery/capacity"; printf 'Discharging\n' > "$PS/battery/status"
# the quick menu's header: the memory and the heat on the right of the clock (the owner, 2026-12-01: "the thor button
# menu should also display ram usage and temps"); the stand-in sysstat's 2048 of 7300 MB, 50 and 44 degrees
ts_run quickhead "home 0; quick; sleep 300; shot quickhead" BANANA_SYSSTAT="$TS/sysstat"
qh=$(convert "$OUT/thor-st-quickhead-bot.png" -crop 560x70+620+18 +repage -threshold 40% -format '%[fx:int(mean*1000)]' info: 2>/dev/null)
[ "${qh:-0}" -gt 20 ] || { echo "FAIL thor quick menu: no RAM and temperatures on the header's right ($qh/1000 lit)"; fail=1; }
ts_run powerread "home 0; powerread" BANANA_POWER_SUPPLY="$PS"
ts_check powerread "powerread: 81 discharging"
# Power off, the last tile (the Thor's power button only sleeps it): A arms it, moving away disarms it, A twice turns it
# off (settings result 6, POWEROFF); not on the RG DS's board. Before it: Wi-Fi, Bluetooth and Screenshot (result 14:
# the quick menu closed, the screenshot tool run with its 0.3 s wait - a stand-in here)
printf '#!/bin/sh\necho "shot $1" >> "%s/shot.log"\n' "$TS" > "$TS/shot"; chmod +x "$TS/shot"; rm -f "$TS/shot.log"
ts_run quickpower "home 0; quick; quickstate; quicktile power; quickstate; press a; quickstate; press up; quickstate; quicktile power; press a; press a; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_check quickpower "quickstate: sel=0 .*leds_effect=[a-z]* night_light=[a-z]* wifi=[a-z]* bluetooth=[a-z]* shot power$"
ts_check quickpower "quickstate: sel=12 .* power$"
ts_check quickpower "press a: settings result 2"
ts_check quickpower "quickstate: sel=12 .* power=armed$"
ts_check quickpower "quickstate: sel=9 .* shot power$"
ts_check quickpower "press a: settings result 6"
ts_run quickshot "home 0; quick; quicktile screenshot; press a; quickstate; sleep 300" BANANA_SYSSTAT="$TS/sysstat" BANANA_SCREENSHOT="$TS/shot"
ts_check quickshot "press a: settings closed"
ts_check quickshot "quickstate: closed"
grep -qx 'shot 0.3' "$TS/shot.log" 2>/dev/null || { echo "FAIL thor quick menu: the screenshot tool wasn't run ($(cat "$TS/shot.log" 2>/dev/null))"; fail=1; }
# a tap anywhere on a tile or a slider is its own (the owner, 2026-11-19: only the icon took a tap): the board is hit-tested
# at the scale it was drawn at. Taps (640x480 px of the bottom screen's canvas): the Bottom screen slider at a half and at
# nine tenths of its width, the Stick lights tile (right column) by its text, the Light effect tile (middle) near its
# right edge, where the old hit test found the Wi-Fi tile
ts_run quicktouch "home 0; quick; shot quicktouch; quickstate; touch 1 320 97; quickstate; touch 1 549 97; quickstate; touch 1 541 207; quickstate; touch 1 402 269; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_check quicktouch "quickstate: sel=1 top=[0-9]* bottom=500 "
ts_check quicktouch "quickstate: sel=1 top=[0-9]* bottom=900 "
ts_check quicktouch "quickstate: sel=5 .* leds=yellow .* wifi=on "
ts_check quicktouch "quickstate: sel=7 .* leds_effect=breathe night_light=off wifi=on "
ts_not quicktouch "wifi=off"
# the shelf's tiles in a game list: one size for the whole system, its box's own shape, whatever each cover's shape
# (the owner's Thor, 2026-11-23: a tile took its own cover's shape, so the picture and its black window changed size at
# every step through a GBA list). Two GBA games here, a square cover in one colour and a wide one in another: each
# selected in turn, its picture on the plate measured (the colour's own rows and columns)
if command -v convert >/dev/null 2>&1; then
    mkdir -p "$TS/roms/gba/media/box"
    convert -size 600x600 xc:'#ff00ff' "$TS/roms/gba/media/box/Orchard Tactics.png"
    convert -size 900x600 xc:'#00ffff' "$TS/roms/gba/media/box/Tiny Fruit Advance.png"
    ts_run tilesize "lib gba 0; wait 1500; shot tile0; press right; wait 1500; shot tile1"
    tsz() { convert "$OUT/thor-st-$1-bot.png" -crop 400x460+420+380 +repage -fill black +opaque "$2" -trim -format '%wx%h' info: 2>/dev/null; }
    t0=$(tsz tile0 '#ff00ff'); t1=$(tsz tile1 '#00ffff')
    [ -n "$t0" ] && [ "$t0" = "$t1" ] || { echo "FAIL thor shelf: the selected tile's picture is $t0 for a square cover and $t1 for a wide one"; fail=1; }
    # swiping on the bottom screen's shelf (the owner, 2026-11-23): the selection follows the finger, one game for each
    # shelf step it moves (left: on to the next), back the other way; a quick flick one game; a mostly up-and-down move
    # nothing; nothing launched by any of them. Five GBA games
    for g in "Swipe A" "Swipe B" "Swipe C" "Swipe D" "Swipe E"; do : > "$TS/roms/gba/$g.gba"; done
    ts_run swipe "lib gba 0; wait 1500; where; hswipe 1 520 120 300 600; wait 800; where; hswipe 1 120 340 300 400; wait 800; where; hswipe 1 400 300 300 120; wait 800; where; hswipe 1 320 330 100 400; wait 800; where"
    grep -a "where\|hswipe" "$OUT/thor-st-swipe.log" > "$OUT/thor-st-swipe.trace"
    ts_check swipe "where: view 1 sys [0-9]* game 0"
    ts_check swipe "hswipe 520 to 120: 3 moves, used, view 1 game 3"
    ts_check swipe "hswipe 120 to 340: 1 moves, used, view 1 game 2"
    ts_check swipe "hswipe 400 to 300: 0 moves, used, view 1 game 3"	# (a flick: no step during it, one on release)
    ts_check swipe "hswipe 320 to 330: 0 moves, unused, view 1 game 3"
    ts_not swipe "starting\|launch"
    rm -f "$TS/roms/gba/Swipe "*.gba
    # the box's width while it fades from one game to the next: the same as at rest (the owner, 2026-11-23: "it gets wider
    # temporarily during the transition"). The fade drew both pictures stretched to the element's width - right for a
    # picture centred in it, not for the Thor's box, set against the element's left edge. Two GBA covers in magenta and
    # cyan; the box's columns (saturated, bright) at rest and in the fade's frames, the background's glow left out
    convert -size 600x600 xc:'#ff00ff' "$TS/roms/gba/media/box/Orchard Tactics.png"
    convert -size 900x600 xc:'#00ffff' "$TS/roms/gba/media/box/Tiny Fruit Advance.png"
    ts_run fadewidth "lib gba 0; wait 3000; shot fw0; press right; wait 16; rawframe fw1 99; wait 33; rawframe fw2 99; wait 33; rawframe fw3 99; wait 400; shot fw4"
    # (the box: saturated and not dark - magenta and cyan are 50% lightness, so a lightness cut alone found only the
    # spine's white title, which Creato's thinner letters no longer leave after the Open)
    boxw() { convert "$OUT/thor-st-$1-top.png" -crop 760x760+100+120 +repage -colorspace HSL -separate -delete 0 \( -clone 0 -threshold 60% \) \( -clone 1 -threshold 30% \) -delete 0,1 -compose multiply -composite -morphology Open Disk:4 -trim -format '%w' info: 2>/dev/null; }
    w0=$(boxw fw0); w4=$(boxw fw4)
    for f in fw1 fw2 fw3; do
        w=$(boxw $f)
        [ -n "$w" ] && [ "$w" -le $((w0 + 4)) ] && [ "$w" -le $((w4 + 4)) ] || { echo "FAIL thor shelf: the box is $w px wide in $f of the fade, $w0 at rest before and $w4 after"; fail=1; }
    done
    # a game's box after a game with no cover (the owner's GBA list starts on a homebrew ROM with none): the box drawn
    # before it - another list's, a DS case - must not stand in for the new game's while that one is being made. It did,
    # in the other system's case and size, for five frames on the owner's Thor, 2026-11-23. A DS game's cover in
    # yellow, a GBA list starting on a game with none, then a step to one with a cover: no yellow in those frames
    # ("rawframe": as the device draws while the box is still being made; "shot" finishes it first. sbm: a frame on the
    # game with no cover, as the device draws dozens of)
    mkdir -p "$TS/roms/nds/media/box"; for b in "$TS/roms/nds/media/box/"*.png; do [ -f "$b" ] && cp "$b" "$b.kept"; done
    for r in "$TS/roms/nds/"*.nds; do n=${r##*/}; convert -size 560x500 xc:'#ffff00' "$TS/roms/nds/media/box/${n%.*}.png"; done
    : > "$TS/roms/gba/Aaa Plain.gba"
    ts_run stalebox "lib nds 0; wait 3000; shot sb0; lib gba 0; wait 3000; rawframe sbm; press right; wait 16; rawframe sb1; wait 16; rawframe sb2; wait 33; rawframe sb3"
    for f in sb1 sb2 sb3; do
        n=$(convert "$OUT/thor-st-$f-top.png" -fuzz 15% -fill black +opaque '#ffff00' -fill white -opaque '#ffff00' -format '%[fx:int(mean*w*h)]' info: 2>/dev/null)
        [ "${n:-1}" -lt 50 ] || { echo "FAIL thor shelf: $f, a GBA game after one with no cover, shows the DS game's box from before ($n px)"; fail=1; }
    done
    n=$(convert "$OUT/thor-st-sb0-top.png" -fuzz 15% -fill black +opaque '#ffff00' -fill white -opaque '#ffff00' -format '%[fx:int(mean*w*h)]' info: 2>/dev/null)
    [ "${n:-0}" -gt 1000 ] || echo "FAIL thor shelf: the stale-box check's DS box isn't yellow ($n px): the check proves nothing"
    rm -f "$TS/roms/gba/Aaa Plain.gba" "$TS/roms/nds/media/box/"*.png
    for b in "$TS/roms/nds/media/box/"*.kept; do [ -f "$b" ] && mv "$b" "${b%.kept}"; done
    rm -rf "$TS/roms/gba/media"
fi
# over a game with every tile there is (15 on the owner's Thor, 2026-11-23: the Thor's own and the Thor-against-Android
# ones together made five rows, the fifth drawn over the Close and Change chips): the rows fit above the chips, whose
# strip is the one the board without a game has
mkdir -p "$TS/lx"; for t in refresh-for game-profile; do printf '#!/bin/sh\n' > "$TS/lx/$t"; chmod +x "$TS/lx/$t"; done
echo gba > "$TS/run/screens-game"
ts_run quickfull "home 0; quick /roms/gba/x.gba; quickstate; shot quickfull" BANANA_SYSSTAT="$TS/sysstat" BANANA_LIBEXEC="$TS/lx"
rm -f "$TS/run/screens-game"
ts_check quickfull "quickstate: sel=0 .* quit perf=.* night_light=[a-z]* bottom_screen=auto refresh=system profile wifi=[a-z]* bluetooth=[a-z]* shot power$"
if command -v compare >/dev/null 2>&1; then
    for f in quicktouch quickfull; do convert "$OUT/thor-st-$f-bot.png" -crop 420x96+40+952 +repage "$OUT/thor-st-$f-chip.png"; done
    [ "$(compare -metric AE "$OUT/thor-st-quicktouch-chip.png" "$OUT/thor-st-quickfull-chip.png" null: 2>&1 | awk '{ printf "%d", $1 }')" = 0 ] ||
        { echo "FAIL thor quick menu: with every tile over a game, the last row is drawn over the Close chip"; fail=1; }
fi
# a slider follows the finger (the owner: "brightness sliders for screens are not smooth when dragging your finger"):
# down at nine tenths of Bottom screen, moved to a half, then to three tenths, lifted there. The level is live as the
# finger goes (drag=), kept at the lift; the plate drawn under the finger mid-drag ($OUT/thor-st-quickdrag-bot.png)
ts_run quickdrag "home 0; quick; shot quickdrag0; tdown 550 97; quickstate; tmove 400 97; tmove 320 97; quickstate; shot quickdrag; tmove 205 97; quickstate; tup 205 97; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_check quickdrag "tdown 550 97: settings result 1"
ts_check quickdrag "quickstate: sel=1 top=[0-9]* bottom=[0-9]* .* drag=900$"
ts_check quickdrag "tmove 320 97: moved"
ts_check quickdrag "quickstate: sel=1 top=[0-9]* bottom=[0-9]* .* drag=500$"
ts_check quickdrag "quickstate: sel=1 top=[0-9]* bottom=[0-9]* .* drag=300$"
ts_check quickdrag "quickstate: sel=1 top=[0-9]* bottom=300 .* power$"
ts_not quickdrag "bottom=300 .* drag="	# (kept only at the lift)
# closed (B) under a dragging finger: the level kept stays (the live one put back), and the slider is let go
ts_run quickdrag-close "home 0; quick; shot qdc; tdown 549 97; tmove 100 97; quickstate; press b; quickstate; quick; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_check quickdrag-close "quickstate: sel=1 top=[0-9]* bottom=300 .* drag=100$"
ts_check quickdrag-close "quickstate: closed"
ts_check quickdrag-close "quickstate: sel=0 top=[0-9]* bottom=300 .* power$"
ts_run quickpower-rgds "home 0; quick; quickstate" BANANA_BOARD=rgds BANANA_SYSSTAT="$TS/sysstat"
ts_not quickpower-rgds "quickstate: .* power"
ts_check quickpower-rgds "quickstate: sel=0 "
ts_not quickpower-rgds "quickstate: .* perf="
# outside a game (the Thor): the Performance tile is the mode every game without its own starts in (settings.conf's
# default_perf, before its system's; banana-perf and run-rocknix as for a game's own); over a game it stays the game's
# (per-game-perf.conf). Read back when the quick menu opens again; gameperf names the mode a game would start in
sed -i '/^default_perf *=/d' "$TS/data/settings.conf"
pg=$(cat "$TS/data/per-game-perf.conf" 2>/dev/null)
ts_run quickperf "home 0; gameperf steady Peel Quest.nds; gameperf steady Other.nds; quick; quickstate; press down; press down; press down; quickstate; press a; quickstate; press b; quick; quickstate; \
    gameperf steady Other.nds; gameperf - Other.nds; gameperf steady Peel Quest.nds" BANANA_SYSSTAT="$TS/sysstat"
ts_check quickperf "gameperf: powersave Peel Quest.nds"
ts_check quickperf "gameperf: steady Other.nds"
ts_check quickperf "quickstate: sel=0 top=[0-9]* bottom=[0-9]* volume=[0-9]* perf= fan=[a-z]* "
ts_check quickperf "quickstate: sel=3 .* perf= fan="
ts_check quickperf "quickstate: sel=3 .* perf=powersave fan="
ts_check quickperf "quickstate: sel=0 .* perf=powersave fan="
ts_not quickperf "quickstate: .* quit"
grep -q '^default_perf = powersave$' "$TS/data/settings.conf" || { echo "FAIL thor quick menu: the default mode wasn't kept: $(grep default_perf "$TS/data/settings.conf")"; fail=1; }
[ "$(cat "$TS/data/per-game-perf.conf" 2>/dev/null)" = "$pg" ] || { echo "FAIL thor quick menu: outside a game, a game's own mode changed"; fail=1; }
# (a game without its own mode starts in the default; a game's own still wins)
[ "$(grep -c '^banana-ui: gameperf: powersave Other.nds$' "$OUT/thor-st-quickperf.log")" = 2 ] || { echo "FAIL thor quick menu: a game without its own mode doesn't start in the default"; fail=1; }
[ "$(grep -c '^banana-ui: gameperf: powersave Peel Quest.nds$' "$OUT/thor-st-quickperf.log")" = 2 ] || { echo "FAIL thor quick menu: a game's own mode lost to the default"; fail=1; }
sed -i '/^default_perf *=/d' "$TS/data/settings.conf"
ts_run quickperf-none "home 0; gameperf - Other.nds" BANANA_SYSSTAT="$TS/sysstat"
ts_check quickperf-none "gameperf: balanced Other.nds"
grep -q '^Peel Quest.nds = powersave$' "$TS/data/per-game-perf.conf" 2>/dev/null || { echo "FAIL thor quick menu: the game's performance mode wasn't kept"; fail=1; }
# Settings > Power > Sleep under ROCKNIX (no bananad there): A twice asks the handheld tool for ROCKNIX's sleep
# (handheld sleep-now: the power key's rocknix-fake-suspend) and closes the settings; bananad's file isn't written
rm -f "$TS/handheld.log" "$TS/sleep-now"
ts_run rxsleep "home 0; section Power; press a; press right; press a; sleep 300" BANANA_ROCKNIX=1 BANANA_SLEEP_REQUEST="$TS/sleep-now"
ts_check rxsleep "press a: settings closed"
grep -qx 'sleep-now' "$TS/handheld.log" 2>/dev/null || { echo "FAIL thor sleep: the Sleep row didn't run handheld sleep-now: $(cat "$TS/handheld.log" 2>/dev/null | tr '\n' ' ')"; fail=1; }
[ ! -e "$TS/sleep-now" ] || { echo "FAIL thor sleep: the Sleep row asked bananad under ROCKNIX"; fail=1; }
# the level card (ROCKNIX's osd-watch: every change of a level, the menu's own too): the menu's own slider just moved
# is no news, a level changed elsewhere is (osdown: the menu changed one itself in the last moment)
ts_run osdown "home 0; osdown; quick; press left; osdown" BANANA_SYSSTAT="$TS/sysstat"
ts_check osdown "osdown: no"
ts_check osdown "osdown: yes"
# the battery empty under ROCKNIX (no bananad, and ROCKNIX powers off at no level): two readings in a row at or under
# battery_shutdown_percent (3) while discharging shut it down (the game quit first, so it saves); one low reading, one
# on the charger or plugged in and full, or one above it in between, don't; the RG DS's menu leaves it to bananad
ts_run lowbat "home 0; battery 3; battery 50; battery 3; battery 2 charging; battery 2 charging; battery 2 idle; battery 2 idle; battery 4; battery 4" BANANA_ROCKNIX=1
ts_not lowbat "battery empty"
ts_run lowbat-off "home 0; battery 3; battery 2" BANANA_ROCKNIX=1
ts_check lowbat-off "battery empty: 2% twice in a row, shutting down"
[ "$(grep -c 'battery empty' "$OUT/thor-st-lowbat-off.log")" = 1 ] || { echo "FAIL thor battery: not one shutdown"; fail=1; }
ts_run lowbat-bananad "home 0; battery 3; battery 2"
ts_not lowbat-bananad "battery empty"
# the theme's fades (no iris at these shapes): a game ending (black to the menu), the boot into the menu, the arrival,
# the menu to the shutdown; each frame drawn at the screens' sizes, the first and last as they should be
ts_run fades "home 0; wait 2400; trans game fade-game-0 0; trans game fade-game-110 110; trans game fade-game-220 220; trans boot fade-boot-130 130; \
    trans arrival fade-arrival-420 420; trans arrival fade-arrival-2400 2400; trans arrival fade-arrival-3800 3800; trans outro fade-outro-200 200"
ts_check fades "trans game fade-game-0 at 0 ms (fades 1)"
if command -v convert >/dev/null; then
    for f in game-0 arrival-3800 outro-200; do
        [ "$(convert "$OUT/thor-st-fade-$f-top.png" -format '%[fx:maxima]' info: 2>/dev/null)" = 0 ] || { echo "FAIL thor fades: $f isn't black"; fail=1; }
    done
    for f in game-110 game-220 boot-130 arrival-420; do
        [ "$(identify -format '%wx%h' "$OUT/thor-st-fade-$f-top.png" 2>/dev/null)" = 1920x1080 ] || { echo "FAIL thor fades: $f's top isn't 1920x1080"; fail=1; }
        [ "$(convert "$OUT/thor-st-fade-$f-top.png" -format '%[fx:standard_deviation>0.01]' info: 2>/dev/null)" = 1 ] || { echo "FAIL thor fades: $f is blank"; fail=1; }
    done
    cmp -s "$OUT/thor-st-fade-game-110-top.png" "$OUT/thor-st-fade-game-220-top.png" && { echo "FAIL thor fades: the game's fade doesn't move"; fail=1; }
    # the setup at the Thor's shapes: true black, the status bar over the top screen (lit pixels in its first 90 lines),
    # every slide drawn
    for s in lang controls home home-paired steam steam-ok steam-confirm steam-wrong steam-qr steam-qr-failed accounts-qr done quick; do
        [ "$(convert "$OUT/thor-st-$s-bot.png" -format '%[fx:standard_deviation>0.01]' info: 2>/dev/null)" = 1 ] || { echo "FAIL thor setup: $s's bottom is blank"; fail=1; }
    done
    [ "$(convert "$OUT/thor-st-lang-top.png" -format '%[pixel:p{4,1075}]' info: 2>/dev/null)" = "srgb(0,0,0)" ] || { echo "FAIL thor setup: the top isn't true black"; fail=1; }
    [ "$(convert "$OUT/thor-st-lang-top.png" -crop 1920x90+0+0 -format '%[fx:maxima>0.5]' info: 2>/dev/null)" = 1 ] || { echo "FAIL thor setup: no status bar on the setup's top screen"; fail=1; }
fi

# the PC games hub (the PC games tile's page where the image has the pc-games tool): the real tool's list of a made-up
# shelf (two games on the card, one only in the Steam library), a game's sheet and a setting changed in its .pc, the
# folder taken off the card only on the second A, and a download through a stand-in for the steam tool
PCF=$TS/pcroms; rm -rf "$PCF"; mkdir -p "$PCF/Alpha/bin" "$PCF/Beta"
head -c 300000 /dev/zero > "$PCF/Alpha/bin/alpha.exe"; head -c 2000 /dev/zero > "$PCF/Alpha/tool.exe"; head -c 4000 /dev/zero > "$PCF/Beta/beta.exe"
printf 'exe = Alpha/bin/alpha.exe\n' > "$PCF/Alpha.pc"; printf 'exe = Beta/beta.exe\n' > "$PCF/Beta.pc"; printf 'steam = 4242\n' > "$PCF/Cloudy.pc"
printf '#!/bin/sh\nRUN=${BANANA_RUN:-/run/banana}\ncase $1 in\nstatus) echo ready=yes; echo user=tester ;;\ninstall) echo "4242 40 downloading" > "$RUN/steam.progress"; sleep 0.3; echo "4242 100 done" > "$RUN/steam.progress" ;;\nstop) echo "$2 0 stopped" > "$RUN/steam.progress" ;;\nesac\n' > "$TS/pcsteam"; chmod +x "$TS/pcsteam"
rm -f "$TS/run/steam.progress"
# the memory mode's rows (E19, review 20 item 3): Memory and Merge memory written to the game's .pc, and the last run's
# record from pc-memory.tsv as a line (7066 MB: 6.9 GB, swapped)
printf 'Alpha\t2026-11-30\t7500\t7100\t1200\t7066\t3\tswapped\nOther\t2026-11-29\t7500\t3000\t0\t2900\t0\tfits\n' > "$TS/data/pc-memory.tsv"
ts_run pcmem "home 0; pcgames; press a; pcstate; frame; shot pc-mem; press down; press down; press down; press down; press down; press right; press down; press right; press right; pcstate" \
    BANANA_PCGAMES="$HERE/../system/rootfs/usr/libexec/banana/pc-games" BANANA_PC_ROMS="$PCF" BANANA_STEAM="$TS/pcsteam"
ts_check pcmem "pcstate: level=1 .* rows=play|preset:Balanced|hud:Off|d3d:DXVK (Vulkan)|keys:The pad|mem:Auto|ksm:Auto|exe:alpha.exe|memlast:Needed 6.9 GB, swapped|remove|"
ts_check pcmem "pcstate: level=1 .* row=6 rows=play|preset:Balanced|hud:Off|d3d:DXVK (Vulkan)|keys:The pad|mem:Tight|ksm:Off|"
grep -q '^mem = tight$' "$PCF/Alpha.pc" && grep -q '^ksm = off$' "$PCF/Alpha.pc" || { echo "FAIL thor pc games: Memory / Merge memory weren't written to the game's .pc: $(cat "$PCF/Alpha.pc")"; fail=1; }
printf 'exe = Alpha/bin/alpha.exe\n' > "$PCF/Alpha.pc"
ts_run pc "home 0; pcgames; pcstate; shot pc; press a; pcstate; press down; press right; pcstate; shot pc-sheet; press up; press up; press a; pcstate; press a; pcstate; press y; press y; pcstate; press a; press a; sleep 100; wait 1100; pcstate; sleep 600; wait 1100; pcstate; press b; press b; pcstate" \
    BANANA_PCGAMES="$HERE/../system/rootfs/usr/libexec/banana/pc-games" BANANA_PC_ROMS="$PCF" BANANA_STEAM="$TS/pcsteam"
ts_check pc "pcgames open"
ts_check pc "pcstate: level=0 filter=0 shown=3 game=Alpha state=installed"
ts_check pc "pcstate: level=1 .* rows=play|preset:Balanced|hud:Off|d3d:DXVK (Vulkan)|keys:The pad|mem:Auto|ksm:Auto|exe:alpha.exe|memlast:Needed 6.9 GB, swapped|remove|"
ts_check pc "pcstate: level=1 .* row=1 rows=play|preset:Careful|"
ts_check pc "pcstate: level=1 .* game=Alpha state=installed row=9 "
ts_check pc "pcstate: level=0 filter=0 shown=3 game=Alpha state=cloud\|pcstate: level=0 filter=0 shown=2 "
ts_check pc "pcstate: level=0 filter=2 shown=[12] game=Cloudy state=cloud"
ts_check pc "dl=4242:40:downloading"
ts_check pc "dl=4242:100:done"
ts_check pc "pcstate: closed"
grep -q '^preset = compatible$' "$PCF/Alpha.pc" 2>/dev/null || [ ! -f "$PCF/Alpha.pc" ] || { echo "FAIL thor pc games: the sheet's Compatibility wasn't written to the game's .pc"; fail=1; }
[ ! -d "$PCF/Alpha" ] || { echo "FAIL thor pc games: Remove from the card left the game's folder"; fail=1; }
[ -d "$PCF/Beta" ] || { echo "FAIL thor pc games: another game's folder is gone"; fail=1; }
# (without the tool the tile is its plain shelf)
ts_run pc-none "home 0; pcgames; pcstate"
ts_check pc-none "pcgames no hub"

# touch targets on the bottom screen in Peel (E3): every one at least 112 x 112 px (BANANA_TOUCHDEBUG logs the smallest of
# each page), a chip pressed where it is drawn (B Back on the left; between the chips nothing), and one tap acting on a
# switch row (Quick resume flips at once, and is saved)
sed -i 's/^theme = .*/theme = user:peel/' "$TS/data/settings.conf"
sed -i '/^quick_resume *=/d' "$TS/data/settings.conf"
ts_run touch "home 0; press start; press a; wait 400; frame; rowstate; touch 1 330 320; rowstate; touch 1 320 465; touch 1 60 465; rowstate; frame" BANANA_TOUCHDEBUG=1
ts_check touch "touch 330 320: settings result 2"
ts_check touch "rowstate: row sel=4 Nintendo DS|Quick resume|quick_resume|.*|On|choice"
ts_check touch "touch 320 465: settings result 0"
ts_check touch "touch 60 465: settings result 1"
ts_check touch "rowstate: grid sel=0"
grep -q '^quick_resume = on' "$TS/data/settings.conf" || { echo "FAIL thor touch: one tap on Quick resume wasn't saved"; fail=1; }
grep 'touch targets:' "$OUT/thor-st-touch.log" | awk '{ if ($(NF-3) < 112 || $(NF-1) < 112) { print "FAIL thor touch: a target under 112 px: " $0; bad = 1 } } END { exit bad }' || fail=1
grep -q 'touch targets:' "$OUT/thor-st-touch.log" || { echo "FAIL thor touch: BANANA_TOUCHDEBUG logged no targets"; fail=1; }
# the dock's app shortcuts in Peel (E15): Files opens from the home and from a library and B goes back where it was; the
# gear opens Settings, the Select button the search (both were dead taps)
ts_run dock "home 0; wait 600; frame; touch 1 222 450; press b; press right; touch 1 162 450; press b; touch 1 60 450; press b; press a; wait 600; frame; touch 1 290 450; press b; press right"
ts_check dock "touch 222 450: files open"
ts_check dock "press right: used, view 0 "
ts_check dock "touch 162 450: settings open"
ts_check dock "touch 60 450: search open"
ts_check dock "touch 290 450: files open"
ts_check dock "press right: used, view 1 "
# the confirm dialog (E9): A on an action row asks (Cancel picked first: A again takes it back), the action's button
# does it (Restart: settings result 5, REBOOT); one tap on an action row asks at once, B takes it back; no help says
# "Press A twice" any more
ts_run confirm "home 0; section Power; press down; press a; rowstate; press a; rowstate; press a; press right; rowstate; press a; frame; touch 1 300 140; rowstate; press b; rowstate"
ts_check confirm "rowstate: row sel=[0-9]* Power|Restart|reboot|||action confirm=reboot:cancel"
ts_check confirm "rowstate: row sel=[0-9]* Power|Restart|reboot|||action confirm=reboot:do"
ts_check confirm "press a: settings result 5"
[ "$(grep -c 'confirm=reboot:cancel' "$OUT/thor-st-confirm.log")" = 2 ] || { echo "FAIL thor confirm: a tap on Restart didn't ask at once"; fail=1; }
[ "$(grep -c 'settings result 5' "$OUT/thor-st-confirm.log")" = 1 ] || { echo "FAIL thor confirm: Cancel (or B) restarted"; fail=1; }
grep rowstate "$OUT/thor-st-confirm.log" | tail -1 | grep -q "action$" || { echo "FAIL thor confirm: B left the dialog up"; fail=1; }
if grep -q 'Press A twice' "$HERE/src/settings.cpp"; then echo "FAIL: a help still says Press A twice (E9)"; fail=1; fi
# the choice list (E7): A on Screensaver opens its list (the one set picked first), DOWN and A on "After 5 minutes" sets it
# and closes the list; B closes it with nothing changed; a tap on the row's value opens it too
sed -i '/^screensaver_seconds *=/d' "$TS/data/settings.conf"; printf 'screensaver_seconds = 60\n' >> "$TS/data/settings.conf"
ts_run choice "home 0; section Display & sound; rowkey screensaver_seconds; rowstate; press a; rowstate; shot choice; press down; press down; rowstate; press a; rowstate; press a; press down; press b; rowstate; frame; touch 1 500 310; rowstate; press b"
ts_check choice "rowstate: row sel=[0-9]* Display & sound|Screensaver|screensaver_seconds|.*|After 1 minute|choice choices=screensaver_seconds:After 1 minute/After 1 minute"
ts_check choice "choices=screensaver_seconds:After 5 minutes/After 1 minute"
ts_check choice "rowstate: row sel=[0-9]* Display & sound|Screensaver|screensaver_seconds|.*|After 5 minutes|choice$"
grep -q '^screensaver_seconds = 300' "$TS/data/settings.conf" || { echo "FAIL thor choice: After 5 minutes wasn't saved"; fail=1; }
[ "$(grep 'rowstate' "$OUT/thor-st-choice.log" | sed -n 5p | grep -c 'After 5 minutes|choice$')" = 1 ] || { echo "FAIL thor choice: B on the list changed the value or left it up"; fail=1; }
grep 'rowstate' "$OUT/thor-st-choice.log" | sed -n 6p | grep -q 'choices=screensaver_seconds:' || { echo "FAIL thor choice: a tap on the value didn't open the list"; fail=1; }
# the toast (E9): one up with details; X opens them, B takes them back; gone after its 2.8 s
ts_run toast "home 0; section Network; say critical Couldn't connect to Home-5G|Wrong password; wait 80; shot toast-in; wait 400; toaststate; shot toast; press x; toaststate; press b; say good Saved on the card; wait 3000; toaststate"
ts_check toast "toast: critical: Couldn't connect to Home-5G (X Details: Wrong password)"
ts_check toast "toaststate: critical|Couldn't connect to Home-5G|Wrong password$"
ts_check toast "toaststate: critical|Couldn't connect to Home-5G|Wrong password|details"
ts_check toast "toaststate: none"
# what the system has to say once: an update rolled back (banana-slot's updates/.rolled-back), a PC game out of memory
# (pc-memory's state); each said once, its file gone after
mkdir -p "$TS/data/updates"; echo "0.6.0 b 0.5.9 a" > "$TS/data/updates/.rolled-back"; echo "oom Cyber Quest 2077 15800" > "$TS/run/pc-memory.state"
ts_run sysnotice "home 0; sysnotice; sysnotice; sysnotice"
ts_check sysnotice "notice: The update didn't start: Banana 0.6.0 didn't start, so the handheld went back to 0.5.9."
ts_check sysnotice "notice: Cyber Quest 2077 ran out of memory: It used about 15.4 GB"
ts_check sysnotice "notice: none"
[ ! -e "$TS/data/updates/.rolled-back" ] && [ ! -e "$TS/run/pc-memory.state" ] || { echo "FAIL thor notices: a notice's file was left (said again at the next look)"; fail=1; }
# (the rollback kept as the last one, for Settings > System > Updates > Update's line)
grep -q '^0.6.0 b 0.5.9 a' "$TS/data/updates/last-rollback" 2>/dev/null || { echo "FAIL thor notices: the rollback wasn't kept as updates/last-rollback"; fail=1; }
# a drag over Peel's grid (E3): a row's height up moves the cursor a row on (4 systems), down a row back; a tap still picks
ts_run drag "home 0; wait 600; frame; swipe 200 200 200 40; frame; swipe 200 100 200 260; frame; swipe 300 100 300 102"
ts_check drag "swipe 200 200 -> 200 40: used, view 0 sys 4 "
ts_check drag "swipe 200 100 -> 200 260: used, view 0 sys 0 "
ts_check drag "swipe 300 100 -> 300 102: used, view 0 sys 1 "
# Peel's d-pad steps a row of its grid by the grid's own columns (E8 "row+" / "row-": 4 here)
ts_run rows "home 0; wait 600; frame; press down; press up"
ts_check rows "press down: used, view 0 sys 4 "
ts_check rows "press up: used, view 0 sys 0 "
# touch scrolling (the owner, 2026-12-01: "smoothly scroll with touch"): a slow drag up Peel's grid moves it while the
# finger is still down (a row for each row's height), back down returns it; a short quick flick steps on release
cp "$TS/data/settings.conf" "$TS/settings.vdrag-bak"; sed -i 's/^theme = .*/theme = user:peel/' "$TS/data/settings.conf"
ts_run vdrag "home 0; wait 900; frame; vdrag 1 100 200 90 600; wait 500; frame; vdrag 1 100 90 200 600; wait 500; frame; vdrag 1 100 200 150 64"
ts_check vdrag "vdrag 200 to 90 in 600 ms: 1 moves, at 4 while held, used, view 0 sys 4 "
ts_check vdrag "vdrag 90 to 200 in 600 ms: 1 moves, at 0 while held, used, view 0 sys 0 "
ts_check vdrag "vdrag 200 to 150 in 64 ms: 0 moves, at 0 while held, used, view 0 sys 4 "
mv "$TS/settings.vdrag-bak" "$TS/data/settings.conf"
# the old Menu look > Motion Off (the top screen's movement and shine, nothing else) reads as E11's Full, not Reduced:
# Reduced also cuts every fade and steps the screensaver once in 6 s (the owner's Thor, 2026-12-01: "very laggy")
cp "$TS/data/settings.conf" "$TS/settings.motion-bak"; sed -i '/^motion *=/d' "$TS/data/settings.conf"; echo "motion = off" >> "$TS/data/settings.conf"
ts_run motionold "home 0; section Display & sound; rowkey motion; rowstate"
ts_check motionold "rowstate: row .*|Motion|motion|.*|Full|"
mv "$TS/settings.motion-bak" "$TS/data/settings.conf"
sed -i 's/^theme = .*/theme = user:thor-oled/' "$TS/data/settings.conf"
