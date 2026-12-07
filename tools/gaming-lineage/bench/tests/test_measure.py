"""The protocol's steps against a scripted stand-in for the device (FakeAdb): what is sent, what is computed."""
import json
import os
import shutil
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from benchlib import measure  # noqa: E402
from benchlib.adb import AdbError, FakeAdb  # noqa: E402
from benchlib.config import Profile  # noqa: E402
from tests.vclock import VirtualClock  # noqa: E402


def fx(name):
    with open(os.path.join(HERE, "fixtures", name)) as f:
        return f.read()


OFFSET_MS = 1765048800123 - 701000  # wall - monotonic, from the alarm and header fixtures
HOME = "org.hypnos.launcher"

PROFILE = """
[packages]
launcher = auto
launcher_bottom = auto
menu = org.hypnos.thormenu
[input]
pad = Odin Controller
gpio = gpio-keys
[game]
package = org.ppsspp.ppsspp
start = -n org.ppsspp.ppsspp/.PpssppActivity
[actions]
home = key:KEY_HOME@pad
home_settle_s = 0
wake = sh:true
scroll = hat:right@pad*3/0.01
[protocol]
poll_interval_s = 0.01
after_action_s = 0.05
first_frame_timeout_s = 1
"""


def mono_to_wall_ns(mono_ns):
    return mono_ns + OFFSET_MS * 1000000


def base_device():
    a = FakeAdb()
    a.add(r"resolve-activity .*category\.HOME$", "priority=0\n%s/.HomeActivity\n" % HOME)
    a.add(r"resolve-activity .*SECONDARY_HOME$", "priority=0\n%s/.BottomActivity\n" % HOME)
    a.add(r"^getevent -p$", fx("getevent_p.txt"))
    a.add(r"dumpsys alarm", fx("dumpsys_alarm_head.txt"))
    a.add(r"dumpsys gfxinfo \S+ \| grep -m1 Uptime", "Uptime: 701000 Realtime: 702500\n")
    a.add(r"^getprop$", fx("getprop.txt"))
    return a


