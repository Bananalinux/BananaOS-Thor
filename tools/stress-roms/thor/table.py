#!/usr/bin/env python3
"""table.py <runs dir> [name...]: one markdown row per Thor stress run - starts?, presented fps + pacing (MangoHud),
emulator CPU (whole process and its busiest thread, % of one core), core clocks, GPU clock/load, hottest zone, power."""
import glob, os, re, sys

HZ = 100.0

def kv(line):
    return dict(x.split("=", 1) for x in line.split()[1:] if "=" in x)

def run_row(d):
    name = os.path.basename(d)
    meta = open(os.path.join(d, "meta.txt")).read() if os.path.exists(os.path.join(d, "meta.txt")) else ""
    emu = re.search(r"emu=(\S+)", meta); sysm = re.search(r"system=(\S+)", meta); rom = re.search(r"rom=(\S+)", meta)
    chk = open(os.path.join(d, "check.txt")).read() if os.path.exists(os.path.join(d, "check.txt")) else ""
    st = re.search(r"start_s=([\d.]+).*comm=(\S+)", chk)
    started = "yes (%s s, %s)" % (round(float(st.group(1)), 1), st.group(2)) if st else "NO"
    how = "launch file" if "launch file" in chk else ("run-rocknix direct" if "direct:" in chk else "?")
    mango = open(os.path.join(d, "mango-sum.txt")).read().strip() if os.path.exists(os.path.join(d, "mango-sum.txt")) else ""
    m = re.search(r"= ([\d.]+) fps presented.*p50 ([\d.]+) p95 ([\d.]+) p99 ([\d.]+).*>25 ms ([\d.]+) %", mango)
    fps = "%s (p95 %s ms, >25 ms %s %%)" % (m.group(1), m.group(3), m.group(5)) if m else "-"
    cpu = thr = clk = gpu = temp = pw = "-"
    sp = os.path.join(d, "samples.txt")
    if os.path.exists(sp):
        S = []; T = {}
        for l in open(sp):
            if l.startswith("S "): S.append(kv(l))
            elif l.startswith("T "):
                k = kv(l); T.setdefault(k["tid"], []).append((float(k["t"]), int(k["ut"]) + int(k["st"]), k["name"]))
        if len(S) > 2:
            t0, t1 = float(S[0]["t"]), float(S[-1]["t"]); dur = t1 - t0
            per = []
            for tid, v in T.items():
                if len(v) > 1: per.append(((v[-1][1] - v[0][1]) / HZ / dur * 100, v[-1][2]))
            per.sort(reverse=True)
            cpu = "%.0f" % sum(p for p, _ in per)
            thr = "%s %.0f" % (per[0][1], per[0][0]) if per else "-"
            ncpu = len([k for k in S[0] if re.fullmatch(r"cpu\d+", k)])
            avg = lambda k: sum(float(s[k]) for s in S if s.get(k, "-") not in ("-", "")) / max(1, sum(1 for s in S if s.get(k, "-") not in ("-", "")))
            clk = "/".join("%.0f" % (avg("cpu%d" % i) / 1000) for i in (0, 3, 7) if i < ncpu)
            if "gpu" in S[0]:
                g = avg("gpu"); gpu = "%.0f MHz" % (g / 1e6 if g > 1e5 else g)
            temps = [float(v) for s in S for k, v in s.items() if k.startswith("temp") and v not in ("-", "")]
            temp = "%.0f" % (max(temps) / 1000) if temps else "-"
            try:
                p = [abs(float(s["bat_ua"]) * float(s["bat_uv"])) / 1e12 for s in S if s.get("bat_ua", "-") not in ("-", "") and s.get("bat_uv", "-") not in ("-", "")]
                pw = "%.1f" % (sum(p) / len(p)) if p else "-"
            except ValueError: pass
    return "| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
        name, sysm.group(1) if sysm else "?", emu.group(1) if emu else "?", started, how, fps, cpu, thr, clk, gpu, temp + (" / " + pw + " W" if pw != "-" else ""))

def main():
    base = sys.argv[1]; names = sys.argv[2:]
    dirs = [os.path.join(base, n) for n in names] if names else sorted(glob.glob(os.path.join(base, "*")))
    print("| run | system | emulator | starts? | launch | fps presented (pacing) | CPU % (process) | busiest thread % | clock MHz cpu0/3/7 | GPU | max temp C / power |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for d in dirs:
        if os.path.isdir(d): print(run_row(d))

if __name__ == "__main__":
    main()
