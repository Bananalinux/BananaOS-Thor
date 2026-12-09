"""The report as one self-contained HTML page: the Markdown report's tables, plus inline SVG charts of RAM,
timings and the frame-time distribution (stdlib only: no plotting library, no network, no script needed).

Two series, stock and ours, in a fixed colour order (stock = slot 1 blue, ours = slot 2 orange) with light and
dark steps; the pair was checked for colour-vision separation. Every value is also printed next to its mark
and in the tables, so nothing is told by colour alone."""

import glob
import html as H
import os
import re

from . import measure, parse as P
from .stats import describe, percentile

W = 760  # chart width, px

CSS = """
.viz-root { color-scheme: light; --surface-1:#ffffff; --text-primary:#191919; --text-secondary:#666666;
  --grid:#e6e6e6; --axis:#bdbdbd; --stock:#257de0; --ours:#f47230; --pass:#008a17; --fail:#d02c2f;
  --banner-bg:#fff4d6; --banner-fg:#5c4200;
  font: 14px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; color: var(--text-primary);
  background: var(--surface-1); max-width: 1000px; margin: 0 auto; padding: 24px; }
@media (prefers-color-scheme: dark) { :root:where(:not([data-theme="light"])) .viz-root { color-scheme: dark;
  --surface-1:#191919; --text-primary:#efefef; --text-secondary:#9c9c9c; --grid:#2e2e2e; --axis:#555;
  --stock:#338ced; --ours:#e76624; --pass:#0aac23; --fail:#eb6263; --banner-bg:#3a2f10; --banner-fg:#ffd98a; } }
:root[data-theme="dark"] .viz-root { color-scheme: dark; --surface-1:#191919; --text-primary:#efefef;
  --text-secondary:#9c9c9c; --grid:#2e2e2e; --axis:#555; --stock:#338ced; --ours:#e76624; --pass:#0aac23;
  --fail:#eb6263; --banner-bg:#3a2f10; --banner-fg:#ffd98a; }
body { margin: 0; background: var(--surface-1); }
h1 { font-size: 22px; margin: 0 0 8px; } h2 { font-size: 17px; margin: 28px 0 8px; }
.banner { background: var(--banner-bg); color: var(--banner-fg); font-weight: 700; padding: 10px 14px;
  border-radius: 6px; margin: 0 0 16px; letter-spacing: .02em; }
.sub { color: var(--text-secondary); margin: 0 0 12px; }
.legend { display: flex; gap: 18px; margin: 4px 0 6px; color: var(--text-secondary); font-size: 13px; }
.legend i { display: inline-block; width: 12px; height: 12px; border-radius: 3px; margin-right: 6px;
  vertical-align: -1px; }
figure { margin: 8px 0 22px; } figcaption { font-weight: 600; margin-bottom: 2px; }
svg text { fill: var(--text-secondary); font-size: 12px; }
svg .val { fill: var(--text-primary); font-size: 12px; }
svg .lbl { fill: var(--text-primary); font-size: 12.5px; }
svg .grid { stroke: var(--grid); stroke-width: 1; } svg .axis { stroke: var(--axis); stroke-width: 1; }
svg .stock { fill: var(--stock); stroke: var(--stock); } svg .ours { fill: var(--ours); stroke: var(--ours); }
svg .line { fill: none; stroke-width: 2; } svg .ref { stroke: var(--text-secondary); stroke-dasharray: 4 4; }
svg .hit:hover + .mark, svg .mark:hover { opacity: .75; }
table { border-collapse: collapse; width: 100%; font-size: 12.5px; margin: 6px 0 14px; }
th, td { border-bottom: 1px solid var(--grid); padding: 4px 6px; text-align: left; vertical-align: top; }
td.num { text-align: right; font-variant-numeric: tabular-nums; }
.PASS { color: var(--pass); font-weight: 600; } .FAIL { color: var(--fail); font-weight: 600; }
details { margin: 6px 0; } summary { cursor: pointer; color: var(--text-secondary); }
code { font-size: 12px; }
"""


def esc(s):
    return H.escape(str(s), quote=True)


