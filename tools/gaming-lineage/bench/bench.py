#!/usr/bin/env python3
"""Release-criteria harness: the same protocol on the stock Thor firmware and on ours, then a comparison.

  bench doctor   --profile configs/ours.ini          what works on the attached device (tools, permissions)
  bench discover --profile configs/ours.ini          HOME package, input devices, displays: fills a profile
  bench ram      --profile P [--out DIR]             RAM idle and in play, K boots
  bench boot     --profile P                         boot milestones over K boots (boot-markers.sh)
  bench timing   --profile P [--only home,resume]    launches, Home, resume, switches, menu
  bench frames   --profile P [--only scroll,menu]    frame pacing: the launcher on both panels, the menu
  bench parity   --profile P [--non-interactive]     parity.tsv checks (and questions)
  bench all      --profile P                         ram, timing, frames, parity into one results directory
  bench report   --stock DIR [DIR...] --ours DIR [DIR...] [--targets configs/targets.ini] [-o report.md]
  bench check-parity [parity.tsv]                    validate the checklist file (no device)

Results go to results/<label>-<YYYYmmdd-HHMMSS>/ (metrics.jsonl, meta.json, raw/, parity-results.tsv).
docs/gaming-lineage/release-criteria.md is the manual.
"""

import argparse
import configparser
import os
import shlex
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from benchlib import actions as A  # noqa: E402
from benchlib import parse as P  # noqa: E402
from benchlib.adb import Adb, AdbError  # noqa: E402
from benchlib.config import Profile, TargetsError, load_targets  # noqa: E402
from benchlib import htmlreport, measure, parity, report  # noqa: E402


def _warn_unknown(prof):
    for name in prof.unknown():
        sys.stderr.write("bench: warning: %s in %s is not a setting (misspelt?); its default is used\n" %
                         (name, prof.path))


def _session(args, adb=None):
    prof = Profile(args.profile)
    _warn_unknown(prof)
    bad = prof.bad_values()
    if bad:   # before hours of measuring with a protocol the profile did not ask for
        for b in bad:
            sys.stderr.write("bench: %s: %s\n" % (prof.path, b))
        sys.exit(2)
    if getattr(args, "quick", False):
        # quick mode: 3 runs per side. Enough to see a large change, never enough for a verdict at p < 0.05
        # (an exact Mann-Whitney test of 3 against 3 cannot go below p = 0.1); the report says so.
        for k in ("ram_runs", "timing_runs", "frame_runs"):
            prof.set("protocol", k, 3)
        prof.set("protocol", "quick", "yes")
    serial = args.serial or prof.get("device", "serial") or None
    adb = adb or Adb(serial, log=(lambda s: sys.stderr.write(s + "\n")) if args.verbose else None)
    out = args.out or os.path.join(HERE, "results", "%s-%s" % (prof.label, time.strftime("%Y%m%d-%H%M%S")))
    s = measure.Session(adb, prof, out)
    s.log("results: " + out)
    s.meta()
    return s


