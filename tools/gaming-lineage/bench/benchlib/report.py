"""Stock-versus-ours report: one Markdown file with the tables, each criterion's pass/fail, and the verdict."""

import fnmatch
import json
import os

from . import measure
from . import parity as PY
from .config import ram_variant_gb
from .stats import describe, mann_whitney, median, min_detectable, mw_min_p

SECTIONS = [
    ("RAM at idle (Home, screens on, after settling)", "ram.idle.*"),
    ("RAM while playing", "ram.play.*"),
    ("Game launch", "timing.launch_*"),
    ("Tap in the launcher to the game's first frame", "timing.tap_to_game.*"),
    ("Return to Home", "timing.home.*"),
    ("Resume play from Home", "timing.resume.*"),
    ("App switch", "timing.switch_*"),
    ("Thor menu", "timing.menu_open.*"),
    ("Frame pacing", "frames.*"),
    ("Boot (bench boot)", "boot.*"),
    # last: a metric no section above names would otherwise be left out, and its targets never judged
    ("Other measurements", "*"),
]

LOWER_IS_BETTER_EXCEPT = ("mem_available_kb", "free_ram_kb", ".frames", "screens_on")


def lower_is_better(metric):
    return not metric.endswith(LOWER_IS_BETTER_EXCEPT)


def _fmt(v, unit=""):
    if v is None:
        return "-"
    if unit == "kB" or (isinstance(v, (int, float)) and abs(v) >= 10000):
        return "{:,.0f}".format(v)
    if isinstance(v, float) and v.is_integer():
        return str(int(v))
    if isinstance(v, float):
        return "%.1f" % v
    return str(v)


def _unit(metric):
    if metric.endswith("_kb"):
        return "kB"
    if metric.endswith("_ms"):
        return "ms"
    if metric.endswith("_pct"):
        return "%"
    return ""


def _stat(values, stat):
    from .stats import percentile
    if not values:
        return None
    if stat.startswith("p") and stat[1:].replace(".", "", 1).isdigit():
        return percentile(values, float(stat[1:]))
    return describe(values).get(stat)


def _meta(dirs):
    for d in dirs:
        p = os.path.join(d, "meta.json")
        if os.path.exists(p):
            with open(p) as f:
                return json.load(f)
    return {}


def _metas(dirs):
    out = []
    for d in dirs:
        p = os.path.join(d, "meta.json")
        if os.path.exists(p):
            with open(p) as f:
                out.append(json.load(f))
    return out


def _quick(dirs):
    """True when any of the directories was measured with --quick (_meta reads only the first)."""
    return any(m.get("quick") for m in _metas(dirs))


def _mixed(dirs):
    """What differs between one side's directories that must not: the build or the edition."""
    out = []
    for what, get in (("build", lambda m: (m.get("props") or {}).get("ro.build.fingerprint")),
                      ("edition", lambda m: m.get("edition"))):
        seen = sorted({v for v in map(get, _metas(dirs)) if v})
        if len(seen) > 1:
            out.append("%s (%s)" % (what, ", ".join(seen)))
    return out


def _parity_results(dirs):
    """Every directory's rows, by id: a later directory's row replaces an earlier one's (a `parity --only` re-run of
    a few rows settles those rows and keeps the rest)."""
    out = {}
    for d in dirs:
        p = os.path.join(d, "parity-results.tsv")
        if os.path.exists(p):
            for r in PY.read_results(p):
                out[r["id"]] = r  # keeps the row's first place: the table stays in checklist order
    return list(out.values())


