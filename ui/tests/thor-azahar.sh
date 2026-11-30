# The AYN Thor's 3DS game in AzaharPlus, its screen changed while it plays (src/settings_azahar.cpp). Sourced by run.sh
# ($OUT, $HERE and $fail are its). The quick menu over the running game has a "3DS screen" tile when AzaharPlus is
# what runs (the pid in azaharplus.pid alive and named azahar); its page has the For row and the game page's AzaharPlus
# rows; a change goes through rocknix-options set (this game by default, the system's with For), then azaharplus-config
# for the running game, then SIGUSR1 to that pid. The running game's own page (the full menu) sends its changes the same
# way. Stand-ins: rocknix-options (logs, then runs the real one on test files), azaharplus-config (logs, and what
# system.cfg held then), a dummy process named azahar (logs the signals it gets); one named otherwise is never
# signalled. Synthetic files only. PNGs and logs: $OUT/thor-az-*.
Ta=$OUT/thor-az-fx
rm -rf "$Ta"; mkdir -p "$Ta/run" "$Ta/data" "$Ta/roms/3ds" "$Ta/bin" "$Ta/ini"
touch "$Ta/data/setup-done"
: > "$Ta/roms/3ds/Peel Quest.3ds"; : > "$Ta/roms/3ds/Other Game.3ds"
printf '[3ds]\nname = Nintendo 3DS\nfolder = %s\next = 3ds\nrun = /usr/libexec/banana/run-rocknix 3ds %%ROM%% --core=azahar-sa --emulator=azahar --controllers=""\n' \
    "$Ta/roms/3ds" > "$Ta/systems.conf"
cat > "$Ta/es_systems.cfg" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<systemList>
  <system>
    <name>3ds</name>
    <fullname>Nintendo 3DS</fullname>
    <path>/storage/roms/3ds</path>
    <extension>.3ds</extension>
    <command>/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR% --controllers="%CONTROLLERSCONFIG%"</command>
    <platform>3ds</platform>
    <emulators>
      <emulator name="azahar"><cores><core default="true">azahar-sa</core></cores></emulator>
    </emulators>
  </system>
</systemList>
XML
printf '3ds azaharplus azaharplus-sa default\n' > "$Ta/extra.conf"
printf '[Layout]\nlayout_option=1\n[Renderer]\nresolution_factor=1\n' > "$Ta/ini/qt-config.ini"
# rocknix-options: each call logged, then the real one
cat > "$Ta/bin/rocknix-options" <<SH
#!/bin/sh
[ "\$1" = set ] && echo "options \$*" >> "$Ta/calls"
exec "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" "\$@"
SH
# azaharplus-config: its arguments and the AzaharPlus lines system.cfg had when it ran (written before it?)
cat > "$Ta/bin/azaharplus-config" <<SH
#!/bin/sh
echo "config \$* | \$(grep internal_resolution "$Ta/system.cfg" 2>/dev/null | tr '\n' ' ')" >> "$Ta/calls"
[ -f "\$1" ] || exit 1
SH
# the dummy emulator: its name is what /proc/<pid>/comm shows; each SIGUSR1 logged (in a file of its own: it is handled
# between two sleeps, after the next call may have been logged), with how many configs were written before it
cat > "$Ta/bin/azahar" <<SH
#!/bin/sh
trap 'echo "usr1 after \$(grep -c "^config" "$Ta/calls" 2>/dev/null) configs" >> "$Ta/signals"' USR1
while :; do sleep 0.05; done
SH
chmod +x "$Ta/bin/rocknix-options" "$Ta/bin/azaharplus-config" "$Ta/bin/azahar"
cp "$Ta/bin/azahar" "$Ta/bin/notazahar"
# ta_run <name> <script>: the log in $OUT/thor-az-<name>.log
ta_run() {
    env BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RUN="$Ta/run" \
        BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 BANANA_NOW=1767225600 BANANA_LIBEXEC="$Ta/libexec" \
        BANANA_ROCKNIX_OPTIONS="$Ta/bin/rocknix-options" BANANA_AZAHARPLUS_CONFIG="$Ta/bin/azaharplus-config" \
        BANANA_AZAHARPLUS_INI="$Ta/ini/qt-config.ini" BANANA_AZAHARPLUS_PID="$Ta/run/azaharplus.pid" \
        ROCKNIX_SETTINGS="$Ta/system.cfg" ROCKNIX_LOCK="$Ta/lock" ROCKNIX_ES_SYSTEMS="$Ta/es_systems.cfg" \
        ROCKNIX_ES_FEATURES="$HERE/../rocknix/tests/es_features.cfg" ROCKNIX_ES_EXTRA="$Ta/extra.conf" \
        ROCKNIX_ES_FEATURES_EXTRA="$HERE/../rocknix/sideload/es_features-extra.cfg" \
        "$HERE/banana-ui" --headless "$OUT/thor-az-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$Ta/systems.conf" \
        --roms "$Ta/roms" --data "$Ta/data" --script "$2" 2> "$OUT/thor-az-$1.log" || { echo "FAIL thor-az: banana-ui ($1) exited $?"; fail=1; }
}
ta_check() { grep -q -- "$2" "$OUT/thor-az-$1.log" || { echo "FAIL thor-az ($1): no '$2'"; fail=1; }; }
ta_not() { if grep -q -- "$2" "$OUT/thor-az-$1.log"; then echo "FAIL thor-az ($1): '$2'"; fail=1; fi; }
# ta_signals <n>: the dummy got a signal after the n-th config was written (it handles one between its sleeps, and two
# sent within one sleep are one pending signal, as for AzaharPlus: what counts is one after the last write)
ta_signals() {
    i=0; while ! grep -q "^usr1 after $1 configs" "$Ta/signals" 2>/dev/null && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done
    grep -q "^usr1 after $1 configs" "$Ta/signals" 2>/dev/null || { echo "FAIL thor-az: no signal after config $1: $(tr '\n' ';' < "$Ta/signals" 2>/dev/null)"; fail=1; }
}
GAME='/roms/3ds/Peel Quest.3ds'

