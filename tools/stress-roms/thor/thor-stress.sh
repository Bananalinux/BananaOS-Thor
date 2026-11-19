#!/bin/bash
# thor-stress.sh <system> <rom> <seconds> <name> [mango exe names...]
# PC side of one Thor stress run: pushes the ROM + collector + thor-run.sh to /storage/stress, runs thor-run.sh under
# the shared device lock (/run/thor-panels.lock, held only for this run), pulls the data to $OUT/<name>/ and writes the
# stress-test-roms summary. Results default: ~/Projects/thor-rocknix/stress-2026-11-19/runs.
set -u
T=${THOR:-root@192.168.50.160}
H=$HOME/.claude/skills/stress-test-roms/scripts; D=$(cd "$(dirname "$0")" && pwd)
SYS=$1; ROM=$2; SEC=$3; NAME=$4; shift 4; MANGO="$*"
[ -f "$ROM" ] || { echo "no ROM $ROM" >&2; exit 2; }
OUT=${OUT:-$HOME/Projects/thor-rocknix/stress-2026-11-19/runs}/$NAME; mkdir -p "$OUT"
B=$(basename "$ROM")
[ -f "${ROM%.*}.phases.tsv" ] && cp "${ROM%.*}.phases.tsv" "$OUT/phases.tsv"
{ echo "device=thor system=$SYS emu=${EMU:-default} rom=$B seconds=$SEC name=$NAME mango=$MANGO date=$(date -Is)"
  echo "rom_md5=$(md5sum < "$ROM" | cut -d' ' -f1)"
  r=$(dirname "$(readlink -f "$ROM")"); git -C "$r" rev-parse --show-toplevel >/dev/null 2>&1 &&
    echo "git $(git -C "$r" rev-parse --show-toplevel) $(git -C "$r" rev-parse --short HEAD) $(git -C "$r" branch --show-current) dirty=$(git -C "$r" status --porcelain | wc -l)"
} > "$OUT/meta.txt"
ssh "$T" 'mkdir -p /storage/stress/roms' || exit 1
ssh "$T" 'cat > /storage/stress/collect.sh' < "$H/collect.sh"
ssh "$T" 'cat > /storage/stress/thor-run.sh' < "$D/thor-run.sh"
ssh "$T" "cat > '/storage/stress/roms/$B'" < "$ROM"
ssh "$T" "cat /etc/os-release; grep -E '^(global|$SYS)\.' /storage/.config/system/configs/system.cfg; grep -E '^(video_driver|video_threaded|audio_driver|audio_latency|video_vsync|video_max_swapchain|video_frame_delay|run_ahead|rewind_enable)' /storage/.config/retroarch/retroarch.cfg" > "$OUT/device-config.txt" 2>&1
R=/storage/stress/out-$NAME
ssh "$T" "rm -rf $R; flock /run/thor-panels.lock env EMU='${EMU:-}' KEEP='${KEEP:-}' LAUNCH='${LAUNCH:-}' WAITS='${WAITS:-}' OVR='${OVR:-}' PEEK='${PEEK:-}' FPSOSD='${FPSOSD:-}' sh /storage/stress/thor-run.sh $SYS '/storage/stress/roms/$B' $SEC $R '$MANGO' 9>&-" | tee "$OUT/run.txt"
ssh "$T" "tar -C $R -cf - . && rm -rf $R" | tar -C "$OUT" -xf -
[ -f "$OUT/samples.txt" ] && python3 -I "$H/summarize.py" "$OUT" > "$OUT/summary.md" 2>"$OUT/summary.err"
[ -d "$OUT/mango" ] && python3 -I "$D/mango-sum.py" "$OUT" | tee "$OUT/mango-sum.txt"
echo "data: $OUT"
