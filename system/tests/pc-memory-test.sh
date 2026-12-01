#!/bin/sh
# usr/libexec/banana/pc-memory against a made-up /sys and /proc with the AYN Thor's profile: the video memory DXVK is
# told of, scaled to the RAM (the Base's 8 GB, a 12 GB, the Max's 16 GB) and by the game's profile; "on" and "off"
# around a game (the sysctls set and put back, the second zram made and taken away, a service stopped only when nobody
# uses it and started again, KSM's daemon for a game that merges), the guard's warning and its record of the game's
# peak and of an OOM kill; KSM merging kept across exec (where this kernel has it); the backing file; and the RG DS's
# profile touching nothing.
#   sh system/tests/pc-memory-test.sh
cd "$(dirname "$0")/../.." || exit 1
PM=$PWD/system/rootfs/usr/libexec/banana/pc-memory
T=$(mktemp -d)
trap 'for p in "$T"/run/pc-memory/guard.pid; do [ -f "$p" ] && kill "$(cat "$p")" 2>/dev/null; done; rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
SH=${TEST_SH:-sh}; [ -z "$TEST_SH" ] && command -v busybox >/dev/null && SH="busybox ash"

# the made-up handheld: <ram kB>
mk() {
    rm -rf "$T/sys" "$T/proc" "$T/run" "$T/data" "$T/lib"
    S=$T/sys P=$T/proc
    mkdir -p "$P/sys/vm" "$P/pressure" "$P/net" "$P/self" "$S/class/zram-control" "$S/block/zram0" "$S/block/zram1" \
        "$S/kernel/mm/ksm" "$S/fs/cgroup/banana-game" "$T/run" "$T/data" "$T/lib"
    printf 'MemTotal:       %s kB\nMemFree:        100000 kB\nMemAvailable:   %s kB\nSwapTotal:      3840000 kB\nSwapFree:       3840000 kB\n' "$1" "$(($1 / 2))" > "$P/meminfo"
    for f in swappiness compact_memory; do echo 0 > "$P/sys/vm/$f"; done; echo 100 > "$P/sys/vm/swappiness"
    printf 'some avg10=0.00 avg60=0.00 avg300=0.00 total=0\nfull avg10=0.00 avg60=0.00 avg300=0.00 total=0\n' > "$P/pressure/memory"
    printf 'pswpin 0\npswpout 0\nallocstall_normal 0\noom_kill 0\n' > "$P/vmstat"
    printf '  sl  local_address rem_address   st\n' > "$P/net/tcp"
    echo 1 > "$S/class/zram-control/hot_add"; : > "$S/class/zram-control/hot_remove"
    echo 'lzo-rle [lz4] zstd' > "$S/block/zram1/comp_algorithm"
    for f in disksize mem_limit reset; do : > "$S/block/zram1/$f"; done
    echo 0 > "$S/kernel/mm/ksm/run"; echo 100 > "$S/kernel/mm/ksm/pages_to_scan"; echo 20 > "$S/kernel/mm/ksm/sleep_millisecs"
    # the game's control group, with one process of 3 GB resident and 500 MB swapped
    echo "0::/banana-game" > "$P/self/cgroup"; echo 50 > "$S/fs/cgroup/banana-game/cgroup.procs"
    mkdir -p "$P/50"; printf 'Name:\tgame.exe\nVmRSS:\t3000000 kB\nVmSwap:\t500000 kB\n' > "$P/50/status"
    # the services: stand-ins that write down what they were asked
    for s in share ssh; do printf '#!/bin/sh\necho "%s $1" >> "%s/services"\n' "$s" "$T" > "$T/lib/$s"; chmod +x "$T/lib/$s"; done
    : > "$T/services"
}
run() { env BANANA_SYS="$T/sys" BANANA_PROC="$T/proc" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_PC="$T/pc" \
    BANANA_LIBEXEC="$T/lib" BANANA_HW_CONF="$HW" BANANA_PC_MEM_TICK=1 BANANA_BIN="$T/bin" BANANA_PC_ZRAM_RETRY=1 $SH "$PM" "$@"; }
