#!/bin/sh
# usr/libexec/banana/pc-perf (the PC games' performance levers, docs/THOR-PC-PERFORMANCE.md) against stand-ins: each
# key's variables, perf.conf's defaults under a game's own keys, a game's dxvk.conf keeping its own keys, the CPU
# placement and Wine's server through stand-ins of taskset and nice, ntsync loaded, gamescope around a scaled game; and
# pc-games running a game with them (before the memory mode's and the game's own "env", which win), run-pc wrapping it.
HERE=$(cd "$(dirname "$0")/.." && pwd)
L=$HERE/rootfs/usr/libexec/banana
PP=$L/pc-perf
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL pc-perf: $*"; fail=1; }
mkdir -p "$T/pc" "$T/mnt" "$T/dev" "$T/bin" "$T/data" "$T/roms"
# stand-ins: each writes down how it was called
for c in taskset modprobe nice; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/calls"\n' "$c" "$T" > "$T/bin/$c"
done
printf '#!/bin/sh\necho "nice $*" >> "%s/calls"\nshift 2; exec "$@"\n' "$T" > "$T/bin/nice"
printf '#!/bin/sh\necho "gamescope $*" >> "%s/calls"\nwhile [ "$1" != -- ]; do shift; done; shift\nDISPLAY=:7 exec "$@"\n' "$T" > "$T/bin/gamescope"
printf '#!/bin/sh\necho "box64 $*" >> "%s/calls"\n' "$T" > "$T/box64"
chmod +x "$T/bin/"* "$T/box64"
mkdir -p "$T/proc"; printf "MemTotal: 7800000 kB\nMemAvailable: 5000000 kB\n" > "$T/proc/meminfo"
export BANANA_PC="$T/pc" BANANA_PC_MNT="$T/mnt" BANANA_DEV="$T/dev" BANANA_BIN="$T/bin" BANANA_DATA="$T/data" \
    BANANA_BOX64="$T/box64" BANANA_MODULES="$T/none"
pe() { env -u DXVK_CONFIG sh "$PP" env "$@"; }
# no keys anywhere: only Box64's code cache, in the runtime; nothing else changes
printf 'exe = G/g.exe\n' > "$T/plain.pc"
o=$(pe "$T/plain.pc")
echo "$o" | grep -q "BOX64_DYNACACHE=\${BOX64_DYNACACHE:-1}" && echo "$o" | grep -q "BOX64_DYNACACHE_FOLDER=.*'$T/mnt/cache/box64'" ||
    bad "the code cache's default: $o"
echo "$o" | grep -qE 'DXVK_CONFIG|MAXCPU|PRESENT|FRAME_RATE|RCFILE|NORCFILES' && bad "defaults changed more than the code cache: $o"
# fps: DXVK 3.x's config limits (no DXVK_FRAME_RATE any more) and VKD3D-Proton's
printf 'exe = G/g.exe\nfps = 40\nlatency = 1\ncompile = 4\npresent = mailbox\n' > "$T/fps.pc"
o=$(pe "$T/fps.pc")
echo "$o" | grep -q "DXVK_CONFIG='dxvk.maxFrameRate=40;dxgi.maxFrameRate=40;d3d9.maxFrameRate=40;dxgi.maxFrameLatency=1;d3d9.maxFrameLatency=1;dxvk.numCompilerThreads=4'" ||
    bad "fps/latency/compile: $o"
echo "$o" | grep -q 'VKD3D_FRAME_RATE:-40' && echo "$o" | grep -q 'VKD3D_SWAPCHAIN_LATENCY_FRAMES:-1' && echo "$o" | grep -q 'MESA_VK_WSI_PRESENT_MODE:-mailbox' ||
    bad "VKD3D's or Mesa's: $o"
