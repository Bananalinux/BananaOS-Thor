#!/bin/sh
# usr/libexec/banana/steam-profile against a stand-in Steam (its folder: manifests, games' files, Proton versions, the
# launch options and compatibility tool files), a stand-in game (it writes down what it was started with, then ends
# when told) and a stand-in pc-perf; fake app ids, no real game. The layers, the engines told from the files, the
# fallback chain after fake crashes, the owner's keys over everything, the frame rate choosing between two steps that
# ran, Steam's files rewritten and put back, and a non-Steam game left exactly as it is.
#   sh system/tests/steam-profile-test.sh
cd "$(dirname "$0")/../.." || exit 1
L=$PWD/system/rootfs/usr/libexec/banana
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL steam-profile: $*"; fail=1; }
[ -x "$L/steam-profile" ] || { echo "FAIL steam-profile: no usr/libexec/banana/steam-profile"; exit 1; }
S=$T/Steam
export BANANA_DATA="$T/data/banana" BANANA_PC="$T/data/pc" BANANA_RUN="$T/run" BANANA_STEAM_ROOT="$S"
export BANANA_PC_PERF="$T/bin/pc-perf" BANANA_PC_MEMORY="$T/none" BANANA_STEAM_WRAP=/w/steam-profile
export BANANA_ROCKNIX_OPTIONS="$T/bin/rocknix-options" BANANA_SHADER_PREP="$T/bin/shader-prep" BANANA_STEAM_DESKTOPS="$T/desktops"
unset SteamAppId SteamGameId STEAM_COMPAT_INSTALL_PATH VKD3D_CONFIG
sp() { sh "$L/steam-profile" "$@"; }
mkdir -p "$T/bin" "$S/steamapps/common" "$S/userdata/42/config" "$S/config"
# the stand-in pc-perf: its env says the profile's fps as DXVK's; start writes down that it ran
cat > "$T/bin/pc-perf" <<'EOF'
#!/bin/sh
case $1 in
env) f=$(sed -n 's/^fps = //p' "$2"); [ -n "$f" ] && echo "export DXVK_CONFIG='dxvk.maxFrameRate=$f'"; [ -n "$BANANA_PC" ] && echo "export PERF_PC='$BANANA_PC'" ;;
start) echo start >> "${BANANA_RUN:-/x}/perf-calls" ;;
esac
EOF
chmod +x "$T/bin/pc-perf"
# stand-ins for cloud/11's rocknix-options (its settings: "<system>|<rom>|<key>=<value>" lines) and shader-prep (its
# calls, and the state line it leaves)
cat > "$T/bin/rocknix-options" <<'SH'
#!/bin/sh
f=${BANANA_RUN:-/x}/../rx.cfg
case $1 in
get) sed -n "s/^$2|$3|$4=//p" "$f" 2>/dev/null | tail -n 1 ;;
set) { grep -v "^$2|$3|$4=" "$f" 2>/dev/null; [ -n "$5" ] && echo "$2|$3|$4=$5"; } > "$f.new"; mv "$f.new" "$f" ;;
esac
SH
cat > "$T/bin/shader-prep" <<'SH'
#!/bin/sh
echo "shader-prep $*" >> "$BANANA_RUN/../prep-calls"
echo "BANANA_LIBEXEC=$BANANA_LIBEXEC BANANA_ROCKNIX_OPTIONS=$BANANA_ROCKNIX_OPTIONS" > "$BANANA_RUN/../prep-env"
echo "done 1 1 0 $2 ${3##*/}" > "$BANANA_RUN/shader-prep.state"
SH
chmod +x "$T/bin/rocknix-options" "$T/bin/shader-prep"; mkdir -p "$T/desktops" "$T/run"
printf '[Desktop Entry]\nName=Fake Unity\nExec=steam steam://rungameid/900001\n' > "$T/desktops/Fake Unity.desktop"
printf '[Desktop Entry]\nName=Other\nExec=steam steam://rungameid/9000011\n' > "$T/desktops/Other.desktop"