# a stand-in for "timeout" (around swapoff: the host's swap is never touched): what it was asked, written down, and
# $T/timeout.rc as its exit status (124: swapoff didn't finish in time)
mkdir -p "$T/bin"
printf '#!/bin/sh\necho "timeout $*" >> "%s/cmds"\nexit $(cat "%s/timeout.rc" 2>/dev/null || echo 0)\n' "$T" "$T" > "$T/bin/timeout"; chmod +x "$T/bin/timeout"
# wait (5 s at most) until no game's zram is left to take away
noleft() { i=0; while ls "$T"/run/pc-memory/zram-left.* >/dev/null 2>&1 && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done; }
v() { cat "$1" 2>/dev/null; }
HW=$T/thor.conf
grep -E '^HW_(ZRAM|PC_)' system/rootfs/etc/banana/hw/thor.conf > "$HW"

echo "pc-memory vram and env: scaled to the RAM"
mk 7680000
check "$(run vram auto) $(run vram tight) $(run vram off)" "2048 1280 0" "Base (7.5 GB seen): 2048 MB, tight 1280, off none"
mk 11800000; check "$(run vram auto)" 3328 "12 GB (11.5 seen): 3328 MB"
mk 15400000; check "$(run vram auto)" 4352 "Max (15 GB seen): 4352 MB"
mk 2000000; check "$(run vram auto)" 1024 "never under 1 GB"
mk 7680000
e=$(run env auto)
check "$(echo "$e" | sed -n "s/^export DXVK_CONFIG='\(.*\)'$/\1/p")" "dxgi.maxDeviceMemory=2048;dxgi.maxSharedMemory=1792;d3d9.maxAvailableMemory=2048" "DXVK_CONFIG: device, shared and D3D9 memory"
echo "$e" | grep -q 'heap_memory_percent\|BOX64_DYNAREC_PURGE\|trackPipeline'; check $? 1 "auto: no hard caps, no purge"
e=$(run env tight)
echo "$e" | grep -q "trackPipelineLifetime=True'" && echo "$e" | grep -q 'heap_memory_percent:-0.5' && echo "$e" | grep -q 'BOX64_DYNAREC_PURGE:-1'
check $? 0 "tight: pipelines freed, Turnip's heap halved, Box64's old blocks purged"
check "$(DXVK_CONFIG='dxgi.maxDeviceMemory=4096' run env auto | sed -n "s/^export DXVK_CONFIG='.*;\(dxgi.maxDeviceMemory=4096\)'$/\1/p")" "dxgi.maxDeviceMemory=4096" "a DXVK_CONFIG already set goes last (it wins)"
check "$(DXVK_CONFIG="dxvk.x='a b'" run env auto | (eval "$(cat)"; echo "$DXVK_CONFIG"))" "dxgi.maxDeviceMemory=2048;dxgi.maxSharedMemory=1792;d3d9.maxAvailableMemory=2048;dxvk.x='a b'" "a DXVK_CONFIG with quotes in it evals as it was"
check "$(run env off)" "" "off: nothing"
echo 'HW_PC_VRAM=off' >> "$HW"; check "$(run env auto)" "" "HW_PC_VRAM=off: nothing"
grep -v '^HW_PC_VRAM=off' "$HW" > "$HW.n" && mv "$HW.n" "$HW"
check "$( (eval "$(run env auto)"; echo "$BANANA_PC_VRAM_MB") )" 2048 "the lines eval in a shell"

