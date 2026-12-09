"""Parsers for the text that adb shell commands print. Pure functions: text in, data out.

Every format below was read in the source that prints it, twice: at lineage-24.0 (the tip of 2026-12-06; ours) and
at AOSP android-13.0.0_r1 (the stock Thor's Android 13; AYN's own changes to it are not public and unchecked).
Differences found and handled: Displayed has no "for user N" on 13; framestats has 23 columns on 13 (FrameInterval
before FrameStartTime) and 25 on 17 (FrameStartTime first, plus WorkloadTarget and AnimationTime); dumpsys meminfo's
summary is the same apart from extra lines (13: ION; 17: Global Mapped Bitmaps, Kernel CMA) that are not parsed;
--list and --latency differ as below. Sources:
  /proc/meminfo                     the kernel's fs/proc/meminfo.c ("Name:   1234 kB")
  dumpsys meminfo                   frameworks/base services/core/java/com/android/server/am/ActivityManagerService.java
                                    (dumpApplicationMemoryUsage*, dumpMemItems, stringifySize "%,9dK")
  dumpsys gfxinfo <pkg> framestats  frameworks/base libs/hwui/ProfileData.cpp (summary), JankTracker.cpp
                                    (---PROFILEDATA--- block), FrameInfo.cpp (column names; the header line is
                                    read, never assumed, because the column set differs between releases)
  dumpsys SurfaceFlinger --latency  frameworks/native services/surfaceflinger/SurfaceFlinger.cpp (dumpStats: the
                                    vsync period in ns, then desired, actual, ready, tab-separated). Android 13:
                                    the layer's FrameTracker, always 127 rows oldest first, zeros where unused and
                                    INT64_MAX while fences are pending. lineage-24.0: Layer::getFrameStats ->
                                    FrameTimeline::generateFrameStats, only the layer's presented frames within
                                    the OLDEST n of the last 64 display frames (n = frames the layer latched since
                                    --latency-clear), so a window that just appeared may show none: Android 14+
                                    timings use a perfetto frame-timeline trace instead (measure.frame_source)
  dumpsys SurfaceFlinger --list     SurfaceFlinger.cpp: one RequestedLayerState{name ...} per line (lineage-24.0);
                                    Layer::getDebugName, a bare "name#sequence" per line, on Android 13
  am start -W                       frameworks/base .../am/ActivityManagerShellCommand.java (Status, LaunchState,
                                    Activity, TotalTime, WaitTime, Complete)
  logcat Displayed                  frameworks/base .../wm/ActivityMetricsLogger.java logAppDisplayed
                                    ("Displayed <cmp> for user <u>: +1s234ms"; Android 13 has no "for user")
  getevent -t / -p                  system/core toolbox/getevent.c (EVIOCSCLOCKID CLOCK_MONOTONIC, "[%8ld.%06ld] ")
  dumpsys alarm                     frameworks/base apex/jobscheduler/.../alarm/AlarmManagerService.java
                                    ("nowRTC=<ms>=<date> nowELAPSED=<ms>")
  "Uptime: X Realtime: Y"           ActivityManagerService (header of dumpsys gfxinfo and dumpsys meminfo)
"""

import re

INT64_MAX = 9223372036854775807

# --------------------------------------------------------------------------------------------------- /proc/meminfo


def parse_proc_meminfo(text):
    """Return {field: kB} for every 'Name:  N kB' (or 'Name: N' without unit) line."""
    out = {}
    for line in text.splitlines():
        m = re.match(r"^\s*([A-Za-z0-9_()]+):\s+(\d+)(?:\s*kB)?\s*$", line)
        if m:
            out[m.group(1)] = int(m.group(2))
    return out


def meminfo_summary(mi):
    """The RAM figures the release criteria use, in kB, from a parse_proc_meminfo() dict."""
    total = mi.get("MemTotal", 0)
    avail = mi.get("MemAvailable")
    if avail is None:  # kernels before 3.14 only; the Thor's are newer, kept for safety
        avail = mi.get("MemFree", 0) + mi.get("Cached", 0) + mi.get("Buffers", 0)
    swap_total = mi.get("SwapTotal", 0)
    swap_used = swap_total - mi.get("SwapFree", swap_total)
    return {
        "mem_total_kb": total,
        "mem_available_kb": avail,
        "used_kb": total - avail,
        "swap_total_kb": swap_total,
        "swap_used_kb": swap_used,
        "mem_free_kb": mi.get("MemFree", 0),
        "cached_kb": mi.get("Cached", 0),
    }