def build(stock_dirs, ours_dirs, targets, alpha=0.05):
    """Returns (markdown, verdict dict)."""
    S = measure.load_metrics(stock_dirs)
    O = measure.load_metrics(ours_dirs)
    ms, mo = _meta(stock_dirs), _meta(ours_dirs)
    ctx = {"edition": mo.get("edition", ""),
           "variant_gb": ram_variant_gb(median(O.get("ram.idle.mem_total_kb", [])))}
    # a limit for one edition or RAM variant is dropped when ours' is not known: say so, and give no PASS
    unscoped = sorted({"edition" for t in targets if t.edition and ctx["edition"] not in ("lite", "full")} |
                      {"RAM variant" for t in targets if t.variant_gb and not ctx["variant_gb"]})
    targets = [t for t in targets if t.applies(ctx)]
    lines = ["# Release criteria: stock Thor firmware vs ours", ""]
    lines.append("| | stock | ours |")
    lines.append("|---|---|---|")
    for key, label in (("profile", "profile"), ("edition", "edition"), ("launcher", "HOME package"),
                       ("menu", "Thor menu package"), ("game_name", "game"), ("time", "measured")):
        lines.append("| %s | %s | %s |" % (label, ms.get(key, "-") or "-", mo.get(key, "-") or "-"))
    fp = lambda m: (m.get("props") or {}).get("ro.build.fingerprint", "-")
    lines.append("| build | `%s` | `%s` |" % (fp(ms), fp(mo)))
    vs = ram_variant_gb(median(S.get("ram.idle.mem_total_kb", [])))
    lines.append("| RAM variant | %s | %s |" % ("%s GB" % vs if vs else "-",
                                               "%s GB" % ctx["variant_gb"] if ctx["variant_gb"] else "-"))
    lines.append("")
    lines.append("Each figure is the median of the runs; spread is (max - min) / median; p is a two-sided exact "
                 "Mann-Whitney U test of stock against ours (below %.2f: the difference is not run-to-run noise)."
                 % alpha)
    lines.append("")
    lines.append("Runs and what they can show: an exact rank test of n stock against m ours runs cannot give a p "
                 "below 2 / C(n+m, n): 3 vs 3: 0.100 (no difference can ever count as real), 5 vs 5: 0.008. "
                 "*detectable* is an estimate of the smallest difference of typical values these runs could tell "
                 "from noise (two-sided 0.05, 80 % power, from the runs' own spread); a change smaller than it "
                 "that a target needs is not settled by these runs. '-': not detectable at all with these counts.")
    lines.append("")
    quick = [k for k, d in (("stock", stock_dirs), ("ours", ours_dirs)) if _quick(d)]
    if quick:
        lines.append("**Quick mode (3 runs) on %s: a first look, not a release verdict.**" % " and ".join(quick))
        lines.append("")

    results = []  # per target evaluation
    used = set()
    all_metrics = sorted(set(S) | set(O))
    for title, pat in SECTIONS:
        ms_ = [m for m in all_metrics if fnmatch.fnmatchcase(m, pat) and m not in used]
        if not ms_:
            continue
        lines += ["## " + title, "",
                  "| metric | stock median | ours median | change | stock spread | ours spread | n | p | detectable | target | result |",
                  "|---|---:|---:|---:|---:|---:|---|---:|---:|---|---|"]
        for m in ms_:
            used.add(m)
            ds, do = describe(S.get(m, [])), describe(O.get(m, []))
            _, p = mann_whitney(S.get(m, []), O.get(m, []))
            tgt_parts, res_parts = [], []
            for t in [t for t in targets if t.matches(m)]:
                sv, ov = _stat(S.get(m, []), t.stat), _stat(O.get(m, []), t.stat)
                ok, bound = t.evaluate(sv, ov)
                txt = "%s%s %s%s" % ("goal: " if t.level == "goal" else "", t.rule, _fmt(t.value),
                                     "" if t.stat == "median" else " (%s)" % t.stat)
                if bound is not None and t.rule not in ("max", "min"):
                    txt += (" (<= %s)" if t.rule in ("reduce_pct", "reduce_by", "not_worse") else " (>= %s)") % \
                        _fmt(bound)
                tgt_parts.append(txt)
                if t.level == "goal":
                    res_parts.append("no data" if ok is None else "goal met" if ok else "goal not met")
                else:
                    res_parts.append(("NO DATA" if ok is None else "PASS" if ok else "FAIL") +
                                     ("" if t.gate else " (info)"))
                results.append({"metric": m, "target": t, "ok": ok, "stock": sv, "ours": ov, "p": p})
            tgt_txt, res_txt = "; ".join(tgt_parts), "; ".join(res_parts)
            ch = ""
            if ds.get("n") and do.get("n") and ds["median"]:
                ch = "%+.1f%%" % (100.0 * (do["median"] - ds["median"]) / abs(ds["median"]))
            sp = lambda d: ("%.0f%%" % d["spread_pct"]) if d.get("spread_pct") is not None else "-"
            mdd = min_detectable(S.get(m, []), O.get(m, []), alpha)
            det = "-"
            if mdd is not None:
                det = _fmt(mdd, _unit(m)) + (" (%.0f%%)" % (100.0 * mdd / abs(ds["median"])) if ds.get("median") else "")
            lines.append("| `%s` | %s | %s | %s | %s | %s | %s/%s | %s | %s | %s | %s |" % (
                m, _fmt(ds.get("median"), _unit(m)), _fmt(do.get("median"), _unit(m)), ch, sp(ds), sp(do),
                ds.get("n", 0), do.get("n", 0), ("%.3f" % p) if p is not None else "-", det, tgt_txt, res_txt))
            for r in results:
                if r["metric"] == m and "mdd" not in r:
                    r["mdd"] = mdd
        lines.append("")

    # targets with no metric at all on either side: the criterion was not measured
    for t in targets:
        if not any(t.matches(m) for m in all_metrics):
            results.append({"metric": t.pattern, "target": t, "ok": None, "stock": None, "ours": None, "p": None})

    # parity
    ps, po = _parity_results(stock_dirs), _parity_results(ours_dirs)
    regressions, unknown = [], []
    if ps or po:
        rows, regressions, unknown = PY.compare(ps, po)
        lines += ["## Feature parity", "",
                  "Regressions: **%d**; parity rows not established on both sides: **%d**." %
                  (len(regressions), len(unknown)), "",
                  "| id | scope | area | feature | stock | ours | |", "|---|---|---|---|---|---|---|"]
        for r in rows:
            flag = "REGRESSION" if r["id"] in regressions else ("open" if r["id"] in unknown else "")
            # a "|" in a checklist cell would end the Markdown cell early and shift the row's columns
            lines.append("| `%s` | %s | %s | %s | %s | %s | %s |" % tuple(
                str(c).replace("|", "\\|") for c in (r["id"], r["scope"], r["area"], r["feature"],
                                                      r["stock"], r["ours"], flag)))
        lines.append("")
    else:
        lines += ["## Feature parity", "", "No parity results (run `bench parity` on both firmwares).", ""]

    gated = [r for r in results if r["target"].gate]
    failed = [r for r in gated if r["ok"] is False]
    missing = [r for r in gated if r["ok"] is None]
    goals_missed = [r for r in results if r["target"].level == "goal" and r["ok"] is False]
    noisy = [r for r in gated if r["ok"] and r["target"].rule in ("reduce_pct", "reduce_by", "increase_pct")
             and (r["p"] is None or r["p"] >= alpha)]
    small_n = sorted({r["metric"] for r in results if r["stock"] is not None and r["ours"] is not None and
                      r.get("mdd") is None})
    mixed = [(k, x) for k, d in (("stock", stock_dirs), ("ours", ours_dirs)) for x in _mixed(d)]
    # one firmware against itself (the stock profile run on ours, or the wrong results globbed): no comparison
    fps = lambda dirs: {(m.get("props") or {}).get("ro.build.fingerprint") for m in _metas(dirs)} - {None, ""}
    same = sorted(fps(stock_dirs) & fps(ours_dirs))
    # two Thors of different RAM: every RAM figure differs for that reason alone
    variants = (vs, ctx["variant_gb"]) if vs and ctx["variant_gb"] and vs != ctx["variant_gb"] else None
    verdict = "PASS"
    if failed or regressions:
        verdict = "FAIL"
    elif missing or unknown or (not ps and not po) or quick or mixed or unscoped or same or variants:
        verdict = "INCOMPLETE"  # quick: 3 runs are a first look, never a release (RELEASE.md asks for exit 0)
    lines += ["## Verdict: **%s**" % verdict, ""]
    for x in unscoped:
        lines.append("Ours' %s is not known (%s), so the limits for one %s were not applied: no PASS." %
                     (x, "meta.json's edition is %r: set [device] edition = lite or full in the profile" %
                      ctx["edition"] if x == "edition" else
                      "no ram.idle.mem_total_kb", x))
    for k, x in mixed:
        lines.append("The %s directories differ in %s: their runs are pooled as one firmware, so no PASS." %
                     (k, x))
    if variants:
        lines.append("Stock was measured on a %s GB Thor and ours on a %s GB one: the RAM figures do not compare, "
                     "so no PASS." % variants)
    if same:
        lines.append("Stock and ours were measured on the same build (%s): not a comparison, so no PASS." %
                     ", ".join(same))
    if failed:
        lines.append("Failed criteria: " + ", ".join("`%s`" % r["metric"] for r in failed) + ".")
    if regressions:
        lines.append("Feature regressions: " + ", ".join("`%s`" % r for r in regressions) + ".")
    if missing:
        lines.append("Not measured on one or both sides: " + ", ".join("`%s`" % r["metric"] for r in missing) + ".")
    if quick and not (failed or regressions):
        lines.append("Measured with --quick on %s: measure again without it for a verdict." % " and ".join(quick))
    if unknown:
        lines.append("Parity rows to settle by hand: " + ", ".join("`%s`" % r for r in unknown) + ".")
    if goals_missed:
        lines.append("Goals not met (not release blockers): " +
                     ", ".join("`%s` (%s %g)" % (r["metric"], r["target"].rule, r["target"].value)
                               for r in goals_missed) + ".")
    if noisy:
        lines.append("Passed, but not separable from noise at p < %.2f with these runs (add runs): %s." % (
            alpha, ", ".join("`%s`" % r["metric"] for r in noisy)))
    if small_n:
        lines.append("Too few runs to detect any difference (fewer than 5 a side, or a side with one value): %s." %
                     ", ".join("`%s`" % m for m in small_n))
    lines.append("")
    return "\n".join(lines) + "\n", {"verdict": verdict, "failed": [r["metric"] for r in failed],
                                     "missing": [r["metric"] for r in missing], "regressions": regressions,
                                     "unknown": unknown, "noisy": [r["metric"] for r in noisy], "too_few_runs": small_n}