# the stand-in game: what it was started with in $T/seen, then ended after GAME_SECS with GAME_RC
cat > "$T/bin/game" <<'EOF'
#!/bin/sh
{ echo "args=$*"; echo "wined3d=${PROTON_USE_WINED3D:-}"; echo "tso=${FEX_PARANOIDTSO:-}"; echo "vkd3d=${VKD3D_CONFIG:-}"
  echo "dxvk=${DXVK_CONFIG:-}"; echo "x=${MY_VAR:-}"; } > "$GAME_SEEN"
sleep "${GAME_SECS:-0}"; exit "${GAME_RC:-0}"
EOF
chmod +x "$T/bin/game"
export GAME_SEEN="$T/seen"
seen() { sed -n "s/^$1=//p" "$T/seen"; }
# game <id> <seconds> [rc]: a start of the game as Steam makes it, through the hook
game() { rm -f "$T/seen"; SteamAppId=$1 GAME_SECS=$2 GAME_RC=${3:-0} sh "$L/steam-profile" run "$T/bin/game" -steam; }
app() {	# app <id> <name> <folder>: an installed game
    printf '"AppState"\n{\n\t"appid"\t\t"%s"\n\t"name"\t\t"%s"\n\t"installdir"\t\t"%s"\n}\n' "$1" "$2" "$3" > "$S/steamapps/appmanifest_$1.acf"
    mkdir -p "$S/steamapps/common/$3"
}
# the games: Unity, Unreal 5, a D3D12 game of no known engine, a game with nothing to tell, one curated, one with
# an anti-cheat that refuses Linux; and Steam's own Proton, which isn't a game
app 900001 "Fake Unity" "Fake Unity"; mkdir -p "$S/steamapps/common/Fake Unity/Fake_Data"
: > "$S/steamapps/common/Fake Unity/UnityPlayer.dll"; : > "$S/steamapps/common/Fake Unity/Fake_Data/globalgamemanagers"
app 900002 "Fake Unreal" "Fake Unreal"; mkdir -p "$S/steamapps/common/Fake Unreal/Fake/Binaries/Win64" "$S/steamapps/common/Fake Unreal/Engine/Binaries"
printf 'MZ....++UE5+Release-5.3....' > "$S/steamapps/common/Fake Unreal/Fake/Binaries/Win64/Fake-Win64-Shipping.exe"
app 900003 "Fake DX12" "Fake DX12"; mkdir -p "$S/steamapps/common/Fake DX12/D3D12"; : > "$S/steamapps/common/Fake DX12/D3D12/D3D12Core.dll"
app 900004 "Fake Plain" "Fake Plain"; : > "$S/steamapps/common/Fake Plain/game.exe"
app 1091500 "Cyberpunk 2077" "Cyberpunk 2077"
app 578080 "PUBG" "PUBG"
app 1493710 "Proton Experimental" "Proton - Experimental"
mkdir -p "$S/steamapps/common/Proton 9.0 (Beta)" "$S/steamapps/common/Proton 10.0" "$S/steamapps/common/Proton 8.0" "$S/steamapps/common/Proton 6.3"
# (Steam's names: 9.0 -> proton_9, 6.3 -> proton_63: sync maps only a name that is installed)

