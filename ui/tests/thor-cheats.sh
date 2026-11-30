# The AYN Thor's Cheats page (src/settings_cheats.cpp) with the real banana-cheats on made-up files. Sourced by run.sh
# ($OUT, $HERE and $fail are its). Checked: the page from the script's op (as the in-game menu's hook opens it) with the
# database's list, a change kept in the game's own file (game not running), Y (only those on), X (all off); the game
# page's Cheats row and its value; the quick menu's Cheats tile over a running game; a core that can't take cheats with
# the system's one that can offered and taken. Shots of each at both panels: $OUT/thor-ch-*.
Tc=$OUT/thor-ch-fx
rm -rf "$Tc"; mkdir -p "$Tc/run" "$Tc/data" "$Tc/roms/gba" "$Tc/info" "$Tc/db/Nintendo - Game Boy Advance"
touch "$Tc/data/setup-done"
GBAc="$Tc/roms/gba/Peel Quest (USA).gba"; : > "$GBAc"
printf '[gba]\nname = Game Boy Advance\nfolder = %s\next = gba\nrun = /usr/libexec/banana/run-rocknix gba %%ROM%% --core=mgba --emulator=retroarch --controllers=""\n' \
    "$Tc/roms/gba" > "$Tc/systems.conf"
printf 'corename = "mGBA"\ncheats = "true"\n' > "$Tc/info/mgba_libretro.info"
printf 'corename = "gpSP"\ncheats = "false"\n' > "$Tc/info/gpsp_libretro.info"
cat > "$Tc/db/Nintendo - Game Boy Advance/Peel Quest (USA).cht" <<'EOF'
cheats = 6

cheat0_desc = "Needed first"

cheat1_desc = "Master Code"
cheat1_code = "D8BAE4D9+4864DCE5"
cheat1_enable = false

cheat2_desc = "Battles"

cheat3_desc = "No Random Battle"
cheat3_code = "320375D4+0000"
cheat3_enable = false

cheat4_desc = "Max Money"
cheat4_code = "00000000+18059EB6"
cheat4_enable = false

cheat5_desc = "A cheat with a long name that has to be cut to fit the row on the bottom panel of the handheld"
cheat5_code = "73005E00+09CD"
cheat5_enable = false
EOF
OWNc="$Tc/db/mGBA/Peel Quest (USA).cht"
tc_run() {
    env BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RUN="$Tc/run" \
        BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 BANANA_NOW=1767225600 BANANA_LIBEXEC="$Tc/libexec" \
        BANANA_CHEATS="$HERE/../system/rootfs/usr/libexec/banana/banana-cheats" \
        BANANA_ROCKNIX_OPTIONS="$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" \
        BANANA_CHEAT_DB="$Tc/db" BANANA_RA_INFO="$Tc/info" BANANA_RA_CFG="$Tc/retroarch.cfg" BANANA_ROMS="$Tc/roms" \
        BANANA_GAME_CTL="$Tc/none" BANANA_SETTINGS_CONF="$Tc/data/settings.conf" BANANA_DRASTIC_DIR="$Tc/drastic" BANANA_CHEATS_ANY_PROCESS=1 \
        ROCKNIX_SETTINGS="$Tc/system.cfg" ROCKNIX_LOCK="$Tc/lock" ROCKNIX_ES_SYSTEMS="$HERE/../rocknix/tests/es_systems.cfg" \
        ROCKNIX_ES_FEATURES="$HERE/../rocknix/tests/es_features.cfg" ROCKNIX_ES_EXTRA="$Tc/extra.conf" \
        "$HERE/banana-ui" --headless "$OUT/thor-ch-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$Tc/systems.conf" \
        --roms "$Tc/roms" --data "$Tc/data" --script "$2" 2> "$OUT/thor-ch-$1.log" || { echo "FAIL thor-ch: banana-ui ($1) exited $?"; fail=1; }
}
tc_check() { grep -q -- "$2" "$OUT/thor-ch-$1.log" || { echo "FAIL thor-ch ($1): no '$2'"; fail=1; }; }
: > "$Tc/extra.conf"; : > "$Tc/system.cfg"

# 1. the page as the in-game menu's hook opens it: the database's 4 cheats; A on the 2nd keeps it in the game's own file;
# Y shows only that one; X turns them all off
tc_run page "cheats gba $GBAc; cheatsstate; shot page; press down; press a; sleep 1500; shot on; cheatsstate; press y; shot only; cheatsstate; press x; sleep 1500; shot off; cheatsstate; press b; cheatsstate"
tc_check page "cheatsstate: mode=live rows=4 on=0 sel=0 busy=0 last=- row=Master Code:off"
tc_check page "cheatsstate: mode=live rows=4 on=1 sel=1 busy=0 last=kept row=No Random Battle:on"
tc_check page "cheatsstate: mode=live rows=4 on=1 sel=0 busy=0 last=kept only row=No Random Battle:on"
tc_check page "cheatsstate: mode=live rows=4 on=0 sel=0 busy=0 last=kept only"
tc_check page "cheatsstate: closed"
[ -f "$OWNc" ] || { echo "FAIL thor-ch: the game's own file wasn't made"; fail=1; }
grep -q 'cheat3_enable = false' "$OWNc" || { echo "FAIL thor-ch: all off didn't reach the file"; fail=1; }
for s in page-top page-bot on-bot only-bot off-bot; do [ -f "$OUT/thor-ch-$s.png" ] || { echo "FAIL thor-ch: no $s.png"; fail=1; }; done

