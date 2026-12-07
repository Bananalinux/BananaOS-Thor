"""Statistics, action recipes, the parity runner, targets and the report: no device."""
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
BENCH = os.path.dirname(HERE)
sys.path.insert(0, BENCH)

from benchlib import actions as A  # noqa: E402
from benchlib import parse as P  # noqa: E402
from benchlib import htmlreport  # noqa: E402
from benchlib import parity as PY  # noqa: E402
from benchlib import report  # noqa: E402
from benchlib.adb import AdbError, FakeAdb  # noqa: E402
from benchlib.config import Profile, Target, TargetsError, load_targets, ram_variant_gb  # noqa: E402
from benchlib import stats as S  # noqa: E402
from benchlib.stats import describe, mann_whitney, percentile  # noqa: E402


def fx(name):
    with open(os.path.join(HERE, "fixtures", name)) as f:
        return f.read()


class Stats(unittest.TestCase):
    def test_percentile(self):
        self.assertEqual(percentile([1, 2, 3, 4], 50), 2.5)
        self.assertEqual(percentile([5], 99), 5.0)
        self.assertIsNone(percentile([], 50))
        self.assertAlmostEqual(percentile(list(range(101)), 90), 90.0)

    def test_describe(self):
        d = describe([10, 12, 11, 30])
        self.assertEqual(d["median"], 11.5)
        self.assertAlmostEqual(d["spread_pct"], 100 * 20 / 11.5)
        self.assertEqual(describe([])["n"], 0)

    def test_mann_whitney_exact(self):
        # complete separation with 5 vs 5: p = 2 / C(10,5) = 2/252
        u, p = mann_whitney([1, 2, 3, 4, 5], [6, 7, 8, 9, 10])
        self.assertEqual(u, 0)
        self.assertAlmostEqual(p, 2 / 252.0)
        _, p = mann_whitney([1, 3, 5, 7, 9], [2, 4, 6, 8, 10])
        self.assertGreater(p, 0.5)
        # 3 vs 3 can never reach p < 0.05 (2/20 = 0.1): the report then says "add runs"
        _, p = mann_whitney([1, 2, 3], [4, 5, 6])
        self.assertAlmostEqual(p, 0.1)

    def test_min_p_and_detectable(self):
        self.assertAlmostEqual(S.mw_min_p(3, 3), 0.1)
        self.assertAlmostEqual(S.mw_min_p(5, 5), 2 / 252.0)
        self.assertIsNone(S.min_detectable([1, 2, 3], [1, 2, 3]))  # 3 vs 3 can never reach 0.05
        # sd 1.58 each side, n 5: (2.306 + 0.889) * sqrt(2.5/5 * 2) = 3.195
        self.assertAlmostEqual(S.min_detectable([1, 2, 3, 4, 5], [2, 3, 4, 5, 6]), 3.195, places=3)

    def test_mann_whitney_matches_brute_force_permutations(self):
        # the reference: every split of the pooled values into n1 and n2, U recounted, two-sided by distance from
        # n1 * n2 / 2. With ties the tie-free table gives too small a p (e.g. [4, 2] vs [1, 2]: 1/3 instead of 2/3).
        import itertools
        import random

        def u_of(a, b):
            return sum(1 if x > y else 0.5 if x == y else 0 for x in a for y in b)

        def reference(xs, ys):
            pool, n1 = xs + ys, len(xs)
            mu = n1 * len(ys) / 2.0
            far = abs(u_of(xs, ys) - mu)
            hit = total = 0
            for idx in itertools.combinations(range(len(pool)), n1):
                a = [pool[i] for i in idx]
                b = [pool[i] for i in range(len(pool)) if i not in idx]
                total += 1
                hit += abs(u_of(a, b) - mu) >= far - 1e-9
            return hit / float(total)

        self.assertAlmostEqual(mann_whitney([4, 2], [1, 2])[1], 2 / 3.0)
        rnd = random.Random(7)
        for _ in range(150):
            xs = [rnd.choice([rnd.randint(0, 4), rnd.uniform(0, 5)]) for _ in range(rnd.randint(1, 6))]
            ys = [rnd.choice([rnd.randint(1, 5), rnd.uniform(0, 5)]) for _ in range(rnd.randint(1, 6))]
            u, p = mann_whitney(xs, ys)
            self.assertEqual(u, u_of(xs, ys))
            self.assertAlmostEqual(p, reference(xs, ys), msg="%r vs %r" % (xs, ys))
        # all values equal: nothing to tell apart
        self.assertEqual(mann_whitney([3, 3, 3], [3, 3, 3])[1], 1.0)
        # None (a run that did not measure) is ignored, also by min_detectable's counts
        self.assertEqual(mann_whitney([1, None, 2], [5, 6]), mann_whitney([1, 2], [5, 6]))
        self.assertIsNone(S.min_detectable([1, 2, None, None, None], [4, 5, 6, 7, 8]))

    def test_mann_whitney_large_uses_normal(self):
        _, p = mann_whitney(list(range(30)), list(range(100, 130)))
        self.assertLess(p, 1e-6)