# 1. AzaharPlus running: the tile, its page (For: this game), a change kept for the game then sent, For to the system's
"$Ta/bin/azahar" & AZP=$!
echo $AZP > "$Ta/run/azaharplus.pid"
rm -f "$Ta/calls" "$Ta/signals" "$Ta/system.cfg"
ta_run live "gamesys 3ds; quick $GAME; quickstate; quicktile azscreen; shot quicktile; press a; azstate; shot azscreen; press down; press right; azstate; press up; press right; azstate; press down; press right; press right; azstate; press b; quickstate"
ta_check live "quickstate: .* azscreen"
ta_check live "azstate: sel=0 for=game internal_resolution=- screen_layout=- secondary_display_layout=- enable_secondary_display=- swap_screens=- small_screen_position=- large_screen_proportion=- screen_gap=- aspect_ratio=-"
ta_check live "azstate: sel=1 for=game internal_resolution=auto .* last=applied"
ta_check live "azstate: sel=0 for=system internal_resolution=-"
ta_check live "azstate: sel=1 for=system internal_resolution=1 .* last=applied"
ta_check live "quickstate: .* azscreen"
ta_signals 3
# (in order: kept, then written with the kept value there, then the signal; the game's first, then the system's)
want="options set 3ds Peel Quest.3ds internal_resolution auto;config $Ta/ini/qt-config.ini 3ds Peel Quest.3ds | 3ds[\"Peel Quest.3ds\"].internal_resolution=auto ;options set 3ds - internal_resolution auto;config $Ta/ini/qt-config.ini 3ds Peel Quest.3ds | 3ds[\"Peel Quest.3ds\"].internal_resolution=auto 3ds.internal_resolution=auto ;options set 3ds - internal_resolution 1;config $Ta/ini/qt-config.ini 3ds Peel Quest.3ds | 3ds[\"Peel Quest.3ds\"].internal_resolution=auto 3ds.internal_resolution=1 ;"
[ "$(tr '\n' ';' < "$Ta/calls" 2>/dev/null)" = "$want" ] || { echo "FAIL thor-az: the calls: $(tr '\n' ';' < "$Ta/calls" 2>/dev/null)"; fail=1; }
# (each signal after its file was written: the first after one config at least)
head -n 1 "$Ta/signals" | grep -q '^usr1 after [1-9]' || { echo "FAIL thor-az: signalled before the file was written: $(head -n 1 "$Ta/signals")"; fail=1; }
for s in azscreen-top azscreen-bot quicktile-bot; do [ -f "$OUT/thor-az-$s.png" ] || { echo "FAIL thor-az: no $s.png"; fail=1; }; done

