#!/usr/bin/env python3
"""A SAMPLE stock-vs-ours report made from the test fixtures, to show what the report looks like.

NOT MEASUREMENTS. RAM figures go through the real parsers from fixture dumps (gen_fixtures.py's, with a few
percent of run-to-run jitter); frame times go through the real framestats path from generated frames; timing
figures are made-up numbers drawn around plausible values. Every page and file this writes says so.

  python3 tests/make_sample.py OUTDIR      -> OUTDIR/{stock,ours}/ results, OUTDIR/bench-sample.{md,html}
"""
import os
import random
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BENCH = os.path.dirname(HERE)
sys.path.insert(0, BENCH)
sys.path.insert(0, HERE)

import gen_fixtures as G  # noqa: E402
from vclock import VirtualClock  # noqa: E402
from benchlib import htmlreport, measure, report  # noqa: E402
from benchlib.adb import FakeAdb  # noqa: E402
from benchlib.config import Profile, load_targets  # noqa: E402


def fx(name):
    with open(os.path.join(HERE, "fixtures", name)) as f:
        return f.read()


def jitter_kb(text, rng, pct=0.03):
    """Scale every 'N,NNNK' size in a dumpsys meminfo text by one random factor near 1."""
    f = 1 + rng.uniform(-pct, pct)
    return re.sub(r"(\d{1,3}(?:,\d{3})+|\d+)K", lambda m: "{:,}K".format(int(int(m.group(1).replace(",", "")) * f)),
                  text)


def gfx(pkg, window_cls, durations, period):
    cols = G.A17_COLS
    lines = ["Applications Graphics Acceleration Info:", "Uptime: 1 Realtime: 1", "",
             "Window: %s/%s" % (pkg, window_cls), "", "---PROFILEDATA---", ",".join(cols) + ","]
    lines += G.frames(cols, durations, period, 900000000000)
    lines += ["---PROFILEDATA---", ""]
    return "\n".join(lines) + "\n"


SIDES = {
    # side: (launcher pkg, top cls, bottom cls, menu pkg, meminfo fixture, proc fixture, frame-time scale)
    "stock": ("com.android.launcher3", "com.android.launcher3.uioverlays.QuickstepLauncher",
              "com.android.launcher3.SecondaryDisplayLauncher", "stock.thor.menu", "dumpsys_meminfo_a13.txt",
              "proc_meminfo_stock.txt", 1.0),
    "ours": ("org.hypnos.launcher", "org.hypnos.launcher.HomeActivity", "org.hypnos.launcher.BottomActivity",
             "org.hypnos.thormenu", "dumpsys_meminfo_a17.txt", "proc_meminfo_ours.txt", 0.85),
}

TIMINGS = {  # metric: (stock median, ours median, spread) in ms; MADE UP for the sample
    "timing.launch_cold.am_total_ms": (1150, 930, 60), "timing.launch_warm.am_total_ms": (210, 160, 20),
    "timing.launch_cold.first_surface_frame_ms": (1900, 1750, 120), "timing.tap_to_game.frame_ms": (1350, 1080, 80),
    "timing.home.frame_ms": (140, 95, 15), "timing.home.settled_ms": (420, 330, 30),
    "timing.resume.frame_ms": (190, 150, 20), "timing.switch_intent.am_total_ms": (230, 180, 20),
    "timing.switch_menu.frame_ms": (260, 210, 25), "timing.menu_open.frame_ms": (110, 85, 12),
}


