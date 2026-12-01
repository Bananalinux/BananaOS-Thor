#!/bin/sh
# shader-prep: which targets offer "Compile shaders before start" and "Compile shaders now" (and which don't: no
# placebo), the Steam backend (Steam's databases for the game found through its library folders, replayed into the
# driver cache the game has, its progress, the cap, a stop, nothing recorded, no replayer, a second start with nothing
# new skipped), the launch hook (only with the option on, never failing the start) and run-rocknix calling it. A
# stand-in Steam folder and fossilize_replay (logs its arguments and cache variables, prints Fossilize's progress
# lines); synthetic files only. Run from anywhere: sh system/tests/shader-prep-test.sh
HERE=$(cd "$(dirname "$0")/../.." && pwd)
L=$HERE/system/rootfs/usr/libexec/banana
SP=$L/shader-prep
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
check() { if [ "$2" != "$3" ]; then echo "FAIL shader-prep: $1: got '$2', wanted '$3'"; fail=1; fi; }
has() { case $2 in *"$3"*) ;; *) echo "FAIL shader-prep: $1: no '$3' in '$2'"; fail=1 ;; esac; }

[ -x "$SP" ] || { echo "FAIL shader-prep: no $SP"; exit 1; }
sh -n "$SP" || { echo "FAIL shader-prep: doesn't parse"; exit 1; }

# ---- caps: the real ones, and the emulators that have nothing to add
check "steam's modes" "$(sh "$SP" caps steam steam steam | head -n 1)" "before,now key=prepare_shaders_before_start on=on off=off default=off"
check "AzaharPlus" "$(sh "$SP" caps 3ds azaharplus azaharplus-sa | head -n 1)" "before key=prepare_shaders_before_start on=on off=off default=off"
check "Dolphin: ROCKNIX's own key, on by default" "$(sh "$SP" caps gamecube dolphin dolphin-sa | head -n 1)" "before key=shader_precompile on=true off=false default=on"
check "Dolphin on the Wii" "$(sh "$SP" caps wii dolphin dolphin-sa | head -n 1)" "before key=shader_precompile on=true off=false default=on"
[ "$(sh "$SP" caps steam steam steam | sed -n 2p)" != "" ] || { echo "FAIL shader-prep: steam's option has no help"; fail=1; }
[ "$(sh "$SP" caps steam steam steam | sed -n 3p)" != "" ] || { echo "FAIL shader-prep: steam's action has no help"; fail=1; }
for t in "3ds azahar azahar-sa" "psp ppsspp ppsspp-sa" "psvita vita3k vita3k-sa" "ps2 armsx2 armsx2-sa" "gamecube retroarch dolphin" \
         "dreamcast flycast flycast-sa" "xbox xemu xemu-sa" "gba retroarch mgba" "nds drastic drastic-sa"; do
    # shellcheck disable=SC2086
    out=$(sh "$SP" caps $t); rc=$?
    check "no option for $t" "$rc:$out" "1:"
done

# ---- the Steam backend
S=$T/Steam; LIB2="$T/card/Steam Library"	# (a library's path with a space)
mkdir -p "$S/steamapps" "$LIB2/steamapps" "$T/run" "$T/data" "$T/bin"
cat > "$S/steamapps/libraryfolders.vdf" <<EOF
"libraryfolders"
{
	"0"
	{
		"path"		"$S"
	}
	"1"
	{
		"path"		"$LIB2"
	}
}
EOF
# the game is in the second library; a stale folder for it in the first is not the one
: > "$LIB2/steamapps/appmanifest_4000.acf"
mkdir -p "$S/steamapps/shadercache/4000/fozpipelinesv6" "$LIB2/steamapps/shadercache/4000/fozpipelinesv6" \
    "$LIB2/steamapps/shadercache/4000/mesa_shader_cache_sf"
