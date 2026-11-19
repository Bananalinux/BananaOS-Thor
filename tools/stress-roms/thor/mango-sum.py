#!/usr/bin/env python3
"""mango-sum.py <run dir>: frame pacing from the MangoHud CSV log(s) in <run dir>/mango (one line per presented frame:
fps, frametime ms, ..., elapsed ns). Skips the first 5 s (start-up). Prints presented fps, frametime avg/p50/p95/p99/max,
and the share of frames that took longer than 1.5x and 2.5x the content's frame (16.7 ms at 60 Hz: a repeat on the
panel = visible judder)."""
import csv, glob, os, sys

def main():
    run = sys.argv[1]
    files = sorted(glob.glob(os.path.join(run, "mango", "*.csv")))
    if not files:
        print("mango: no log"); return
    ft = []; el = []
    for f in files:
        with open(f, newline="") as fh:
            rows = list(csv.reader(fh))
        hdr = next(i for i, r in enumerate(rows) if r and r[0] == "fps")
        cols = rows[hdr]; i_ft = cols.index("frametime"); i_el = cols.index("elapsed")
        for r in rows[hdr + 1:]:
            try: ft.append(float(r[i_ft])); el.append(float(r[i_el]) / 1e9)
            except (ValueError, IndexError): pass
    t0 = el[0] + 5.0
    sel = [x for x, t in zip(ft, el) if t >= t0]
    if len(sel) < 10:
        print("mango: too few frames"); return
    s = sorted(sel); n = len(s); tot = sum(sel) / 1000.0
    pct = lambda p: s[min(n - 1, int(p * n))]
    print(f"mango: {n} frames in {tot:.1f} s = {n / tot:.2f} fps presented; frametime avg {sum(sel) / n:.2f} p50 {pct(.5):.2f} "
          f"p95 {pct(.95):.2f} p99 {pct(.99):.2f} max {s[-1]:.1f} ms; >25 ms {sum(x > 25 for x in sel) / n * 100:.1f} %, "
          f">41.7 ms {sum(x > 41.7 for x in sel) / n * 100:.2f} %")

if __name__ == "__main__":
    main()