def _legend():
    return ('<div class="legend"><span><i style="background:var(--stock)"></i>stock</span>'
            '<span><i style="background:var(--ours)"></i>ours</span></div>')


def _nice_max(v):
    if v <= 0:
        return 1
    import math
    e = 10 ** math.floor(math.log10(v))
    for m in (1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10):
        if m * e >= v:
            return m * e
    return 10 * e


def _ticks(vmax, n=5):
    step = vmax / n
    return [step * i for i in range(n + 1)]


def _fmt(v):
    if v is None:
        return "-"
    if abs(v) >= 100:
        return "{:,.0f}".format(v)
    return "{:.1f}".format(v)


def bar_chart(title, unit, rows, note=""):
    """Horizontal paired bars: rows = [(label, stock median, ours median)]. Value printed at each bar's end."""
    rows = [r for r in rows if r[1] is not None or r[2] is not None]
    if not rows:
        return ""
    left, right, bh, gap, group = 190, 70, 14, 2, 46
    vmax = _nice_max(max(v for r in rows for v in r[1:] if v is not None))
    pw = W - left - right
    h = 24 + group * len(rows) + 22
    x = lambda v: left + pw * v / vmax
    out = ['<svg viewBox="0 0 %d %d" width="100%%" role="img" aria-label="%s">' % (W, h, esc(title))]
    for t in _ticks(vmax):
        out.append('<line class="grid" x1="%.1f" x2="%.1f" y1="16" y2="%d"/>' % (x(t), x(t), h - 22))
        out.append('<text x="%.1f" y="%d" text-anchor="middle">%s</text>' % (x(t), h - 6, _fmt(t)))
    out.append('<text x="%d" y="12" text-anchor="end">%s</text>' % (W - right, esc(unit)))
    for i, (label, s, o) in enumerate(rows):
        y0 = 24 + group * i
        out.append('<text class="lbl" x="%d" y="%d" text-anchor="end">%s</text>' % (left - 10, y0 + bh + 5,
                                                                                    esc(label)))
        for j, (cls, v) in enumerate((("stock", s), ("ours", o))):
            if v is None:
                continue
            y = y0 + j * (bh + gap)
            wpx = max(1.0, x(v) - left)
            # a bar with only its data end rounded (4 px), anchored flat on the baseline
            r = min(4, wpx)
            d = "M%.1f %.1f H%.1f a%g %g 0 0 1 %g %g V%.1f a%g %g 0 0 1 -%g %g H%.1f Z" % (
                left, y, left + wpx - r, r, r, r, r, y + bh - r, r, r, r, r, left)
            out.append('<g><title>%s, %s: %s %s</title><path class="mark %s" d="%s"/></g>' % (
                esc(label), cls, _fmt(v), esc(unit), cls, d))
            out.append('<text class="val" x="%.1f" y="%.1f">%s</text>' % (left + wpx + 5, y + bh - 3, _fmt(v)))
    out.append('<line class="axis" x1="%d" x2="%d" y1="16" y2="%d"/>' % (left, left, h - 22))
    out.append("</svg>")
    return '<figure><figcaption>%s</figcaption>%s%s%s</figure>' % (
        esc(title), _legend(), "".join(out), '<div class="sub">%s</div>' % esc(note) if note else "")