echo x > "$S/steamapps/shadercache/4000/fozpipelinesv6/steam_pipeline_cache.foz"
F=$LIB2/steamapps/shadercache/4000/fozpipelinesv6
echo a > "$F/steam_pipeline_cache.foz"; echo b > "$F/steamapp_pipeline_cache.foz"
: > "$F/steam_pipeline_cache_whitelist.foz"; : > "$F/foz_cache_idx.foz"; : > "$F/replay_cache.0.foz"
printf '[Desktop Entry]\nName=Peel Quest\nExec=steam steam://rungameid/4000\n' > "$T/Peel Quest.desktop"
printf '[Desktop Entry]\nName=New\nExec=steam steam://rungameid/5000\n' > "$T/New.desktop"
printf '[Desktop Entry]\nName=Odd\nExec=something else\n' > "$T/Odd.desktop"
# the stand-in replayer: FZ_STEPS progress reports, FZ_SLEEP s apart, exit FZ_RC
cat > "$T/bin/fossilize_replay" <<EOF
#!/bin/sh
echo "args \$*" >> "$T/fz.log"
echo "env \${MESA_SHADER_CACHE_DIR:-unset} \${MESA_DISK_CACHE_SINGLE_FILE:-unset}\${MESA_DISK_CACHE_DATABASE:+ db}" >> "$T/fz.log"
for a; do [ -f "\$a" ] || echo "missing \$a" >> "$T/fz.log"; done
trap 'echo killed >> "$T/fz.log"; exit 143' TERM
i=0; n=\${FZ_STEPS:-3}
while [ \$i -lt \$n ]; do
    i=\$((i + 1))
    echo "Fossilize INFO: =================" >&2
    echo "Fossilize INFO:    Overall \$((i * 10)) / \$((n * 10))" >&2
    sleep \${FZ_SLEEP:-0}
done
exit \${FZ_RC:-0}
EOF
chmod +x "$T/bin/fossilize_replay"
# the option's value, as rocknix-options get gives it
cat > "$T/bin/rocknix-options" <<EOF
#!/bin/sh
[ "\$1" = get ] && sed -n "s/^\$2 \$3 \$4=//p" "$T/opts"
EOF
chmod +x "$T/bin/rocknix-options"
: > "$T/opts"
cat > "$T/bin/notify" <<EOF
#!/bin/sh
echo "notify \$*" >> "$T/notify.log"
EOF
chmod +x "$T/bin/notify"
mkdir -p "$T/libexec"; ln -s "$T/bin/notify" "$T/libexec/notify"
sp() { env BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_LIBEXEC="$T/libexec" BANANA_ROCKNIX_OPTIONS="$T/bin/rocknix-options" \
    BANANA_STEAM_HOME="$S" BANANA_FOSSILIZE="$T/bin/fossilize_replay" BANANA_SHADER_PREP_TICK=0.1 "$@"; }
st() { cut -d' ' -f1-3 "$T/run/shader-prep.state" 2>/dev/null; }

# now: the game's library, its recorded and downloaded databases only, the single-file driver cache there
sp sh "$SP" now steam "$T/Peel Quest.desktop"; check "now's status" $? 0
check "now's state" "$(st)" "done 30 30"
has "the state names the game" "$(cat "$T/run/shader-prep.state")" " steam Peel Quest.desktop"
has "the databases" "$(grep ^args "$T/fz.log")" "--progress --num-threads"
has "the downloaded one" "$(grep ^args "$T/fz.log")" "$F/steam_pipeline_cache.foz"
has "the recorded one" "$(grep ^args "$T/fz.log")" "$F/steamapp_pipeline_cache.foz"
case $(grep ^args "$T/fz.log") in *whitelist*|*_idx*|*replay_cache*|*"$S/steamapps"*) echo "FAIL shader-prep: Steam's bookkeeping or the wrong library replayed: $(grep ^args "$T/fz.log")"; fail=1 ;; esac
check "the driver cache" "$(grep ^env "$T/fz.log")" "env $LIB2/steamapps/shadercache/4000 1"
grep -q "4000: done (30 / 30" "$T/data/logs/shader-prep.log" || { echo "FAIL shader-prep: not logged: $(cat "$T/data/logs/shader-prep.log")"; fail=1; }
[ -f "$T/run/shader-prep.pid" ] && { echo "FAIL shader-prep: the pid file stayed"; fail=1; }