# ------------------------------------------------------------------------------------------------ dumpsys meminfo

_SIZE_LINE = re.compile(r"^(\s*)([\d,]+)K: (.*?)\s*$")
_PROC_LABEL = re.compile(r"^(.*?) \(pid (\d+)( / activities)?\)(?: \(user (\d+)\))?$")


def _kb(s):
    return int(s.replace(",", "").strip().rstrip("K"))


def parse_dumpsys_meminfo(text):
    """Parse the global `dumpsys meminfo` (no package argument).

    Returns a dict:
      uptime_ms, realtime_ms
      pss_by_process: [{name, pid, kb, activities}]           ("Total PSS by process")
      pss_by_oom: {label: kb}, pss_by_oom_procs: {label: [proc...]}  ("Total PSS by OOM adjustment", top level
                  and the processes listed under each)
      pss_by_category: {label: kb}                            ("Total PSS by category", top level only)
      rss_by_process / rss_by_oom / rss_by_category           (Android 14+ only; same shapes)
      total_ram_kb, free_ram_kb, used_ram_kb, used_pss_kb, kernel_kb, lost_ram_kb,
      zram_physical_kb, swap_used_kb, swap_total_kb           (when printed)
    """
    res = {
        "pss_by_process": [], "pss_by_oom": {}, "pss_by_oom_procs": {}, "pss_by_category": {},
        "rss_by_process": [], "rss_by_oom": {}, "rss_by_oom_procs": {}, "rss_by_category": {},
    }
    section = None
    top_indent = None
    current_top = None
    for raw in text.splitlines():
        line = raw.rstrip()
        m = re.match(r"^Uptime: (\d+) Realtime: (\d+)", line)
        if m:
            res["uptime_ms"], res["realtime_ms"] = int(m.group(1)), int(m.group(2))
            continue
        m = re.match(r"^Total (PSS|RSS) by (process|OOM adjustment|category):$", line)
        if m:
            kind = m.group(1).lower()
            what = {"process": "process", "OOM adjustment": "oom", "category": "category"}[m.group(2)]
            section = "%s_by_%s" % (kind, what)
            top_indent = None
            current_top = None
            continue
        sm = _SIZE_LINE.match(line)
        if section and sm:
            # dumpMemItems prints prefix + "%,9dK" + ": " + label; subitems get 4 more spaces of prefix, so the
            # column of the "K:" tells a top-level item from one listed under it.
            col = len(sm.group(1)) + len(sm.group(2))
            if top_indent is None:
                top_indent = col
            kb = _kb(sm.group(2))
            # with -a (dumpSwapPss) each line also ends in "(<n>K in swap)" after a 60-column label
            label = re.sub(r"\s*\(\s*[\d,]+K in swap\)$", "", sm.group(3))
            is_top = col <= top_indent
            if section.endswith("_by_process"):
                if is_top:
                    res[section].append(_proc_item(label, kb))
            elif section.endswith("_by_oom"):
                if is_top:
                    res[section][label] = kb
                    current_top = label
                    res[section + "_procs"][label] = []
                elif current_top is not None:
                    res[section + "_procs"][current_top].append(_proc_item(label, kb))
            elif section.endswith("_by_category"):
                if is_top:
                    res[section][label] = kb
            continue
        if line.strip() == "":
            # a blank line ends a list (the category list is followed by one, then the RAM summary)
            if section and top_indent is not None:
                section = None
            continue
        if not sm:
            section = None if not line.startswith(" ") else section
        m = re.match(r"^\s*Total RAM:\s+([\d,]+)K", line)
        if m:
            res["total_ram_kb"] = _kb(m.group(1))
        m = re.match(r"^\s*Free RAM:\s+([\d,]+)K", line)
        if m:
            res["free_ram_kb"] = _kb(m.group(1))
        m = re.match(r"^\s*Used RAM:\s+([\d,]+)K \(\s*([\d,]+)K used pss \+\s*([\d,]+)K kernel\)", line)
        if m:
            res["used_ram_kb"] = _kb(m.group(1))
            res["used_pss_kb"] = _kb(m.group(2))
            res["kernel_kb"] = _kb(m.group(3))
        m = re.match(r"^\s*Lost RAM:\s+(-?[\d,]+)K", line)
        if m:
            res["lost_ram_kb"] = int(m.group(1).replace(",", ""))
        m = re.match(r"^\s*ZRAM:\s+([\d,]+)K physical used for\s+([\d,]+)K in swap \(\s*([\d,]+)K total swap\)",
                     line)
        if m:
            res["zram_physical_kb"] = _kb(m.group(1))
            res["swap_used_kb"] = _kb(m.group(2))
            res["swap_total_kb"] = _kb(m.group(3))
    return res


