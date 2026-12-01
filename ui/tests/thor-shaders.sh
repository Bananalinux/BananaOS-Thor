# Shaders compiled ahead (usr/libexec/banana/shader-prep, docs/THOR-SHADER-PRECOMPILE.md) on the game page. Sourced by
# run.sh ($OUT, $HERE and $fail are its). A Steam game's page (ROCKNIX's Steam shelf: its run line through run-rocknix)
# has the "Compile shaders before start" row (rocknix-options, from shader-prep caps) and the "Compile shaders now" row:
# A starts shader-prep now in the background with the game's system and file, its progress comes up on the row from
# shader-prep's state line as it is written, A again stops it, and the end shows. Another game's line isn't shown on
# this one. A game whose emulator does it by itself (a PSP game) has neither row. Stand-in shader-prep (logs its calls,
# writes the state lines the test asks for); synthetic files only. PNGs and logs: $OUT/thor-sp-*.
Ts=$OUT/thor-sp-fx
rm -rf "$Ts"; mkdir -p "$Ts/run" "$Ts/data" "$Ts/roms/steam" "$Ts/roms/psp" "$Ts/bin"
touch "$Ts/data/setup-done"
printf '[Desktop Entry]\nName=Peel Quest\nExec=steam steam://rungameid/4000\n' > "$Ts/roms/steam/Peel Quest.desktop"
: > "$Ts/roms/psp/Banana Run.iso"
{
    printf '[steam]\nname = Steam\nfolder = %s\next = desktop\nrun = /usr/libexec/banana/run-rocknix steam %%ROM%% --core=steam --emulator=steam --controllers=""\n\n' "$Ts/roms/steam"
    printf '[psp]\nname = PSP\nfolder = %s\next = iso\nrun = /usr/libexec/banana/run-rocknix psp %%ROM%% --core=ppsspp-sa --emulator=ppsspp --controllers=""\n' "$Ts/roms/psp"
} > "$Ts/systems.conf"
cat > "$Ts/es_systems.cfg" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<systemList>
  <system><name>steam</name><path>/storage/roms/steam</path><extension>.desktop</extension>
    <emulators><emulator name="steam"><cores><core default="true">steam</core></cores></emulator></emulators></system>
  <system><name>psp</name><path>/storage/roms/psp</path><extension>.iso</extension>
    <emulators><emulator name="ppsspp"><cores><core default="true">ppsspp-sa</core></cores></emulator></emulators></system>
</systemList>
XML
printf '<features/>\n' > "$Ts/es_features.cfg"
# the stand-in: the real caps, every other call logged; "now" writes the lines in $Ts/lines (one each 0.1 s) unless
# cancelled
cat > "$Ts/bin/shader-prep" <<SH
#!/bin/sh
[ "\$1" = caps ] && exec sh "$HERE/../system/rootfs/usr/libexec/banana/shader-prep" "\$@"
echo "\$*" >> "$Ts/calls"
case \$1 in
now) echo \$\$ > "$Ts/run/shader-prep.pid"; while IFS= read -r l; do [ -f "$Ts/cancelled" ] && break; echo "\$l" > "$Ts/run/shader-prep.state"; sleep 0.1; done < "$Ts/lines" ;;
cancel) : > "$Ts/cancelled"; sleep 0.2; echo "stopped 30 100 4 steam Peel Quest.desktop" > "$Ts/run/shader-prep.state" ;;
esac
SH
chmod +x "$Ts/bin/shader-prep"
ts_run() {
    env BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RUN="$Ts/run" \
        BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 BANANA_NOW=1767225600 BANANA_LIBEXEC="$Ts/libexec" \
        BANANA_ROCKNIX_OPTIONS="$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" BANANA_SHADER_PREP="$Ts/bin/shader-prep" \
        ROCKNIX_SETTINGS="$Ts/system.cfg" ROCKNIX_LOCK="$Ts/lock" ROCKNIX_ES_SYSTEMS="$Ts/es_systems.cfg" \
        ROCKNIX_ES_FEATURES="$Ts/es_features.cfg" ROCKNIX_ES_EXTRA="$Ts/none" ROCKNIX_ES_FEATURES_EXTRA="$Ts/none" \
        "$HERE/banana-ui" --headless "$OUT/thor-sp-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$Ts/systems.conf" \
        --roms "$Ts/roms" --data "$Ts/data" --script "$2" 2> "$OUT/thor-sp-$1.log" || { echo "FAIL thor-sp: banana-ui ($1) exited $?"; fail=1; }
}
ts_check() { grep -q -- "$2" "$OUT/thor-sp-$1.log" || { echo "FAIL thor-sp ($1): no '$2'"; fail=1; }; }
ts_not() { if grep -q -- "$2" "$OUT/thor-sp-$1.log"; then echo "FAIL thor-sp ($1): '$2'"; fail=1; fi; }
# the Steam game's page: down to the Compile shaders now row (a state line each step, the first picked one is it)
downs=; i=0; while [ $i -lt 12 ]; do downs="$downs; spstate; press down"; i=$((i + 1)); done
# (the library sorted by system: PSP is shelf 0, Steam 1 - found below by the row)
printf 'running 10 100 1 steam Peel Quest.desktop\nrunning 30 100 2 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\nrunning 30 100 3 steam Peel Quest.desktop\n' > "$Ts/lines"
rm -f "$Ts/calls" "$Ts/cancelled" "$Ts/run/shader-prep.state"
shelf=
for sh_ in 0 1; do
    ts_run find "lib $sh_ 0; press x$downs"
    grep -q "spstate: row=picked" "$OUT/thor-sp-find.log" && { shelf=$sh_; break; }