DEVICES = P.parse_getevent_p(fx("getevent_p.txt"))
ALIASES = {"pad": "Odin Controller", "gpio": "gpio-keys", "touch_top": "goodix"}


class Actions(unittest.TestCase):
    def test_parse_and_anchor(self):
        st = A.parse_action("key:KEY_F24@gpio; sleep:0.6; hat:down@pad*2/0.2; !key:BTN_A@pad")
        self.assertEqual([s.kind for s in st], ["key", "sleep", "hat", "key"])
        self.assertEqual((st[2].repeat, st[2].gap), (2, 0.2))
        self.assertTrue(st[3].anchor)
        self.assertFalse(st[0].anchor)
        st = A.parse_action("sleep:1; keyevent:KEYCODE_HOME")
        self.assertTrue(st[1].anchor)  # first non-sleep step by default

    def test_sh_keeps_star(self):
        st = A.parse_action("sh:ls /sdcard/*2")
        self.assertEqual((st[0].arg, st[0].repeat), ("ls /sdcard/*2", 1))

    def test_compile_key(self):
        script, anchor = A.compile_action(A.parse_action("key:KEY_HOME@pad"), ALIASES, DEVICES)
        self.assertIn("sendevent /dev/input/event4 1 102 1", script)
        self.assertIn("sendevent /dev/input/event4 1 102 0", script)
        self.assertIn('echo "BENCH_MARK $(date +%s%N) 0"', script)
        self.assertEqual(anchor, {"index": 0, "kind": "key", "path": "/dev/input/event4", "type": 1, "code": 102,
                                  "value": 1})

    def test_compile_hat_tap_repeat(self):
        script, anchor = A.compile_action(A.parse_action("hat:right@pad*3/0.1; tap:100,200"), ALIASES, DEVICES)
        self.assertEqual(script.count("sendevent /dev/input/event4 3 16 1"), 3)
        self.assertEqual(script.count("sleep 0.1"), 2)
        self.assertIn("sendevent /dev/input/event1 3 53 100", script)
        self.assertEqual((anchor["type"], anchor["code"], anchor["value"]), (3, 0x10, 1))

    def test_compile_java_steps(self):
        script, anchor = A.compile_action(A.parse_action("keyevent:KEYCODE_HOME; am:-W -n a/.B"), {}, [])
        self.assertIn("input keyevent KEYCODE_HOME", script)
        self.assertIn("am start -W -n a/.B", script)
        self.assertIsNone(anchor["type"])

    def test_errors(self):
        with self.assertRaises(A.ActionError):
            A.compile_action(A.parse_action("key:KEY_HOME@nosuch"), ALIASES, DEVICES)
        with self.assertRaises(A.ActionError):
            A.parse_action("bogus:1")
        with self.assertRaises(A.ActionError):
            A.key_code("KEY_NOPE")

    def test_find_anchor_event(self):
        ev = P.parse_getevent_t(fx("getevent_t.txt"))
        anchor = {"index": 0, "kind": "key", "path": "/dev/input/event4", "type": 1, "code": 102, "value": 1}
        offset_ms = 1765048800123 - 701000  # wall - mono
        mark = 1234490000000 + int(offset_ms * 1e6)  # the mark 10 ms before the event, on the wall clock
        self.assertEqual(A.find_anchor_event(ev, anchor, mark, offset_ms), 1234500000000)
        far = 1234000000000 + int(offset_ms * 1e6) - 5 * 10 ** 9  # 5 s too early: outside the window
        self.assertIsNone(A.find_anchor_event(ev, anchor, far, offset_ms))
        manual = {"kind": "manual", "path": None, "type": 1, "code": None, "value": 1}
        self.assertEqual(A.find_anchor_event(ev, manual, None, None), 1234500000000)

    def test_marks(self):
        self.assertEqual(A.parse_marks("BENCH_MARK 5 0\nx\nBENCH_MARK 7 0\nBENCH_MARK 9 2\n"), {0: [5, 7], 2: [9]})


