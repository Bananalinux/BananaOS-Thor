# The AYN Thor's Game menu (src/settings_gamemenu.cpp): the Home button tapped in a game. Sourced by run.sh ($OUT,
# $HERE and $fail are its). It runs the real game-ctl against a stand-in RetroArch (rocknix/tests/fake/retroarch-netcmd.py,
# its slots and files as RetroArch 1.22.2 keeps them): the tabs there are (Cheats only with the cheats tool and a game
# that has some, the emulator's own tab only where there is one), Save / Load / Restart / Quit and the slots, the
# States page, the quit question's three ways, the System tab (the quick menu's board, without Quit and the meters), the
# 3DS screen page's B back to the Game menu, a game-ctl failure shown, the dim and the dark, and an emulator game-ctl
# has no way into (Quit only, asked plainly). Synthetic files only. PNGs and logs: $OUT/thor-gm-*.
Tg=$OUT/thor-gm-fx
rm -rf "$Tg"; mkdir -p "$Tg/run" "$Tg/data" "$Tg/roms/gba" "$Tg/states/gba" "$Tg/bin" "$Tg/libexec"
touch "$Tg/data/setup-done"
: > "$Tg/roms/gba/Peel Quest.gba"
printf '[gba]\nname = Game Boy Advance\nfolder = %s\next = gba\nrun = /bin/true %%ROM%%\n' "$Tg/roms/gba" > "$Tg/systems.conf"
SB="$Tg/states/gba/Peel Quest"
# two states there already, with pictures (any PNG: the menu's own slot picture)
for sl in 2 .auto; do printf 'old %s\n' "$sl" > "$SB.state$sl"; cp "$HERE/assets/rnds/game_slot.png" "$SB.state$sl.png"; done
touch -d '2026-01-01 10:20' "$SB.state2" "$SB.state2.png"; touch -d '2025-12-31 21:00' "$SB.state.auto" "$SB.state.auto.png"
GCTL=$HERE/../system/rootfs/usr/libexec/banana/game-ctl
# the game-ctl the menu runs: the real one, each call logged
cat > "$Tg/bin/game-ctl" <<SH
#!/bin/sh
echo "\$*" >> "$Tg/calls"
exec python3 -I "$GCTL" "\$@"
SH
# the cheats work's tool: "live 12 2" for this game
cat > "$Tg/bin/banana-cheats" <<'SH'
#!/bin/sh
[ "$1" = caps ] && echo "live 12 2"
SH
chmod +x "$Tg/bin/game-ctl" "$Tg/bin/banana-cheats"
gm_emu() { printf 'emu=%s\ncore=%s\nsystem=gba\nrom=%s/roms/gba/Peel Quest.gba\nstates=%s/states/gba\n' "$1" "$2" "$Tg" "$Tg" > "$Tg/run/game-emu"; }
gm_emu retroarch mgba
# the stand-in RetroArch
rm -f "$Tg/port"
python3 -I "$HERE/../rocknix/tests/fake/retroarch-netcmd.py" "$Tg/port" "$Tg/ra.log" "$SB" 0 0 & GMRA=$!
i=0; while [ ! -s "$Tg/port" ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i + 1)); done
# tg_run <name> <script> [env...]: the log in $OUT/thor-gm-<name>.log
tg_run() {
    n=$1; sc=$2; shift 2
    env BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RUN="$Tg/run" \
        BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 BANANA_NOW=1767263400 BANANA_LIBEXEC="$Tg/libexec" BANANA_GAME_CTL="$Tg/bin/game-ctl" \
        BANANA_GAME_EMU="$Tg/run/game-emu" BANANA_RA_PORT="$(cat "$Tg/port")" GAME_CTL_GAP_MS=0 GAME_CTL_WAIT_MS=2000 \
        BANANA_CHEATS="$Tg/bin/banana-cheats" "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-gm-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$Tg/systems.conf" \
        --roms "$Tg/roms" --data "$Tg/data" --script "$sc" 2> "$OUT/thor-gm-$n.log" || { echo "FAIL thor-gm: banana-ui ($n) exited $?"; fail=1; }
}
tg_check() { grep -q -- "$2" "$OUT/thor-gm-$1.log" || { echo "FAIL thor-gm ($1): no '$2'"; fail=1; }; }
tg_not() { if grep -q -- "$2" "$OUT/thor-gm-$1.log"; then echo "FAIL thor-gm ($1): '$2'"; fail=1; fi; }
GAME="$Tg/roms/gba/Peel Quest.gba"

