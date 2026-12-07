"""Parity runner: reads parity.tsv, runs each automatable check over adb, asks the person for the rest, and
writes parity-results.tsv into the results directory.

parity.tsv format (tab-separated, UTF-8; lines starting with # and blank lines are ignored; the first
non-comment line is the header and names the columns, so columns can be added later):

  id       stable identifier, [a-z0-9_.-]+, never reused (docs/gaming-lineage/parity.md refers to rows by it)
  scope    parity   a capability of the stock Thor that ours must keep (a failure on ours is a regression)
           addition something only ours has (reported, never a regression)
           info     recorded for the report, no pass/fail meaning
  area     grouping for the report (display, input, menu, power, ...)
  feature  one line, what a person would check
  mode     adb      the check command decides
           manual   a person decides (the harness prints feature + note and asks)
           both     the check runs first (its output is shown), then a person confirms
  check    a device shell command (adb shell); ${section.key} is the profile's value (${packages.menu}),
           ${launcher} the HOME package found on the device. Empty for manual rows.
  expect   how the check's output decides: rc0 | nonempty | contains:TEXT | regex:RE | equals:TEXT |
           lines>=N | not:<one of the others>. Empty = rc0.
  note     what to look at for a manual check, or why the check is what it is

Statuses written: pass, fail, error (the check could not run), skip (the person skipped it, the row has
nothing to check on this side, or the check names a profile value that is unset or empty: detail "no value in
the profile for ${section.key}", and compare() lists such a stock row as unknown rather than settled), pending (manual, not answered: --non-interactive).
"""

import csv
import io
import os
import re
import sys

COLUMNS = ["id", "scope", "area", "feature", "mode", "check", "expect", "note"]
SCOPES = ("parity", "addition", "info")
MODES = ("adb", "manual", "both")


class ParityFormatError(ValueError):
    pass


def load_parity(path_or_text, is_text=False):
    if is_text:
        text = path_or_text
    else:
        with open(path_or_text, encoding="utf-8") as f:
            text = f.read()
    lines = [l for l in text.splitlines() if l.strip() and not l.lstrip().startswith("#")]
    if not lines:
        return []
    header = lines[0].split("\t")
    missing = [c for c in COLUMNS if c not in header]
    if missing:
        raise ParityFormatError("parity.tsv header lacks: " + ", ".join(missing))
    rows, ids = [], set()
    for n, line in enumerate(lines[1:], 2):
        vals = line.split("\t")
        if len(vals) > len(header):
            raise ParityFormatError("row %d has %d fields, header has %d (a tab inside a field?)" %
                                    (n, len(vals), len(header)))
        vals += [""] * (len(header) - len(vals))
        r = dict(zip(header, (v.strip() for v in vals)))
        if not re.fullmatch(r"[a-z0-9_.-]+", r["id"]):
            raise ParityFormatError("bad id on row %d: %r" % (n, r["id"]))
        if r["id"] in ids:
            raise ParityFormatError("duplicate id " + r["id"])
        ids.add(r["id"])
        if r["scope"] not in SCOPES:
            raise ParityFormatError("row %s: scope must be one of %s" % (r["id"], SCOPES))
        if r["mode"] not in MODES:
            raise ParityFormatError("row %s: mode must be one of %s" % (r["id"], MODES))
        if r["mode"] in ("adb", "both") and not r["check"]:
            raise ParityFormatError("row %s: mode %s needs a check" % (r["id"], r["mode"]))
        validate_expect(r["expect"], r["id"])
        rows.append(r)
    return rows


def validate_expect(expect, rid="?"):
    e = expect
    while e.startswith("not:"):
        e = e[4:]
    if e in ("", "rc0", "nonempty"):
        return
    if re.match(r"^(contains|equals):.+", e):
        return
    if e.startswith("regex:"):
        try:
            re.compile(e[6:])
        except re.error as x:
            raise ParityFormatError("row %s: bad regex: %s" % (rid, x))
        return
    if re.fullmatch(r"lines>=\d+", e):
        return
    raise ParityFormatError("row %s: unknown expect %r" % (rid, expect))


def judge(expect, rc, out):
    if expect.startswith("not:"):
        return not judge(expect[4:], rc, out)
    if expect in ("", "rc0"):
        return rc == 0
    if expect == "nonempty":
        return out.strip() != ""
    if expect.startswith("contains:"):
        return expect[9:] in out
    if expect.startswith("equals:"):
        return out.strip() == expect[7:]
    if expect.startswith("regex:"):
        return re.search(expect[6:], out, re.M) is not None
    m = re.fullmatch(r"lines>=(\d+)", expect)
    if m:
        return len([l for l in out.splitlines() if l.strip()]) >= int(m.group(1))
    raise ValueError(expect)


NO_VALUE = "no value in the profile for "