class Parity(unittest.TestCase):
    def test_shipped_checklist_is_valid(self):
        rows = PY.load_parity(os.path.join(BENCH, "parity.tsv"))
        self.assertGreater(len(rows), 40)
        self.assertTrue(all(r["scope"] in PY.SCOPES for r in rows))

    def test_format_errors(self):
        hdr = "\t".join(PY.COLUMNS) + "\n"
        for bad in ("x\tparity\ta\tf\tadb\t\t\t\n",  # adb without a check
                    "x\tnope\ta\tf\tmanual\t\t\t\n",  # scope
                    "X\tparity\ta\tf\tmanual\t\t\t\n",  # id
                    "x\tparity\ta\tf\tadb\ttrue\tregex:(\t\n"):  # regex
            with self.assertRaises(PY.ParityFormatError):
                PY.load_parity(hdr + bad, is_text=True)
        with self.assertRaises(PY.ParityFormatError):
            PY.load_parity(hdr + "a\tparity\ta\tf\tmanual\t\t\t\n" * 2, is_text=True)

    def test_judge(self):
        self.assertTrue(PY.judge("", 0, ""))
        self.assertFalse(PY.judge("rc0", 1, "x"))
        self.assertTrue(PY.judge("contains:mtp", 0, "mtp,adb"))
        self.assertTrue(PY.judge("not:contains:package:", 1, ""))
        self.assertTrue(PY.judge("lines>=2", 0, "a\nb\n\n"))
        self.assertTrue(PY.judge("regex:^[2-9]", 0, "2\n"))

    def test_run_and_compare(self):
        text = "\t".join(PY.COLUMNS) + "\n" + "\n".join([
            "menu.installed\tparity\tmenu\tmenu app\tadb\tpm path ${packages.menu}\tcontains:package:\t",
            "net.wifi\tparity\tnet\twifi\tadb\tcmd wifi status\tregex:Wifi is enabled\t",
            "audio.spk\tparity\taudio\tspeakers\tmanual\t\t\t",
            "home.x\tinfo\thome\tx\tadb\techo ${launcher}\tcontains:org.hypnos.launcher\t",
            "add.y\taddition\tx\ty\tmanual\t\t\t"]) + "\n"
        rows = PY.load_parity(text, is_text=True)
        prof = Profile(text="[packages]\nmenu = org.hypnos.thormenu\n")
        v = prof.vars()
        v["launcher"] = "org.hypnos.launcher"
        ours = FakeAdb([(r"pm path org\.hypnos\.thormenu", "FAIL"), (r"cmd wifi status", "Wifi is enabled\n"),
                        (r"echo org.hypnos.launcher", "org.hypnos.launcher\n")])
        res_o = PY.run_parity(rows, ours, v, ask=lambda r, o: "pass", log=lambda s: None)
        st = {r["id"]: r["status"] for r in res_o}
        self.assertEqual(st, {"menu.installed": "fail", "net.wifi": "pass", "audio.spk": "pass", "home.x": "pass",
                              "add.y": "pass"})
        self.assertIn("pm path org.hypnos.thormenu", ours.calls)
        stock = FakeAdb([(r"pm path", "package:/system/app/M/M.apk\n"), (r"cmd wifi status", "Wifi is enabled\n")])
        res_s = PY.run_parity(rows, stock, v, ask=None, log=lambda s: None)  # non-interactive
        self.assertEqual({r["id"]: r["status"] for r in res_s}["audio.spk"], "pending")
        rows_c, regressions, unknown = PY.compare(res_s, res_o)
        self.assertEqual(regressions, ["menu.installed"])
        self.assertEqual(unknown, [])  # stock pending, ours pass: nothing to settle
        self.assertEqual(len(rows_c), 5)

    def test_adb_error_is_an_open_row_not_a_result(self):
        # a hung or lost device must not decide a check either way, least of all a "not:" one
        row = "h.x\taddition\th\tx\tadb\tpm path a\tnot:contains:package:\t\n"
        rows = PY.load_parity("\t".join(PY.COLUMNS) + "\n" + row, is_text=True)

        class Hung(FakeAdb):
            def shell_rc(self, command, timeout=120):
                raise AdbError("timed out after 120s: adb shell pm path a")
        res = PY.run_parity(rows, Hung(), {}, log=lambda s: None)
        self.assertEqual(res[0]["status"], "error")
        self.assertIn("timed out", res[0]["detail"])

    def test_missing_variable_skips(self):
        rows = PY.load_parity("\t".join(PY.COLUMNS) + "\nz\tparity\ta\tf\tadb\techo ${nope.x}\t\t\n", is_text=True)
        res = PY.run_parity(rows, FakeAdb(), {}, log=lambda s: None)
        self.assertEqual(res[0]["status"], "skip")

    def test_empty_profile_value_is_no_value_not_a_failure(self):
        # stock.ini ships "menu =" until AYN's package is known: "pm path " must not run and fail the row
        rows = PY.load_parity("\t".join(PY.COLUMNS) +
                              "\nmenu.installed\tparity\tmenu\tf\tadb\tpm path ${packages.menu}\tcontains:package:\t\n",
                              is_text=True)
        for v in ({"packages.menu": ""}, {"packages.menu": "  "}, {}):
            adb = FakeAdb([(r"pm path", "Error: no package specified\n")])
            logged = []
            res = PY.run_parity(rows, adb, v, log=logged.append)
            self.assertEqual(res[0]["status"], "skip")
            self.assertEqual(res[0]["detail"], "no value in the profile for ${packages.menu}")
            self.assertEqual(adb.calls, [])
            self.assertIn("no value in the profile", logged[0])
        stock = PY.run_parity(rows, FakeAdb(), {"packages.menu": ""}, log=lambda s: None)
        ours = PY.run_parity(rows, FakeAdb([(r"pm path", "package:/x.apk\n")]), {"packages.menu": "a.b"},
                             log=lambda s: None)
        _, regressions, unknown = PY.compare(stock, ours)
        self.assertEqual((regressions, unknown), ([], []))  # ours passes: nothing to settle
        ours = PY.run_parity(rows, FakeAdb([(r"pm path", "")]), {"packages.menu": "a.b"}, log=lambda s: None)
        _, regressions, unknown = PY.compare(stock, ours)
        self.assertEqual((regressions, unknown), ([], ["menu.installed"]))  # stock not established
        # a person's own skip on stock still settles the row
        mine = [dict(stock[0], detail="")]
        self.assertEqual(PY.compare(mine, ours)[2], [])

    def test_results_roundtrip(self):
        d = tempfile.mkdtemp()
        try:
            res = [{"id": "a", "scope": "parity", "area": "x", "feature": "f", "status": "pass", "detail": "rc=0"}]
            PY.write_results(res, os.path.join(d, "r.tsv"))
            self.assertEqual(PY.read_results(os.path.join(d, "r.tsv"))[0]["status"], "pass")
        finally:
            shutil.rmtree(d)