# 1. opened over a RetroArch game: Game first, every tab it has (no Cheats: no cheats hook in this build's main, see 6),
# the slot Save and Load use the newest numbered one (2); every tab drawn
rm -f "$Tg/calls"
tg_run open "gamesys gba $GAME; gamemenu $GAME; gmstate; shot game; press down; press right; shot game-load; gmtab states; gmstate; shot states; gmtab emu; shot emu; gmtab system; quickstate; gmstate; shot system; press l; gmstate"
tg_check open "gmstate: tab=game page=gamemenu row=0 col=0 slot=2 .*tabs=game,states,emu,system states=auto,2 "
tg_check open "gmstate: tab=states page=gamemenu"
tg_check open "gmstate: tab=system page=quick"
tg_not open "quickstate: .* quit"	# (Quit is the Game tab's)
tg_check open "gmstate: tab=emu page=gamemenu"	# (L from System: the tab before it)
grep -qx "menu" "$Tg/calls" || { echo "FAIL thor-gm: game-ctl not asked: $(tr '\n' ';' < "$Tg/calls")"; fail=1; }
grep -q "gamemenu open in" "$OUT/thor-gm-open.log" || { echo "FAIL thor-gm: no open time"; fail=1; }
for s in game-bot game-load-bot states-bot emu-bot system-bot; do [ -f "$OUT/thor-gm-$s.png" ] || { echo "FAIL thor-gm: no $s.png"; fail=1; }; done

# 2. Save (to slot 2, the newest), then a slot's Load from the strip: game-ctl's save and load, Undo kept first; the
# notes; Restart; a load closes the menu (back into the game)
: > "$Tg/ra.log"; rm -f "$Tg/calls"
tg_run save "gamemenu $GAME; press down; press a; gmstate; gmfinish; gmstate; shot saved; press down; press left; press left; gmstate; press a; gmfinish; gmstate"
tg_check save "gmstate: .* busy=save 2"
tg_check save "gmfinish: result 2"	# (CHANGED: the menu stays)
tg_check save "note=Saved to slot 2"
tg_check save "gmstate: tab=game page=gamemenu row=2 col=0 slot=auto "
tg_check save "gmfinish: result 3"	# (CLOSED: the load took the game back)
tg_check save "gmstate: closed"
grep -q '^SAVE_STATE (slot 2)' "$Tg/ra.log" || { echo "FAIL thor-gm: Save didn't save slot 2: $(tr '\n' ';' < "$Tg/ra.log")"; fail=1; }
grep -q '^LOAD_STATE_SLOT -1' "$Tg/ra.log" && [ -f "$SB.state9" ] || { echo "FAIL thor-gm: the Auto load / Undo: $(tr '\n' ';' < "$Tg/ra.log")"; fail=1; }
[ "$(tr '\n' ';' < "$Tg/calls")" = "menu;save 2;states;load auto;" ] || { echo "FAIL thor-gm: calls $(tr '\n' ';' < "$Tg/calls")"; fail=1; }
: > "$Tg/ra.log"
tg_run reset "gamemenu $GAME; press down; press right; press right; press a; gmfinish; gmstate"
grep -q '^RESET' "$Tg/ra.log" || { echo "FAIL thor-gm: Restart sent no RESET"; fail=1; }
tg_check reset "gmstate: closed"

# 3. Quit asks: three ways. Save your spot (quit-prepare save, then QUIT_GAME), without saving (nosave), keep playing
tg_run quit "gamemenu $GAME; press down; press right; press right; press right; press a; gmstate; shot quit; press a; gmfinish"
tg_check quit "gmstate: .* ask=0 "
tg_check quit "gmfinish: result 13"	# (QUIT_GAME)
tg_run quitno "gamemenu $GAME; press down; press right; press right; press right; press a; press down; press a; gmstate; gmfinish"
tg_check quitno "busy=quit-prepare nosave"
tg_check quitno "gmfinish: result 13"
[ -d "$Tg/run/game-ctl-keep" ] || { echo "FAIL thor-gm: nosave kept nothing aside"; fail=1; }
BANANA_RUN="$Tg/run" python3 -I "$GCTL" quit-finish
tg_run quitkeep "gamemenu $GAME; press down; press right; press right; press right; press a; press down; press down; press a; gmstate"
tg_check quitkeep "gmstate: tab=game .* ask=- busy=-"
tg_not quitkeep "busy=quit"

# 4. States: Y twice deletes (asked first), X saves into an empty slot; game-ctl failing: the note says so and the
# menu stays
tg_run states "gamemenu $GAME; gmtab states; press right; press right; press right; gmstate; press y; gmstate; shot delete; press y; gmfinish; gmstate; press down; press x; gmfinish; gmstate"
tg_check states "gmstate: tab=states .*stsel=2 "
tg_check states "delete=2"
tg_check states "note=Deleted slot 2"
tg_check states "note=Saved to slot 6"
[ ! -e "$SB.state2" ] && [ -f "$SB.state6" ] || { echo "FAIL thor-gm: delete 2 / save 3: $(ls "$Tg/states/gba" | tr '\n' ';')"; fail=1; }
kill $GMRA 2>/dev/null; wait $GMRA 2>/dev/null || true	# (killed: 143, not a failure under run.sh's set -e)
tg_run fails "gamemenu $GAME; press down; press a; gmfinish; gmstate; shot fails" GAME_CTL_WAIT_MS=300
tg_check fails "note=Couldn't save"
tg_check fails "gmstate: tab=game page=gamemenu"