def range_chart(title, unit, rows, note=""):
    """Median dot with a min-max line per side: rows = [(label, [stock values], [ours values])]."""
    rows = [r for r in rows if r[1] or r[2]]
    if not rows:
        return ""
    left, right, group = 230, 60, 40
    vmax = _nice_max(max(v for r in rows for vs in r[1:] for v in vs))
    pw = W - left - right
    h = 24 + group * len(rows) + 22
    x = lambda v: left + pw * v / vmax
    out = ['<svg viewBox="0 0 %d %d" width="100%%" role="img" aria-label="%s">' % (W, h, esc(title))]
    for t in _ticks(vmax):
        out.append('<line class="grid" x1="%.1f" x2="%.1f" y1="16" y2="%d"/>' % (x(t), x(t), h - 22))
        out.append('<text x="%.1f" y="%d" text-anchor="middle">%s</text>' % (x(t), h - 6, _fmt(t)))
    out.append('<text x="%d" y="12" text-anchor="end">%s</text>' % (W - right, esc(unit)))
    for i, (label, sv, ov) in enumerate(rows):
        y0 = 24 + group * i
        out.append('<text class="lbl" x="%d" y="%d" text-anchor="end">%s</text>' % (left - 10, y0 + 15, esc(label)))
        for j, (cls, vs) in enumerate((("stock", sv), ("ours", ov))):
            if not vs:
                continue
            d = describe(vs)
            y = y0 + 6 + j * 14
            out.append('<g><title>%s, %s: median %s %s (min %s, max %s, n %d)</title>'
                       '<rect fill="transparent" x="%.1f" y="%.1f" width="%.1f" height="14"/>'
                       '<line class="mark %s" stroke-width="2" x1="%.1f" x2="%.1f" y1="%.1f" y2="%.1f"/>'
                       '<circle class="mark %s" cx="%.1f" cy="%.1f" r="5" stroke="var(--surface-1)" '
                       'stroke-width="2"/></g>' % (
                           esc(label), cls, _fmt(d["median"]), esc(unit), _fmt(d["min"]), _fmt(d["max"]), d["n"],
                           x(d["min"]) - 6, y - 7, x(d["max"]) - x(d["min"]) + 12,
                           cls, x(d["min"]), x(d["max"]), y, y, cls, x(d["median"]), y))
            out.append('<text class="val" x="%.1f" y="%.1f">%s</text>' % (x(d["max"]) + 8, y + 4,
                                                                         _fmt(d["median"])))
    out.append('<line class="axis" x1="%d" x2="%d" y1="16" y2="%d"/>' % (left, left, h - 22))
    out.append("</svg>")
    return '<figure><figcaption>%s</figcaption>%s%s%s</figure>' % (
        esc(title), _legend(), "".join(out), '<div class="sub">%s</div>' % esc(note) if note else "")


def ecdf_chart(title, stock, ours, period_ms, xmax=None):
    """Share of frames at or under each frame time (ECDF), stock and ours, with the vsync period marked."""
    if not stock and not ours:
        return ""
    left, right, top, bottom = 56, 90, 16, 40
    ph = 220
    h = top + ph + bottom
    xmax = xmax or _nice_max(max(percentile(stock or [0], 99) or 0, percentile(ours or [0], 99) or 0,
                                 period_ms * 2))
    pw = W - left - right
    x = lambda v: left + pw * min(v, xmax) / xmax
    y = lambda f: top + ph * (1 - f)
    out = ['<svg viewBox="0 0 %d %d" width="100%%" role="img" aria-label="%s">' % (W, h, esc(title))]
    for f in (0, .25, .5, .75, 1):
        out.append('<line class="grid" x1="%d" x2="%d" y1="%.1f" y2="%.1f"/>' % (left, W - right, y(f), y(f)))
        out.append('<text x="%d" y="%.1f" text-anchor="end">%d%%</text>' % (left - 6, y(f) + 4, f * 100))
    for t in _ticks(xmax):
        out.append('<text x="%.1f" y="%d" text-anchor="middle">%s</text>' % (x(t), top + ph + 16, _fmt(t)))
    out.append('<text x="%.1f" y="%d" text-anchor="middle">frame time (ms)</text>' % (left + pw / 2, h - 4))
    out.append('<text x="12" y="%.1f" transform="rotate(-90 12 %.1f)" text-anchor="middle">frames at or under'
               '</text>' % (top + ph / 2, top + ph / 2))
    out.append('<line class="ref" x1="%.1f" x2="%.1f" y1="%d" y2="%d"/>' % (x(period_ms), x(period_ms), top,
                                                                           top + ph))
    out.append('<text x="%.1f" y="%d">1 vsync = %.1f ms</text>' % (x(period_ms) + 4, top + ph - 8, period_ms))
    keys = []
    for cls, vals in (("stock", stock), ("ours", ours)):
        if not vals:
            continue
        xs = sorted(vals)
        n = len(xs)
        pts = ["%.1f,%.1f" % (x(0), y(0))]
        for i, v in enumerate(xs):
            pts.append("%.1f,%.1f" % (x(v), y(i / n)))
            pts.append("%.1f,%.1f" % (x(v), y((i + 1) / n)))
        pts.append("%.1f,%.1f" % (x(xmax), y(1)))
        p50, p90, p99 = percentile(xs, 50), percentile(xs, 90), percentile(xs, 99)
        out.append('<g><title>%s: n %d, p50 %.1f ms, p90 %.1f ms, p99 %.1f ms</title>'
                   '<polyline class="mark line %s" points="%s"/></g>' % (cls, n, p50, p90, p99, cls,
                                                                          " ".join(pts)))
        keys.append('<span><i style="background:var(--%s)"></i>%s: p50 %.1f ms, p90 %.1f ms, p99 %.1f ms, '
                    '%d frames</span>' % (cls, cls, p50, p90, p99, n))
    out.append('<line class="axis" x1="%d" x2="%d" y1="%.1f" y2="%.1f"/>' % (left, W - right, y(0), y(0)))
    out.append("</svg>")
    return '<figure><figcaption>%s</figcaption>%s%s</figure>' % (
        esc(title), '<div class="legend">%s</div>' % "".join(keys), "".join(out))