# 2. the quick menu over the running game: its Cheats tile opens the same page, B back to the quick menu
tc_run quick "gamesys gba $GBAc; quick $GBAc; quickstate; quicktile cheats; press a; cheatsstate; shot quick; press b; quickstate"
tc_check quick "quickstate: .* cheats"
tc_check quick "cheatsstate: mode=live rows=4"
tc_check quick "quickstate: sel="

# 3. a core that can't take cheats (gpSP): Not supported, mGBA offered; A gives the game mGBA, the list comes
printf 'gba["Peel Quest (USA).gba"].emulator=retroarch\ngba["Peel Quest (USA).gba"].core=gpsp\n' > "$Tc/system.cfg"
tc_run none "cheats gba $GBAc; cheatsstate; shot none; press a; cheatsstate; shot switched"
tc_check none "cheatsstate: mode=none rows=0 on=0 sel=0 busy=0 last=- offer=retroarch/mgba"
tc_check none "cheatsstate: mode=live rows=4 on=0 sel=0 busy=0 last=switched"
grep -q 'gba\["Peel Quest (USA).gba"\].core=mgba' "$Tc/system.cfg" || { echo "FAIL thor-ch: the offered core not kept: $(cat "$Tc/system.cfg")"; fail=1; }

# 4. the game page (the library's game, X): its Cheats row with the count, A on it opens the page, B back to the game page
: > "$Tc/system.cfg"
tc_run game "lib 0 0; press x; gamecheats"
k=$(sed -n 's/.*gamecheats: row=\([0-9]*\) .*/\1/p' "$OUT/thor-ch-game.log")
if [ -z "$k" ]; then echo "FAIL thor-ch: no Cheats row on the game page: $(grep gamecheats "$OUT/thor-ch-game.log")"; fail=1
else
    tc_check game "gamecheats: row=$k of=[0-9]* sel=0 value=0 of 4 on"
    s="lib 0 0; press x"; i=0; while [ $i -lt "$k" ]; do s="$s; press down"; i=$((i + 1)); done
    tc_run gamerow "$s; gamecheats; shot gamerow; press a; cheatsstate; press down; press a; sleep 1500; shot gamech; cheatsstate; press b; gamecheats"
    tc_check gamerow "gamecheats: row=$k of=[0-9]* sel=$k value=0 of 4 on"
    tc_check gamerow "cheatsstate: mode=live rows=4 on=1"
    tc_check gamerow "gamecheats: row=$k of=[0-9]* sel=$k value=1 of 4 on"
fi

# 5. DraStic running (game-emu as run-rocknix writes it): On restart, X "Restart game" closes the menu and leaves the
# restart to banana-cheats on its own (here it finds no game.pid and stops: nothing to restart)
mkdir -p "$Tc/roms/nds" "$Tc/db/Nintendo - Nintendo DS"
NDSc="$Tc/roms/nds/Peel Quest DS (USA).nds"; : > "$NDSc"
printf 'cheats = 2\n\ncheat0_desc = "Max Money"\ncheat0_code = "021C4E84 000F423F"\ncheat0_enable = false\n\ncheat1_desc = "Running Shoes"\ncheat1_code = "94000130 FFFB0000"\ncheat1_enable = false\n' \
    > "$Tc/db/Nintendo - Nintendo DS/Peel Quest DS (USA).cht"
printf 'emu=drastic\ncore=drastic-sa\nsystem=nds\nrom=%s\n' "$NDSc" > "$Tc/run/game-emu"
tc_run drastic "gamesys nds $NDSc; quick $NDSc; quicktile cheats; press a; cheatsstate; press a; sleep 800; shot drastic; cheatsstate; press x; cheatsstate"
tc_check drastic "cheatsstate: mode=restart rows=2 on=0"
tc_check drastic "cheatsstate: mode=restart rows=2 on=1 sel=0 busy=0 last=restart row=Max Money:on"
tc_check drastic "cheatsstate: closed"
grep -q '^\[Max Money\]+' "$Tc/drastic/cheats/Peel Quest DS (USA).cht" 2>/dev/null || { echo "FAIL thor-ch: DraStic's file: $(cat "$Tc/drastic/cheats/"*.cht 2>&1)"; fail=1; }
rm -f "$Tc/run/game-emu"
