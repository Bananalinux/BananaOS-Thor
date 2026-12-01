#!/bin/sh
# usr/libexec/banana/tune against a made-up /sys and /proc with the AYN Thor's profile: the sysctls, MGLRU, huge pages,
# the idle-state quirk, the card's scheduler and read-ahead, zram sized by the RAM (the Base's 8 GB and the Max's 16 GB)
# with its second algorithm and limit, the recompression pass, the quirk lifted for a sleep, the daemons' OOM protection; and a profile with none of
# the keys (the RG DS's) touching nothing.
#   sh system/tests/tune-test.sh
cd "$(dirname "$0")/../.." || exit 1
TU=$PWD/system/rootfs/usr/libexec/banana/tune
T=$(mktemp -d)
trap '[ -f "$T/run/zram-recompress.pid" ] && kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
SH=sh; command -v busybox >/dev/null && SH="busybox ash"   # (rcS's shell where there is one)

# the made-up handheld: <ram kB>
mk() {
    rm -rf "$T/sys" "$T/proc" "$T/run"
    S=$T/sys P=$T/proc
    mkdir -p "$P/sys/vm" "$S/kernel/mm/lru_gen" "$S/kernel/mm/transparent_hugepage" "$S/module/zswap/parameters" \
        "$S/devices/system/cpu/cpu0/cpuidle/state1" "$S/block/mmcblk0/queue" "$S/block/mmcblk0p1" "$S/block/sda/queue" \
        "$S/block/zram0" "$T/run" "$S/module/rsinput/parameters"
    echo 0 > "$S/module/rsinput/parameters/trigger_left_deadzone"; echo 0 > "$S/module/rsinput/parameters/trigger_right_deadzone"
    printf 'MemTotal:       %s kB\nMemFree:        100 kB\n' "$1" > "$P/meminfo"
    for f in watermark_scale_factor vfs_cache_pressure dirty_background_bytes dirty_bytes overcommit_memory swappiness page-cluster; do
        echo 0 > "$P/sys/vm/$f"
    done
    echo 0 > "$S/kernel/mm/lru_gen/min_ttl_ms"
    echo 'always defer defer+madvise [madvise] never' > "$S/kernel/mm/transparent_hugepage/defrag"
    echo Y > "$S/module/zswap/parameters/enabled"
    echo 0 > "$S/devices/system/cpu/cpu0/cpuidle/state1/disable"
    for d in mmcblk0 sda; do echo '[none] mq-deadline kyber bfq' > "$S/block/$d/queue/scheduler"; echo 128 > "$S/block/$d/queue/read_ahead_kb"; done
    echo 'lzo-rle [lz4] zstd' > "$S/block/zram0/comp_algorithm"
    for f in recomp_algorithm disksize mem_limit idle recompress reset backing_dev writeback writeback_limit writeback_limit_enable; do : > "$S/block/zram0/$f"; done
    rm -rf "$T/data" "$T/pc"; mkdir -p "$T/data" "$T/pc"
    printf 'Filename Type Size Used Priority\n' > "$P/swaps"
    # processes: udevd (pid 10), bananad (20), the menu (30)
    for p in 10:udevd 20:bananad 30:banana-ui; do mkdir -p "$P/${p%%:*}"; echo "${p#*:}" > "$P/${p%%:*}/comm"; echo 0 > "$P/${p%%:*}/oom_score_adj"; done
}
run() { env BANANA_SYS="$T/sys" BANANA_PROC="$T/proc" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_PC="$T/pc" BANANA_LOOP=/dev/loop3 BANANA_BIN="$T/bin" BANANA_HW_CONF="$HW" $SH "$TU" "$@"; }
# stand-ins for the commands that would touch the host's swap and loop devices: what they were asked, written down;
# "timeout" exits with $T/timeout.rc (124: swapoff didn't finish), "losetup -j" names the loop devices in $T/loops
mkdir -p "$T/bin"
printf '#!/bin/sh\necho "timeout $*" >> "%s/cmds"\nexit $(cat "%s/timeout.rc" 2>/dev/null || echo 0)\n' "$T" "$T" > "$T/bin/timeout"
printf '#!/bin/sh\necho "losetup $*" >> "%s/cmds"\n[ "$1" = -j ] && for d in $(cat "%s/loops" 2>/dev/null); do echo "$d: []: ($2)"; done\nexit 0\n' "$T" "$T" > "$T/bin/losetup"
chmod +x "$T/bin/timeout" "$T/bin/losetup"
v() { cat "$1"; }
# the Thor's profile, as shipped (the keys tune reads)
HW=$T/thor.conf
grep -E '^HW_(ZRAM|SYSCTL|MGLRU_TTL_MS|THP_DEFRAG|CPUIDLE_OFF|IO|OOM_PROTECT|PAD_TRIGGER_DEADZONE)' system/rootfs/etc/banana/hw/thor.conf > "$HW"