def frame_times(dirs):
    """{(scenario, panel): (period ms, [frame ms])} from the per-panel frame times `bench frames` keeps in raw/."""
    import json
    out = {}
    for d in dirs:
        for f in sorted(glob.glob(os.path.join(d, "raw", "*-run*-frametimes-*.json"))):
            m = re.match(r"(.+?)-run\d+-frametimes-(.+)\.json$", os.path.basename(f))
            if not m:
                continue
            with open(f) as fh:
                j = json.load(fh)
            key = (m.group(1), m.group(2))
            prev = out.get(key, (j["period_ns"] / 1e6, []))
            out[key] = (prev[0], prev[1] + j["ms"])
    return out


def md_to_html(md):
    """Just enough Markdown for report.build's output: headings, tables, paragraphs, **bold**, `code`."""
    out, table = [], []

    def inline(s):
        s = esc(s)
        s = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", s)
        s = re.sub(r"`(.+?)`", r"<code>\1</code>", s)
        s = re.sub(r"\b(PASS|FAIL)\b", r'<span class="\1">\1</span>', s)
        return s

    def flush():
        if not table:
            return
        rows = [r for r in table if not re.match(r"^\|[-:| ]+\|$", r)]
        # split on "|" but not on an escaped "\|" (a pipe inside a cell), which shows as a plain "|"
        cells = [[c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", r.strip()[1:-1])] for r in rows]
        out.append("<table><thead><tr>%s</tr></thead><tbody>" % "".join("<th>%s</th>" % inline(c)
                                                                        for c in cells[0]))
        for r in cells[1:]:
            out.append("<tr>%s</tr>" % "".join(
                '<td%s>%s</td>' % (' class="num"' if re.match(r"^[-+\d.,%]+$", c) else "", inline(c)) for c in r))
        out.append("</tbody></table>")
        table.clear()

    for line in md.splitlines():
        if line.startswith("|"):
            table.append(line)
            continue
        flush()
        if line.startswith("## "):
            out.append("<h2>%s</h2>" % inline(line[3:]))
        elif line.startswith("# "):
            continue  # the page has its own title
        elif line.strip():
            out.append("<p>%s</p>" % inline(line))
    flush()
    return "\n".join(out)


def build_html(stock_dirs, ours_dirs, md, sample=False):
    S = measure.load_metrics(stock_dirs)
    O = measure.load_metrics(ours_dirs)
    med = lambda D, k, div=1.0: (describe(D[k])["median"] / div) if D.get(k) else None
    MB = 1024.0
    parts = []
    title = "Release criteria: stock Thor firmware vs ours"
    if sample:
        parts.append('<div class="banner">SAMPLE DATA FROM FIXTURES, NOT MEASUREMENTS. Every number on this page '
                     'comes from the harness\'s test fixtures (synthesized dumps); no Thor was measured.</div>')
    parts.append("<h1>%s</h1>" % esc(title))

    parts.append("<h2>RAM</h2>")
    parts.append(bar_chart("System RAM, median of the runs", "MB", [
        ("Used RAM at idle", med(S, "ram.idle.dumpsys_used_ram_kb", MB), med(O, "ram.idle.dumpsys_used_ram_kb", MB)),
        ("Used RAM in play", med(S, "ram.play.dumpsys_used_ram_kb", MB), med(O, "ram.play.dumpsys_used_ram_kb", MB)),
        ("System overhead in play", med(S, "ram.play.system_overhead_kb", MB),
         med(O, "ram.play.system_overhead_kb", MB)),
        ("MemTotal - MemAvailable, idle", med(S, "ram.idle.used_kb", MB), med(O, "ram.idle.used_kb", MB)),
    ], "Used RAM is dumpsys meminfo's (used PSS + kernel), after 5 min on Home and am kill-all. "
       "System overhead = Used RAM minus the game's PSS."))
    procs = [("system_server", "system_server"), ("SystemUI", "systemui"), ("launcher (both panels)", "launcher"),
             ("Thor menu", "menu"), ("SurfaceFlinger", "surfaceflinger"), ("HAL services", "hals")]
    parts.append(bar_chart("PSS at idle by process, median", "MB",
                           [(lbl, med(S, "ram.idle.pss.%s_kb" % k, MB), med(O, "ram.idle.pss.%s_kb" % k, MB))
                            for lbl, k in procs]))

    parts.append("<h2>Timings</h2>")
    tm = [("cold launch (am TotalTime)", "timing.launch_cold.am_total_ms"),
          ("warm launch (am TotalTime)", "timing.launch_warm.am_total_ms"),
          ("cold launch to emulator frame", "timing.launch_cold.first_surface_frame_ms"),
          ("press in launcher to game frame", "timing.tap_to_game.frame_ms"),
          ("Home key to launcher frame", "timing.home.frame_ms"),
          ("Home key to transition end", "timing.home.settled_ms"),
          ("resume from Home", "timing.resume.frame_ms"),
          ("switch app by intent", "timing.switch_intent.am_total_ms"),
          ("switch app via Thor menu", "timing.switch_menu.frame_ms"),
          ("Thor menu first frame", "timing.menu_open.frame_ms")]
    parts.append(range_chart("Time to the frame that matters: median (dot) and range of the runs", "ms",
                             [(lbl, S.get(k, []), O.get(k, [])) for lbl, k in tm]))

    parts.append("<h2>Frame-time distribution</h2>")
    parts.append('<p class="sub">From hwui framestats (FrameCompleted - IntendedVsync) of every run; the dashed '
                 'line is one vsync of the panel the window is on. Further left and steeper is better.</p>')
    fs, fo = frame_times(stock_dirs), frame_times(ours_dirs)
    names = {"launcher_scroll": "Scrolling the launcher (top panel's scroll action)",
             "launcher_scroll_bottom": "Scrolling the launcher (bottom panel's scroll action)",
             "menu_open": "Opening the Thor menu over a game"}
    for key in sorted(set(fs) | set(fo)):
        scen, panel = key
        period = (fs.get(key) or fo.get(key))[0]
        parts.append(ecdf_chart("%s: frames on the %s panel (%.0f Hz)" % (names.get(scen, scen), panel,
                                                                           1000.0 / period),
                                (fs.get(key) or (0, []))[1], (fo.get(key) or (0, []))[1], period))

    parts.append("<h2>Tables</h2>")
    parts.append(md_to_html(md))
    return ('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" '
            'content="width=device-width, initial-scale=1"><title>%s%s</title><style>%s</style></head>'
            '<body><main class="viz-root">%s</main></body></html>\n' % (
                "SAMPLE - " if sample else "", esc(title), CSS, "\n".join(parts)))