def cmd_doctor(args):
    prof = Profile(args.profile)
    adb = Adb(args.serial or prof.get("device", "serial") or None)
    ok = True

    def check(name, good, detail=""):
        nonlocal ok
        ok = ok and good
        print("%-4s %-44s %s" % ("ok" if good else "FAIL", name, detail))

    devs = adb.devices()
    unknown = prof.unknown()
    check("profile settings all known", not unknown, " ".join(unknown) + (" (misspelt?)" if unknown else ""))
    bad = prof.bad_values()
    check("profile values readable", not bad, "; ".join(bad))
    check("adb sees a device", bool(devs), " ".join(devs))
    if not devs:
        return 1
    print("     build: " + adb.getprop("ro.build.fingerprint"))
    d = adb.shell("date +%s%N").strip()
    check("date prints nanoseconds (toybox %N)", d.isdigit() and len(d) >= 18, d)
    gp = adb.shell("getevent -p 2>&1 | head -50")
    check("getevent can open input devices", "add device" in gp and "Permission denied" not in gp,
          "" if "add device" in gp else gp.strip()[:120])
    # every recipe's input devices ([input] aliases) found on this device: else that scenario fails hours in
    devices = P.parse_getevent_p(adb.shell("getevent -p 2>&1"))
    aliases = {k: prof.get("input", k) for k in prof.cp.options("input")}
    for k in prof.cp.options("actions"):
        if k in ("home_settle_s", "scroll_display", "menu_display") or not prof.get("actions", k):
            continue
        try:
            steps = A.parse_action(prof.get("actions", k))
            if any(st.kind in ("key", "hold", "hat", "tap") for st in steps):
                A.compile_action(steps, aliases, devices)
                check("actions.%s input device found" % k, True)
        except ValueError as e:
            check("actions.%s input device found" % k, False, str(e))
    rc, out = adb.shell_rc("ls -l /dev/input/ | head -3")
    check("/dev/input listable", rc == 0, out.strip().splitlines()[0] if out.strip() else "")
    mi = adb.shell("dumpsys meminfo | grep -E '^Total PSS by|Used RAM' ")
    check("dumpsys meminfo summary", "Total PSS by" in mi)
    ui = prof.get("packages", "systemui")
    g = adb.shell("dumpsys gfxinfo %s framestats | grep -c PROFILEDATA" % ui).strip()
    check("gfxinfo framestats", g.isdigit() and int(g) >= 2, "PROFILEDATA markers: " + g)
    sf = adb.shell("dumpsys SurfaceFlinger --latency | head -1").strip()
    check("SurfaceFlinger --latency", sf.isdigit(), "vsync period %s ns" % sf)
    lst = adb.shell("dumpsys SurfaceFlinger --list | head -3")
    check("SurfaceFlinger --list", bool(lst.strip()))
    alarm = adb.shell("dumpsys alarm | grep -m1 nowRTC=")
    hdr = adb.shell("dumpsys gfxinfo %s | grep -m1 Uptime:" % ui)
    off = P.wall_minus_mono_ms(alarm, hdr)
    check("wall/monotonic clock offset", off is not None, "%s ms" % off)
    pf = adb.shell("command -v perfetto").strip()
    check("perfetto present", bool(pf), pf)
    tp = measure.find_trace_processor()
    fsrc = measure.pick_frame_source(prof, adb)
    print("     frame source: %s (SDK %s)" % (fsrc, adb.getprop("ro.build.version.sdk")))
    if fsrc == "perfetto":
        check("trace_processor_shell on this PC (frame timings)", bool(tp),
              tp or "needed for frame timings on Android 14+: put it on PATH or set TRACE_PROCESSOR")
    else:
        print("%-4s %-44s %s" % ("ok" if tp else "info", "trace_processor_shell on this PC", tp or
                                 "not found: perfetto traces are kept but not analysed (set TRACE_PROCESSOR)"))
    home = P.parse_resolve_activity_brief(adb.shell(
        "cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.HOME"))
    check("HOME activity resolves", bool(home), home or "")
    check("game.start set (am start arguments)", bool(prof.get("game", "start")), prof.get("game", "start")[:60])
    for sec, key in (("game", "package"), ("packages", "menu")):
        pkg = prof.get(sec, key)
        if pkg:
            # the filter is a substring match: "pm list packages com.foo" also lists com.foobar
            present = "package:" + pkg in adb.shell("pm list packages %s" % shlex.quote(pkg)).split()
            check("%s.%s installed" % (sec, key), present, pkg)
    return 0 if ok else 1


def cmd_discover(args):
    prof = Profile(args.profile) if args.profile else Profile()
    adb = Adb(args.serial or prof.get("device", "serial") or None)
    home = P.parse_resolve_activity_brief(adb.shell(
        "cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.HOME"))
    bottom = P.parse_resolve_activity_brief(adb.shell(
        "cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.SECONDARY_HOME"))
    print("[packages]")
    print("; HOME %s, SECONDARY_HOME %s" % (home or "none", bottom or "none"))
    print("launcher = %s" % (home or "auto"))
    print("launcher_bottom = %s" % (bottom or "auto"))
    pk = adb.shell("pm list packages").split()
    cands = sorted(p[8:] for p in pk if any(w in p.lower() for w in ("ayn", "odin", "thor", "menu", "cocoon",
                                                                      "launcher", "hypnos", "game")))
    print("; candidates (menu, launchers, AYN apps): " + " ".join(cands))
    print()
    print("[input]")
    devs = P.parse_getevent_p(adb.shell("getevent -p"))
    for d in devs:
        keys = sorted(d["caps"].get(1, set()))
        absx = sorted(d["caps"].get(3, set()))
        role = []
        if 102 in keys:
            role.append("KEY_HOME")
        if 194 in keys:
            role.append("KEY_F24 (AYN key)")
        if 304 in keys:
            role.append("gamepad")
        if 0x35 in absx:
            role.append("touchscreen")
        print("; %s  %r  %s" % (d["path"], d["name"], ", ".join(role)))
    print("; set pad/gpio/touch_top/touch_bottom to a regex of the right name above")
    print()
    print("[displays]")
    print("; " + " | ".join(l.strip() for l in adb.shell(
        "dumpsys display | grep -E 'mDisplayId=|refreshRate|renderFrameRate' | head -12").splitlines()))
    print("; SurfaceFlinger pacesetter vsync (ns): " + adb.shell("dumpsys SurfaceFlinger --latency | head -1").strip())
    return 0