done
if [ -z "$shelf" ]; then echo "FAIL thor-sp: no Compile shaders now row on the Steam game's page: $(grep spstate "$OUT/thor-sp-find.log" | tail -n 1)"; fail=1
else
    n=$(grep 'spstate:' "$OUT/thor-sp-find.log" | grep -n 'row=picked' | head -n 1 | cut -d: -f1)
    go="lib $shelf 0; press x"; i=1; while [ $i -lt "$n" ]; do go="$go; press down"; i=$((i + 1)); done
    ts_check find "spstate: row=yes value=Compile now line="
    # A: started with the game's system and file; its progress shown; a shot of the row while it runs; A again stops it
    ts_run now "$go; spstate; shot idle; press a; sleep 400; spstate; shot running; press a; sleep 400; spstate"
    ts_check now "spstate: row=picked value=Compile now line=$"
    ts_check now "spstate: row=picked value=Compiling: [13]0 % line=running"
    ts_check now "spstate: row=picked value=Stopped at 30 % line=stopped"
    [ "$(head -n 1 "$Ts/calls" 2>/dev/null)" = "now steam $Ts/roms/steam/Peel Quest.desktop" ] || { echo "FAIL thor-sp: started with: $(head -n 1 "$Ts/calls" 2>/dev/null)"; fail=1; }
    grep -qx cancel "$Ts/calls" || { echo "FAIL thor-sp: A again didn't stop it: $(tr '\n' ';' < "$Ts/calls")"; fail=1; }
    for s in idle-top idle-bot running-top running-bot; do [ -f "$OUT/thor-sp-$s.png" ] || { echo "FAIL thor-sp: no $s.png"; fail=1; }; done
    # the end of a run, and the lines that say why nothing was done; another game's line isn't this one's
    for l in "done 100 100 42 steam Peel Quest.desktop|Done in 42 s" "nothing 0 0 0 steam Peel Quest.desktop|Nothing recorded yet" \
             "capped 50 100 1800 steam Peel Quest.desktop|Time limit: 50 % done" "failed 0 0 0 steam Peel Quest.desktop|Didn't work" \
             "running 40 100 3 steam Peel Quest.desktop|Stopped at 40 %" "running 50 100 3 steam Other.desktop|Compile now" "running 5 10 3 psp Peel Quest.desktop|Compile now"; do
        echo "${l%%|*}" > "$Ts/run/shader-prep.state"; rm -f "$Ts/run/shader-prep.pid"	# (no process: a line left by one killed outright)
        ts_run end "$go; spstate"
        ts_check end "spstate: row=picked value=${l#*|}"
    done
    # the option's row is on the page too (rocknix-options from shader-prep caps)
    ts_run before "$go; shot page"
    grep -q "Compile shaders before start" "$Ts/system.cfg" 2>/dev/null && { echo "FAIL thor-sp: a row was written by looking"; fail=1; }
fi
# a PSP game: neither row (PPSSPP loads its cache by itself)
other=$((1 - ${shelf:-1}))
ts_run psp "lib $other 0; press x; spstate"
ts_check psp "spstate: row=no"