echo "$o" | grep -q DXVK_FRAME_RATE && bad "DXVK_FRAME_RATE (gone in DXVK 3)"
# the evaluated lines: a DXVK_CONFIG already set stays after ours (it wins in DXVK)
r=$(DXVK_CONFIG="dxgi.maxFrameRate=30" sh -c 'eval "$(sh "$0" env "$1")"; echo "$DXVK_CONFIG"' "$PP" "$T/fps.pc")
case $r in "dxvk.maxFrameRate=40;"*";dxgi.maxFrameRate=30") ;; *) bad "an earlier DXVK_CONFIG not kept last: $r" ;; esac
# the game's own dxvk.conf keeps its keys (as pc-memory's PM-10)
printf '[game.exe]\ndxgi.maxFrameRate = 50\n' > "$T/dxvk.conf"
o=$(pe "$T/fps.pc" "$T/dxvk.conf")
echo "$o" | grep -q 'dxgi.maxFrameRate' && bad "a key of the game's dxvk.conf overridden: $o"
echo "$o" | grep -q 'd3d9.maxFrameRate=40' || bad "the other keys dropped with the game's own: $o"
# perf.conf: the owner's defaults; the game's own key wins
printf 'fps = 60\ncores = big\n' > "$T/pc/perf.conf"
o=$(pe "$T/plain.pc")
echo "$o" | grep -q 'maxFrameRate=60' && echo "$o" | grep -q 'BOX64_MAXCPU:-5' || bad "perf.conf's defaults: $o"
o=$(pe "$T/fps.pc"); echo "$o" | grep -q 'maxFrameRate=40' || bad "the game's fps under perf.conf's: $o"
[ "$(sh "$PP" get "$T/fps.pc" cores)" = big ] || bad "get: cores $(sh "$PP" get "$T/fps.pc" cores)"
printf 'exe = G/g.exe\nfps = off\ncores = all\n' > "$T/off.pc"
o=$(pe "$T/off.pc"); echo "$o" | grep -qE 'maxFrameRate|MAXCPU' && bad "a game's off/all under perf.conf's: $o"
rm -f "$T/pc/perf.conf"
# Box64's rc files and code cache
printf 'exe = G/g.exe\nbox64rc = none\ndynacache = ro\n' > "$T/rc.pc"
o=$(pe "$T/rc.pc"); echo "$o" | grep -q 'BOX64_NORCFILES=1' && echo "$o" | grep -q 'BOX64_DYNACACHE=2' || bad "box64rc none / dynacache ro: $o"
: > "$T/my.rc"; printf 'exe = G/g.exe\nbox64rc = %s\n' "$T/my.rc" > "$T/rc2.pc"
pe "$T/rc2.pc" | grep -q "BOX64_RCFILE='$T/my.rc'" || bad "box64rc <file>"
# a value with a quote can't break out of the eval
printf "exe = G/g.exe\nbox64rc = %s/it's.rc\n" "$T" > "$T/q.pc"; : > "$T/it's.rc"
r=$(sh -c 'eval "$(sh "$0" env "$1")"; echo "$BOX64_RCFILE"' "$PP" "$T/q.pc")
[ "$r" = "$T/it's.rc" ] || bad "a quote in a path: $r"
# start: the shell's CPUs, ntsync loaded when it isn't there, Wine's server at nice -5
printf 'exe = G/g.exe\ncores = prime\nserver = high\n' > "$T/start.pc"
: > "$T/calls"; WINE=$T/wine BANANA_PC_SHELL=4242 sh "$PP" start "$T/start.pc"
grep -q "^taskset -p -c 5-7 4242$" "$T/calls" || bad "start: taskset: $(cat "$T/calls")"
grep -q "^modprobe ntsync$" "$T/calls" || bad "start: ntsync not loaded"
# (Wine's server on the game's cores too: taskset -p moved the game's shell, not the server pc-perf starts)
grep -q "^taskset -c 5-7 nice -n -5 $T/box64 $T/wine/bin/wineserver -p 30$" "$T/calls" || bad "start: Wine's server: $(cat "$T/calls")"
printf 'exe = G/g.exe\nserver = high\n' > "$T/srv-all.pc"
: > "$T/calls"; WINE=$T/wine BANANA_PC_SHELL=4242 sh "$PP" start "$T/srv-all.pc"
grep -q "^nice -n -5 $T/box64 $T/wine/bin/wineserver -p 30$" "$T/calls" && grep -q "^box64 $T/wine/bin/wineserver -p 30$" "$T/calls" ||
    bad "start: Wine's server on every core: $(cat "$T/calls")"