# engines told from the files
d() { sp detect "$S/steamapps/common/$1"; }
[ "$(d "Fake Unity")" = "unity dx11" ] || bad "detect Unity: $(d "Fake Unity")"
[ "$(d "Fake Unreal")" = "unreal5 dx12" ] || bad "detect Unreal 5: $(d "Fake Unreal")"
mkdir -p "$T/ue4/G/Binaries/Win64"; printf 'MZ....++UE4+Release-4.27....' > "$T/ue4/G/Binaries/Win64/G-Win64-Shipping.exe"
[ "$(sp detect "$T/ue4")" = "unreal4 dx11" ] || bad "detect Unreal 4: $(sp detect "$T/ue4")"
[ "$(d "Fake DX12")" = "unknown dx12" ] || bad "detect D3D12: $(d "Fake DX12")"
[ "$(d "Fake Plain")" = "unknown dx11" ] || bad "detect nothing: $(d "Fake Plain")"
for e in "source:hl2.exe" "gamemaker:data.win" "rpgmaker-mv:www/js/rpg_core.js" "rpgmaker:Game.rgss3a" "xna:FNA.dll" "godot:game.pck" "source2:game/bin/win64/engine2.dll"; do
    f=$T/eng/${e%%:*}/${e#*:}; mkdir -p "${f%/*}"; : > "$f"
    [ "$(sp detect "$T/eng/${e%%:*}" | cut -d' ' -f1)" = "${e%%:*}" ] || bad "detect ${e%%:*}: $(sp detect "$T/eng/${e%%:*}")"
done

# the layers: the defaults, then the engine's, then the curated game's, each key saying where it came from
sp show 900001 > "$T/show"
grep -qxF 'd3d = dxvk (default)' "$T/show" || bad "layers: d3d not the default's: $(cat "$T/show")"
grep -qxF 'keys = d3d preset fps' "$T/show" || bad "show: the keys offered: $(grep keys "$T/show")"
grep -qxF 'args = -force-d3d11 -screen-fullscreen 1 (engine unity)' "$T/show" || bad "layers: Unity's args: $(cat "$T/show")"
grep -qxF 'fps = 60 (engine unity)' "$T/show" || bad "layers: Unity's fps: $(cat "$T/show")"
grep -q 'why = Unity: ' "$T/show" || bad "layers: no reason: $(grep why "$T/show")"
[ "$(sp get 900002 api)" = dx12 ] || bad "Unreal 5's api: $(sp get 900002 api)"
[ "$(sp get 900002 vkd3d)" = nodxr ] || bad "Unreal 5's vkd3d: $(sp get 900002 vkd3d)"
grep -q '^engine = unreal5$' "$T/data/pc/steam-profiles/learned/900002.conf" || bad "the detected engine wasn't kept"
sp show 1091500 > "$T/show"
grep -qxF 'fps = 30 (curated)' "$T/show" || bad "curated: Cyberpunk's fps: $(cat "$T/show")"
grep -qxF 'd3d = dxvk (default)' "$T/show" || bad "curated: the default under it: $(cat "$T/show")"
[ "$(sp get 900004 fps)" = "" ] || bad "a game with no engine has an fps: $(sp get 900004 fps)"

# a launch: the profile's variables and arguments in, pc-perf asked for its keys, the cores placed
game 900001 0 1 >/dev/null 2>&1
[ "$(seen args)" = "-steam -force-d3d11 -screen-fullscreen 1" ] || bad "run: the args: $(seen args)"
[ "$(seen dxvk)" = "dxvk.maxFrameRate=60" ] || bad "run: pc-perf's fps: $(seen dxvk)"
[ -z "$(seen wined3d)" ] || bad "run: WineD3D at the first start"
grep -q start "$T/run/perf-calls" 2>/dev/null || bad "run: pc-perf start not called"
grep -q '900001 (Fake Unity)\|900001 ()' "$T/data/banana/logs/steam-profile.log" || bad "run: no log line"

# the fallback chain after fake crashes (fail_secs set to 1 for the test, the owner's key): DXVK -> WineD3D, then
# FEX's careful preset, then the next older Proton installed (10 -> 9), then nothing more
sp set 900001 fail_secs=1
game 900001 0 1 >/dev/null 2>&1   # (this start, the one before it ended at once too, but fail_secs was 20: still a crash)
sp show 900001 | grep -qxF 'd3d = wined3d (learned)' || bad "chain: no WineD3D after a crash: $(sp show 900001)"
game 900001 0 1 >/dev/null 2>&1
[ "$(seen wined3d)" = 1 ] || bad "chain: PROTON_USE_WINED3D not set at step 1"
sp show 900001 | grep -qxF 'preset = compatible (learned)' || bad "chain: no careful preset at step 2: $(sp show 900001)"
game 900001 0 1 >/dev/null 2>&1
[ "$(seen tso)" = 1 ] && [ "$(seen wined3d)" = 1 ] || bad "chain: step 2 not WineD3D and FEX_PARANOIDTSO: $(cat "$T/seen")"
[ "$(sp get 900001 proton)" = proton_9 ] || bad "chain: step 3 not the older Proton: $(sp show 900001)"
game 900001 0 1 >/dev/null 2>&1
sp show 900001 | grep -qxF 'step = 3 of 3' || bad "chain: went past its end: $(sp show 900001 | grep step)"
grep -q "nothing left to try" "$T/data/banana/logs/steam-profile.log" || bad "chain: its end not logged"
# a run long enough: the step kept
game 900001 2 >/dev/null 2>&1
grep -q '^ok.3 = 1' "$T/data/pc/steam-profiles/learned/900001.conf" || bad "chain: a step that ran not kept"
# a D3D12 game: no WineD3D step (WineD3D has no D3D12)
sp set 900003 fail_secs=1
game 900003 0 1 >/dev/null 2>&1
sp show 900003 | grep -qxF 'preset = compatible (learned)' || bad "D3D12: the first step isn't the preset: $(sp show 900003)"
sp show 900003 | grep -q '^d3d = wined3d' && bad "D3D12: WineD3D chosen"
# a step that ran before: one crash isn't enough to leave it, two are
sp set 900004 fail_secs=1
game 900004 2 >/dev/null 2>&1; game 900004 0 1 >/dev/null 2>&1
sp show 900004 | grep -qxF 'step = 0 of 3' || bad "a crash at a step that ran: stepped down at once: $(sp show 900004 | grep step)"
game 900004 0 1 >/dev/null 2>&1
sp show 900004 | grep -qxF 'step = 1 of 3' || bad "two crashes at a step that ran: not stepped down"
# the owner stopping a game early isn't a crash
sp set 900002 fail_secs=5
SteamAppId=900002 GAME_SECS=4 sh "$L/steam-profile" run "$T/bin/game" >/dev/null 2>&1 & p=$!
sleep 1; kill -TERM $p; wait $p
sp show 900002 | grep -qxF 'step = 0 of 2' || bad "stopped by the owner: counted as a crash: $(sp show 900002 | grep step)"

# a quit from the game's own menu (rc 0) isn't a crash, however soon
sp set 900002 fail_secs=60
game 900002 0 0 >/dev/null 2>&1
sp show 900002 | grep -qxF 'step = 0 of 2' || bad "a quick quit with rc 0: counted as a crash: $(sp show 900002 | grep step)"
# a Unity game that ships D3D12Core.dll still runs D3D11 (its engine's -force-d3d11): WineD3D stays its first step
mkdir -p "$S/steamapps/common/Fake Unity/D3D12"; : > "$S/steamapps/common/Fake Unity/D3D12/D3D12Core.dll"
app 900005 "Fake Unity 12" "Fake Unity/../Fake Unity"
[ "$(sp get 900005 api)" = dx11 ] || bad "a Unity game with D3D12Core.dll: api $(sp get 900005 api)"
sp show 900005 | grep -qxF 'step = 0 of 3' || bad "a Unity game with D3D12Core.dll: chain $(sp show 900005 | grep step)"

# the frame rate: of two steps that ran, the faster
game 900004 2 >/dev/null 2>&1                      # (step 1 ran)
sp bench 900004 41
printf 'step = 0\nok.0 = 1\nbench.0 = 35\nok.1 = 1\nbench.1 = 41\n' >> "$T/data/pc/steam-profiles/learned/900004.conf"
sp show 900004 | grep -qxF 'step = 1 of 3' || bad "bench: not the faster step 1: $(sp show 900004 | grep step)"
sed -i 's/^bench.0 = 35/bench.0 = 55/' "$T/data/pc/steam-profiles/learned/900004.conf"
sp show 900004 | grep -qxF 'step = 0 of 3' || bad "bench: not the faster step 0: $(sp show 900004 | grep step)"

# the owner's keys win over the curated, the engine's and the learned; reset brings the recommended back
sp set 1091500 fps=60 'env=MY_VAR=yes PATH=/evil'
sp show 1091500 | grep -qxF 'fps = 60 (yours)' || bad "override: fps not the owner's: $(sp show 1091500)"
sp set 900001 d3d=dxvk
sp show 900001 | grep -qxF 'd3d = dxvk (yours)' || bad "override: the learned WineD3D won: $(sp show 900001)"
game 1091500 0 1 >/dev/null 2>&1
[ "$(seen x)" = yes ] || bad "override: the owner's env not in"
[ "$(seen dxvk)" = "dxvk.maxFrameRate=60" ] || bad "override: pc-perf not given the owner's fps: $(seen dxvk)"
[ "$(seen args)" = "-steam --launcher-skip" ] || bad "curated: Cyberpunk's args: $(seen args)"
sp set 900001 d3d=opengl 2>/dev/null && bad "a d3d that isn't one taken"
sp set 900001 color=red 2>/dev/null && bad "a key that isn't one taken"
sp reset 1091500; sp reset 900001
[ "$(sp get 1091500 fps)" = 30 ] || bad "reset: Cyberpunk's fps not the curated 30: $(sp get 1091500 fps)"
sp show 900001 | grep -qxF 'step = 0 of 3' || bad "reset: what was learned stayed"
sp show 900001 | grep -qxF 'd3d = dxvk (default)' || bad "reset: the owner's key stayed"
[ "$(sp get 900001 engine 2>/dev/null)" = "" ] && grep -q '^engine = unity' "$T/data/pc/steam-profiles/learned/900001.conf" || bad "reset: the detected engine lost"

# precompile is cloud/11's own setting (rocknix-options' prepare_shaders_before_start for the game's Steam tab entry):
# written and read there, not in the profile; on, shader-prep compiles before a start from Steam's screens, but not
# twice when the menu's run-rocknix has just done it
sp set 900001 precompile=on
grep -qxF "steam|Fake Unity.desktop|prepare_shaders_before_start=on" "$T/rx.cfg" || bad "precompile: not written to the shader option: $(cat "$T/rx.cfg" 2>/dev/null)"
grep -q precompile "$T/data/pc/steam-profiles/override/900001.conf" 2>/dev/null && bad "precompile: a second copy in the profile"
sp show 900001 | grep -qxF 'precompile = on (shader option)' || bad "precompile: not shown from the shader option: $(sp show 900001 | grep precompile)"
sp set 900004 precompile=on 2>/dev/null && bad "precompile: taken for a game with no Steam tab entry"
# (an older version's "precompile" in the owner's file: shown nowhere, never runs shader-prep, gone at the next set)
echo "precompile = on" >> "$T/data/pc/steam-profiles/override/900004.conf"
sp show 900004 | grep -q '^precompile' && bad "precompile: an old profile key shown"
rm -f "$T/prep-calls" "$T/run/shader-prep.state"
game 900001 0 >/dev/null 2>&1
grep -qxF "shader-prep before steam $T/desktops/Fake Unity.desktop  " "$T/prep-calls" 2>/dev/null || bad "precompile: shader-prep not run before the start: $(cat "$T/prep-calls" 2>/dev/null)"
game 900001 0 >/dev/null 2>&1
[ "$(grep -c . "$T/prep-calls")" = 1 ] || bad "precompile: compiled twice in a row: $(cat "$T/prep-calls")"
grep -q "BANANA_LIBEXEC=$L " "$T/prep-env" 2>/dev/null || bad "precompile: shader-prep not given this view's tools: $(cat "$T/prep-env" 2>/dev/null)"
# a "Compile shaders now" stopped moments ago isn't a compile: done again at the start
sed -i 's/^done /stopped /' "$T/run/shader-prep.state"
game 900001 0 >/dev/null 2>&1
[ "$(grep -c . "$T/prep-calls")" = 2 ] || bad "precompile: a stopped compile counted as done: $(cat "$T/prep-calls")"
sp set 900001 precompile=
rm -f "$T/prep-calls"; game 900001 0 >/dev/null 2>&1
[ -f "$T/prep-calls" ] && bad "precompile: shader-prep ran with the option off"
sp reset 900001

# anti-cheat: never worked around, the game runs as it is and the reason is shown
game 578080 0 1 >/dev/null 2>&1
[ "$(seen args)" = "-steam" ] || bad "anti-cheat: the game wasn't run as it is: $(seen args)"
grep -q "BattlEye refuses Proton" "$T/run/steam-profile.notice" || bad "anti-cheat: no notice"
sp show 578080 | grep -qxF 'support = unsupported (curated)' || bad "anti-cheat: not marked"

# a non-Steam game: no app id (a shortcut's SteamAppId is 0, its id above 2^31): run untouched, nothing learned
n=$(ls "$T/data/pc/steam-profiles/learned" | wc -l)
rm -f "$T/seen"; SteamAppId=0 SteamGameId=12345678901234567 GAME_SECS=0 sh "$L/steam-profile" run "$T/bin/game" -x >/dev/null 2>&1
[ "$(seen args)" = "-x" ] && [ -z "$(seen dxvk)$(seen wined3d)$(seen tso)" ] || bad "non-Steam: something applied: $(cat "$T/seen")"
rm -f "$T/seen"; SteamAppId= GAME_SECS=0 sh "$L/steam-profile" run "$T/bin/game" AppId=0 >/dev/null 2>&1
[ "$(seen args)" = "AppId=0" ] || bad "non-Steam: AppId=0 got a profile: $(cat "$T/seen")"
[ "$(ls "$T/data/pc/steam-profiles/learned" | wc -l)" = "$n" ] || bad "non-Steam: something learned"
# ...and the reaper's AppId= argument names a Steam game when SteamAppId doesn't
rm -f "$T/seen"; GAME_SECS=0 sh "$L/steam-profile" run "$T/bin/game" AppId=900002 >/dev/null 2>&1
[ "$(seen vkd3d)" = nodxr ] || bad "AppId= argument: no profile: $(cat "$T/seen")"
# a .pc game through pc-games is never touched: pc-games doesn't know this tool
grep -q steam-profile "$L/pc-games" "$L/run-pc" && bad "pc-games or run-pc call steam-profile"

# Steam's files: the hook into every game's launch options (the owner's own kept around it), the profile's Proton into
# the mapping (an installed one only; the owner's own mapping left alone), all of it put back by unsync
cat > "$S/userdata/42/config/localconfig.vdf" <<'EOF'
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
					"900001"
					{
						"LaunchOptions"		"-windowed"
						"LastPlayed"		"1700000000"
					}
					"900002"
					{
						"LaunchOptions"		"PROTON_LOG=1 %command% -foo"
					}
					"900005"
					{
						"LaunchOptions"		"/old/libexec/steam-profile run %command% -old"
					}
				}
			}
		}
	}
	"friends"
	{
		"x"		"y"
	}
}
EOF
cat > "$S/config/config.vdf" <<'EOF'
"InstallConfigStore"
{
	"Software"
	{
		"Valve"
		{
			"Steam"
			{
				"CompatToolMapping"
				{
					"900003"
					{
						"name"		"proton_8"
						"config"		""
						"priority"		"250"
					}
				}
			}
		}
	}
}
EOF
cp "$S/userdata/42/config/localconfig.vdf" "$T/lc.orig"
sp set 900004 proton=proton_9; sp set 900003 proton=proton_10; sp set 900002 proton=proton_99; sp set 900005 proton=proton_63
sp sync
LC=$S/userdata/42/config/localconfig.vdf
lo() { python3 -I -c 'import re, sys
s = open(sys.argv[1]).read(); m = re.search(r"\"%s\"\s*\{[^{}]*?\"LaunchOptions\"\s*\"((?:[^\"\\\\]|\\\\.)*)\"" % sys.argv[2], s)
print(m.group(1) if m else "")' "$LC" "$1"; }
[ "$(lo 900001)" = "/w/steam-profile run %command% -windowed" ] || bad "sync: plain options: $(lo 900001)"
[ "$(lo 900002)" = "PROTON_LOG=1 /w/steam-profile run %command% -foo" ] || bad "sync: %command% options: $(lo 900002)"
[ "$(lo 900004)" = "/w/steam-profile run %command%" ] || bad "sync: a game with none: $(lo 900004)"
[ "$(lo 1493710)" = "" ] || bad "sync: Proton got a hook"
[ "$(lo 900005)" = "/w/steam-profile run %command% -old" ] || bad "sync: an older path's hook not replaced: $(lo 900005)"
grep -q '"LastPlayed"' "$LC" && grep -q '"friends"' "$LC" || bad "sync: Steam's other keys lost"
cp "$LC" "$T/lc.1"; sp sync; cmp -s "$LC" "$T/lc.1" || bad "sync: not the same the second time"
cf() { python3 -I -c 'import re, sys
s = open(sys.argv[1]).read(); m = re.search(r"\"%s\"\s*\{\s*\"name\"\s*\"([^\"]*)\"" % sys.argv[2], s)
print(m.group(1) if m else "")' "$S/config/config.vdf" "$1"; }
[ "$(cf 900004)" = proton_9 ] || bad "sync: the profile's Proton not mapped: $(cf 900004)"
[ "$(cf 900003)" = proton_8 ] || bad "sync: the owner's own mapping changed: $(cf 900003)"
[ "$(cf 900002)" = "" ] || bad "sync: a Proton that isn't installed mapped"
[ "$(cf 900005)" = proton_63 ] || bad "sync: Proton 6.3 not mapped as proton_63: $(cf 900005)"
# the owner picks another tool in Steam for a game this tool mapped: theirs from then on
sed -i '/"900004"/,/}/s/"proton_9"/"proton_experimental"/' "$S/config/config.vdf"
sp sync
[ "$(cf 900004)" = proton_experimental ] || bad "sync: the owner's later choice overwritten: $(cf 900004)"
sed -i '/"900004"/,/}/s/"proton_experimental"/"proton_9"/' "$S/config/config.vdf"; echo "900004 proton_9" > "$T/data/pc/steam-profiles/compat-ours"
sp set 900004 proton=; sp sync
[ "$(cf 900004)" = "" ] || bad "sync: a Proton the profile dropped stayed mapped"
sp set 900004 proton=proton_9; sp sync
# Steam rewrites the file while it runs and when it ends (its own layout, keys added, the apps in its order); the owner
# changes one game's options in Steam around the hook. unsync: the owner's originals back exactly, the changed one as
# the owner left it without the hook
python3 -I - "$LC" <<'PY'
import sys, re
p = sys.argv[1]; s = open(p).read()
s = s.replace('"LastPlayed"\t\t"1700000000"', '"LastPlayed"\t\t"1700009999"\n\t\t\t\t\t\t"Playtime"\t\t"42"')
s = s.replace("\t\t\"", " \"")
s = re.sub(r'(/w/steam-profile run %command% -foo)', r'/w/steam-profile run %command% -foo -bar', s)
open(p, "w").write(s)
PY
sp unsync
[ "$(lo 900001)" = "-windowed" ] || bad "unsync: the owner's original options not back exactly: $(lo 900001)"
grep -q '"Playtime"' "$LC" || bad "unsync: what Steam added lost"
[ "$(lo 900002)" = "PROTON_LOG=1 %command% -foo -bar" ] || bad "unsync: the owner's options changed in Steam since: $(lo 900002)"
[ "$(lo 900004)" = "" ] || bad "unsync: our options stayed: $(lo 900004)"
[ "$(cf 900004)" = "" ] && [ "$(cf 900003)" = proton_8 ] || bad "unsync: mapping $(cf 900004) / $(cf 900003)"
grep -q '/w/steam-profile' "$LC" && bad "unsync: the hook left in"
# ...and without Python (the uninstall's case): the hook out by sed, a "%command%" alone gone
sp sync; mkdir -p "$T/nopy"; for c in sh sed awk grep cat mkdir mv rm date tr tail head cut ls sort find pidof wc env; do
    p=$(command -v $c) && ln -sf "$p" "$T/nopy/$c"; done
PATH=$T/nopy sh "$L/steam-profile" unsync
[ "$(lo 900001)" = "-windowed" ] && [ "$(lo 900002)" = "PROTON_LOG=1 %command% -foo -bar" ] && [ "$(lo 900004)" = "" ] || bad "unsync without Python: $(lo 900001) /: $(lo 900002) / $(lo 900004)"
grep -q '/w/steam-profile' "$LC" && bad "unsync without Python: the hook left in"
# a hook of another path at unsync (sync from the sideload, unsync from the image), and games an older version hooked
# without recording their originals: the owner's text back all the same
sp sync; BANANA_STEAM_WRAP=/other/steam-profile sh "$L/steam-profile" unsync
[ "$(lo 900001)" = "-windowed" ] || bad "unsync from another path: $(lo 900001)"
sp sync; rm -f "$T/data/pc/steam-profiles/launch-options-orig.json"; sp sync; sp unsync
[ "$(lo 900001)" = "-windowed" ] && [ "$(lo 900002)" = "PROTON_LOG=1 %command% -foo -bar" ] || bad "unsync with no originals recorded: $(lo 900001) / $(lo 900002)"

# the menu's list of installed games
sp games > "$T/games"
grep -q "^900002	Fake Unreal	unreal5	[0-9]	" "$T/games" || bad "games: $(cat "$T/games")"
grep -q "^1493710" "$T/games" && bad "games: Proton listed"
[ $fail = 0 ] && echo "steam-profile: all checks passed"
exit $fail