def _proc_item(label, kb):
    m = _PROC_LABEL.match(label)
    if m:
        return {"name": m.group(1), "pid": int(m.group(2)), "kb": kb, "activities": bool(m.group(3))}
    return {"name": label, "pid": None, "kb": kb, "activities": False}


OOM_KEYS = {
    # dumpsys label (DUMP_MEM_OOM_LABEL in ActivityManagerService) -> metric key
    "Native": "native", "System": "system", "Persistent": "persistent", "Persistent Service": "persistent_service",
    "Foreground": "foreground", "Visible": "visible", "Perceptible": "perceptible",
    "Perceptible Medium": "perceptible_medium", "Perceptible Low": "perceptible_low", "Backup": "backup",
    "Heavy Weight": "heavy_weight", "A Services": "a_services", "Home": "home", "Previous": "previous",
    "B Services": "b_services", "Cached": "cached",
}


def oom_metrics(parsed, kind="pss"):
    """{metric_key: kb} for every OOM bucket printed (unknown labels are slugified)."""
    out = {}
    for label, kb in parsed.get(kind + "_by_oom", {}).items():
        key = OOM_KEYS.get(label) or re.sub(r"[^a-z0-9]+", "_", label.lower()).strip("_")
        out[key] = kb
    return out


def pss_of(parsed, patterns, kind="pss"):
    """Sum of the PSS (kB) of every process whose name fully matches one of the regexes, and the names matched."""
    regs = [re.compile(p) for p in patterns]
    total, names = 0, []
    for p in parsed.get(kind + "_by_process", []):
        if any(r.fullmatch(p["name"]) for r in regs):
            total += p["kb"]
            names.append(p["name"])
    return total, names


# ---------------------------------------------------------------------------------------------------- gfxinfo


def parse_gfxinfo(text):
    """Parse `dumpsys gfxinfo <pkg> [framestats]`.

    Returns {uptime_ms, realtime_ms, summary: {...}, windows: [{window, rows: [dict]}], columns: [...]}.
    summary has total_frames, janky_frames, janky_pct, p50_ms, p90_ms, p95_ms, p99_ms and one
    'number_<jank type>' key per "Number X: N" line (the first, process-wide block only).
    Frame rows are dicts keyed by the header's column names (header read from the dump).
    """
    res = {"summary": {}, "windows": [], "columns": []}
    lines = text.splitlines()
    i = 0
    window = None
    summary_done = False
    while i < len(lines):
        line = lines[i].strip()
        m = re.match(r"^Uptime: (\d+) Realtime: (\d+)", line)
        if m:
            res["uptime_ms"], res["realtime_ms"] = int(m.group(1)), int(m.group(2))
        m = re.match(r"^Window: (.*)$", line)
        if m:
            window = m.group(1)
            summary_done = True  # per-window blocks follow the process-wide one
        if not summary_done:
            _gfx_summary_line(line, res["summary"])
        if line == "---PROFILEDATA---":
            i += 1
            # header line, then rows, then a closing ---PROFILEDATA---
            if i < len(lines) and lines[i].strip() and lines[i].strip() != "---PROFILEDATA---":
                cols = [c for c in lines[i].strip().split(",") if c != ""]
                res["columns"] = cols
                rows = []
                i += 1
                while i < len(lines) and lines[i].strip() != "---PROFILEDATA---":
                    vals = [v for v in lines[i].strip().split(",") if v != ""]
                    if vals and len(vals) >= len(cols):
                        try:
                            rows.append(dict(zip(cols, (int(v) for v in vals))))
                        except ValueError:
                            pass
                    i += 1
                res["windows"].append({"window": window, "rows": rows})
        i += 1
    return res