def cmd_ram(args):
    s = _session(args)
    s.ram()
    s.close()
    return 0


def cmd_boot(args):
    s = _session(args)
    s.boot()
    s.close()
    return 0


TIMING_PARTS = ("launch_cold", "launch_warm", "tap_launch", "home", "resume", "switch_intent", "switch_menu",
                "menu_open")
FRAMES_PARTS = ("scroll", "scroll_bottom", "menu")


def _only(args, parts):
    """--only as a list, or None for all; a name that is not a part stops the command (it would measure nothing
    for that part and say nothing)."""
    if not args.only:
        return None
    names = [n for n in args.only.split(",") if n]
    bad = [n for n in names if n not in parts]
    if bad or not names:
        print("bench %s: --only takes %s, not %r" % (args.cmd, ",".join(parts), args.only), file=sys.stderr)
        sys.exit(2)
    return names


def cmd_timing(args):
    only = _only(args, TIMING_PARTS)
    s = _session(args)
    s.timing(only)
    s.close()
    return 0


def cmd_frames(args):
    only = _only(args, FRAMES_PARTS)
    s = _session(args)
    s.frames(only)
    s.close()
    return 0


def cmd_parity(args, session=None, rows=None):
    rows = rows if rows is not None else parity.load_parity(args.checklist)   # before the session: no device yet
    s = session or _session(args)
    variables = s.p.vars()
    variables["launcher"] = s.launcher()
    ask = None if args.non_interactive else parity.interactive_ask()
    res = parity.run_parity(rows, s.adb, variables, ask=ask, log=s.log,
                            only=args.only.split(",") if args.only else None)
    if args.only and not res:
        s.log("parity: --only %s matches no row of %s (the ids are its first column)" %
              (args.only, args.checklist))
        if session is None:
            s.close()
        return 2
    path = os.path.join(s.outdir, "parity-results.tsv")
    parity.write_results(res, path)
    s.log("parity results: " + path)
    if session is None:
        s.close()
    return 0


def cmd_all(args):
    rows = parity.load_parity(args.checklist)   # a broken checklist stops now, not after hours of measuring
    s = _session(args)
    s.ram()
    s.timing()
    s.frames()
    cmd_parity(args, s, rows)
    s.close()
    return 0


def cmd_report(args):
    both = sorted(set(map(os.path.realpath, args.stock)) & set(map(os.path.realpath, args.ours)))
    if both:
        print("bench report: %s is given as both --stock and --ours" % ", ".join(both), file=sys.stderr)
        return 2
    for d in args.stock + args.ours:
        if not os.path.isfile(os.path.join(d, "metrics.jsonl")):
            print("bench report: %s is not a results directory (no metrics.jsonl)" % d, file=sys.stderr)
            return 2
    try:
        targets = load_targets(args.targets)
    except TargetsError as e:
        print("bench report: %s" % e, file=sys.stderr)
        return 2
    md, verdict = report.build(args.stock, args.ours, targets)
    if args.html:
        with open(args.html, "w") as f:
            f.write(htmlreport.build_html(args.stock, args.ours, md, sample=args.sample))
        print("html report: %s" % args.html)
    if args.o:
        with open(args.o, "w") as f:
            f.write(md)
        print("report: %s  verdict: %s" % (args.o, verdict["verdict"]))
    elif not args.html:
        sys.stdout.write(md)
    else:
        print("verdict: %s" % verdict["verdict"])
    return {"PASS": 0, "INCOMPLETE": 2}.get(verdict["verdict"], 1)