echo "tune boot: the Thor's profile"
mk 7680000
run boot
check "$(v "$P/sys/vm/watermark_scale_factor") $(v "$P/sys/vm/dirty_background_bytes") $(v "$P/sys/vm/dirty_bytes") $(v "$P/sys/vm/overcommit_memory")" \
    "100 33554432 134217728 1" "HW_SYSCTL into /proc/sys"
check "$(v "$S/kernel/mm/lru_gen/min_ttl_ms")" 1000 "MGLRU's min_ttl_ms"
check "$(v "$S/kernel/mm/transparent_hugepage/defrag")" defer "THP defrag"
check "$(v "$S/devices/system/cpu/cpu0/cpuidle/state1/disable")" 1 "cpu0's state1 off"
check "$(v "$S/module/zswap/parameters/enabled")" N "zswap off in front of zram"
check "$(v "$S/module/rsinput/parameters/trigger_left_deadzone") $(v "$S/module/rsinput/parameters/trigger_right_deadzone")" "64 64" "the triggers' dead zone (R2 let go kept firing at 1..16)"
check "$(v "$S/block/mmcblk0/queue/scheduler") $(v "$S/block/mmcblk0/queue/read_ahead_kb")" "mq-deadline 1024" "the card's scheduler and read-ahead"
check "$(v "$S/block/sda/queue/scheduler") $(v "$S/block/sda/queue/read_ahead_kb")" "[none] mq-deadline kyber bfq 128" "the UFS (no rule) left alone"

echo "tune io: a card put in later, a scheduler the kernel hasn't"
mkdir -p "$S/block/mmcblk1/queue"; echo '[none] kyber' > "$S/block/mmcblk1/queue/scheduler"; echo 128 > "$S/block/mmcblk1/queue/read_ahead_kb"
run io mmcblk1
check "$(v "$S/block/mmcblk1/queue/scheduler") $(v "$S/block/mmcblk1/queue/read_ahead_kb")" "[none] kyber 1024" "no mq-deadline: the scheduler kept, the read-ahead set"
run io mmcblk0p1; check $? 0 "a partition (no queue): nothing, no error"

echo "tune zram: sized by the RAM"
run zram
check "$(v "$S/block/zram0/disksize")" 3750M "Base (7.5 GB seen): half"
check "$(v "$S/block/zram0/mem_limit")" 1875M "... a quarter as its limit"
check "$(v "$S/block/zram0/comp_algorithm")" lz4 "LZ4 first"
check "$(v "$S/block/zram0/recomp_algorithm")" "algo=zstd priority=1" "zstd as the second"
check "$(v "$P/sys/vm/swappiness") $(v "$P/sys/vm/page-cluster")" "100 0" "swappiness and page-cluster"
check "$(v "$S/block/zram0/idle")" all "pages marked idle for the first pass"
[ -f "$T/run/zram-recompress.pid" ] && kill -0 "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; check $? 0 "the recompression loop runs"
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
mk 15400000; run zram
check "$(v "$S/block/zram0/disksize")" 7519M "Max (15 GB seen): half"
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
mk 7680000; echo '/dev/zram0 partition 4 0 100' >> "$P/swaps"; run zram
check "$(v "$S/block/zram0/disksize")" "" "already swapping on zram0: left as it is"
mk 7680000; echo 'HW_ZRAM=2048' >> "$HW"; run zram
check "$(v "$S/block/zram0/disksize")" 2048M "a size in MB (the old profile's form)"
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
grep -v '^HW_ZRAM=2048' "$HW" > "$HW.n" && mv "$HW.n" "$HW"
mk 7680000; echo 'HW_ZRAM=lots' >> "$HW"; run zram
check "$(v "$S/block/zram0/disksize")" "" "a size that is no size: nothing"
grep -v '^HW_ZRAM=lots' "$HW" > "$HW.n" && mv "$HW.n" "$HW"

