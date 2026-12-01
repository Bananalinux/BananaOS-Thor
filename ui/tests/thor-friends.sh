# The Friends window on the Thor (settings_friends.cpp: a panel over the main menu's top screen; sourced by run.sh after setup-thor.sh: $OUT, $HERE, $FX and
# $fail are its), with the Steam tool's stand-in (fake-steam.sh: its friends list from $FAKE_STEAM_FRIENDS): signed out
# (Discord's row and the sign-in, the code from the page, then the list once the app approved it), an empty list, a
# mixed one with long names, 200 friends paged through, Steam not answering (the last list kept and said so), the
# button in the top screen's bottom-left corner (its tap, R3), closing (B, a tap outside, the bottom screen), the fade,
# a drag, Discord's row starting the Discord entry. The
# PNGs are $OUT/thor-fr-*.png
TF=$OUT/thor-friends; rm -rf "$TF"; mkdir -p "$TF/data" "$TF/run" "$TF/pc/steam/avatars" "$TF/apps/discord"
cp -r "$FX/roms" "$TF/"; cp -r "$FX/data/." "$TF/data/"; echo "setup 2" > "$TF/data/setup-done"
# (the Friends button and the tabs home are Thor OLED's: pinned, Peel is the Thor's default since E14)
sed -i '/^theme *=/d' "$TF/data/settings.conf"; echo "theme = user:thor-oled" >> "$TF/data/settings.conf"
touch "$TF/apps/discord/Discord.app"
# an avatar (a real JPEG, as Steam's), and the lists
convert -size 64x64 gradient:'#3d8bff'-'#ff3d8b' "$TF/pc/steam/avatars/a1.jpg" 2>/dev/null
printf '76561198000000011\tonline\tamy in game\t%s\t1145360\tHades\t\n' "$TF/pc/steam/avatars/a1.jpg" > "$TF/mixed.tsv"
printf '76561198000000012\taway\tAway Al\t\t\t\t\n76561198000000013\tonline\tZed with an extraordinarily long Steam name that never ends at all\t\t2000\tA game with a title far too long for any row on the bottom screen\t\n' >> "$TF/mixed.tsv"
printf '76561198000000014\toffline\tbob offline\t\t\t\t1763589200\n76561198000000015\toffline\tcarol\t\t\t\t\n' >> "$TF/mixed.tsv"
: > "$TF/empty.tsv"
i=0; : > "$TF/many.tsv"
while [ $i -lt 200 ]; do
    if [ $i -lt 30 ]; then st=online; else st=offline; fi
    printf '7656119800000%04d\t%s\tFriend %03d\t\t\t\t\n' $i $st $i >> "$TF/many.tsv"; i=$((i + 1))