def _gfx_summary_line(line, s):
    m = re.match(r"^Total frames rendered: (\d+)", line)
    if m:
        s["total_frames"] = int(m.group(1))
    m = re.match(r"^Janky frames: (\d+) \(([\d.]+)%\)", line)
    if m:
        s["janky_frames"] = int(m.group(1))
        s["janky_pct"] = float(m.group(2))
    m = re.match(r"^(50|90|95|99)th percentile: (\d+)ms", line)
    if m:
        s["p%s_ms" % m.group(1)] = int(m.group(2))
    m = re.match(r"^Number (.+?): (\d+)$", line)
    if m:
        key = "number_" + re.sub(r"[^a-z0-9]+", "_", m.group(1).lower()).strip("_")
        s[key] = int(m.group(2))


def framestats_rows(parsed, include_flagged=False):
    """All frame rows of all windows, oldest first; rows with Flags != 0 (first frame of a window, layout
    change, ...) are left out unless asked, as Android's own jank tools do."""
    rows = []
    for w in parsed["windows"]:
        for r in w["rows"]:
            if include_flagged or r.get("Flags", 0) == 0:
                rows.append(r)
    rows.sort(key=lambda r: r.get("IntendedVsync", 0))
    return rows


def frame_metrics_from_framestats(rows, period_ns):
    """Frame-time figures from framestats rows.

    frame time      = FrameCompleted - IntendedVsync (what the app took, from its vsync to GPU done)
    janky           = FrameCompleted after FrameDeadline when the release prints a deadline (> 0), else frame
                      time > one vsync period
    late vsyncs     = sum over frames of max(0, ceil(frame time / period) - 1): vsyncs the frame overran
    """
    import math
    times, janky, late = [], 0, 0
    for r in rows:
        iv, fc = r.get("IntendedVsync", 0), r.get("FrameCompleted", 0)
        if iv <= 0 or fc <= 0 or fc < iv:
            continue
        ft = fc - iv
        times.append(ft / 1e6)
        dl = r.get("FrameDeadline", 0)
        if dl and dl > iv and dl < INT64_MAX:
            if fc > dl:
                janky += 1
        elif ft > period_ns:
            janky += 1
        late += max(0, math.ceil(ft / period_ns) - 1)
    return _frame_summary(times, janky, late)


def _frame_summary(times_ms, janky, missed):
    from .stats import percentile
    n = len(times_ms)
    return {
        "frames": n,
        "p50_ms": percentile(times_ms, 50) if n else None,
        "p90_ms": percentile(times_ms, 90) if n else None,
        "p99_ms": percentile(times_ms, 99) if n else None,
        "janky_pct": (100.0 * janky / n) if n else None,
        "missed_vsyncs": missed if n else None,
    }


# ------------------------------------------------------------------------------------------------ SurfaceFlinger


def parse_sf_latency(text):
    """`dumpsys SurfaceFlinger --latency [layer]` -> (period_ns, [(desired, actual, ready)]) with the records
    that have no present time (0, or INT64_MAX = still pending) dropped."""
    lines = [l for l in text.splitlines() if l.strip()]
    if not lines:
        return None, []
    try:
        period = int(lines[0].strip())
    except ValueError:
        period = None
    recs = []
    for l in lines[1:]:
        parts = l.split()
        if len(parts) != 3:
            continue
        try:
            d, a, r = (int(x) for x in parts)
        except ValueError:
            continue
        if a <= 0 or a >= INT64_MAX:
            continue
        recs.append((d, a, r))
    recs.sort(key=lambda x: x[1])
    return period, recs


def merge_sf_records(*record_lists):
    """Union of several polls of the same layer (the tracker keeps 127 records, so a long scenario is polled)."""
    seen = {}
    for recs in record_lists:
        for rec in recs:
            seen[rec[1]] = rec
    return [seen[k] for k in sorted(seen)]


def frame_metrics_from_sf(records, period_ns):
    """Frame pacing from present times: intervals between consecutive presents.
    janky = an interval over 1.5 periods; missed vsyncs = sum(round(interval / period) - 1)."""
    times, janky, missed = [], 0, 0
    for prev, cur in zip(records, records[1:]):
        d = cur[1] - prev[1]
        if d <= 0:
            continue
        times.append(d / 1e6)
        if d > 1.5 * period_ns:
            janky += 1
        missed += max(0, int(round(d / period_ns)) - 1)
    return _frame_summary(times, janky, missed)


_LAYER_TAIL = re.compile(r" (?:parentId|relativeParentId|mirrorId|z|layerStack)=.*$| !handle.*$")