# Mesa's default cache when the game hasn't used Steam's folder for it
rm -rf "$LIB2/steamapps/shadercache/4000/mesa_shader_cache_sf" "$LIB2/steamapps/shadercache/4000/.banana-shader-prep"; : > "$T/fz.log"
sp sh "$SP" now steam "$T/Peel Quest.desktop"
check "no per-game driver cache" "$(grep ^env "$T/fz.log")" "env unset unset"
# (a cache not known to be the game's: not marked compiled, so a start compiles again)
[ -f "$LIB2/steamapps/shadercache/4000/.banana-shader-prep" ] && { echo "FAIL shader-prep: marked compiled into a cache that may not be the game's"; fail=1; }
mkdir -p "$LIB2/steamapps/shadercache/4000/mesa_shader_cache_db"; : > "$T/fz.log"
sp sh "$SP" now steam "$T/Peel Quest.desktop"
check "the database kind" "$(grep ^env "$T/fz.log")" "env $LIB2/steamapps/shadercache/4000 unset db"
rm -rf "$LIB2/steamapps/shadercache/4000/mesa_shader_cache_db" "$LIB2/steamapps/shadercache/4000/.banana-shader-prep"
mkdir -p "$LIB2/steamapps/shadercache/4000/mesa_shader_cache"; : > "$T/fz.log"
sp sh "$SP" now steam "$T/Peel Quest.desktop"
check "the multi-file one" "$(grep ^env "$T/fz.log")" "env $LIB2/steamapps/shadercache/4000 unset"

# nothing recorded for a game yet; no app id; no replayer; the replayer failing
: > "$T/fz.log"
sp sh "$SP" now steam "$T/New.desktop"; check "nothing yet: status" $? 0
check "nothing yet" "$(st)" "nothing 0 0"
[ -s "$T/fz.log" ] && { echo "FAIL shader-prep: replayed with nothing to replay"; fail=1; }
sp sh "$SP" now steam "$T/Odd.desktop"; check "no app id: status" $? 1
check "no app id" "$(st)" "failed 0 0"
sp env BANANA_FOSSILIZE="$T/none" sh "$SP" now steam "$T/Peel Quest.desktop"; check "no replayer: status" $? 1
check "no replayer" "$(st)" "failed 0 0"
sp env FZ_RC=1 sh "$SP" now steam "$T/Peel Quest.desktop"; check "replayer failed: status" $? 1
check "replayer failed" "$(st | cut -d' ' -f1)" "failed"
# (Steam's own folder's databases when the game's library isn't known to it)
mkdir -p "$S/steamapps/shadercache/6000/fozpipelinesv6"; echo c > "$S/steamapps/shadercache/6000/fozpipelinesv6/steam_pipeline_cache.foz"
printf 'Exec=steam steam://rungameid/6000\n' > "$T/Six.desktop"; : > "$T/fz.log"
sp sh "$SP" now steam "$T/Six.desktop"
has "a game with no manifest: the folder there is" "$(grep ^args "$T/fz.log")" "$S/steamapps/shadercache/6000/fozpipelinesv6/steam_pipeline_cache.foz"

# the cap: the replayer stopped, the state says so
: > "$T/fz.log"
sp env FZ_STEPS=50 FZ_SLEEP=0.1 BANANA_SHADER_PREP_NOW_CAP=1 sh "$SP" now steam "$T/Peel Quest.desktop"
check "capped" "$(st | cut -d' ' -f1)" "capped"
grep -q killed "$T/fz.log" || { echo "FAIL shader-prep: the capped replayer wasn't stopped"; fail=1; }

# cancel: the running work stopped, its replayer too; progress seen while it ran
: > "$T/fz.log"
sp env FZ_STEPS=100 FZ_SLEEP=0.1 sh "$SP" now steam "$T/Peel Quest.desktop" &
bg=$!
i=0; while [ "$(st | cut -d' ' -f1)" != running ] || [ "$(st | cut -d' ' -f2)" = 0 ]; do sleep 0.1; i=$((i + 1)); [ $i -gt 50 ] && break; done
check "running, with progress" "$(st | cut -d' ' -f1,3)" "running 1000"
sp sh "$SP" cancel
wait $bg
check "stopped" "$(st | cut -d' ' -f1)" "stopped"
grep -q killed "$T/fz.log" || { echo "FAIL shader-prep: the stopped replayer kept going"; fail=1; }
[ -f "$T/run/shader-prep.pid" ] && { echo "FAIL shader-prep: the pid file stayed after the stop"; fail=1; }
sp sh "$SP" cancel; check "cancel with nothing running" $? 0
# a state left "running" by one killed outright: cancel says stopped; a pid file naming another program: not touched
echo "running 3 10 5 steam Peel Quest.desktop" > "$T/run/shader-prep.state"
sleep 30 & other=$!
sleep 0.3	# (its own name by then, not this script's)
echo $other > "$T/run/shader-prep.pid"
sp sh "$SP" cancel
check "a stale running state" "$(st)" "stopped 3 10"
kill -0 $other 2>/dev/null || { echo "FAIL shader-prep: cancel killed a process that isn't shader-prep"; fail=1; }
kill $other 2>/dev/null; wait $other 2>/dev/null; rm -f "$T/run/shader-prep.pid"