# 2. the full menu (the game frozen): the running game's own page sends a change; another game's page only keeps it
# (the library sorted: Other Game is 0, Peel Quest 1)
rm -f "$Ta/calls" "$Ta/signals"
ta_run page "gamesys 3ds $GAME; lib 0 1; press x; press down; press down; press right; press b; lib 0 0; press x; press down; press down; press right; press b"
ta_signals 1
grep -q '^options set 3ds Other Game.3ds internal_resolution' "$Ta/calls" || { echo "FAIL thor-az: the other game's change not kept: $(tr '\n' ';' < "$Ta/calls")"; fail=1; }
[ "$(grep -c '^config ' "$Ta/calls")" = 1 ] && grep -q "^config .* 3ds Peel Quest.3ds" "$Ta/calls" ||
    { echo "FAIL thor-az: only the running game's change is sent: $(tr '\n' ';' < "$Ta/calls")"; fail=1; }

# 2b. Settings > Other systems > Nintendo 3DS (no game of its own) while the game runs: the system's change kept for the
# system and sent to the running game (azaharplus-config gives the game its own value where it has one)
rm -f "$Ta/calls" "$Ta/signals"
s="gamesys 3ds $GAME; section Other systems"; i=0; while [ $i -lt 16 ]; do s="$s; rowstate; press down"; i=$((i + 1)); done
ta_run sysrows "$s"
n3=$(sed -n 's/.*rowstate: row sel=[0-9]* [^|]*|//p' "$OUT/thor-az-sysrows.log" | awk '!seen[$0]++' | grep -n '^Nintendo 3DS|' | cut -d: -f1)
if [ -z "$n3" ]; then echo "FAIL thor-az: no Nintendo 3DS row in Other systems"; fail=1
else
    rm -f "$Ta/calls" "$Ta/signals"
    s="gamesys 3ds $GAME; section Other systems"; i=1; while [ $i -lt "$n3" ]; do s="$s; press down"; i=$((i + 1)); done
    ta_run system "$s; press a; press down; press right; press b"
    ta_signals 1
    grep -q '^options set 3ds - internal_resolution' "$Ta/calls" && grep -q "^config .* 3ds Peel Quest.3ds" "$Ta/calls" ||
        { echo "FAIL thor-az: the system page's change not kept for the system and sent: $(tr '\n' ';' < "$Ta/calls")"; fail=1; }
fi
# 3. the pid file names a process that isn't AzaharPlus: no tile, nothing written or signalled from the game page
kill $AZP 2>/dev/null || true; wait $AZP 2>/dev/null || true
"$Ta/bin/notazahar" & NAP=$!
echo $NAP > "$Ta/run/azaharplus.pid"
rm -f "$Ta/calls" "$Ta/signals"
ta_run wrong "gamesys 3ds; quick $GAME; quickstate; quicktile azscreen"
ta_run wrongpage "gamesys 3ds $GAME; lib 0 1; press x; press down; press down; press right; press b"
ta_not wrong "quickstate: .* azscreen"
ta_check wrong "quicktile azscreen: no such tile"
sleep 0.2
grep -q '^options set 3ds Peel Quest.3ds' "$Ta/calls" || { echo "FAIL thor-az (wrong): the change not kept: $(tr '\n' ';' < "$Ta/calls" 2>/dev/null)"; fail=1; }
{ grep -q '^config' "$Ta/calls" || [ -s "$Ta/signals" ]; } && { echo "FAIL thor-az (wrong): a process not named azahar was sent to: $(tr '\n' ';' < "$Ta/calls") $(cat "$Ta/signals" 2>/dev/null)"; fail=1; }
kill $NAP 2>/dev/null || true; wait $NAP 2>/dev/null || true
# 4. a stale pid (no such process) and no game running (gamesys empty): no tile
rm -f "$Ta/calls"
ta_run stale "gamesys 3ds; quick $GAME; quickstate"
ta_not stale "quickstate: .* azscreen"
"$Ta/bin/azahar" & AZP=$!
echo $AZP > "$Ta/run/azaharplus.pid"
ta_run nogame "quick $GAME; quickstate"
ta_not nogame "quickstate: .* azscreen"
kill $AZP 2>/dev/null || true; wait $AZP 2>/dev/null || true