def parse_sf_list(text):
    """Layer names from `dumpsys SurfaceFlinger --list` (both the lineage-24.0 and the Android 13 form)."""
    names = []
    for l in text.splitlines():
        l = l.rstrip()
        if not l.strip():
            continue
        if l.startswith("RequestedLayerState{"):
            body = l[len("RequestedLayerState{"):]
            if body.endswith("}"):
                body = body[:-1]
            body = _LAYER_TAIL.sub("", body)
            names.append(body)
        elif l.startswith("Display ") or l.endswith(":"):
            continue  # headers some releases print ("Display 0 ...", "Layers:")
        else:
            names.append(l.strip())
    return names


def layers_for_package(names, pkg):
    """Layers that belong to a package's windows: (all, surface_views). Package names appear in window layer
    names as '<pkg>/<activity>' and in SurfaceView layers as 'SurfaceView[<pkg>/...]' or 'SurfaceView - <pkg>/...'."""
    mine = [n for n in names if (pkg + "/") in n or n.startswith(pkg + "#") or n == pkg]
    svs = [n for n in mine if "SurfaceView" in n]
    return mine, svs


# ------------------------------------------------------------------------------------------- launches and logcat


def parse_am_start_w(text):
    res = {}
    for line in text.splitlines():
        line = line.strip()
        for key, name in (("Status", "status"), ("LaunchState", "launch_state"), ("Activity", "activity")):
            if line.startswith(key + ": "):
                res[name] = line.split(": ", 1)[1].strip()
        m = re.match(r"^(TotalTime|WaitTime|ThisTime): (-?\d+)$", line)
        if m:
            res[{"TotalTime": "total_ms", "WaitTime": "wait_ms", "ThisTime": "this_ms"}[m.group(1)]] = int(m.group(2))
        if line.startswith("Error"):
            res["error"] = line
        if line == "Complete":
            res["complete"] = True
    return res


def parse_duration_ms(s):
    """TimeUtils.formatDuration as printed in Displayed lines: '+1s234ms', '+850ms', '+2m3s4ms'."""
    s = s.strip().lstrip("+")
    total = 0
    found = False
    for num, unit in re.findall(r"(\d+)(ms|d|h|m|s)", s):
        found = True
        total += int(num) * {"d": 86400000, "h": 3600000, "m": 60000, "s": 1000, "ms": 1}[unit]
    return total if found else None


_EPOCH_LINE = re.compile(r"^\s*(\d+\.\d+)\s+(\d+)\s+(\d+)\s+([VDIWEF])\s+(.*?)\s*:\s(.*)$")


def parse_logcat_epoch(text):
    """`logcat -v epoch` lines -> [(epoch_s float, tag, message)]."""
    out = []
    for line in text.splitlines():
        m = _EPOCH_LINE.match(line)
        if m:
            out.append((float(m.group(1)), m.group(5), m.group(6)))
    return out


def find_displayed(logcat_entries, component=None):
    """[(epoch_s, component, ms)] for the ActivityTaskManager/ActivityManager Displayed lines."""
    out = []
    for ts, tag, msg in logcat_entries:
        m = re.match(r"^Displayed (\S+?)(?: for user \d+)?: (\+\S+?)(?: \(total .*\))?$", msg)
        if m and (component is None or _same_component(m.group(1), component)):
            out.append((ts, m.group(1), parse_duration_ms(m.group(2))))
    return out


def find_start(logcat_entries, component_or_pkg):
    """[(epoch_s, message)] for 'START u0 {...}' lines naming the component or package."""
    out = []
    for ts, tag, msg in logcat_entries:
        if msg.startswith("START u") and component_or_pkg.split("/")[0] in msg:
            out.append((ts, msg))
    return out


def full_component(c):
    """'pkg/.Cls' -> 'pkg/pkg.Cls' (resolve-activity and Displayed lines shorten the class)."""
    if not c or "/" not in c:
        return c
    pkg, cls = c.split("/", 1)
    return pkg + "/" + (pkg + cls if cls.startswith(".") else cls)


def _same_component(a, b):
    def norm(c):
        if "/" not in c:
            return c
        pkg, cls = c.split("/", 1)
        if cls.startswith("."):
            cls = pkg + cls
        return pkg + "/" + cls
    return norm(a) == norm(b) or a.split("/")[0] == b  # b may be a bare package


# ------------------------------------------------------------------------------------------------------ getevent