class Targets(unittest.TestCase):
    def test_rules(self):
        self.assertEqual(Target("m", "reduce_pct", 25).evaluate(1000, 750), (True, 750))
        self.assertEqual(Target("m", "reduce_pct", 25).evaluate(1000, 751)[0], False)
        self.assertEqual(Target("m", "reduce_by", 300).evaluate(1000, 700), (True, 700))
        self.assertEqual(Target("m", "not_worse", 0).evaluate(10, 10.0)[0], True)
        self.assertEqual(Target("m", "max", 150).evaluate(None, 151)[0], False)
        self.assertEqual(Target("m", "reduce_pct", 25).evaluate(None, 1), (None, None))
        self.assertEqual(Target("m", "max", 1).evaluate(5, None), (None, None))

    def test_conditions(self):
        t = Target("m", "max", 1, edition="lite", variant_gb="12")
        self.assertTrue(t.applies({"edition": "lite", "variant_gb": 12}))
        self.assertFalse(t.applies({"edition": "full", "variant_gb": 12}))
        self.assertFalse(t.applies({"edition": "lite", "variant_gb": 16}))
        self.assertFalse(Target("m", "max", 1, level="goal").gate)

    def test_variant(self):
        self.assertEqual(ram_variant_gb(11633384), 12)
        self.assertEqual(ram_variant_gb(7500000), 8)
        self.assertEqual(ram_variant_gb(15500000), 16)
        self.assertIsNone(ram_variant_gb(None))

    def test_shipped_targets_load(self):
        ts = load_targets(os.path.join(BENCH, "configs", "targets.ini"))
        pats = [t.pattern for t in ts]
        self.assertIn("ram.idle.dumpsys_used_ram_kb", pats)
        self.assertEqual(pats.count("timing.home.frame_ms"), 2)
        lim = [t for t in ts if t.pattern == "ram.idle.dumpsys_used_ram_kb" and t.level == "limit"
               and t.edition == "lite" and t.rule == "reduce_by"][0]
        self.assertEqual(lim.value, 350 * 1024)

    def test_misspelt_values_are_errors_not_dropped_limits(self):
        d = tempfile.mkdtemp()
        try:
            for body, msg in (("rule = max 1\ngate = yse\n", "gate must be yes or no"),
                              ("rule = max 1\nedition = lte\n", "edition must be lite or full"),
                              ("rule = max 1\nvariant_gb = 12GB\n", "variant_gb must be"),
                              ("rule = max 1\nlevel = goals\n", "level must be"),
                              ("rule = max 1\nstat = meadian\n", "stat must be"),
                              ("rule = max\n", "needs a number"),
                              ("rule = max 1.5x\n", "needs a number"),
                              ("rule = maximum 1\n", "unknown rule"),
                              ("rule = max 1\nedtion = lite\n", "unknown key.s. edtion"),
                              ("rule = max 1\n[targt n]\nrule = max 1\n", "\\[targt n\\] is not a"),
                              ("rule = max 1\n[target ]\nrule = max 1\n", "is not a")):
                p = os.path.join(d, "t.ini")
                with open(p, "w") as f:
                    f.write("[target m]\n" + body)
                with self.subTest(body=body), self.assertRaisesRegex(TargetsError, msg):
                    load_targets(p)
            with open(p, "w") as f:
                f.write("# every limit commented out\n")
            with self.assertRaisesRegex(TargetsError, "no \\[target"):
                load_targets(p)
            with open(p, "w") as f:
                f.write("[target m]\nrule = max 1\ngate = No\nstat = p90\nedition = lite\nvariant_gb = 12\n")
            t = load_targets(p)[0]
            self.assertEqual((t.gate, t.stat, t.edition, t.variant_gb, t.value), (False, "p90", "lite", "12", 1.0))
        finally:
            shutil.rmtree(d)


