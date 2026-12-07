"""The command line end to end, through the POSIX sh entry point, with tests/fake-adb standing in for adb."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
BENCH = os.path.dirname(HERE)
sys.path.insert(0, BENCH)

from tests.test_logic import write_run  # noqa: E402


def read(path):
    with open(path) as f:
        return f.read()


def bench(*args):
    env = dict(os.environ, ADB=os.path.join(HERE, "fake-adb"))
    p = subprocess.run(["sh", os.path.join(BENCH, "bench")] + list(args), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, env=env, timeout=120)
    return p.returncode, p.stdout.decode()


class Cli(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.d)

    def test_check_parity(self):
        rc, out = bench("check-parity")
        self.assertEqual(rc, 0, out)
        self.assertIn("rows OK", out)

    def test_doctor(self):
        rc, out = bench("doctor", "--profile", os.path.join(BENCH, "configs", "ours.ini"))
        self.assertIn("ok   adb sees a device", out)
        self.assertIn("ok   wall/monotonic clock offset", out)
        self.assertIn("org.hypnos.launcher/.HomeActivity", out)
        self.assertIn("ok   packages.menu installed", out)
        self.assertIn("ok   actions.menu_open input device found", out)   # key:KEY_F24@gpio, gpio-keys
        self.assertEqual(rc, 0, out)

    def test_doctor_with_a_misspelt_setting(self):
        prof = os.path.join(self.d, "p.ini")
        with open(prof, "w") as f:
            f.write("[device]\ninclude = %s\n[protocol]\nram_run = 3\n[protocl]\nquick = yes\n"
                    % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("FAIL profile settings all known", out)
        self.assertIn("protocol.ram_run protocl.quick (misspelt?)", out)
        self.assertEqual(rc, 1, out)

    def test_a_misspelt_value_stops_a_measurement_before_the_device(self):
        prof = os.path.join(self.d, "p.ini")
        with open(prof, "w") as f:
            f.write("[device]\ninclude = %s\n[protocol]\nkill_all_before_idle = yse\nram_runs = five\n"
                    % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("ram", "--profile", prof, "--out", os.path.join(self.d, "r"))
        self.assertEqual(rc, 2, out)
        self.assertIn("protocol.kill_all_before_idle = yse: want yes or no", out)
        self.assertIn("protocol.ram_runs = five: want a whole number above 0", out)
        self.assertNotIn("Traceback", out)
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("FAIL profile values readable", out)
        with open(prof, "a") as f:
            f.write("frame_source = perfeto\n")
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("protocol.frame_source = perfeto: want auto or latency or perfetto", out)
        with open(prof, "w") as f:
            f.write("[device]\ninclude = %s\nedition = Lite\n[actions]\nhome = keyevnt:KEYCODE_HOME\n"
                    "menu_open = key:BTN_MODEE\n" % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("device.edition = Lite: want lite or full", out)
        self.assertIn("actions.home: unknown step kind: keyevnt", out)
        self.assertIn("actions.menu_open: unknown key BTN_MODEE", out)
        with open(prof, "a") as f:   # not even INI: a message, not a traceback
            f.write("[device]\n")
        rc, out = bench("doctor", "--profile", prof)
        self.assertEqual(rc, 2, out)
        self.assertIn("section 'device' already exists", out)
        self.assertNotIn("Traceback", out)

    def test_a_broken_checklist_stops_before_any_measuring(self):
        bad = os.path.join(self.d, "bad.tsv")
        with open(bad, "w") as f:
            f.write("id\tscope\n")
        for cmd in (["check-parity", bad], ["all", "--profile", os.path.join(BENCH, "configs", "ours.ini"),
                                            "--checklist", bad, "--out", os.path.join(self.d, "r")]):
            rc, out = bench(*cmd)
            self.assertEqual(rc, 2, out)
            self.assertIn("header lacks: area", out)
            self.assertNotIn("Traceback", out)
        self.assertFalse(os.path.exists(os.path.join(self.d, "r")))   # no session was started

    def test_doctor_finds_no_device_for_an_alias(self):
        prof = os.path.join(self.d, "p.ini")
        with open(prof, "w") as f:
            f.write("[device]\ninclude = %s\n[input]\ngpio = no-such-keys\n"
                    % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("FAIL actions.menu_open input device found", out)
        self.assertIn("no input device named like 'no-such-keys'", out)
        self.assertEqual(rc, 1, out)

    def test_no_game_start_is_a_message_not_a_traceback(self):
        prof = os.path.join(self.d, "p.ini")
        with open(prof, "w") as f:
            f.write("[device]\ninclude = %s\n[game]\nstart =\n" % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("FAIL game.start set", out)
        # a measuring command that meets it: the message, exit 1 (in-process: a real run waits on settle times)
        import importlib.util
        import io
        from contextlib import redirect_stderr
        spec = importlib.util.spec_from_file_location("bench_cli", os.path.join(BENCH, "bench.py"))
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)

        def boom(args):
            raise RuntimeError("profile [game] start is empty")
        mod.cmd_check_parity = boom
        err = io.StringIO()
        with redirect_stderr(err):
            rc = mod.main(["check-parity"])
        self.assertEqual((rc, err.getvalue()), (1, "bench: profile [game] start is empty\n"))

    def test_doctor_package_is_an_exact_match(self):
        prof = os.path.join(self.d, "p.ini")
        with open(prof, "w") as f:   # fake-adb answers "pm list packages org.hypnos.thormenu" only
            f.write("[device]\ninclude = %s\n[packages]\nmenu = org.hypnos.thormen\n"
                    % os.path.join(BENCH, "configs", "ours.ini"))
        rc, out = bench("doctor", "--profile", prof)
        self.assertIn("FAIL packages.menu installed", out)

    def test_discover(self):
        rc, out = bench("discover")
        self.assertEqual(rc, 0, out)
        self.assertIn("launcher = org.hypnos.launcher/.HomeActivity", out)
        self.assertIn("launcher_bottom = org.hypnos.launcher/.BottomActivity", out)
        self.assertIn("KEY_F24 (AYN key)", out)
        self.assertIn("touchscreen", out)

    def test_parity_non_interactive(self):
        out_dir = os.path.join(self.d, "ours")
        rc, out = bench("parity", "--profile", os.path.join(BENCH, "configs", "ours.ini"), "--out", out_dir,
                        "--non-interactive")
        self.assertEqual(rc, 0, out)
        res = read(os.path.join(out_dir, "parity-results.tsv"))
        self.assertIn("menu.installed\tparity\tmenu\tThe menu's app is installed\tpass", res)
        self.assertIn("display.two_panels\tparity\tdisplay\tBoth panels are displays Android drives\tpass", res)
        self.assertIn("home.no_stock_launcher\taddition", res)
        self.assertIn("\tpending\t", res)
        self.assertTrue(os.path.exists(os.path.join(out_dir, "meta.json")))

    def test_parity_only_matching_nothing(self):
        rc, out = bench("parity", "--profile", os.path.join(BENCH, "configs", "ours.ini"), "--out",
                        os.path.join(self.d, "o"), "--non-interactive", "--only", "menu.instaled")
        self.assertEqual(rc, 2, out)
        self.assertIn("--only menu.instaled matches no row", out)
        self.assertFalse(os.path.exists(os.path.join(self.d, "o", "parity-results.tsv")))

    def test_only_with_a_misspelt_part(self):
        for cmd, bad in (("timing", "hmoe"), ("frames", "scrol"), ("timing", ",")):
            rc, out = bench(cmd, "--profile", os.path.join(BENCH, "configs", "ours.ini"), "--out",
                            os.path.join(self.d, cmd), "--only", bad)
            self.assertEqual(rc, 2, out)
            self.assertIn("--only takes", out)
            self.assertFalse(os.path.exists(os.path.join(self.d, cmd)))  # stopped before measuring anything

    def test_report(self):
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        write_run(s, {"ram.idle.dumpsys_used_ram_kb": [2600000] * 3})
        write_run(o, {"ram.idle.dumpsys_used_ram_kb": [2100000] * 3}, {"edition": "lite"})
        rc, out = bench("report", "--stock", s, "--ours", o, "-o", os.path.join(self.d, "r.md"))
        self.assertEqual(rc, 2, out)  # INCOMPLETE: most criteria not measured in this made-up pair
        md = read(os.path.join(self.d, "r.md"))
        self.assertIn("ram.idle.dumpsys_used_ram_kb", md)
        self.assertIn("Not measured on one or both sides", md)

    def test_options_given_twice_add_up(self):
        s, o = os.path.join(self.d, "s"), os.path.join(self.d, "o")
        write_run(s, {"timing.home.frame_ms": [1, 2, 3]})
        write_run(o, {"timing.home.frame_ms": [1, 2, 3]})
        # o reaches the stock list only if the first --stock is kept: then it is on both sides
        rc, out = bench("report", "--stock", o, "--stock", s, "--ours", o)
        self.assertEqual(rc, 2, out)
        self.assertIn("given as both --stock and --ours", out)

    def test_report_of_one_directory_as_both_sides(self):
        d = os.path.join(self.d, "r")
        os.makedirs(d)
        open(os.path.join(d, "metrics.jsonl"), "w").close()
        rc, out = bench("report", "--stock", d, "--ours", d + "/")
        self.assertEqual(rc, 2, out)
        self.assertIn("given as both --stock and --ours", out)

    def test_report_of_a_mistyped_directory(self):
        s = os.path.join(self.d, "s")
        write_run(s, {"x": [1]})
        rc, out = bench("report", "--stock", s, "--ours", os.path.join(self.d, "ours-typo"))
        self.assertEqual(rc, 2, out)
        self.assertIn("ours-typo is not a results directory", out)
        self.assertNotIn("Traceback", out)

    def test_mistyped_files(self):
        for args in (["doctor", "--profile", os.path.join(self.d, "nope.ini")],
                     ["check-parity", os.path.join(self.d, "nope.tsv")]):
            rc, out = bench(*args)
            self.assertEqual(rc, 2, out)
            self.assertIn("nope.", out)
            self.assertNotIn("Traceback", out)

    def test_sample_html(self):
        p = subprocess.run([sys.executable, os.path.join(HERE, "make_sample.py"), self.d], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=300)
        self.assertEqual(p.returncode, 0, p.stdout.decode())
        page = read(os.path.join(self.d, "bench-sample.html"))
        self.assertIn("SAMPLE DATA FROM FIXTURES, NOT MEASUREMENTS", page)
        self.assertEqual(page.count("<svg"), 6)  # 2 RAM, 1 timings, 3 frame-time distributions
        self.assertIn("frames on the bottom panel (60 Hz)", page)
        self.assertIn("<table>", page)
        md = read(os.path.join(self.d, "bench-sample.md"))
        self.assertTrue(md.startswith("> SAMPLE DATA FROM FIXTURES"))


if __name__ == "__main__":
    unittest.main()