echo "pc-memory on and off: the Thor's profile"
mk 7680000
# ksmbd.mountd and dropbear running, nobody connected
mkdir -p "$P/40" "$P/41"; echo ksmbd.mountd > "$P/40/comm"; echo dropbear > "$P/41/comm"; echo 41 > "$T/run/dropbear.pid"
run on "My Game" ksm
check "$(v "$P/sys/vm/swappiness")" 150 "swappiness for the game"
check "$(v "$P/sys/vm/compact_memory")" 1 "memory compacted"
check "$(v "$S/block/zram1/disksize") $(v "$S/block/zram1/mem_limit") $(v "$S/block/zram1/comp_algorithm")" "1875M 900M lz4" "a second zram: a quarter of the RAM, an eighth of it at most, LZ4"
sleep 0.3
check "$(sort "$T/services" | tr '\n' ' ')" "share down ssh down " "share and SSH stopped (nobody on them)"
check "$(v "$S/kernel/mm/ksm/run") $(v "$S/kernel/mm/ksm/pages_to_scan") $(v "$S/kernel/mm/ksm/sleep_millisecs")" "1 1000 200" "KSM's daemon on for a merging game"
[ -f "$T/run/pc-memory/guard.pid" ] && kill -0 "$(cat "$T/run/pc-memory/guard.pid")" 2>/dev/null; check $? 0 "the guard runs"
# the game runs short: a quarter of the time every task stalled on memory
printf 'some avg10=40.12 avg60=10.00 avg300=1.00 total=9\nfull avg10=25.05 avg60=5.00 avg300=1.00 total=9\n' > "$P/pressure/memory"
sed -i 's/^MemAvailable:.*/MemAvailable:   300000 kB/; s/^SwapFree:.*/SwapFree:       1792000 kB/' "$P/meminfo"
sleep 2.5
check "$(v "$T/run/pc-memory.state")" "pressure My Game 292 25.0" "the warning, for the menu"
grep -q 'My Game: short of memory: 292 MB available, swap 2000 MB used, PSI full avg10 25%' "$T/data/logs/pc-memory.log"; check $? 0 "... and in the log"
# then the OOM killer takes it
printf 'pswpin 25600\npswpout 0\nallocstall_normal 3\noom_kill 1\n' > "$P/vmstat"
# (its memory freed by the kill: room again to take the game's zram away)
sed -i 's/^MemAvailable:.*/MemAvailable:   5000000 kB/' "$P/meminfo"
run off 137
check "$(v "$P/sys/vm/swappiness")" 100 "swappiness back"
check "$(v "$S/block/zram1/reset") $(v "$S/class/zram-control/hot_remove")" "1 1" "the game's zram taken away"
check "$(v "$S/kernel/mm/ksm/run") $(v "$S/kernel/mm/ksm/pages_to_scan") $(v "$S/kernel/mm/ksm/sleep_millisecs")" "0 100 20" "KSM as it was (stopped, nothing unmerged)"
check "$(sort "$T/services" | tr '\n' ' ')" "share down share up ssh down ssh up " "share and SSH back"
[ ! -e "$T/run/pc-memory/on" ] && [ ! -e "$T/run/pc-memory/guard.pid" ]; check $? 0 "nothing left on"
check "$(cut -f1,3,4,5,6,7,8 "$T/data/pc-memory.tsv")" "My Game	7500	7208	2000	3417	25	oom" "the record: RAM, peak used, swap, the game's processes, PSI, oom"
grep -q 'My Game: ended after .* (oom): .*biggest: game.exe.*100 MB read back from swap, 3 direct reclaims, OOM kills 1, exit 137' "$T/data/logs/pc-memory.log"; check $? 0 "the log's summary"
check "$(v "$T/run/pc-memory.state")" "oom My Game 7208" "an OOM kill, for the menu"
run report | grep -q '^My Game .* oom$'; check $? 0 "report"

echo "pc-memory: a service in use is left alone, a game that fits"
mk 7680000
mkdir -p "$P/40" "$P/41"; echo ksmbd.mountd > "$P/40/comm"; echo dropbear > "$P/41/comm"; echo 41 > "$T/run/dropbear.pid"
# a computer on the share (port 445), and USB debugging's own SSH up
printf '  sl  local_address rem_address   st\n   0: 0100007F:01BD 0200007F:C000 01 0\n' > "$P/net/tcp"
echo $$ > "$T/run/usb-debug.dropbear.pid"
echo 1 > "$S/kernel/mm/ksm/run"
run on "Small Game"; sleep 0.3
check "$(cat "$T/services")" "" "share in use and USB debugging up: nothing stopped"
check "$(v "$S/kernel/mm/ksm/run") $(v "$S/kernel/mm/ksm/pages_to_scan")" "1 100" "no merging asked: KSM untouched"
run off 0
check "$(v "$S/kernel/mm/ksm/run")" 1 "a KSM already running is left running"
check "$(grep '^Small Game' "$T/data/pc-memory.tsv" | cut -f6,8)" "3417	fits" "a game that fits"
# ROCKNIX: the game's processes in a scope under games.slice (HW_GAME_CGROUP), the guard outside it
echo "0::/system.slice/bananasway.service" > "$P/self/cgroup"; mkdir -p "$S/fs/cgroup/games.slice/pc-game-9.scope"
echo 50 > "$S/fs/cgroup/games.slice/pc-game-9.scope/cgroup.procs"; echo 'HW_GAME_CGROUP=/sys/fs/cgroup/games.slice' >> "$HW"
run on "Scoped Game"; sleep 1.5; run off 0
check "$(grep '^Scoped Game' "$T/data/pc-memory.tsv" | cut -f6)" 3417 "ROCKNIX: the game's scope under games.slice counted"
grep -v '^HW_GAME_CGROUP' "$HW" > "$HW.n" && mv "$HW.n" "$HW"
[ ! -e "$T/run/pc-memory.state" ]; check $? 0 "no warning left for the menu"