: > "$T/dev/ntsync"; : > "$T/calls"; sh "$PP" start "$T/plain.pc"
[ -s "$T/calls" ] && bad "start with the defaults (ntsync there): $(cat "$T/calls")"
printf 'exe = G/g.exe\nsync = server\n' > "$T/srv.pc"; rm -f "$T/dev/ntsync"; : > "$T/calls"; sh "$PP" start "$T/srv.pc"
grep -q modprobe "$T/calls" && bad "sync = server loaded ntsync"
# no taskset: the game runs all the same
rm "$T/bin/taskset"; BANANA_PC_SHELL=1 sh "$PP" start "$T/start.pc" || bad "start failed without taskset"
# wrap: gamescope around a scaled game, its Xwayland's socket handed on; the command as it is otherwise
printf 'exe = G/g.exe\nscale = 720p\n' > "$T/scale.pc"
: > "$T/calls"; r=$(sh "$PP" wrap "$T/scale.pc" sh -c 'echo "ran $BANANA_PC_X11 $1"' x arg)
grep -q -- "^gamescope --backend wayland -f -W 1920 -H 1080 -w 1280 -h 720 -F fsr -- " "$T/calls" || bad "wrap: $(cat "$T/calls")"
[ "$r" = "ran /tmp/.X11-unix/X7 arg" ] || bad "wrap: inside gamescope: $r"
# pc-bench's overlay layer: the game's, not gamescope's (both are Vulkan programs writing the same file)
printf '#!/bin/sh\necho "gamescope [$VK_INSTANCE_LAYERS] [$VK_LOADER_LAYERS_ENABLE]" >> "%s/calls"\nwhile [ "$1" != -- ]; do shift; done; shift\nDISPLAY=:7 exec "$@"\n' "$T" > "$T/bin/gamescope"
: > "$T/calls"; r=$(VK_INSTANCE_LAYERS=L1 VK_LOADER_LAYERS_ENABLE=L2 sh "$PP" wrap "$T/scale.pc" sh -c 'echo "$VK_INSTANCE_LAYERS $VK_LOADER_LAYERS_ENABLE"')
grep -q '^gamescope \[\] \[\]$' "$T/calls" && [ "$r" = "L1 L2" ] || bad "wrap: the layers: gamescope's $(cat "$T/calls"), the game's $r"
: > "$T/calls"; r=$(sh "$PP" wrap "$T/plain.pc" echo plain)
[ "$r" = plain ] && [ ! -s "$T/calls" ] || bad "wrap without scale: $r $(cat "$T/calls")"
rm "$T/bin/gamescope"; r=$(sh "$PP" wrap "$T/scale.pc" echo noscope); [ "$r" = noscope ] || bad "wrap without gamescope: $r"
sh -n "$PP" || bad "sh -n"

# pc-games run: the levers in the game's environment, under the memory mode's and the game's own env
W=$T/mnt/wine-11.0
mkdir -p "$W/bin" "$T/mnt/dxvk-3.1.1/x64" "$T/mnt/prefix" "$T/roms/G"
: > "$W/bin/wine"; : > "$W/bin/wineserver"; chmod +x "$W/bin/"*; : > "$T/mnt/dxvk-3.1.1/x64/d3d11.dll"; : > "$T/mnt/prefix/system.reg"
: > "$T/mnt/.pads-sdl"; : > "$T/roms/G/g.exe"
cat > "$T/box64" <<BOX
#!/bin/sh
case "\$*" in *g.exe*) echo "game [\$DXVK_CONFIG] [\$VKD3D_FRAME_RATE] [\$BOX64_MAXCPU] [\$BOX64_DYNACACHE_FOLDER]" >> "$T/game" ;; esac
exit 0
BOX
chmod +x "$T/box64"
printf 'exe = G/g.exe\nfps = 60\ncores = big\nenv = VKD3D_FRAME_RATE=45\n' > "$T/roms/G.pc"
printf '#!/bin/sh\necho "taskset $*" >> "%s/calls"\n' "$T" > "$T/bin/taskset"; chmod +x "$T/bin/taskset"
: > "$T/calls"
env -u DXVK_CONFIG BANANA_PC_ROMS="$T/roms" BANANA_PC_NOMOUNT=1 BANANA_PC_X11= BANANA_HW_CONF="$T/none" BANANA_PC_MEMORY="$T/none" \
    BANANA_PC_PERF="$PP" sh "$L/pc-games" run "$T/roms/G.pc" >/dev/null 2>&1
grep -q "^game \[dxvk.maxFrameRate=60;dxgi.maxFrameRate=60;d3d9.maxFrameRate=60\] \[45\] \[5\] \[$T/mnt/cache/box64\]$" "$T/game" 2>/dev/null ||
    bad "pc-games run: $(cat "$T/game" 2>/dev/null)"
grep -q "^taskset -p -c 3-7 " "$T/calls" || bad "pc-games run: the cores not set: $(cat "$T/calls")"
# ROCKNIX's folder mode, as on the Thor (no BANANA_PC_MNT: the runtime is /data/pc/runtime): Box64's code cache there
ln -s "$T/mnt" "$T/pc/runtime"; printf 'HW_SERVICES=systemd\n' > "$T/hw-sd.conf"; : > "$T/game"
env -u DXVK_CONFIG -u BANANA_PC_MNT BANANA_PC_NOBINFMT=1 BANANA_PC_ROMS="$T/roms" BANANA_PC_X11= BANANA_HW_CONF="$T/hw-sd.conf" BANANA_PC_MEMORY="$T/none" \
    BANANA_PC_PERF="$PP" sh "$L/pc-games" run "$T/roms/G.pc" >/dev/null 2>&1