echo "tune recompress: one pass"
mk 7680000; : > "$S/block/zram0/idle"
run recompress; check "$(v "$S/block/zram0/recompress")" "" "no zram swap yet: nothing"
echo '/dev/zram0 partition 4 0 100' >> "$P/swaps"; run recompress
check "$(v "$S/block/zram0/recompress")" "type=idle priority=1" "the idle pages recompressed, no threshold (the kernel would drop what stays over it)"
check "$(v "$S/block/zram0/idle")" all "every page marked idle again"
check "$(v "$S/block/zram0/writeback")" "" "no backing device: nothing written to the card"

echo "tune zram: the card as zram's overflow (asked for by the owner)"
mk 7680000; run zram; kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
check "$(v "$S/block/zram0/backing_dev")" "" "not asked for: no backing device"
mk 7680000; echo 'zram_writeback = on' > "$T/data/settings.conf"; run zram; kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
check "$(v "$S/block/zram0/backing_dev")" "" "asked for, but its file isn't made: none (nothing is made at boot)"
mk 7680000; echo 'zram_writeback = on' > "$T/data/settings.conf"; head -c 1048576 /dev/zero > "$T/pc/zram-backing.img"; run zram
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
check "$(v "$S/block/zram0/backing_dev") $(v "$S/block/zram0/disksize")" "/dev/loop3 3750M" "asked for and made: the file's loop device given to zram"
echo '/dev/zram0 partition 4 0 100' >> "$P/swaps"; run recompress
check "$(v "$S/block/zram0/writeback") $(v "$S/block/zram0/writeback_limit") $(v "$S/block/zram0/writeback_limit_enable")" "huge_idle 16384 1" "a pass: the idle pages that didn't compress written out, 64 MB at most"