def expand(check, variables):
    """Substitutes ${section.key}. A key the profile lacks, or leaves empty (stock.ini's "menu =" until someone
    finds AYN's package), raises KeyError: "pm path " with nothing after it must not run and decide the row."""
    def rep(m):
        k = m.group(1)
        if k not in variables or not str(variables[k] or "").strip():
            raise KeyError(k)
        return str(variables[k]).strip()
    return re.sub(r"\$\{([A-Za-z0-9_.]+)\}", rep, check)


def run_parity(rows, adb, variables, ask=None, log=None, only=None):
    """ask(row, check_output) -> 'pass' | 'fail' | 'skip' | None (None = pending). Returns result dicts."""
    log = log or (lambda s: sys.stderr.write(s + "\n"))
    results = []
    for r in rows:
        if only and not any(re.fullmatch(o.replace("*", ".*"), r["id"]) for o in only):
            continue
        status, detail, out = None, "", ""
        if r["mode"] in ("adb", "both"):
            try:
                cmd = expand(r["check"], variables)
            except KeyError as k:
                cmd = None
                status, detail = "skip", NO_VALUE + "${%s}" % k.args[0]
            if cmd is not None:
                if re.search(r"\$\{", cmd):
                    status, detail = "error", "unexpanded placeholder"
                else:
                    try:
                        rc, out = adb.shell_rc(cmd, timeout=120)
                        ok = judge(r["expect"], rc, out)
                        status = "pass" if ok else "fail"
                        detail = "rc=%d %s" % (rc, _short(out))
                    except Exception as x:  # adb gone, timeout
                        status, detail = "error", str(x)
        if r["mode"] in ("manual", "both") and status not in ("skip", "error"):
            answer = ask(r, out) if ask else None
            if answer is None:
                status = "pending" if r["mode"] == "manual" or status is None else status + "+pending"
            else:
                if r["mode"] == "both" and status == "fail" and answer == "pass":
                    detail += " (check failed, person says it works)"
                status = answer
        log("  %-8s %-28s %s%s" % (status, r["id"], r["feature"],
                                   " (%s)" % detail if detail.startswith(NO_VALUE) else ""))
        results.append({"id": r["id"], "scope": r["scope"], "area": r["area"], "feature": r["feature"],
                        "status": status, "detail": detail})
    return results


def _short(s, n=160):
    s = " ".join(s.split())
    return s if len(s) <= n else s[:n] + "..."


def interactive_ask(stream_in=None, stream_out=None):
    sin = stream_in or sys.stdin
    sout = stream_out or sys.stderr

    def ask(row, out):
        sout.write("\n[%s] %s\n" % (row["id"], row["feature"]))
        if row.get("note"):
            sout.write("    " + row["note"] + "\n")
        if out:
            sout.write("    check output: " + _short(out, 400) + "\n")
        while True:
            sout.write("    works? [y]es / [n]o / [s]kip / [p]ending: ")
            sout.flush()
            a = sin.readline().strip().lower()
            if a in ("y", "yes"):
                return "pass"
            if a in ("n", "no"):
                return "fail"
            if a in ("s", "skip"):
                return "skip"
            if a in ("p", ""):
                return None
    return ask


def write_results(results, path):
    with open(path, "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["id", "scope", "area", "feature", "status", "detail"])
        for r in results:
            w.writerow([r[k] for k in ("id", "scope", "area", "feature", "status", "detail")])


def read_results(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def _no_value(r):
    """A row skipped because the profile had no value for its check: not established, not a choice to skip."""
    return bool(r) and r["status"] == "skip" and (r.get("detail") or "").startswith(NO_VALUE)


def compare(stock, ours):
    """Rows by id with both sides' status, and the regressions: scope parity, passing on stock, not passing on
    ours. 'unknown' collects parity rows whose ours status is pending/error/missing (they block a release until
    answered, but are not called regressions)."""
    s = {r["id"]: r for r in stock}
    o = {r["id"]: r for r in ours}
    rows, regressions, unknown = [], [], []
    for rid in list(s) + [i for i in o if i not in s]:
        a, b = s.get(rid), o.get(rid)
        ref = a or b
        sa = a["status"] if a else "missing"
        sb = b["status"] if b else "missing"
        rows.append({"id": rid, "scope": ref["scope"], "area": ref["area"], "feature": ref["feature"],
                     "stock": sa, "ours": sb})
        if ref["scope"] != "parity":
            continue
        if sa == "pass" and sb == "fail":
            regressions.append(rid)
        elif sa == "pass" and sb != "pass":
            unknown.append(rid)  # pending, error, skip, missing on ours
        elif (sa not in ("pass", "fail", "skip") or _no_value(a)) and sb != "pass":
            unknown.append(rid)  # stock not established and ours not passing: someone has to look
    return rows, regressions, unknown
