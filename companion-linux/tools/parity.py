#!/usr/bin/env python3
"""Pixel parity: the shim's renders against upstream's Robolectric reference renders.

  parity.py REF_DIR SHIM_DIR OUT_DIR [--threshold 8] [--max-percent 0.5]

REF_DIR and SHIM_DIR hold one sub-directory per *_SHOTS variable (what tools/run-ref-shots.sh and the shim's appTest write).
A pixel differs when any channel (RGBA) differs by more than --threshold (of 255); a shot passes when at most --max-percent
of its pixels differ (the guide: <= 0.5 %, none by more than 8/255). Writes OUT_DIR/report.md (pass/fail per shot) and,
for every failure or size mismatch, OUT_DIR/sheets/<dir>__<name>.png: reference | shim | difference (red, amplified).
Exit status 0 when every shot present on both sides passes.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image


def load(p):
    return np.asarray(Image.open(p).convert("RGBA"), dtype=np.int16)


def sheet(ref, shim, diffmask, out):
    h = max(ref.shape[0], shim.shape[0])
    w = ref.shape[1] + shim.shape[1] + ref.shape[1] + 40
    canvas = Image.new("RGBA", (w, h), (40, 40, 40, 255))
    canvas.paste(Image.fromarray(ref.astype(np.uint8), "RGBA"), (0, 0))
    canvas.paste(Image.fromarray(shim.astype(np.uint8), "RGBA"), (ref.shape[1] + 20, 0))
    if diffmask is not None:
        d = np.zeros((ref.shape[0], ref.shape[1], 4), dtype=np.uint8)
        d[..., 3] = 255
        d[..., 0] = np.clip(diffmask * 4, 0, 255).astype(np.uint8)
        base = (ref[..., :3].mean(axis=2) * 0.25).astype(np.uint8)
        d[..., 1] = base
        d[..., 2] = base
        canvas.paste(Image.fromarray(d, "RGBA"), (ref.shape[1] + shim.shape[1] + 40, 0))
    canvas.convert("RGB").save(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ref")
    ap.add_argument("shim")
    ap.add_argument("out")
    ap.add_argument("--threshold", type=int, default=8)
    ap.add_argument("--max-percent", type=float, default=0.5)
    a = ap.parse_args()
    os.makedirs(os.path.join(a.out, "sheets"), exist_ok=True)
    rows, ok_all = [], True
    only_ref, only_shim = [], []
    for d in sorted(set(os.listdir(a.ref)) | set(os.listdir(a.shim))):
        rd, sd = os.path.join(a.ref, d), os.path.join(a.shim, d)
        rn = {f for f in os.listdir(rd) if f.endswith(".png")} if os.path.isdir(rd) else set()
        sn = {f for f in os.listdir(sd) if f.endswith(".png")} if os.path.isdir(sd) else set()
        only_ref += [f"{d}/{f}" for f in sorted(rn - sn)]
        only_shim += [f"{d}/{f}" for f in sorted(sn - rn)]
        for f in sorted(rn & sn):
            ref, shim = load(os.path.join(rd, f)), load(os.path.join(sd, f))
            name = f"{d}/{f}"
            if ref.shape != shim.shape:
                rows.append((name, "FAIL", f"size {ref.shape[1]}x{ref.shape[0]} vs {shim.shape[1]}x{shim.shape[0]}", "", ""))
                sheet(ref, shim, None, os.path.join(a.out, "sheets", f"{d}__{f}"))
                ok_all = False
                continue
            delta = np.abs(ref - shim).max(axis=2)
            differing = int((delta > a.threshold).sum())
            pct = 100.0 * differing / delta.size
            ok = pct <= a.max_percent
            ok_all &= ok
            rows.append((name, "pass" if ok else "FAIL", f"{pct:.3f} %", str(int(delta.max())), str(differing)))
            if not ok:
                sheet(ref, shim, delta, os.path.join(a.out, "sheets", f"{d}__{f}"))
    passed = sum(1 for r in rows if r[1] == "pass")
    with open(os.path.join(a.out, "report.md"), "w") as o:
        o.write(f"# Pixel parity: {passed} of {len(rows)} shots pass (a pixel differs when a channel is off by > {a.threshold}/255; "
                f"a shot passes at <= {a.max_percent} % differing pixels)\n\n")
        o.write("| shot | result | differing pixels | max channel delta | count |\n|---|---|---|---|---|\n")
        for r in rows:
            o.write("| " + " | ".join(r) + " |\n")
        if only_ref:
            o.write(f"\n## Only in the reference ({len(only_ref)}): the shim did not render these\n\n" + "\n".join(f"- {x}" for x in only_ref) + "\n")
        if only_shim:
            o.write(f"\n## Only on the shim ({len(only_shim)})\n\n" + "\n".join(f"- {x}" for x in only_shim) + "\n")
    print(f"{passed}/{len(rows)} pass; {len(only_ref)} only in reference; report: {os.path.join(a.out, 'report.md')}")
    sys.exit(0 if ok_all and rows else 1)


if __name__ == "__main__":
    main()