echo "tune zram-off: the backing file let go of at power-off (PM-09), and what a power-off left, at the next boot"
: > "$T/cmds"; echo 0 > "$T/timeout.rc"; (sleep 30) & rp=$!; echo $rp > "$T/run/zram-recompress.pid"
run zram-off; rc=$?
check "$rc $(tr '\n' '|' < "$T/cmds") $(v "$S/block/zram0/reset")" "0 timeout 30 swapoff /dev/zram0|losetup -d /dev/loop3| 1" "zram0 swapped off (30 s at most), reset, its loop device detached"
kill -0 $rp 2>/dev/null; check $? 1 "... the recompression loop stopped first (it writes back)"
# swapoff that can't finish in time: nothing reset or detached, said, and rcK's remount fallback as before
: > "$T/cmds"; : > "$S/block/zram0/reset"; echo 124 > "$T/timeout.rc"
run zram-off 2>/dev/null; rc=$?
check "$rc $(tr '\n' '|' < "$T/cmds")$(v "$S/block/zram0/reset")" "1 timeout 30 swapoff /dev/zram0|" "swapoff timed out: zram0 left as it is"
echo 0 > "$T/timeout.rc"
mk 7680000; : > "$T/cmds"; run zram-off; check "$? $(cat "$T/cmds")" "0 " "no backing device (writeback off, the RG DS): nothing"
: > "$T/cmds"; echo none > "$S/block/zram0/backing_dev"; run zram-off; check "$(cat "$T/cmds")" "" "... nor with backing_dev 'none'"
grep -q 'tune zram-off' system/rootfs/etc/init.d/rcK && grep -q 'pc-games umount' system/rootfs/etc/init.d/rcK; check $? 0 "rcK lets go of both before /data is unmounted"
[ "$(grep -n '/tune zram-off' system/rootfs/etc/init.d/rcK | cut -d: -f1)" -lt "$(grep -n '^umount /data' system/rootfs/etc/init.d/rcK | cut -d: -f1)" ]; check $? 0 "... before the umount"
# the next boot: a half-made file (a "backing make" cut off) removed, a loop device still over the file detached, the
# file used; a file cut short not used
mk 7680000; echo 'zram_writeback = on' > "$T/data/settings.conf"; head -c 1048576 /dev/zero > "$T/pc/zram-backing.img"
: > "$T/pc/zram-backing.img.new"; echo /dev/loop5 > "$T/loops"; : > "$T/cmds"; run zram
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
check "$([ -e "$T/pc/zram-backing.img.new" ] && echo left) $(tr '\n' '|' < "$T/cmds") $(v "$S/block/zram0/backing_dev")" " losetup -j $T/pc/zram-backing.img|losetup -d /dev/loop5| /dev/loop3" "stale: the half-made file gone, the old loop device detached, the file used"
rm -f "$T/loops"
mk 7680000; echo 'zram_writeback = on' > "$T/data/settings.conf"; head -c 1000 /dev/zero > "$T/pc/zram-backing.img"; run zram 2>/dev/null
kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
check "$(v "$S/block/zram0/backing_dev") $(v "$S/block/zram0/disksize")" " 3750M" "a backing file cut short: not used, zram all the same"
mk 7680000; : > "$T/pc/zram-backing.img.new"; run zram; kill "$(cat "$T/run/zram-recompress.pid")" 2>/dev/null; rm -f "$T/run/zram-recompress.pid"
[ -e "$T/pc/zram-backing.img.new" ]; check $? 1 "the half-made file removed with writeback off too"

echo "tune sleep: the idle-state quirk lifted for a sleep"
run boot; run sleep pre
check "$(v "$S/devices/system/cpu/cpu0/cpuidle/state1/disable")" 0 "pre: cpu0's state1 allowed"
run sleep post
check "$(v "$S/devices/system/cpu/cpu0/cpuidle/state1/disable")" 1 "post: off again"
run sleep 2>/dev/null; check $? 2 "neither pre nor post is refused"
HOOK=$PWD/system/rootfs/etc/banana/sleep.d/80-cpuidle
[ -x "$HOOK" ]; check $? 0 "sleep.d/80-cpuidle can be run"
grep -q 'tune sleep "\$1"' "$HOOK"; check $? 0 "... and hands pre and post to tune"

echo "tune protect"
run protect
check "$(v "$P/10/oom_score_adj") $(v "$P/20/oom_score_adj") $(v "$P/30/oom_score_adj")" "-900 -900 0" "udevd and bananad protected, the menu not"

echo "a profile without the keys (the RG DS's): nothing touched"
HW=$PWD/system/rootfs/etc/banana/hw/rgds.conf
mk 2000000
before=$(cd "$T" && find sys proc -type f | sort | while read -r f; do printf '%s=%s\n' "$f" "$(cat "$f")"; done)
run boot; run zram; run protect; run recompress; run sleep pre; run sleep post
after=$(cd "$T" && find sys proc -type f | sort | while read -r f; do printf '%s=%s\n' "$f" "$(cat "$f")"; done)
check "$([ "$before" = "$after" ] && echo same)" same "boot, zram, protect, recompress and sleep change nothing"
[ ! -f "$T/run/zram-recompress.pid" ]; check $? 0 "no recompression loop"
run nonsense 2>/dev/null; check $? 2 "an unknown step is refused"

echo "tune: $passed passed, $failed failed"
[ "$failed" = 0 ]