# 5. the System tab: its rows are the quick menu's (a slider moves); B resumes; idle dims at 20 s, black at 2 min, a
# press there only wakes it
tg_run system "gamemenu $GAME; gmtab system; press right; quickstate; gmidle 25000; gmstate; shot dim; gmidle 130000; gmstate; shot dark; press a; gmstate; press b; gmstate"
tg_check system "gmstate: .* idle=dim"
tg_check system "gmstate: .* idle=dark"
tg_check system "gmstate: tab=system page=quick .* busy=-$"
tg_check system "gmstate: closed"

# 6. DraStic (its hotkeys on game-pilot's keyboard; a stand-in pilot writes the state as DraStic would): one slot, no
# States tab, no strip; then an emulator game-ctl has no way into (PPSSPP for now): Game and System only, Quit asked
# plainly (no spot to keep)
mkdir -p "$Tg/nds"
cat > "$Tg/bin/pilot" <<SH
#!/bin/sh
echo "\$*" >> "$Tg/keys"
[ "\$1" = s ] && echo state > "$Tg/nds/Peel Quest_0.dss"
exit 0
SH
chmod +x "$Tg/bin/pilot"
printf 'emu=drastic\ncore=drastic-sa\nsystem=nds\nrom=%s/roms/nds/Peel Quest.nds\nstates=%s/nds\n' "$Tg" "$Tg" > "$Tg/run/game-emu"
tg_run drastic "gamemenu $GAME; gmstate; press down; press a; gmfinish; gmstate; shot drastic" BANANA_GAME_PILOT="$Tg/bin/pilot" BANANA_DRASTIC_CFG=/nonexistent
tg_check drastic "gmstate: tab=game .*tabs=game,system states=- "
tg_check drastic "note=Saved to the quick slot"
[ -f "$Tg/nds/Peel Quest_0.dss" ] && grep -qx s "$Tg/keys" || { echo "FAIL thor-gm: DraStic's save key not pressed: $(cat "$Tg/keys" 2>/dev/null)"; fail=1; }
gm_emu ppsspp ppsspp-sa
tg_run noway "gamemenu $GAME; gmstate; shot noway; press down; press a; gmstate; shot noway-quit; press a"
tg_check noway "gmstate: tab=game .*tabs=game,system states=- "
tg_check noway "press a: settings result 13"
gm_emu retroarch mgba

# 7. the Game menu in place of the quick menu: the Thor, unless settings.conf's game_menu is off; elsewhere the quick menu
tg_run wanted "gmwanted"
tg_check wanted "gmwanted: 1"
printf 'game_menu = off\n' >> "$Tg/data/settings.conf"
tg_run off "gmwanted"
tg_check off "gmwanted: 0"
sed -i '/^game_menu/d' "$Tg/data/settings.conf"
tg_run rgds "gmwanted" BANANA_BOARD=rgds-plus
tg_check rgds "gmwanted: 0"

# 8. the RetroArch game panel beside it: with the Game menu on, its tiles are the Game menu's (Menu's place; Quit opens the
# Game menu's question) and its hints say what Home does; off, Save / Load / ... as before
tg_run panel "gamepanel 1 $GAME; gshot panel; gtouch 110 134; gtouch 110 240"
tg_check panel "gtouch 110 134: action 7 "
tg_check panel "gtouch 110 240: action 8 "
printf 'game_menu = off\n' >> "$Tg/data/settings.conf"
tg_run paneloff "gamepanel 1 $GAME; gshot paneloff; gtouch 110 134; gtouch 516 134"
tg_check paneloff "gtouch 110 134: action 1 "
# (the grid's places as drawn - Save, Load, Save states on top -: a tap on the third is the slots, not RetroArch's
# menu; touches were read against the row's layout, which has Menu there, and its achievements box)
tg_check paneloff "gtouch 516 134: action 0 "
sed -i '/^game_menu/d' "$Tg/data/settings.conf"

# 9. AzaharPlus (its control FIFO, patch 0010; a stand-in): States there, Save into its slot, Quit asked plainly (it
# keeps no spot of its own)
AZ=$Tg/azp; mkdir -p "$AZ/states"
python3 -I "$HERE/../rocknix/tests/fake/azaharplus-ctl.py" "$AZ/ctl" "$AZ/states" 0004000000055D00 "$AZ/log" & GMAZ=$!
i=0; while [ ! -p "$AZ/ctl" ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i + 1)); done
printf 'emu=azaharplus\ncore=azaharplus-sa\nsystem=3ds\nrom=%s/roms/3ds/Peel Quest.3ds\n' "$Tg" > "$Tg/run/game-emu"
tg_run azp "gamemenu $GAME; gmstate; press down; press a; gmfinish; gmstate; press right; press right; press right; press a; gmstate; shot azp-quit" BANANA_AZP_CTL="$AZ/ctl"
tg_check azp "gmstate: tab=game .*tabs=game,states,system states=- "
tg_check azp "note=Saved to slot 1"
tg_check azp "gmstate: .* ask=0 "
[ -f "$AZ/states/0004000000055D00.01.cst" ] || { echo "FAIL thor-gm: AzaharPlus' slot 1 not written: $(tr '\n' ';' < "$AZ/log")"; fail=1; }
kill $GMAZ 2>/dev/null; wait $GMAZ 2>/dev/null || true
gm_emu retroarch mgba