echo "pc-memory: every way a game can end"
mk 7680000
mkdir -p "$P/40" "$P/41"; echo ksmbd.mountd > "$P/40/comm"; echo dropbear > "$P/41/comm"; echo 41 > "$T/run/dropbear.pid"
# a record per game, whatever its name: "Game [v2]" twice is one line
run on "Game [v2]"; sleep 0.3; run off 0; run on "Game [v2]"; sleep 0.3; run off 0
check "$(grep -c '^Game \[v2\]' "$T/data/pc-memory.tsv")" 1 "a name with brackets: one record, the last"
# SSH switched off in Settings while the game ran: not started again after it
: > "$T/services"; run on "Settings Game"; sleep 0.3; echo 'ssh = off' > "$T/data/settings.conf"; run off 0
check "$(sort "$T/services" | tr '\n' ' ')" "share down share up ssh down " "a service switched off meanwhile stays off"
rm -f "$T/data/settings.conf"
# a game ended by the power-off (rcK's powering-off): nothing started again after rcK's "share down" and "ssh down"
: > "$T/services"; run on "Shutdown Game"; sleep 0.3; : > "$T/run/powering-off"; run off 143; rm -f "$T/run/powering-off"
check "$(sort "$T/services" | tr '\n' ' ')" "share down ssh down " "powering off: the services stopped for the game stay stopped"
# swappiness set by someone else while the game ran (tune zram at the end of the boot): left as they set it
run on "Boot Game"; echo 60 > "$P/sys/vm/swappiness"; run off 0
check "$(v "$P/sys/vm/swappiness")" 60 "a sysctl changed during the game is left as it was changed"
echo 100 > "$P/sys/vm/swappiness"
# a game that ends at once, while share's down is still under way: its up comes after it
printf '#!/bin/sh\n[ "$1" = down ] && sleep 4\necho "share $1" >> "%s/services"\n' "$T" > "$T/lib/share"
: > "$T/services"; run on "Quick Game"; run off 0
i=0; while [ "$(grep -c share "$T/services")" -lt 2 ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
check "$(grep share "$T/services" | tr '\n' ' ')" "share down share up " "a quick game: share's up after its down"
printf '#!/bin/sh\necho "share $1" >> "%s/services"\n' "$T" > "$T/lib/share"
# run-pc killed outright (no "off"): the guard puts everything back
: > "$T/services"
( run on "Killed Game" ksm; exec sleep 30 ) & owner=$!
sleep 0.5; check "$(v "$P/sys/vm/swappiness") $(v "$S/kernel/mm/ksm/run")" "150 1" "on, with run-pc running"
kill -9 "$owner"; wait "$owner" 2>/dev/null
i=0; while [ -e "$T/run/pc-memory/on" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done; sleep 0.3
check "$(v "$P/sys/vm/swappiness") $(v "$S/kernel/mm/ksm/run") $(v "$S/class/zram-control/hot_remove")" "100 0 1" "run-pc killed: swappiness, KSM and the game's zram put back by the guard"
check "$(sort "$T/services" | tr '\n' ' ')" "share down share up ssh down ssh up " "... and the services started again"
[ ! -e "$T/run/pc-memory/on" ] && [ ! -e "$T/run/pc-memory/guard.pid" ]; check $? 0 "... and nothing left on"
grep -q 'Killed Game: its launcher went' "$T/data/logs/pc-memory.log"; check $? 0 "... and said in the log"

# a systemd profile (PM-15): "share down" and "ssh down" there switch the service off in its own lasting settings: never
mk 7680000
mkdir -p "$P/40" "$P/41"; echo ksmbd.mountd > "$P/40/comm"; echo dropbear > "$P/41/comm"; echo 41 > "$T/run/dropbear.pid"
echo 'HW_SERVICES=systemd' >> "$HW"; run on "Rocknix Game"; sleep 0.3; run off 0
check "$(cat "$T/services")" "" "a systemd profile: no service stopped, whatever HW_PC_STOP says"
grep -v '^HW_SERVICES' "$HW" > "$HW.n" && mv "$HW.n" "$HW"

echo "pc-memory: the game's zram when it can't be taken away at once (PM-11)"
mk 7680000
# swapoff doesn't finish in 60 s: the device left as it is (still swap), written down, tried again later
run on "Z Game"; : > "$T/cmds"; echo 124 > "$T/timeout.rc"; run off 0
check "$(head -n 1 "$T/cmds")|$(v "$S/block/zram1/reset")|$(v "$S/class/zram-control/hot_remove")|$(ls "$T/run/pc-memory" | grep zram-left)" "timeout 60 swapoff /dev/zram1|||zram-left.1" "swapoff bounded (60 s); when it can't finish, zram1 left as swap and written down"
grep -q "zram1: not taken away yet: swapoff didn't finish in 60 s" "$T/data/logs/pc-memory.log"; check $? 0 "... and said in the log"
echo 0 > "$T/timeout.rc"; noleft
check "$(v "$S/block/zram1/reset") $(v "$S/class/zram-control/hot_remove")" "1 1" "... and taken away at a later try, with no game on"
# the next game while one is left: no second zram on top of it; that game's "off" takes it away
: > "$S/block/zram1/reset"; : > "$S/class/zram-control/hot_remove"; : > "$S/block/zram1/disksize"
run on "Z Game"; echo 124 > "$T/timeout.rc"; run off 0; run on "Next Game"
[ ! -e "$T/run/pc-memory/zram" ] && [ -z "$(v "$S/block/zram1/disksize" | grep -v 1875M)" ]; check $? 0 "a game started with one left: no new zram added"
echo 0 > "$T/timeout.rc"; run off 0; noleft
check "$(v "$S/block/zram1/reset") $(v "$S/class/zram-control/hot_remove") $(ls "$T/run/pc-memory" | grep -c zram-left)" "1 1 0" "... and its off took the left one away"
# not enough room in the RAM for its pages and a tenth to spare: swapoff isn't even tried (it would wake the OOM killer)
: > "$S/block/zram1/reset"; : > "$S/class/zram-control/hot_remove"
echo '1073741824 400000000 420000000 0 420000000 0 0 0 0' > "$S/block/zram1/mm_stat"
run on "Z Game"; sed -i 's/^MemAvailable:.*/MemAvailable:   1500000 kB/' "$P/meminfo"; : > "$T/cmds"; run off 0
check "$(cat "$T/cmds")|$(v "$S/block/zram1/reset")|$(ls "$T/run/pc-memory" | grep zram-left)" "||zram-left.1" "short of RAM for its 1 GB: no swapoff, left for later"
grep -q "zram1: not taken away yet: 1024 MB in it, 1464 MB available" "$T/data/logs/pc-memory.log"; check $? 0 "... and said in the log"
sed -i 's/^MemAvailable:.*/MemAvailable:   3000000 kB/' "$P/meminfo"; noleft
check "$(v "$S/block/zram1/reset") $(grep -c swapoff "$T/cmds")" "1 1" "... taken away once there is room"

echo "pc-memory: Quit game, the real pc-memory under run-pc (PM-12)"
mk 7680000
RP=$PWD/system/rootfs/usr/libexec/banana/run-pc
mkdir -p "$T/rq"
printf '#!/bin/sh\nBANANA_SYS="%s/sys" BANANA_PROC="%s/proc" BANANA_RUN="%s/run" BANANA_DATA="%s/data" BANANA_LIBEXEC="%s/lib" BANANA_HW_CONF="%s" BANANA_PC_MEM_TICK=1 BANANA_BIN="%s/bin" exec %s "%s" "$@"\n' \
    "$T" "$T" "$T" "$T" "$T" "$HW" "$T" "$SH" "$PM" > "$T/rq/pc-memory"
printf '#!/bin/sh\nexit 0\n' > "$T/rq/pc-games"; printf '#!/bin/sh\nsleep 5\n' > "$T/rq/run-wayland"; chmod +x "$T/rq/"*
printf 'exe = Q/q.exe\n' > "$T/Quit Game.pc"
BANANA_LIBEXEC="$T/rq" BANANA_HW_CONF="$HW" setsid sh "$RP" "$T/Quit Game.pc" & sleep 1.5
kill -TERM -"$(cut -d' ' -f5 /proc/$!/stat)"; wait $! 2>/dev/null
i=0; while ! grep -q 'Quit Game: ended' "$T/data/logs/pc-memory.log" 2>/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
grep -q 'Quit Game: ended .*, exit 143$' "$T/data/logs/pc-memory.log"; check $? 0 "the guard (a session of its own) outlives the group's TERM: its record has the exit status"
[ ! -e "$T/run/pc-memory/on" ] && [ ! -e "$T/run/pc-memory/guard.pid" ]; check $? 0 "... and nothing left on"

echo "pc-memory exec-ksm, loop-dio, backing"
check "$(run exec-ksm sh -c 'echo ran $0' x 2>/dev/null)" "ran x" "the command runs"
if [ -r /proc/self/ksm_stat ] && grep -q merge_any /proc/self/ksm_stat && [ "$(id -u)" = 0 ]; then
    check "$(run exec-ksm sh -c 'grep ksm_merge_any /proc/self/ksm_stat' 2>/dev/null)" "ksm_merge_any: yes" "merging kept across exec (this kernel: $(uname -r))"
else echo "  (skipped: this kernel has no ksm_stat merge_any, or not root)"; fi
run loop-dio /tmp/notaloop; check $? 1 "loop-dio: only a loop device"
run backing make 1 >/dev/null 2>&1
check "$(wc -c < "$T/pc/zram-backing.img" 2>/dev/null | tr -d ' ')" 1048576 "the backing file made"
run backing make 1 | grep -q 'there already'; check $? 0 "... once"
run backing make lots >/dev/null 2>&1; check $? 2 "a size that is no size refused"

echo "pc-memory: ROCKNIX's profile on the Thor (hw.conf, then hw-thor.conf, as rocknix-device writes it)"
HW=$T/rocknix.conf
{ cat rocknix/packages/ui/banana-frontend/sources/hw.conf; echo; cat rocknix/packages/ui/banana-frontend/sources/hw-thor.conf; } > "$HW"
mk 7680000
# ROCKNIX's own memory manager: zram0 as big as the RAM, already swap; ksmd running; the game in a scope of games.slice
echo 1 > "$S/kernel/mm/ksm/run"; echo "0::/system.slice/bananasway.service" > "$P/self/cgroup"
mkdir -p "$S/fs/cgroup/games.slice/pc-game-7.scope" "$P/40" "$P/41"; echo 50 > "$S/fs/cgroup/games.slice/pc-game-7.scope/cgroup.procs"
echo ksmbd.mountd > "$P/40/comm"; echo dropbear > "$P/41/comm"; echo 41 > "$T/run/dropbear.pid"
check "$(run vram auto)" 2048 "video memory: 30% of the RAM, as on BananaOS's own image"
run on "Rocknix Game" ksm; sleep 1.5
check "$(v "$P/sys/vm/swappiness") $(v "$P/sys/vm/compact_memory")" "150 1" "on: swappiness 150, memory compacted"
check "$(v "$S/block/zram1/disksize")" "" "no second zram (ROCKNIX's zram0 is the RAM's size)"
check "$(v "$S/kernel/mm/ksm/run") $(v "$S/kernel/mm/ksm/pages_to_scan")" "1 100" "ROCKNIX's ksmd left as it is"
check "$(cat "$T/services")" "" "no service stopped (systemd: PM-15)"
st=$(run status)
echo "$st" | grep -q '^mode: on for Rocknix Game (guard: running' && echo "$st" | grep -q 'sysctl: vm/swappiness = 150 (the game.s 150, before 100)' &&
    echo "$st" | grep -q "games.slice): 3417 MB resident and swapped, the biggest game.exe"; check $? 0 "status during the game: the mode, the sysctl held, the game's memory"
run off 0
check "$(v "$P/sys/vm/swappiness")" 100 "off: swappiness back"
check "$(grep '^Rocknix Game' "$T/data/pc-memory.tsv" | cut -f6,8)" "3417	fits" "the guard's record of the game in games.slice"
check "$(run status | head -n 1)" "mode: off" "status after the game"
# a crash of run-pc itself (killed outright): the guard puts it back
( run on "Crashed Game"; exec sleep 30 ) & owner=$!
sleep 0.5; kill -9 "$owner"; wait "$owner" 2>/dev/null
i=0; while [ -e "$T/run/pc-memory/on" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done; sleep 0.3
check "$(v "$P/sys/vm/swappiness") $([ -e "$T/run/pc-memory/on" ] && echo on || echo off)" "100 off" "run-pc killed: put back by the guard"
HW=$T/thor.conf

echo "a profile without the keys (the RG DS's): nothing touched"
HW=$PWD/system/rootfs/etc/banana/hw/rgds.conf
mk 2000000
before=$(cd "$T" && find sys proc -type f | sort | while read -r f; do printf '%s=%s\n' "$f" "$(cat "$f")"; done)
run on "A Game" ksm; sleep 0.3; run off 0
after=$(cd "$T" && find sys proc -type f | sort | while read -r f; do printf '%s=%s\n' "$f" "$(cat "$f")"; done)
check "$([ "$before" = "$after" ] && echo same)" same "on and off change nothing in /sys and /proc"
check "$(cat "$T/services")" "" "no service stopped"
run nonsense 2>/dev/null; check $? 2 "an unknown step is refused"

echo "run-pc: the memory mode around a game"
RP=$PWD/system/rootfs/usr/libexec/banana/run-pc
mkdir -p "$T/rp"; : > "$T/rp.log"
for x in pc-memory pc-games run-wayland; do printf '#!/bin/sh\necho "%s $*" >> "%s/rp.log"\n' "$x" "$T" > "$T/rp/$x"; chmod +x "$T/rp/$x"; done
printf '#!/bin/sh\necho "run-wayland $*" >> "%s/rp.log"\nexit 3\n' "$T" > "$T/rp/run-wayland"
printf 'exe = Big/big.exe\nmem = tight\n' > "$T/Big Game.pc"; echo 'HW_NAME=x' > "$T/rp.conf"
BANANA_LIBEXEC="$T/rp" BANANA_HW_CONF="$T/rp.conf" sh "$RP" "$T/Big Game.pc"; rc=$?
check "$rc $(tr '\n' '|' < "$T/rp.log")" "3 pc-memory on Big Game ksm|run-wayland --keep-bottom -- $T/rp/pc-games run $T/Big Game.pc|pc-memory off 3|pc-games umount|" "on (merging for tight), the game, off with its exit status"
# Quit game from the menu: SIGTERM to the game's process group, the mode put back
printf '#!/bin/sh\necho "run-wayland $*" >> "%s/rp.log"\nsleep 5\n' "$T" > "$T/rp/run-wayland"; : > "$T/rp.log"
BANANA_LIBEXEC="$T/rp" BANANA_HW_CONF="$T/rp.conf" setsid sh "$RP" "$T/Big Game.pc" & sleep 0.5
kill -TERM -"$(cut -d' ' -f5 /proc/$!/stat)"; wait $! 2>/dev/null
check "$(grep -c '^pc-memory off 143$' "$T/rp.log") $(grep -c '^pc-games umount$' "$T/rp.log")" "1 1" "Quit game (SIGTERM to the group): off and the image let go of all the same"
printf 'exe = banana:setup\n' > "$T/Setup.pc"; : > "$T/rp.log"
BANANA_LIBEXEC="$T/rp" BANANA_HW_CONF="$T/rp.conf" sh "$RP" "$T/Setup.pc"
grep -q 'pc-memory' "$T/rp.log"; check $? 1 "not around the setup"

echo "pc-memory: $passed passed, $failed failed"
[ "$failed" = 0 ]