def side(outdir, name, rng):
    lpkg, top, bottom, menu, memfx, procfx, scale = SIDES[name]
    d = os.path.join(outdir, name)
    shutil.rmtree(d, ignore_errors=True)  # results append: start clean
    a = FakeAdb()
    a.add(r"resolve-activity .*category\.HOME$", "x\n%s/%s\n" % (lpkg, top))
    a.add(r"resolve-activity .*SECONDARY_HOME$", "x\n%s/%s\n" % (lpkg, bottom))
    a.add(r"^getprop$", fx("getprop.txt") if name == "stock" else
          "[ro.build.fingerprint]: [SAMPLE/lineage_hypnos_thor/odin2thor:17/SAMPLE:userdebug/test-keys]\n")
    a.add(r"dumpsys display", "mScreenState=ON\nmScreenState=ON\n")
    a.add(r"cat /proc/meminfo", fx(procfx))
    mem = fx(memfx).replace("cocoon.placeholder", lpkg)
    a.add(r"^dumpsys meminfo$", lambda c: jitter_kb(mem, rng))
    p = Profile(text="[device]\nlabel = %s\nedition = %s\n[packages]\nmenu = %s\n" % (
        name, "lite" if name == "ours" else "", menu))
    s = measure.Session(a, p, d, log=lambda x: None)
    s.meta()
    s.p.set("game", "package", "org.ppsspp.ppsspp")
    s.p.set("game", "start", "-n org.ppsspp.ppsspp/.PpssppActivity")
    s.p.set("actions", "home", "sh:true")
    s.p.set("actions", "home_settle_s", 0)
    play = mem.replace("Total PSS by process:\n", "Total PSS by process:\n    452,000K: org.ppsspp.ppsspp (pid 4321 / "
                       "activities)\n")
    a.add(r"^pidof", "4321\n")
    a.add(r"^date", "1765000000000000000\n")
    for run in (1, 2, 3):
        a.add(r"^dumpsys meminfo$", lambda c: jitter_kb(mem, rng))
        s.ram_snapshot("idle", run)
        a.add(r"^dumpsys meminfo$", lambda c: jitter_kb(play, rng))
        s.ram_play(run, 0)
    # frame pacing: generated frames through the real framestats path, per panel
    for run in range(1, 6):
        for scen, screens in (("launcher_scroll", (("top", top, 8333333, 6.0), ("bottom", bottom, 16666667, 9.0))),
                              ("menu_open", (("bottom", menu + ".MenuActivity", 16666667, 10.0),))):
            text = ""
            for screen, cls, period, mean in screens:
                durs = [max(2.0, rng.lognormvariate(0, 0.35) * mean * scale) for _ in range(120)]
                text += gfx(lpkg if scen != "menu_open" else menu, cls, durs, period)
            a.add(r"dumpsys gfxinfo \S+ framestats", text)
            a.add(r"^getevent", "")
            a.add(r"BENCH_MARK", "")
            pkgs = [lpkg] if scen != "menu_open" else [menu]
            sc = [(scr, cls, per) for scr, cls, per, _ in screens]
            s.p.set("protocol", "after_action_s", 0)
            s.p.set("protocol", "first_frame_timeout_s", 0.01)
            s._offset = 0
            s.frames_scenario(scen, pkgs, "sh:true", run, sc)
    for m, (st, ou, sp) in TIMINGS.items():
        base = st if name == "stock" else ou
        for run in range(1, 11):
            s.record(m, round(rng.gauss(base, sp / 2.0), 1), "ms", run, sample="made-up value for the sample report")
    s.close()
    return d


def main(outdir):
    rng = random.Random(20261206)
    os.makedirs(outdir, exist_ok=True)
    real_time, measure.time = measure.time, VirtualClock()  # no device to wait for: settle times cost nothing
    try:
        sd, od = side(outdir, "stock", rng), side(outdir, "ours", rng)
    finally:
        measure.time = real_time
    targets = load_targets(os.path.join(BENCH, "configs", "targets.ini"))
    md, verdict = report.build([sd], [od], targets)
    md = "> SAMPLE DATA FROM FIXTURES, NOT MEASUREMENTS.\n\n" + md
    with open(os.path.join(outdir, "bench-sample.md"), "w") as f:
        f.write(md)
    with open(os.path.join(outdir, "bench-sample.html"), "w") as f:
        f.write(htmlreport.build_html([sd], [od], md, sample=True))
    print("sample written to %s (verdict on sample data: %s)" % (outdir, verdict["verdict"]))


if __name__ == "__main__":
    if len(sys.argv) > 2 or (len(sys.argv) == 2 and sys.argv[1].startswith("-")):
        # "--help" would otherwise become the output folder
        sys.stdout.write(__doc__)
        sys.exit(0 if sys.argv[1:] in (["-h"], ["--help"]) else 2)
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(BENCH, "results", "sample"))