def cmd_check_parity(args):
    rows = parity.load_parity(args.checklist)
    by = {}
    for r in rows:
        by[(r["scope"], r["mode"])] = by.get((r["scope"], r["mode"]), 0) + 1
    print("%d rows OK: " % len(rows) + ", ".join("%s/%s %d" % (k[0], k[1], v) for k, v in sorted(by.items())))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="bench", description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = ap.add_subparsers(dest="cmd")
    sub.required = True

    def dev(p, profile_required=True):
        p.add_argument("--profile", required=profile_required, help="configs/stock.ini or configs/ours.ini")
        p.add_argument("--serial", help="adb serial (default: the profile's, then ANDROID_SERIAL)")
        p.add_argument("--out", help="results directory (default results/<label>-<time>)")
        p.add_argument("-v", "--verbose", action="store_true", help="print every adb command")
        p.add_argument("--quick", action="store_true", help="3 runs per measurement instead of the profile's (5+): "
                       "a first look, not a release verdict")
        return p

    dev(sub.add_parser("doctor")).set_defaults(fn=cmd_doctor)
    dev(sub.add_parser("discover"), profile_required=False).set_defaults(fn=cmd_discover)
    dev(sub.add_parser("ram")).set_defaults(fn=cmd_ram)
    dev(sub.add_parser("boot")).set_defaults(fn=cmd_boot)
    p = dev(sub.add_parser("timing"))
    p.add_argument("--only", action="append", help=",".join(TIMING_PARTS))
    p.set_defaults(fn=cmd_timing)
    p = dev(sub.add_parser("frames"))
    p.add_argument("--only", action="append", help=",".join(FRAMES_PARTS))
    p.set_defaults(fn=cmd_frames)
    for name, fn in (("parity", cmd_parity), ("all", cmd_all)):
        p = dev(sub.add_parser(name))
        p.add_argument("--checklist", default=os.path.join(HERE, "parity.tsv"))
        p.add_argument("--non-interactive", action="store_true", help="manual rows stay pending")
        p.add_argument("--only", action="append", help="parity ids (globs with *), comma separated")
        p.set_defaults(fn=fn)
    p = sub.add_parser("report")
    # given twice, the lists add up (with nargs="+" alone the last one would replace the others)
    p.add_argument("--stock", nargs="+", action="extend", required=True,
                   help="results directories of the stock firmware")
    p.add_argument("--ours", nargs="+", action="extend", required=True, help="results directories of ours")
    p.add_argument("--targets", default=os.path.join(HERE, "configs", "targets.ini"))
    p.add_argument("-o", help="write the Markdown report here")
    p.add_argument("--html", help="also write a self-contained HTML report with charts here")
    p.add_argument("--sample", action="store_true", help="mark the HTML as sample data (for fixture-made results)")
    p.set_defaults(fn=cmd_report)
    p = sub.add_parser("check-parity")
    p.add_argument("checklist", nargs="?", default=os.path.join(HERE, "parity.tsv"))
    p.set_defaults(fn=cmd_check_parity)
    args = ap.parse_args(argv)
    if isinstance(getattr(args, "only", None), list):   # --only a --only b: both
        args.only = ",".join(args.only)
    try:
        return args.fn(args)
    except AdbError as e:  # the device went away, or adb timed out: say so without a traceback
        print("bench: adb: %s" % e, file=sys.stderr)
        return 1
    except FileNotFoundError as e:  # a mistyped --profile, --targets or checklist (adb itself: see ./bench)
        print("bench: %s: no such file or directory" % e.filename, file=sys.stderr)
        return 2
    except RuntimeError as e:   # what the protocol cannot do (no [game] start, no boot-markers.sh): say it plainly
        print("bench: %s" % e, file=sys.stderr)
        return 1
    except parity.ParityFormatError as e:   # the checklist: say what is wrong with it
        print("bench: %s: %s" % (getattr(args, "checklist", "parity.tsv"), e), file=sys.stderr)
        return 2
    except configparser.Error as e:  # a profile or targets file that is not INI (a section given twice, ...)
        print("bench: %s" % " ".join(str(e).split()), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