class Profiles(unittest.TestCase):
    def test_shipped_profiles(self):
        for name in ("stock", "ours"):
            p = Profile(os.path.join(BENCH, "configs", name + ".ini"))
            self.assertEqual(p.label, name)
            self.assertEqual(p.get("game", "package"), "org.ppsspp.ppsspp")  # from common.ini
            self.assertEqual(p.getint("protocol", "ram_runs"), 5)
            A.parse_action(p.get("actions", "menu_open"))
            A.parse_action(p.get("actions", "scroll"))
        self.assertEqual(Profile(os.path.join(BENCH, "configs", "ours.ini")).get("device", "edition"), "lite")

    def test_expand(self):
        p = Profile(text="[game]\npackage = a.b\n[actions]\nresume = am:-n ${game.package}/.X\n")
        self.assertEqual(p.get("actions", "resume"), "am:-n a.b/.X")


def write_run(d, metrics, meta=None, parity=None):
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "metrics.jsonl"), "w") as f:
        for m, vals in metrics.items():
            for i, v in enumerate(vals, 1):
                f.write(json.dumps({"metric": m, "value": v, "unit": "", "run": i, "info": {}}) + "\n")
    with open(os.path.join(d, "meta.json"), "w") as f:
        json.dump(meta or {}, f)
    if parity:
        PY.write_results(parity, os.path.join(d, "parity-results.tsv"))