done
# tf_run <name> <script> [env...]: the log in $OUT/thor-fr-<name>.log
tf_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_CHECK=0 BANANA_SCRAPE=/bin/true \
        BANANA_RUN="$TF/run" BANANA_PC="$TF/pc" BANANA_STEAM="$HERE/tests/fake-steam.sh" BANANA_DISCORD_APP="$TF/apps/discord/Discord.app" \
        BANANA_LEGCORD="$TF/no-legcord" BANANA_NOW=1763600000 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-fr-$n-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../buildroot/board/thor/systems.conf" \
        --roms "$TF/roms" --data "$TF/data" --script "$scr" 2> "$OUT/thor-fr-$n.log" || { echo "FAIL thor friends: banana-ui ($n) exited $?"; fail=1; }
}
tf_check() { grep -q -- "$2" "$OUT/thor-fr-$1.log" || { echo "FAIL thor friends ($1): no '$2'"; fail=1; }; }
tf_not() { if grep -q -- "$2" "$OUT/thor-fr-$1.log"; then echo "FAIL thor friends ($1): '$2'"; fail=1; fi; }
tf_px() { convert "$OUT/thor-fr-$1.png" -format "%[fx:int(255*p{$2,$3}.r)] %[fx:int(255*p{$2,$3}.g)] %[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }

# signed out: Discord's row and the sign-in; A on the sign-in shows the Steam app's code, the stand-in approves it,
# and the list comes
rm -f "$TF/run/fake-steam.user" "$TF/pc/steam/friends.tsv"
tf_run signin "home 0; friends; friendsstate; shot signedout; press down; friendsstate; shot signin; press a; sleep 400; friendsstate; shot qr; \
    sleep 2600; friendsstate 3000; shot after" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_check signin "friendsstate: user= friends=0 online=0 sel=1 top=0 rows=2 shown=\[Discord\]|\[Sign in\]|"
tf_check signin "friendsstate: user= .* sel=1 "
tf_check signin "friends: steam sign-in"
tf_check signin "friendsstate: user= .*sel=1 .* qr"
tf_check signin "friendsstate: user=scanned friends=5 online=3 sel=2 .*shown=\[Discord\]|(Online (3))|amy in game|Away Al|Zed with"
tf_check signin "line=friends 5 online 3"
# (the Friends window's sign-in is the web one: Steam gives the friends list to no other - the owner's Thor, 2026-11-23)
grep -q '^web-login-qr' "$TF/run/fake-steam.log" 2>/dev/null || { echo "FAIL thor friends: the sign-in from Friends wasn't steam web-login-qr: $(cut -d' ' -f1 "$TF/run/fake-steam.log" 2>/dev/null | sort -u | tr '\n' ' ')"; fail=1; }

# an empty list
echo scanned > "$TF/run/fake-steam.user"; rm -f "$TF/pc/steam/friends.tsv"
tf_run empty "home 0; friends; friendsstate 3000; shot empty" FAKE_STEAM_FRIENDS="$TF/empty.tsv"
tf_check empty "friendsstate: user=scanned friends=0 online=0 .*shown=\[Discord\]|(No Steam friends yet.)|"

# mixed, long names: the first friend picked, the groups, the offline ones under their header
cp "$TF/mixed.tsv" "$TF/pc/steam/friends.tsv"
tf_run mixed "home 0; friends; friendsstate 3000; shot mixed; press down; press down; press down; press down; friendsstate; shot offline; press up; press up; press up; press up; press up; friendsstate; shot discord" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_check mixed "friendsstate: user=scanned friends=5 online=3 sel=2 top=0 "
tf_check mixed "shown=.*(Offline (2))|bob offline|"
tf_check mixed "friendsstate: .* sel=0 top=0 .*shown=\[Discord\]"
# (the picked friend's avatar in the window: its gradient, not the panel's dark)
set -- $(tf_px mixed-mixed-top 560 395); [ $(( ${1:-0} + ${2:-0} + ${3:-0} )) -gt 120 ] || { echo "FAIL thor friends (mixed): no avatar in the window ($*)"; fail=1; }

# 200 friends: paged with R, down to the last, up to the first
cp "$TF/many.tsv" "$TF/pc/steam/friends.tsv"
tf_run many "home 0; friends; friendsstate 3000; shot many; press r; press r; press r; friendsstate; shot paged; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; press r; friendsstate; shot end; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press l; press up; press up; friendsstate" FAKE_STEAM_FRIENDS="$TF/many.tsv"
tf_check many "friendsstate: user=scanned friends=200 online=30 sel=2 top=0 rows=203 "
tf_check many "friendsstate: user=scanned friends=200 online=30 sel=17 top=15 "
tf_check many "friendsstate: user=scanned friends=200 online=30 sel=202 top=198 .*Friend 199|"
tf_check many "friendsstate: user=scanned friends=200 online=30 sel=0 top=0 .*shown=\[Discord\]|(Online (30))|"

# asked again a minute after the last answer while the window is open, not before; closed: never
tf_run refresh "home 0; friends; friendsstate 3000; wait 30000; friendsstate; wait 31000; friendsstate 3000; press b; wait 300; friendsstate; wait 120000; friendsstate" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
[ "$(grep -c 'friends: friends 5 online 3' "$OUT/thor-fr-refresh.log")" = 2 ] || { echo "FAIL thor friends (refresh): asked $(grep -c 'friends: friends 5 online 3' "$OUT/thor-fr-refresh.log") times in 61 s and 2 min closed, not 2"; fail=1; }

# Steam not answering: the last list kept, and the window says so
cp "$TF/mixed.tsv" "$TF/pc/steam/friends.tsv"; touch -d @1763596800 "$TF/pc/steam/friends.tsv"
tf_run stale "home 0; friends; friendsstate 3000; shot stale" FAKE_STEAM_FRIENDS=fail
tf_check stale "friendsstate: user=scanned friends=5 .* line=failed Steam could not be reached"

# a sign-in Steam no longer takes, no list: the sign-in row again, saying so; a failed ask with no list says why
rm -f "$TF/pc/steam/friends.tsv"
tf_run relogin "home 0; friends; friendsstate 3000; shot relogin" FAKE_STEAM_FRIENDS=relogin
tf_check relogin "friendsstate: user=scanned friends=0 online=0 sel=1 top=0 rows=2 shown=\[Discord\]|\[Sign in\]| line=failed Steam gave no access token"
tf_run noreach "home 0; friends; friendsstate 3000" FAKE_STEAM_FRIENDS=fail
tf_check noreach "shown=\[Discord\]|(Couldn't reach Steam. Check Wi-Fi; the window tries again every minute.)|"

# the button (the top screen's bottom-left corner): with the count (3 online), tapped: the window. A sweep of taps
# along the corner finds it (the first that lands opens the window; the rest land on it and are logged)
cp "$TF/mixed.tsv" "$TF/pc/steam/friends.tsv"
sweep=""; x=-110; while [ $x -le 200 ]; do sweep="$sweep touch 0 $x 436;"; x=$((x + 10)); done
tf_run bar "home 0; wait 1200; shot home;$sweep friendsstate" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_check bar "friends tap: user=scanned friends=5 online=3"
# (the button's pixels: the bottom-left corner of the top screen isn't black, the top-right one is)
set -- $(tf_px bar-home-top 150 982); [ $(( ${1:-0} + ${2:-0} + ${3:-0} )) -gt 40 ] || { echo "FAIL thor friends (bar): no button in the top screen's bottom-left corner ($*)"; fail=1; }
# R3 opens it and closes it; B closes it; a tap outside the panel, and one on the bottom screen, close it; the fade:
# part way at 50 ms (the ease about half done: at 120 ms it is 86 % and can round to the open frame), done at 320 ms; closing, then closed once the fade is over
tf_run keys "home 0; wait 1200; shot before; press r3; wait 50; shot fading; wait 270; friendsstate 3000; shot open; press r3; friendsstate; wait 300; friendsstate; \
    press r3; wait 300; press b; wait 300; friendsstate; press r3; wait 300; touch 0 5 20; wait 300; friendsstate; press r3; wait 300; touch 1 300 300; wait 300; friendsstate" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_check keys "press r3: friends window open"
tf_check keys "friendsstate: closing user=scanned"
[ "$(grep -c 'friendsstate: closed' "$OUT/thor-fr-keys.log")" = 4 ] || { echo "FAIL thor friends (keys): closed $(grep -c 'friendsstate: closed' "$OUT/thor-fr-keys.log") times, not 4 (R3, B, a tap outside, the bottom screen)"; fail=1; }
tf_check keys "friends window closed (the bottom screen)"
m0=$(convert "$OUT/thor-fr-keys-before-top.png" -colorspace gray -format '%[fx:int(1000*mean)]' info: 2>/dev/null)
m1=$(convert "$OUT/thor-fr-keys-fading-top.png" -colorspace gray -format '%[fx:int(1000*mean)]' info: 2>/dev/null)
m2=$(convert "$OUT/thor-fr-keys-open-top.png" -colorspace gray -format '%[fx:int(1000*mean)]' info: 2>/dev/null)
[ "${m1:-0}" -ne "${m0:-0}" ] && [ "${m1:-0}" -ne "${m2:-0}" ] || { echo "FAIL thor friends (keys): no fade (mean grey before $m0, at 50 ms $m1, open $m2)"; fail=1; }
# a drag scrolls the list (200 friends: up by about five rows), a tap picks a row, a tap on the picked one opens it
cp "$TF/many.tsv" "$TF/pc/steam/friends.tsv"
tf_run drag "home 0; friends; wait 300; friendsstate 3000; drag 0 300 400 130; friendsstate; touch 0 300 226; friendsstate; shot dragged" FAKE_STEAM_FRIENDS="$TF/many.tsv"
tf_check drag "drag: friends window result 0"
tf_check drag "friendsstate: user=scanned friends=200 online=30 sel=[0-9]* top=5 "
tf_check drag "touch 300 226: friends window result 1"
# Discord's row: the Discord entry started as from its shelf (the window closes)
cp "$TF/mixed.tsv" "$TF/pc/steam/friends.tsv"
tf_run discord "home 0; friends; friendsstate 3000; press up; press up; press a; wait 300; friendsstate" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_check discord "friends: open Discord"
tf_check discord "launch from Settings: $TF/apps/discord/Discord.app"
tf_check discord "friendsstate: closed"
# not signed in: the button without a count; no Steam tool (an RG DS): no button, R3 does nothing
rm -f "$TF/run/fake-steam.user" "$TF/pc/steam/friends.tsv"
tf_run nobar "home 0; wait 1200; shot home" FAKE_STEAM_FRIENDS="$TF/mixed.tsv"
tf_run nosteam "home 0; wait 1200; shot home; press r3" BANANA_STEAM=/nonexistent
tf_check nosteam "press r3: nothing"
# the PC games shelf (a Steam library: hundreds of games) is a tab of its own - Thor OLED's "Steam" - and its games
# aren't entries of the Apps tab (the owner, 2026-11-23: "steam should have its own tab ... it lists all my games in
# the app section")
mkdir -p "$TF/roms/pc"; for g in Alpha Beta Gamma; do echo "steam = 1" > "$TF/roms/pc/$g.pc"; done
tf_run pctab "home 0; shelves"
tf_check pctab "shelves:.* pc(3)"
appsWith=$(grep -a "shelves:" "$OUT/thor-fr-pctab.log" | sed -n 's/.* apps(\([0-9]*\)).*/\1/p')
mv "$TF/roms/pc" "$TF/roms/pc.away"
tf_run pctab-none "home 0; shelves"
mv "$TF/roms/pc.away" "$TF/roms/pc"
appsWithout=$(grep -a "shelves:" "$OUT/thor-fr-pctab-none.log" | sed -n 's/.* apps(\([0-9]*\)).*/\1/p')
[ -n "$appsWith" ] && [ "$appsWith" = "$appsWithout" ] || { echo "FAIL thor friends (pctab): the PC games went into Apps too (Apps: $appsWith with three PC games, $appsWithout without)"; fail=1; }
# a Steam game's play time is Steam's (pc/steam/library.tsv's third column, minutes), not the handheld's: the owner,
# 2026-11-23. Alpha: 754 minutes on Steam; Beta not in the list: the handheld's own (none here, 0m)
mkdir -p "$TF/pc/steam"; printf '1\tAlpha\t754\n' > "$TF/pc/steam/library.tsv"
printf 'steam = 1\n' > "$TF/roms/pc/Alpha.pc"; printf 'steam = 2\n' > "$TF/roms/pc/Beta.pc"
tf_run steamtime "home 0; shelves; lib pc 0; gameinfo; press right; gameinfo"
tf_check steamtime "gameinfo: Alpha | .* | time 12h 34m"
tf_check steamtime "gameinfo: Beta | .* | time 0m"
rm -rf "$TF/roms/pc" "$TF/pc/steam/library.tsv"
# A on a Steam game on its tab: a game on the card (its entry has "exe =") starts; one not yet downloaded opens the PC
# games page (its download). The page's Play starts it too: it opened the page again before, and nothing started (the
# owner's DUSK, 2026-11-23: "nothing happens when i click on play", "it brings the user to another menu with the same
# list of games")
mkdir -p "$TF/roms/pc"; printf 'steam = 1\nexe = Alpha/a.exe\n' > "$TF/roms/pc/Alpha.pc"; printf 'steam = 2\n' > "$TF/roms/pc/Beta.pc"
tf_run pcplay "home pc; press a; wait 2400; wait 100; wait 100" BANANA_PCGAMES=/bin/true
tf_check pcplay "launch [0-9]*: .*/Alpha.pc (system pc)"
grep -q "pcgames open\|press a: banana:pcgames" "$OUT/thor-fr-pcplay.log" && { echo "FAIL thor friends (pcplay): A on a downloaded Steam game opened the PC games page"; fail=1; }
tf_run pcdl "home pc; press right; press a; wait 2400; wait 100; wait 100" BANANA_PCGAMES=/bin/true
tf_check pcdl "launch 1: .* open"
grep -q "launch [0-9]*: .*/Beta.pc (system pc)" "$OUT/thor-fr-pcdl.log" && { echo "FAIL thor friends (pcdl): a Steam game not on the card was started instead of its download page"; fail=1; }
rm -rf "$TF/roms/pc"
# the Steam tab is the Steam app (ROCKNIX's Steam shelf: Steam.desktop, then the games it installed, each a .desktop
# with "steam steam://rungameid/<id>"), not entries in Apps; a game's play time is the Steam app's own
# (userdata/<account>/config/localconfig.vdf, minutes). The owner, 2026-11-23: "We should just use the steam app to
# install games on the device instead"
SA=$TF/steam-apps; SH=$TF/steam-home
mkdir -p "$SA" "$SH/userdata/12345/config"
printf '[Desktop Entry]\nName=Steam\nExec=steam\nType=Application\n' > "$SA/Steam.desktop"
printf '[Desktop Entry]\nName=DUSK\nExec=steam steam://rungameid/519860\nType=Application\n' > "$SA/DUSK.desktop"
printf '[Desktop Entry]\nName=Celeste\nExec=steam steam://rungameid/504230\nType=Application\n' > "$SA/Celeste.desktop"
cat > "$SH/userdata/12345/config/localconfig.vdf" <<'VDF'
"UserLocalConfigStore"
{
	"Software"
	{
		"Valve"
		{
			"Steam"
			{
				"apps"
				{
					"519860"
					{
						"LastPlayed"		"1763600000"
						"Playtime"		"754"
						"cloud"
						{
							"last_sync_state"		"synchronized"
						}
					}
					"504230"
					{
						"Playtime2wks"		"5"
					}
				}
			}
		}
	}
}
VDF
sed "s|^folder = /storage/.local/share/applications|folder = $SA|" "$HERE/../buildroot/board/thor/systems.conf" > "$TF/systems-steam.conf"
grep -q "^\[steam\]" "$TF/systems-steam.conf" || printf '\n[steam]\nname = Steam\nmaker = Valve\nfolder = %s\next = desktop\nrun = /bin/true %%ROM%%\n' "$SA" >> "$TF/systems-steam.conf"
tf_steam() {
    n=$1; scr=$2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RA_CHECK=0 BANANA_SCRAPE=/bin/true \
        BANANA_RUN="$TF/run" BANANA_PC="$TF/pc" BANANA_STEAM_HOME="$SH" BANANA_NOW=1763600000 \
        "$HERE/banana-ui" --headless "$OUT/thor-fr-$n-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$TF/systems-steam.conf" \
        --roms "$TF/roms" --data "$TF/data" --script "$scr" 2> "$OUT/thor-fr-$n.log" || { echo "FAIL thor friends: banana-ui ($n) exited $?"; fail=1; }
}
tf_steam steamapp "home 0; shelves"
tf_check steamapp "shelves:.* steam(3)"
# (Apps holds none of them: Apps here has only the empty app shelves' entries)
tf_check steamapp "shelves:.* apps(0)"
s=$(grep -a "shelves:" "$OUT/thor-fr-steamapp.log" | tr ' ' '\n' | grep -n "^steam(" | cut -d: -f1)
[ -n "$s" ] && tf_steam steamtime2 "home 0; lib $((s - 3)) 0; gameinfo; press right; gameinfo; press right; gameinfo"
tf_check steamtime2 "gameinfo: DUSK | .* | time 12h 34m"
tf_check steamtime2 "gameinfo: Celeste | .* | time 0m"
grep -q "gameinfo: Steam | " "$OUT/thor-fr-steamtime2.log" || { echo "FAIL thor friends (steamtime2): no Steam app entry on its tab"; fail=1; }