class Base(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self._time = measure.time
        measure.time = VirtualClock()

    def tearDown(self):
        measure.time = self._time
        shutil.rmtree(self.d)

    def metrics(self):
        out = {}
        with open(os.path.join(self.d, "metrics.jsonl")) as f:
            for line in f:
                r = json.loads(line)
                out.setdefault(r["metric"], []).append(r)
        return out

    def session(self, adb):
        return measure.Session(adb, Profile(text=PROFILE), self.d, log=lambda s: None)


class Ram(Base):
    def test_snapshot(self):
        a = base_device()
        a.add(r"cat /proc/meminfo", fx("proc_meminfo_ours.txt"))
        a.add(r"^dumpsys meminfo$", fx("dumpsys_meminfo_a17.txt").replace("cocoon.placeholder", HOME))
        a.add(r"dumpsys display", "  mScreenState=ON\n  mScreenState=ON\n")
        s = self.session(a)
        s.ram_snapshot("idle", 1)
        s.close()
        m = self.metrics()
        self.assertEqual(m["ram.idle.used_kb"][0]["value"], 11633384 - 9100000)
        self.assertEqual(m["ram.idle.dumpsys_used_ram_kb"][0]["value"], 821666 + 700000)
        self.assertEqual(m["ram.idle.oom.cached_kb"][0]["value"], 80000)
        self.assertEqual(m["ram.idle.pss.launcher_kb"][0]["value"], 120000)
        self.assertEqual(m["ram.idle.pss.menu_kb"][0]["value"], 30111)
        self.assertEqual(m["ram.idle.pss.system_server_kb"][0]["value"], 301234)
        self.assertEqual(m["ram.idle.pss.hals_kb"][0]["value"], 21000 + 16000)
        self.assertEqual(m["ram.idle.screens_on"][0]["value"], 2)
        self.assertTrue(os.path.exists(os.path.join(self.d, "raw", "idle-run1-dumpsys-meminfo.txt")))

    def test_play_overhead_and_kill(self):
        a = base_device()
        a.add(r"cat /proc/meminfo", fx("proc_meminfo_ours.txt"))
        mem = fx("dumpsys_meminfo_a17.txt").replace("  120,000K: cocoon.placeholder (pid 2210 / activities)",
                                                    "  400,000K: org.ppsspp.ppsspp (pid 4321 / activities)")
        a.add(r"^dumpsys meminfo$", mem)
        pids = iter(["4321\n", "5555\n"])  # a different pid after the 10 minutes: the game was restarted
        a.add(r"^pidof ", lambda c: next(pids))
        a.add(r"^date \+%s%N$", "1765048800000000000\n")
        a.add(r"logcat -d -b main", "1765048900.000  540  540 I lowmemorykiller: Kill 'org.ppsspp.ppsspp' "
                                    "(4321), uid 10150, oom_score_adj 0 to free 400000kB\n")
        s = self.session(a)
        s.ram_play(1, 0)
        s.close()
        m = self.metrics()
        self.assertEqual(m["ram.play.pss.game_kb"][0]["value"], 400000)
        self.assertEqual(m["ram.play.system_overhead_kb"][0]["value"], 821666 + 700000 - 400000)
        self.assertEqual(m["ram.play.game_killed"][0]["value"], 1)
        self.assertEqual(m["ram.play.game_killed"][0]["info"]["kill_log_lines"], 1)
        self.assertIn("am start -W -S -n org.ppsspp.ppsspp/.PpssppActivity", a.calls)

    def test_game_that_never_started_is_not_a_kill(self):
        a = base_device()
        a.add(r"cat /proc/meminfo", fx("proc_meminfo_ours.txt"))
        a.add(r"^dumpsys meminfo$", fx("dumpsys_meminfo_a17.txt"))
        a.add(r"^pidof ", "")
        a.add(r"^date \+%s%N$", "1765048800000000000\n")
        s = self.session(a)
        s.ram_play(1, 0)
        s.close()
        r = self.metrics()["ram.play.game_killed"][0]
        self.assertIsNone(r["value"])
        self.assertIn("not running", r["info"]["why"])


class Timed(Base):
    def test_home_first_frame_from_getevent(self):
        a = base_device()
        ev_ns = 1234500000000  # the KEY_HOME press in getevent_t.txt
        a.add(r"^getevent -t$", fx("getevent_t.txt"))
        # the action script prints its mark 10 ms before the event (wall clock)
        a.add(r"BENCH_MARK", "BENCH_MARK %d 0\n" % mono_to_wall_ns(ev_ns - 10000000))
        a.add(r"SurfaceFlinger --list", "RequestedLayerState{%s/%s.HomeActivity#10 parentId=9}\n"
                                        "RequestedLayerState{%s/%s.BottomActivity#20 parentId=19}\n" %
              (HOME, HOME, HOME, HOME))
        top = [ev_ns + 95000000, ev_ns + 103333333, ev_ns + 111666666, ev_ns + 700000000]
        bottom = [ev_ns - 100000000, ev_ns + 50000000]  # the bottom launcher was drawing before: not "new"
        a.add(r"--latency .*HomeActivity", "8333333\n" + "".join("%d\t%d\t%d\n" % (t, t, t) for t in top))
        a.add(r"--latency .*BottomActivity", "16666667\n" + "".join("%d\t%d\t%d\n" % (t, t, t) for t in bottom))
        s = self.session(a)
        s.action_to_frame("timing.home", 1, "key:KEY_HOME@pad", HOME, name_has="%s.HomeActivity" % HOME)
        s.close()
        m = self.metrics()
        self.assertAlmostEqual(m["timing.home.frame_ms"][0]["value"], 95.0)
        self.assertEqual(m["timing.home.frame_ms"][0]["info"]["t0_source"], "getevent")
        self.assertAlmostEqual(m["timing.home.settled_ms"][0]["value"], 111.666666)
        sent = [c for c in a.calls if "BENCH_MARK" in c][0]
        self.assertIn("sendevent /dev/input/event4 1 102 1", sent)

    def test_wall_clock_fallback(self):
        a = base_device()
        a.add(r"^getevent -t$", "")  # nothing captured (e.g. no permission)
        t0 = 2000000000000
        a.add(r"BENCH_MARK", "BENCH_MARK %d 0\n" % mono_to_wall_ns(t0))
        a.add(r"SurfaceFlinger --list", "%s/%s.HomeActivity#10\n" % (HOME, HOME))
        a.add(r"--latency", "8333333\n%d\t%d\t%d\n" % ((t0 + 250000000,) * 3))
        s = self.session(a)
        s.action_to_frame("timing.home", 1, "keyevent:KEYCODE_HOME", HOME)
        s.close()
        r = self.metrics()["timing.home.frame_ms"][0]
        self.assertAlmostEqual(r["value"], 250.0)
        self.assertEqual(r["info"]["t0_source"], "wall")

    def test_lost_device_during_the_action_stops_the_run(self):
        a = base_device()
        a.add(r"^getevent -t$", "")
        a.add(r"SurfaceFlinger --list", "")

        def lost(cmd):
            raise AdbError("error: no devices/emulators found (adb shell)")
        a.add(r"BENCH_MARK", lost)
        s = self.session(a)
        with self.assertRaises(AdbError):
            s.action_to_frame("timing.home", 1, "keyevent:KEYCODE_HOME", HOME)
        s.close()
        self.assertNotIn("timing.home.frame_ms", self.metrics())


class PerfettoSource(Base):
    """Android 14+ (ours): present times from a frame-timeline trace, not from --latency."""

    def test_first_frame_from_frametimeline(self):
        class PullingAdb(FakeAdb):
            def pull(self, remote, local):
                FakeAdb.pull(self, remote, local)
                with open(local, "w") as f:
                    f.write("trace")
                return ""

        tp = os.path.join(self.d, "fake-tp")
        with open(tp, "w") as f:
            f.write("#!/bin/sh\ncat '%s'\n" % os.path.join(HERE, "fixtures", "tp_frametimeline.csv"))
        os.chmod(tp, 0o755)
        a = PullingAdb(props={"ro.build.version.sdk": "37"})
        a.rules = base_device().rules
        a.add(r"^getevent -t$", "")
        t0 = 1000000000000
        a.add(r"BENCH_MARK", "BENCH_MARK %d 0\n" % mono_to_wall_ns(t0))
        a.add(r"SurfaceFlinger --list", fx("sf_list_a17.txt"))
        p = Profile(text=PROFILE)
        p.set("protocol", "frame_window_s", 0.05)
        old_env = os.environ.get("TRACE_PROCESSOR")
        os.environ["TRACE_PROCESSOR"] = tp
        try:
            s = measure.Session(a, p, self.d, log=lambda x: None)
            self.assertEqual(s.frame_source(), "perfetto")
            s.action_to_frame("timing.resume", 1, "keyevent:KEYCODE_HOME", "org.ppsspp.ppsspp")
            s.close()
        finally:
            if old_env is None:
                del os.environ["TRACE_PROCESSOR"]
            else:
                os.environ["TRACE_PROCESSOR"] = old_env
        m = self.metrics()
        r = m["timing.resume.frame_ms"][0]
        self.assertAlmostEqual(r["value"], 180.0)  # 160 ms start + 20 ms to present
        self.assertEqual(r["info"]["frame_source"], "perfetto")
        self.assertEqual(r["info"]["layer"],
                         "SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302")
        # the last of 8 frames (the dropped 7th is left out) presents at 160 + 7 * 8.33 + 20 ms
        self.assertAlmostEqual(m["timing.resume.settled_ms"][0]["value"], 238.333331, places=3)
        self.assertFalse([c for c in a.calls if "--latency" in c])
        self.assertTrue([c for c in a.calls if "perfetto --txt" in c])

    def test_traced_started_for_a_trace_and_stopped_after(self):
        # HYPNOS_PERF_TRACED=ondemand: traced is off until a trace needs it, and off again after
        a = FakeAdb(props={"ro.build.version.sdk": "37", "persist.traced.enable": "0", "init.svc.traced": "running"})
        a.rules = base_device().rules
        s = measure.Session(a, Profile(text=PROFILE), self.d, log=lambda x: None)
        with mock.patch.object(measure.time, "sleep"):
            t = s.perfetto_start("x", 1)
            s.perfetto_finish(t)
        s.close()
        on = a.calls.index("setprop persist.traced.enable 1")
        trace = [i for i, c in enumerate(a.calls) if "perfetto --txt" in c][0]
        off = a.calls.index("setprop persist.traced.enable 0")
        self.assertLess(on, trace)
        self.assertLess(trace, off)
        # a build that keeps it on: nothing changed
        a = FakeAdb(props={"ro.build.version.sdk": "37", "persist.traced.enable": "1"})
        a.rules = base_device().rules
        s = measure.Session(a, Profile(text=PROFILE), self.d, log=lambda x: None)
        with mock.patch.object(measure.time, "sleep"):
            s.perfetto_finish(s.perfetto_start("x", 1))
        s.close()
        self.assertFalse([c for c in a.calls if "setprop persist.traced" in c])

    def test_without_trace_processor_says_why(self):
        a = FakeAdb(props={"ro.build.version.sdk": "37"})
        a.rules = base_device().rules
        a.add(r"BENCH_MARK", "BENCH_MARK %d 0\n" % mono_to_wall_ns(1000000000000))
        p = Profile(text=PROFILE)
        p.set("protocol", "frame_window_s", 0.05)
        old_env, old_path = os.environ.get("TRACE_PROCESSOR"), os.environ["PATH"]
        os.environ.pop("TRACE_PROCESSOR", None)
        os.environ["PATH"] = self.d
        try:
            s = measure.Session(a, p, self.d, log=lambda x: None)
            s.action_to_frame("timing.home", 1, "keyevent:KEYCODE_HOME", HOME)
            s.close()
        finally:
            os.environ["PATH"] = old_path
            if old_env is not None:
                os.environ["TRACE_PROCESSOR"] = old_env
        r = self.metrics()["timing.home.frame_ms"][0]
        self.assertIsNone(r["value"])
        self.assertIn("trace_processor_shell", r["info"]["why"])


class Frames(Base):
    def test_both_panels_measured_separately(self):
        a = base_device()
        a.add(r"^getevent -t$", "")
        a.add(r"BENCH_MARK", "BENCH_MARK %d 0\n" % mono_to_wall_ns(899000000000))
        g = fx("gfxinfo_framestats_a17.txt").replace("cocoon.placeholder.MainActivity", HOME + ".HomeActivity") \
            .replace("cocoon.placeholder", HOME)
        g13 = fx("gfxinfo_framestats_a13.txt").split("---PROFILEDATA---")
        bottom_block = "Window: %s/%s.BottomActivity\n\n---PROFILEDATA---%s---PROFILEDATA---\n" % (HOME, HOME,
                                                                                                    g13[1])
        a.add(r"dumpsys gfxinfo org\.hypnos\.launcher framestats", g + bottom_block)
        a.add(r"SurfaceFlinger --list", "%s/%s.HomeActivity#10\n" % (HOME, HOME))
        _, recs = None, ["%d\t%d\t%d" % (t, t, t) for t in range(900000000000, 900100000000, 8333333)]
        a.add(r"--latency ", "8333333\n" + "\n".join(recs) + "\n")
        s = self.session(a)
        L = s.launchers()
        self.assertEqual(L["bottom"], (HOME, HOME + "/" + HOME + ".BottomActivity"))
        s.frames_scenario("launcher_scroll", [HOME, HOME], "hat:right@pad*3/0.01", 1,
                          [("top", HOME + ".HomeActivity", 8333333), ("bottom", HOME + ".BottomActivity", 16666666)])
        s.close()
        m = self.metrics()
        self.assertEqual(m["frames.launcher_scroll.top.hwui.frames"][0]["value"], 39)
        self.assertEqual(m["frames.launcher_scroll.bottom.hwui.frames"][0]["value"], 7)
        self.assertAlmostEqual(m["frames.launcher_scroll.bottom.hwui.janky_pct"][0]["value"], 100.0 * 2 / 7)
        self.assertEqual(m["frames.launcher_scroll.top.sf.missed_vsyncs"][0]["value"], 0)
        self.assertEqual(m["frames.launcher_scroll.top.sf.frames"][0]["value"], 12)  # 13 presents, 12 intervals
        self.assertEqual(sum(1 for c in a.calls if c == "dumpsys gfxinfo %s reset" % HOME), 1)  # once per package


class FullProtocol(Base):
    """ram, timing and frames end to end against the scripted device: every scenario runs, nothing raises, the
    expected metric names come out (values here are the fixtures', not meaningful)."""

    def test_all_scenarios_run(self):
        a = base_device()
        a.add(r"cat /proc/meminfo", fx("proc_meminfo_ours.txt"))
        a.add(r"^dumpsys meminfo$", fx("dumpsys_meminfo_a17.txt"))
        a.add(r"SurfaceFlinger --list", fx("sf_list_a17.txt"))
        a.add(r"--latency ", fx("sf_latency.txt"))
        a.add(r"am start -W", fx("am_start_w_cold.txt"))
        a.add(r"logcat -d", fx("logcat_epoch.txt"))
        a.add(r"dumpsys gfxinfo \S+ framestats", fx("gfxinfo_framestats_a17.txt"))
        a.add(r"^date \+%s%N$", "1765000000000000000\n")
        a.add(r"pidof", "4321\n")
        p = Profile(text=PROFILE)
        for sec, k, v in [("app_b", "package", "com.retroarch.aarch64"), ("app_b", "start", "-n x/.X"),
                          ("protocol", "timing_runs", 1), ("protocol", "frame_runs", 1),
                          ("protocol", "ram_runs", 1), ("protocol", "idle_settle_min", 0),
                          ("protocol", "play_min", 0), ("protocol", "kill_all_settle_s", 0),
                          ("actions", "menu_open", "key:KEY_F24@gpio"),
                          ("actions", "menu_switch_to_b", "key:KEY_F24@gpio; !key:BTN_A@pad"),
                          ("actions", "tap_game", "key:BTN_A@pad"), ("actions", "scroll_bottom", "hat:down@pad")]:
            p.set(sec, k, v)
        s = measure.Session(a, p, self.d, log=lambda x: None)
        s.meta()
        s.ram()
        s.timing()
        s.frames()
        s.close()
        m = self.metrics()
        for name in ("ram.idle.dumpsys_used_ram_kb", "ram.play.system_overhead_kb", "ram.play.game_killed",
                     "timing.launch_cold.am_total_ms", "timing.launch_warm.am_total_ms", "timing.home.frame_ms",
                     "timing.resume.frame_ms", "timing.switch_intent.am_total_ms", "timing.switch_menu.frame_ms",
                     "timing.menu_open.frame_ms", "timing.tap_to_game.frame_ms",
                     "frames.launcher_scroll.top.hwui.janky_pct", "frames.launcher_scroll_bottom.top.hwui.p90_ms",
                     "frames.menu_open.bottom.hwui.frames"):
            self.assertIn(name, m)
        self.assertEqual(m["timing.launch_cold.am_total_ms"][0]["value"], 812)
        self.assertIn("am kill-all", a.calls)
        self.assertIn("reboot", a.calls)
        with open(os.path.join(self.d, "meta.json")) as f:
            meta = json.load(f)
        self.assertEqual(meta["launcher_bottom"], HOME + "/" + HOME + ".BottomActivity")


class Helpers(unittest.TestCase):
    def test_boot_markers_table(self):
        out = ("        ms  marker\n      4012  boot_progress_start\n      9876  boot_progress_enable_screen\n"
               "     10234  wm_boot_animation_done (screen + input on)\n"
               "     10500  home first frame (org.hypnos.launcher/.HomeActivity)\n"
               "     11000  home first frame (org.hypnos.launcher/.BottomActivity)\n"
               "     12000  sys.boot_completed (bootstat, s resolution)\n")
        self.assertEqual(measure.parse_boot_markers(out), {
            "boot_progress_start": 4012, "boot_progress_enable_screen": 9876, "wm_boot_animation_done": 10234,
            "home_first_frame": 10500, "home_all_panels": 11000, "sys_boot_completed": 12000})

    def test_kill_lines(self):
        logs = ("1.0 1 1 I am_kill : [0,4321,org.ppsspp.ppsspp,900,empty #17]\n"
                "1.0 1 1 I ActivityManager: Killing 999:com.other/u0a1 (adj 900): empty\n")
        self.assertEqual(measure.count_kill_lines(logs, "org.ppsspp.ppsspp", "4321"), 1)

    def test_first_new_present_and_settle(self):
        layers = {"a.b/a.b.X#1": [(0, 100, 0), (0, 200, 0)], "a.b/a.b.Y#2": [(0, 1100, 0)],
                  "c.d/c.d.Z#3": [(0, 1050, 0)]}
        self.assertEqual(measure.first_new_present(layers, "a.b", 1000, quiet_ns=950), (1100, "a.b/a.b.Y#2"))
        self.assertIsNone(measure.first_new_present(layers, "a.b", 1000, quiet_ns=950, name_has="X"))
        self.assertEqual(measure.settle_time([(0, t, 0) for t in (10, 20, 30, 500)], 0, quiet_ns=100), 30)

    def test_layers_from_frametimeline(self):
        rows = measure.parse_tp_csv(fx("tp_frametimeline.csv"))
        L = measure.layers_from_frametimeline(rows)
        sv = "SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302"
        self.assertEqual(sorted(L), sorted(["org.hypnos.launcher/org.hypnos.launcher.HomeActivity#245", sv]))
        self.assertEqual(len(L[sv]), 7)  # 8 frames, one dropped
        self.assertEqual(L[sv][0][1], 1000180000000)

    def test_frametimeline_rows(self):
        rows = measure.parse_tp_csv('"ts","dur","layer_name","jank_type","present_type"\n'
                                    '1,8000000,"TX - org.hypnos.launcher/x#1","None","On-time Present"\n'
                                    '2,20000000,"TX - org.hypnos.launcher/x#1","App Deadline Missed","Late Present"\n')
        m = measure.frametimeline_metrics(rows, HOME)
        self.assertEqual((m["frames"], m["janky_pct"], m["late_present_pct"]), (2, 50.0, 50.0))


if __name__ == "__main__":
    unittest.main()