class Report(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.d)

    def _parity(self, statuses):
        return [{"id": i, "scope": "parity", "area": "a", "feature": i, "status": s, "detail": ""}
                for i, s in statuses.items()]

    def test_pass_fail_and_regression(self):
        targets = [Target("ram.idle.dumpsys_used_ram_kb", "reduce_by", 358400, edition="lite"),
                   Target("ram.idle.dumpsys_used_ram_kb", "reduce_by", 614400, level="goal", edition="lite"),
                   Target("ram.idle.dumpsys_used_ram_kb", "max", 2516582, edition="lite", variant_gb="12"),
                   Target("ram.idle.dumpsys_used_ram_kb", "not_worse", 0, edition="full"),
                   Target("timing.home.frame_ms", "max", 150)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        write_run(s, {"ram.idle.dumpsys_used_ram_kb": [2600000, 2650000, 2620000],
                      "ram.idle.mem_total_kb": [11633384] * 3, "timing.home.frame_ms": [180, 190, 200]},
                  {"profile": "stock"}, self._parity({"net.wifi": "pass", "menu.x": "pass"}))
        write_run(o, {"ram.idle.dumpsys_used_ram_kb": [2150000, 2160000, 2140000],
                      "ram.idle.mem_total_kb": [11633384] * 3, "timing.home.frame_ms": [120, 130, 125]},
                  {"profile": "ours", "edition": "lite"}, self._parity({"net.wifi": "pass", "menu.x": "fail"}))
        md, v = report.build([s], [o], targets)
        # 2620000 - 2150000 = 470000 kB saved: limit (350 MB) met, goal (600 MB) not; 2.15 GB under 2.4 GB
        self.assertIn("goal not met", md)
        self.assertEqual(v["failed"], [])
        self.assertEqual(v["regressions"], ["menu.x"])
        self.assertEqual(v["verdict"], "FAIL")
        self.assertIn("| RAM variant | 12 GB | 12 GB |", md)
        self.assertNotIn("not_worse 0", md)  # the full-edition target does not apply to a lite run

    def test_incomplete_without_parity_and_noise_note(self):
        targets = [Target("timing.launch_cold.am_total_ms", "reduce_pct", 15)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        write_run(s, {"timing.launch_cold.am_total_ms": [1000, 1010, 990]})
        write_run(o, {"timing.launch_cold.am_total_ms": [800, 810, 790]})
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE")  # no parity results
        self.assertEqual(v["noisy"], ["timing.launch_cold.am_total_ms"])  # 3 vs 3 can't reach p < 0.05
        self.assertIn("-20.0%", md)
        self.assertEqual(v["too_few_runs"], ["timing.launch_cold.am_total_ms"])
        self.assertIn("Too few runs to detect any difference", md)

    def test_detectable_with_five_runs(self):
        targets = [Target("timing.launch_cold.am_total_ms", "reduce_pct", 15)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        write_run(s, {"timing.launch_cold.am_total_ms": [1000, 1010, 990, 1005, 995]}, {"quick": False})
        write_run(o, {"timing.launch_cold.am_total_ms": [800, 810, 790, 805, 795]}, {"quick": True})
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["noisy"], [])  # 5 vs 5, fully separated: p = 0.008
        self.assertEqual(v["too_few_runs"], [])
        # sd 7.9 each side: (2.306 + 0.889) * sqrt(2 * 62.5 / 5) = 15.975 -> "16.0 (2%)"
        self.assertIn("| 16.0 (2%) |", md)
        self.assertIn("Quick mode (3 runs) on ours", md)

    def test_missing_metric_is_incomplete(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"x": [1]}, parity=p)
        write_run(o, {"x": [1]}, parity=p)
        _, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertEqual(v["missing"], ["frames.*.janky_pct"])

    def test_pass(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, parity=p)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, parity=p)
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "PASS", md)

    def test_parity_rerun_of_some_rows_keeps_the_others(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o, o2 = (os.path.join(self.d, x) for x in ("s", "o", "o2"))
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]},
                  parity=self._parity({"a": "pass", "b": "pass", "c": "pass"}))
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]},
                  parity=self._parity({"a": "pass", "b": "pending", "c": "pass"}))
        write_run(o2, {}, parity=self._parity({"b": "pass"}))  # bench parity --only b
        md, v = report.build([s], [o], targets)
        self.assertEqual((v["verdict"], v["unknown"]), ("INCOMPLETE", ["b"]))
        md, v = report.build([s], [o, o2], targets)
        self.assertEqual((v["verdict"], v["unknown"]), ("PASS", []), md)
        self.assertEqual(md.count("| `a` |"), 1)

    def test_every_metric_is_judged_boot_and_unsectioned_ones_too(self):
        targets = [Target("boot.home_first_frame_ms", "not_worse", 0),
                   Target("new.metric_ms", "max", 10)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"boot.home_first_frame_ms": [20000, 20100, 20200], "new.metric_ms": [5, 5, 5]}, parity=p)
        write_run(o, {"boot.home_first_frame_ms": [20000, 20100, 20200], "new.metric_ms": [50, 50, 50]}, parity=p)
        md, v = report.build([s], [o], targets)
        self.assertIn("## Boot", md)
        self.assertIn("`boot.home_first_frame_ms`", md)
        self.assertEqual((v["verdict"], v["failed"]), ("FAIL", ["new.metric_ms"]), md)

    def test_a_pipe_in_a_parity_feature_keeps_the_table_columns(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = [{"id": "a", "scope": "parity", "area": "a", "feature": "60 | 120 Hz", "status": "pass", "detail": ""}]
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, parity=p)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, parity=p)
        md, _ = report.build([s], [o], targets)
        row = [ln for ln in md.splitlines() if ln.startswith("| `a` |")]
        self.assertEqual(len(row), 1, md)
        self.assertIn("60 \\| 120 Hz", row[0])
        self.assertEqual(row[0].replace("\\|", "").count("|"), 8)
        html = htmlreport.md_to_html(md)
        self.assertIn("<td>60 | 120 Hz</td>", html)

    def test_one_kill_or_one_dark_panel_in_any_run_fails(self):
        # the shipped targets: "never killed" and "both panels on in every snapshot" hold for every run, so a
        # single bad run must fail even though the median of 5 is still fine
        ts = [t for t in load_targets(os.path.join(BENCH, "configs", "targets.ini"))
              if t.pattern in ("ram.play.game_killed", "ram.*.screens_on")]
        self.assertEqual(sorted(t.stat for t in ts), ["max", "min"])
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        good = {"ram.play.game_killed": [0] * 5, "ram.idle.screens_on": [2] * 5}
        write_run(s, good, parity=p)
        write_run(o, good, {"edition": "lite"}, parity=p)
        self.assertEqual(report.build([s], [o], ts)[1]["failed"], [])
        for metric, bad in (("ram.play.game_killed", [0, 1, 0, 0, 0]), ("ram.idle.screens_on", [2, 2, 1, 2, 2])):
            write_run(o, dict(good, **{metric: bad}), {"edition": "lite"}, parity=p)
            _, v = report.build([s], [o], ts)
            self.assertEqual((v["verdict"], v["failed"]), ("FAIL", [metric]))

    def test_edition_limits_need_ours_edition(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0),
                   Target("frames.*.janky_pct", "max", 1, edition="lite")]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, parity=p)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"edition": ""}, parity=p)
        md, v = report.build([s], [o], targets)  # the lite limit (max 1) would fail; unknown edition drops it
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertIn("Ours' edition is not known", md)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"edition": "lte"}, parity=p)
        md, v = report.build([s], [o], targets)  # a misspelt profile edition is not known either
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertIn("edition is 'lte'", md)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"edition": "full"}, parity=p)
        self.assertEqual(report.build([s], [o], targets)[1]["verdict"], "PASS")
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"edition": "lite"}, parity=p)
        self.assertEqual(report.build([s], [o], targets)[1]["verdict"], "FAIL")

    def test_quick_run_is_never_a_pass(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, parity=p)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"quick": True}, parity=p)
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertIn("measure again without it", md)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [9, 9, 9]}, {"quick": True}, parity=p)
        self.assertEqual(report.build([s], [o], targets)[1]["verdict"], "FAIL")  # a failure still shows
        # a quick directory second in the list counts too (a full RAM run plus a quick timing run)
        o2 = os.path.join(self.d, "o2")
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, {"quick": False}, parity=p)
        write_run(o2, {"timing.home.frame_ms": [100, 101, 102]}, {"quick": True})
        self.assertEqual(report.build([s], [o], targets)[1]["verdict"], "PASS")
        self.assertEqual(report.build([s], [o, o2], targets)[1]["verdict"], "INCOMPLETE")

    def test_runs_of_two_builds_on_one_side_are_not_pooled_silently(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o, o2 = (os.path.join(self.d, x) for x in ("s", "o", "o2"))
        p = self._parity({"a": "pass"})
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, parity=p)
        one = {"edition": "lite", "props": {"ro.build.fingerprint": "ayn/thor/1"}}
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, one, parity=p)
        write_run(o2, {"timing.home.frame_ms": [100]}, one)
        self.assertEqual(report.build([s], [o, o2], targets)[1]["verdict"], "PASS")
        write_run(o2, {"timing.home.frame_ms": [100]},
                  {"edition": "full", "props": {"ro.build.fingerprint": "ayn/thor/2"}})
        md, v = report.build([s], [o, o2], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertIn("The ours directories differ in build (ayn/thor/1, ayn/thor/2)", md)
        self.assertIn("edition (full, lite)", md)

    def test_two_ram_variants_are_no_pass(self):
        targets = [Target("ram.idle.used_kb", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        write_run(s, {"ram.idle.used_kb": [5000000] * 3, "ram.idle.mem_total_kb": [15500000] * 3}, parity=p)
        write_run(o, {"ram.idle.used_kb": [4000000] * 3, "ram.idle.mem_total_kb": [11633384] * 3},
                  {"edition": "lite"}, parity=p)
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE", md)
        self.assertIn("Stock was measured on a 16 GB Thor and ours on a 12 GB one", md)
        write_run(s, {"ram.idle.used_kb": [5000000] * 3, "ram.idle.mem_total_kb": [11633384] * 3}, parity=p)
        self.assertEqual(report.build([s], [o], targets)[1]["verdict"], "PASS")

    def test_the_same_build_on_both_sides_is_no_pass(self):
        targets = [Target("frames.*.janky_pct", "not_worse", 0)]
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        p = self._parity({"a": "pass"})
        one = {"props": {"ro.build.fingerprint": "ayn/thor/1"}}
        write_run(s, {"frames.launcher_scroll.top.hwui.janky_pct": [5, 6, 7]}, one, parity=p)
        write_run(o, {"frames.launcher_scroll.top.hwui.janky_pct": [3, 4, 5]}, one, parity=p)
        md, v = report.build([s], [o], targets)
        self.assertEqual(v["verdict"], "INCOMPLETE")
        self.assertIn("measured on the same build (ayn/thor/1)", md)


if __name__ == "__main__":
    unittest.main()
