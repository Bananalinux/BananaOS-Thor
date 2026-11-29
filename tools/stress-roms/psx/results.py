#!/usr/bin/env python3
"""Print psxstress's self-report (the results block at 0x801FFC00 = physical 0x001FFC00).
Input: a 2 MiB PS1 RAM dump (`lrrun ... -w ram.bin`), a file holding just the block, or lrhost's output on stdin
(`lrhost <core> psxstress.exe --frames N --every 0 --peek 0x001FFC00 256 | results.py`). GPL-3.0."""
import struct, sys

SCENES = ["racer", "sprites", "field", "audio"]
if len(sys.argv) > 1:
    d = open(sys.argv[1], "rb").read()
else:
    txt = sys.stdin.read().split("peek 001ffc00", 1)[1].split("\n", 1)[1]
    d = bytes.fromhex("".join(txt.split("peek")[0].split("Lightrec")[0].split()))
o = 0x1FFC00 if len(d) >= 0x200000 else 0
if d[o:o + 8] != b"PSXSTRS1":
    sys.exit("no PSXSTRS1 block")
ver, level, pf, ns, loop, phase, frame, total, fin, fdr = struct.unpack_from("<10I", d, o + 8)
print(f"psxstress v{ver} L{level} phase_frames={pf} loop={loop} phase={SCENES[phase]} frame={frame} total={total} "
      f"last frame: {fin} faces through the GTE, {fdr} drawn")
print("phase    frames  checksum  cpu_avg% cpu_max% load_frame% lag  prims_avg prims_max")
for i, name in enumerate(SCENES + ["(cur)"]):
    fr, ck, ls, lm, lag, ps, pm, sp = struct.unpack_from("<8I", d, o + 0x40 + 32 * i)
    if not fr:
        continue
    if i == len(SCENES):
        name = SCENES[phase] + "*"
    print(f"{name:8s} {fr:6d}  {ck:08x}  {ls / max(1, fr - 1) / 10:7.1f} {lm / 10:8.1f} {sp / 10:11.0f} {lag:4d}  {ps // fr:9d} {pm:9d}")