_GETEVENT_T = re.compile(r"^\[\s*(\d+)\.(\d{6})\]\s+(?:(/dev/input/\S+):\s+)?([0-9a-f]{4}) ([0-9a-f]{4}) ([0-9a-f]{8})\s*$")


def parse_getevent_t(text):
    """`getevent -t [dev]` -> [(mono_ns, device or None, type, code, value)]; value is signed 32-bit."""
    out = []
    for line in text.splitlines():
        m = _GETEVENT_T.match(line.strip())
        if not m:
            continue
        ns = int(m.group(1)) * 1000000000 + int(m.group(2)) * 1000
        v = int(m.group(6), 16)
        if v >= 0x80000000:
            v -= 0x100000000
        out.append((ns, m.group(3), int(m.group(4), 16), int(m.group(5), 16), v))
    return out


def parse_getevent_p(text):
    """`getevent -p` -> [{path, name, caps: {type_int: set(codes)}}] (numeric form, no -l)."""
    devs = []
    cur = None
    cur_type = None
    for line in text.splitlines():
        m = re.match(r"^add device \d+: (\S+)", line)
        if m:
            cur = {"path": m.group(1), "name": "", "caps": {}}
            devs.append(cur)
            cur_type = None
            continue
        if cur is None:
            continue
        m = re.match(r'^\s+name:\s+"(.*)"', line)
        if m:
            cur["name"] = m.group(1)
            continue
        m = re.match(r"^\s+(\w+)\s*\(([0-9a-f]{4})\):\s*(.*)$", line)
        if m:
            cur_type = int(m.group(2), 16)
            cur["caps"].setdefault(cur_type, set())
            _caps_codes(m.group(3), cur["caps"][cur_type])
            continue
        if re.match(r"^\s+input props:", line) or re.match(r"^\s+(location|id|version|bus|vendor):", line):
            cur_type = None
            continue
        if cur_type is not None and re.match(r"^\s+[0-9a-f]{4}", line):
            _caps_codes(line, cur["caps"][cur_type])
    return devs


def _caps_codes(s, into):
    # KEY lines: "0072  0073 ..."; ABS lines: "0000  : value 0, min -32768, max 32767, ..."
    if ":" in s and "value" in s:
        m = re.match(r"\s*([0-9a-f]{4})", s)
        if m:
            into.add(int(m.group(1), 16))
        return
    for tok in s.split():
        if re.fullmatch(r"[0-9a-f]{4}", tok):
            into.add(int(tok, 16))


# ------------------------------------------------------------------------------------------- clocks and props


def parse_alarm_now(text):
    """(nowRTC_ms, nowELAPSED_ms) from `dumpsys alarm`, or None."""
    m = re.search(r"nowRTC=(\d+)=.*? nowELAPSED=(\d+)", text)
    return (int(m.group(1)), int(m.group(2))) if m else None


def parse_uptime_header(text):
    """(uptimeMillis, elapsedRealtime) from the 'Uptime: X Realtime: Y' header, or None."""
    m = re.search(r"Uptime: (\d+) Realtime: (\d+)", text)
    return (int(m.group(1)), int(m.group(2))) if m else None


def wall_minus_mono_ms(alarm_text, header_text):
    """wall clock - CLOCK_MONOTONIC, in ms: (nowRTC - nowELAPSED) + (Realtime - Uptime).
    SystemClock.uptimeMillis is CLOCK_MONOTONIC and elapsedRealtime is CLOCK_BOOTTIME; each pair is read at one
    instant, so each difference is exact to the 1 ms the dumps print, and both stay constant while the device is
    awake (the protocol keeps the screens on)."""
    a = parse_alarm_now(alarm_text)
    h = parse_uptime_header(header_text)
    if not a or not h:
        return None
    return (a[0] - a[1]) + (h[1] - h[0])


def parse_getprop(text):
    out = {}
    for line in text.splitlines():
        m = re.match(r"^\[(.*?)\]: \[(.*)\]$", line.strip())
        if m:
            out[m.group(1)] = m.group(2)
    return out


def parse_resolve_activity_brief(text):
    """`cmd package resolve-activity --brief ...` prints the priority line then 'pkg/cls' (or 'No activity found')."""
    lines = [l.strip() for l in text.splitlines() if l.strip()]
    for l in reversed(lines):
        if "/" in l and " " not in l:
            return l
    return None
