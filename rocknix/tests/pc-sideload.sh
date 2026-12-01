#!/bin/sh
# PC games on the ROCKNIX route as the sideload stages them: the scripts tools/rocknix-sideload.sh copies into the
# overlay's usr/libexec/banana (its own list and rocknix/extra-tools.list) hold everything run-pc starts for a game -
# pc-games, the memory mode (pc-memory), the performance levers (pc-perf) and the measurement (pc-bench); and that
# staged run-pc, under the profile rocknix-device writes for the AYN Thor (hw.conf, then hw-thor.conf), puts the
# memory mode in force for the game's length (swappiness, the guard's record of the game in games.slice) and back
# after it, with no second zram and ROCKNIX's KSM left as it is.
HERE=$(cd "$(dirname "$0")/.." && pwd)
R=$HERE/..
fail=0
f() { echo "FAIL pc-sideload: $*"; fail=1; }
T=$(mktemp -d)
trap 'for p in "$T"/run/pc-memory/guard.pid; do [ -f "$p" ] && kill "$(cat "$p")" 2>/dev/null; done; rm -rf "$T"' EXIT
# the stage's copy, as tools/rocknix-sideload.sh does it: its list (the "for f in wifi ..." loop) and extra-tools.list
list=$(sed -n '/^    for f in wifi /,/; do$/p' "$R/tools/rocknix-sideload.sh" | sed 's/for f in//; s/; do$//; s/\\$//' | tr -s ' \n' '  ')
[ -n "$list" ] || f "the sideload's list of scripts not found in tools/rocknix-sideload.sh"
L=$T/root/usr/libexec/banana; mkdir -p "$L"
for x in game-hook $list $(grep -v '^#' "$HERE/extra-tools.list"); do
    [ -f "$R/system/rootfs/usr/libexec/banana/$x" ] && cp "$R/system/rootfs/usr/libexec/banana/$x" "$L/"
done
for x in run-pc pc-games pc-memory pc-perf pc-bench; do
    [ -x "$L/$x" ] || f "the staged overlay has no $x (run-pc's PC game path)"
done
# rocknix-device's profile for the Thor
cat "$HERE/packages/ui/banana-frontend/sources/hw.conf" > "$T/hw.conf"; echo >> "$T/hw.conf"
cat "$HERE/packages/ui/banana-frontend/sources/hw-thor.conf" >> "$T/hw.conf"
# a made-up ROCKNIX Thor: 7.5 GB, zram0 as big as the RAM (rocknix-memory-manager's), ksmd running, the game's scope
S=$T/sys P=$T/proc
mkdir -p "$P/sys/vm" "$P/pressure" "$P/self" "$P/60" "$S/class/zram-control" "$S/block/zram0" "$S/block/zram1" \
    "$S/kernel/mm/ksm" "$S/fs/cgroup/games.slice/pc-game-1.scope" "$T/run" "$T/data"
printf 'MemTotal: 7680000 kB\nMemAvailable: 5000000 kB\nSwapTotal: 7680000 kB\nSwapFree: 7680000 kB\n' > "$P/meminfo"
echo 100 > "$P/sys/vm/swappiness"; echo 0 > "$P/sys/vm/compact_memory"
printf 'some avg10=0.00 avg60=0.00 avg300=0.00 total=0\nfull avg10=0.00 avg60=0.00 avg300=0.00 total=0\n' > "$P/pressure/memory"
printf 'pswpin 0\nallocstall_normal 0\noom_kill 0\n' > "$P/vmstat"
echo "0::/system.slice/bananasway.service" > "$P/self/cgroup"
echo 1 > "$S/class/zram-control/hot_add"; : > "$S/block/zram1/disksize"
echo 1 > "$S/kernel/mm/ksm/run"; echo 100 > "$S/kernel/mm/ksm/pages_to_scan"; echo 20 > "$S/kernel/mm/ksm/sleep_millisecs"
echo 60 > "$S/fs/cgroup/games.slice/pc-game-1.scope/cgroup.procs"
printf 'Name:\twine64-preloader\nVmRSS:\t2048000 kB\nVmSwap:\t0 kB\n' > "$P/60/status"
# the game: pc-games stood in for, writing down the memory mode it ran under
mv "$L/pc-games" "$L/pc-games.real"
cat > "$L/pc-games" <<PG
#!/bin/sh
case \$1 in
run) echo "game swappiness \$(cat "$P/sys/vm/swappiness") compact \$(cat "$P/sys/vm/compact_memory") on \$(cat "$T/run/pc-memory/on" 2>/dev/null)" >> "$T/log"; sleep 2 ;;
umount) echo umount >> "$T/log" ;;
mem) exec "$L/pc-games.real" "\$@" ;;
esac
PG
chmod +x "$L/pc-games"
printf 'exe = G/g.exe\nmem = tight\n' > "$T/G.pc"
env BANANA_LIBEXEC="$L" BANANA_HW_CONF="$T/hw.conf" BANANA_NO_SCOPE=1 BANANA_SYS="$S" BANANA_PROC="$P" BANANA_RUN="$T/run" \
    BANANA_DATA="$T/data" BANANA_PC_MEM_TICK=1 BANANA_BIN="$T/bin" sh "$L/run-pc" "$T/G.pc" > "$T/out" 2>&1
grep -q '^game swappiness 150 compact 1 on G$' "$T/log" || f "the game didn't run in the memory mode: $(cat "$T/log" "$T/out")"
grep -q '^umount$' "$T/log" || f "pc-games umount not run after the game"
i=0; while [ -e "$T/run/pc-memory/on" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(cat "$P/sys/vm/swappiness")" = 100 ] || f "swappiness not put back: $(cat "$P/sys/vm/swappiness")"
[ ! -e "$T/run/pc-memory/on" ] || f "the mode left on after the game"
[ -z "$(cat "$S/block/zram1/disksize")" ] || f "a second zram made on ROCKNIX (its zram0 is the RAM's size)"
[ "$(cat "$S/kernel/mm/ksm/run") $(cat "$S/kernel/mm/ksm/pages_to_scan")" = "1 100" ] || f "ROCKNIX's KSM changed"
awk -F'\t' '$1 == "G" { print $6 }' "$T/data/pc-memory.tsv" 2>/dev/null | grep -qx 2000 ||
    f "the guard's record of the game in games.slice: $(cat "$T/data/pc-memory.tsv" 2>/dev/null)"
grep -q 'DXVK_CONFIG=.dxgi.maxDeviceMemory=1280' <<EOF || f "tight: DXVK not told of 1280 MB"
$(env BANANA_HW_CONF="$T/hw.conf" BANANA_PROC="$P" sh "$L/pc-memory" env tight)
EOF
# pc-memory status, as the owner reads it on the device
o=$(env BANANA_HW_CONF="$T/hw.conf" BANANA_SYS="$S" BANANA_PROC="$P" BANANA_RUN="$T/run" sh "$L/pc-memory" status)
echo "$o" | grep -q '^mode: off$' && echo "$o" | grep -q 'memory (MB): total 7500' && echo "$o" | grep -q '^ksm: run 1' &&
    echo "$o" | grep -q "the game.s processes .*games.slice): 2000 MB" || f "status: $o"
[ $fail = 0 ] && echo "pc-sideload: all passed"
exit $fail