# before (the launch hook): nothing with the option off, the work with it on, skipped when nothing is new, never a
# failed start
rm -f "$T/run/shader-prep.state"; : > "$T/fz.log"
sp sh "$SP" before steam "$T/Peel Quest.desktop" steam steam; check "before, off: status" $? 0
[ -s "$T/fz.log" ] || [ -f "$T/run/shader-prep.state" ] && { echo "FAIL shader-prep: worked with the option off"; fail=1; }
echo "steam Peel Quest.desktop prepare_shaders_before_start=on" > "$T/opts"
echo grown >> "$F/steam_pipeline_cache.foz"	# (the last "now" compiled what was there)
sp sh "$SP" before steam "$T/Peel Quest.desktop" steam steam; check "before, on: status" $? 0
check "before, on" "$(st)" "done 30 30"
: > "$T/fz.log"
sp sh "$SP" before steam "$T/Peel Quest.desktop" steam steam
check "nothing new since" "$(st)" "uptodate 0 0"
[ -s "$T/fz.log" ] && { echo "FAIL shader-prep: replayed again with nothing new"; fail=1; }
echo more >> "$F/steamapp_pipeline_cache.foz"
sp sh "$SP" before steam "$T/Peel Quest.desktop" steam steam
check "a database grew" "$(st)" "done 30 30"
sp sh "$SP" now steam "$T/Peel Quest.desktop"
check "now always compiles" "$(st)" "done 30 30"
echo more >> "$F/steamapp_pipeline_cache.foz"; : > "$T/notify.log"
sp env FZ_STEPS=50 FZ_SLEEP=0.1 BANANA_SHADER_PREP_CAP=1 sh "$SP" before steam "$T/Peel Quest.desktop" steam steam; check "capped start: status" $? 0
check "capped start" "$(st | cut -d' ' -f1)" "capped"
grep -q "notify .*Shaders: stopped after 1 s" "$T/notify.log" || { echo "FAIL shader-prep: no notice for the capped start: $(cat "$T/notify.log")"; fail=1; }
sp env BANANA_FOSSILIZE="$T/none" sh "$SP" before steam "$T/Peel Quest.desktop" steam steam; check "failed start: status" $? 0
# the emulators that do it themselves: nothing done at the start, whatever the option
echo "gamecube Z.iso shader_precompile=true" > "$T/opts"; : > "$T/fz.log"; rm -f "$T/run/shader-prep.state"
sp sh "$SP" before gamecube "$T/Z.iso" dolphin dolphin-sa; check "dolphin before: status" $? 0
sp sh "$SP" before psp "$T/Z.iso" ppsspp ppsspp-sa; check "psp before: status" $? 0
[ -f "$T/run/shader-prep.state" ] && { echo "FAIL shader-prep: worked for an emulator that does it itself"; fail=1; }
sp sh "$SP" now gamecube "$T/Z.iso" 2>/dev/null; check "now for Dolphin refused" $? 1
sp sh "$SP" now psp "$T/Z.iso" 2>/dev/null; check "now for PPSSPP refused" $? 1

# ---- run-rocknix: the hook before runemu.sh, with the game's emulator and core
mkdir -p "$T/rx"
cat > "$T/rx/shader-prep" <<EOF
#!/bin/sh
echo "prep \$*" >> "$T/order"
EOF
cat > "$T/rx/runemu" <<EOF
#!/bin/sh
echo "runemu \$*" >> "$T/order"
EOF
printf '#!/bin/sh\n' > "$T/rx/rocknix-options"
printf '#!/bin/sh\n' > "$T/rx/handheld"
chmod +x "$T/rx/"*
: > "$T/order"
BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/rx" BANANA_RUNEMU="$T/rx/runemu" BANANA_RA_CONF="$T/none" \
    sh "$L/run-rocknix" steam "$T/Peel Quest.desktop" --core=steam --emulator=steam --controllers=""
check "run-rocknix: shader-prep first, then the game" "$(cut -c1-6 "$T/order" | tr '\n' ' ')" "prep b runemu "
check "run-rocknix: its words" "$(head -n 1 "$T/order")" "prep before steam $T/Peel Quest.desktop steam steam"

[ $fail = 0 ] && echo "shader-prep: all passed"
exit $fail
