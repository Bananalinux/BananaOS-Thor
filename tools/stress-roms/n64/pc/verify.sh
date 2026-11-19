#!/bin/bash
# n64stress PC check (correctness only, never speed): builds an x86_64 mupen64plus-next with the angrylion software
# RDP from a copy of the given source tree, builds lrrun-n64, runs the ROM twice with the dynarec and once with the
# cached interpreter, prints the per-phase report and whether the checksums agree.
#   pc/verify.sh [mupen64plus-next source dir] [frames]     (needs nasm in PATH for the x86_64 dynarec)
# Work files go to $WORK (default: a mktemp dir). Never builds inside the source tree.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${1:-/data2/BananaLinux-thor/output/thor/build/libretro-mupen64plus-next-12edd2c74a517ff86dfa8cfc71ad75e4c10486d5}"
FRAMES="${2:-14450}"
WORK="${WORK:-$(mktemp -d)}"
ROM="$HERE/out/n64stress.z64"
[ -f "$ROM" ] || python3 "$HERE/build.py"
if [ ! -f "$WORK/m64n/mupen64plus_next_libretro.so" ]; then
	rm -rf "$WORK/m64n"; cp -r "$SRC" "$WORK/m64n"
	find "$WORK/m64n" -name '*.o' -delete; rm -f "$WORK/m64n/"*.so
	make -C "$WORK/m64n" platform=unix HAVE_THR_AL=1 LLE=1 -j"$(nproc)" > "$WORK/core-build.log" 2>&1
fi
cc -O2 -I "$WORK/m64n/libretro-common/include" -o "$WORK/lrrun-n64" "$HERE/pc/lrrun-n64.c" -ldl
mkdir -p "$WORK/sys"; cd "$WORK/sys"
for tag in dyn1 dyn2 interp; do
	core=dynamic_recompiler; [ "$tag" = interp ] && core=cached_interpreter
	mkdir -p "$WORK/$tag"
	LRRUN_OPTS="mupen64plus-rdp-plugin=angrylion;mupen64plus-rsp-plugin=cxd4;mupen64plus-cpucore=$core" \
		"$WORK/lrrun-n64" "$WORK/m64n/mupen64plus_next_libretro.so" "$ROM" -n "$FRAMES" -H 600 \
		-w "$WORK/$tag/ram.bin" -s "$WORK/$tag/save.srm" > "$WORK/$tag/out.txt" 2>/dev/null
	echo "== $tag"; python3 "$HERE/report.py" "$WORK/$tag/ram.bin" --tsv "$HERE/out/n64stress.phases.tsv"
done
for tag in dyn2 interp; do
	if cmp -s <(python3 "$HERE/report.py" "$WORK/dyn1/ram.bin" | awk 'NR>3 && NF==10 {print $1, $2, $3}') \
	          <(python3 "$HERE/report.py" "$WORK/$tag/ram.bin" | awk 'NR>3 && NF==10 {print $1, $2, $3}'); then
		echo "checksums dyn1 == $tag: OK"; else echo "checksums dyn1 != $tag: MISMATCH"; fi
done
echo "work dir: $WORK"