grep -q "\[$T/pc/runtime/cache/box64\]$" "$T/game" 2>/dev/null || bad "folder mode: Box64's code cache: $(cat "$T/game" 2>/dev/null)"
rm "$T/pc/runtime"
# the dxvk.conf a game's env names (DXVK_CONFIG_FILE) keeps its keys, as its folder's would
printf 'dxgi.maxFrameRate = 30\n' > "$T/roms/G/my.conf"
printf 'exe = G/g.exe\nfps = 60\nenv = DXVK_CONFIG_FILE=%s/roms/G/my.conf\n' "$T" > "$T/roms/G2.pc"
: > "$T/game"
env -u DXVK_CONFIG BANANA_PC_ROMS="$T/roms" BANANA_PC_NOMOUNT=1 BANANA_PC_X11= BANANA_HW_CONF="$T/none" BANANA_PC_MEMORY="$T/none" \
    BANANA_PC_PERF="$PP" sh "$L/pc-games" run "$T/roms/G2.pc" >/dev/null 2>&1
grep -q "^game \[dxvk.maxFrameRate=60;d3d9.maxFrameRate=60\]" "$T/game" 2>/dev/null || bad "the env's DXVK_CONFIG_FILE: $(cat "$T/game" 2>/dev/null)"
# an arm64 entry (cloud/05's mode, no Box64) gets none of it
printf 'exe = G/g.exe\nfps = 60\narch = arm64\n' > "$T/roms/A.pc"; : > "$T/game"
env -u DXVK_CONFIG BANANA_PC_ROMS="$T/roms" BANANA_PC_NOMOUNT=1 BANANA_PC_X11= BANANA_HW_CONF="$T/none" BANANA_PC_MEMORY="$T/none" \
    BANANA_PC_PERF="$PP" sh "$L/pc-games" run "$T/roms/A.pc" >/dev/null 2>&1
grep -q maxFrameRate "$T/game" && bad "an arm64 entry got pc-perf's variables"
# with the memory mode: its keys and ours together
: > "$T/game"
env -u DXVK_CONFIG BANANA_PC_ROMS="$T/roms" BANANA_PC_NOMOUNT=1 BANANA_PC_X11= BANANA_HW_CONF="$T/none" BANANA_PC_MEMORY="$L/pc-memory" \
    BANANA_PC_PERF="$PP" BANANA_PROC="$T/proc" sh "$L/pc-games" run "$T/roms/G.pc" >/dev/null 2>&1
grep -q "dxgi.maxDeviceMemory=.*;dxvk.maxFrameRate=60" "$T/game" 2>/dev/null || bad "pc-games run with pc-memory: $(cat "$T/game" 2>/dev/null)"

# run-pc: the game's command through pc-perf wrap (gamescope for a scaled game)
mkdir -p "$T/lx"; cp "$PP" "$T/lx/pc-perf"
printf '#!/bin/sh\necho "pc-games $* [$BANANA_PC_X11]" >> "%s/calls"\n' "$T" > "$T/lx/pc-games"; chmod +x "$T/lx/pc-games"
printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"
printf 'exe = G/g.exe\nscale = 900p\n' > "$T/roms/S.pc"
printf '#!/bin/sh\necho "gamescope $*" >> "%s/calls"\nwhile [ "$1" != -- ]; do shift; done; shift\nDISPLAY=:3 exec "$@"\n' "$T" > "$T/bin/gamescope"; chmod +x "$T/bin/gamescope"
: > "$T/calls"
BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF="$T/hw.conf" BANANA_NO_SCOPE=1 sh "$L/run-pc" "$T/roms/S.pc" >/dev/null 2>&1
grep -q -- "-w 1600 -h 900 -F fsr" "$T/calls" && grep -q "^pc-games run $T/roms/S.pc \[/tmp/.X11-unix/X3\]$" "$T/calls" ||
    bad "run-pc: a scaled game not in gamescope: $(cat "$T/calls")"
: > "$T/calls"
BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF="$T/hw.conf" BANANA_NO_SCOPE=1 sh "$L/run-pc" "$T/roms/G.pc" >/dev/null 2>&1
grep -q gamescope "$T/calls" && bad "run-pc: gamescope for a game that didn't ask"
grep -q "^pc-games run $T/roms/G.pc" "$T/calls" || bad "run-pc: the game not run: $(cat "$T/calls")"

[ $fail = 0 ] && echo "pc-perf: all passed"
exit $fail
