import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from benchlib import parse as P  # noqa: E402


def fx(name):
    with open(os.path.join(HERE, "fixtures", name)) as f:
        return f.read()


class ProcMeminfo(unittest.TestCase):
    def test_stock_with_swap(self):
        mi = P.parse_proc_meminfo(fx("proc_meminfo_stock.txt"))
        s = P.meminfo_summary(mi)
        self.assertEqual(s["mem_total_kb"], 11633384)
        self.assertEqual(s["used_kb"], 11633384 - 8020000)
        self.assertEqual(s["swap_used_kb"], 4194300 - 4146300)

    def test_ours_no_swap(self):
        s = P.meminfo_summary(P.parse_proc_meminfo(fx("proc_meminfo_ours.txt")))
        self.assertEqual(s["swap_total_kb"], 0)
        self.assertEqual(s["swap_used_kb"], 0)
        self.assertEqual(s["used_kb"], 11633384 - 9100000)

    def test_no_memavailable_fallback(self):
        s = P.meminfo_summary({"MemTotal": 1000, "MemFree": 100, "Cached": 200, "Buffers": 50})
        self.assertEqual(s["mem_available_kb"], 350)


class DumpsysMeminfo(unittest.TestCase):
    def test_a13_pss_only(self):
        d = P.parse_dumpsys_meminfo(fx("dumpsys_meminfo_a13.txt"))
        self.assertEqual((d["uptime_ms"], d["realtime_ms"]), (612345, 612345))
        self.assertEqual(len(d["pss_by_process"]), 12)
        self.assertEqual(d["rss_by_process"], [])
        sysui = [p for p in d["pss_by_process"] if p["name"] == "com.android.systemui"][0]
        self.assertEqual((sysui["pid"], sysui["kb"], sysui["activities"]), (2101, 251234, True))
        self.assertEqual(d["pss_by_oom"]["System"], 412345)
        self.assertEqual(d["pss_by_oom"]["Cached"], 380456)
        # subitems are not taken as buckets
        self.assertNotIn("surfaceflinger (pid 801)", d["pss_by_oom"])
        self.assertEqual([p["name"] for p in d["pss_by_oom_procs"]["Native"]],
                         ["surfaceflinger", "zygote64", "vendor.qti.hardware.display.composer-service"])
        self.assertEqual(d["pss_by_category"]["Dalvik"], 301234)
        self.assertEqual(d["total_ram_kb"], 11633384)
        self.assertEqual(d["used_ram_kb"], 1236592 + 821000)
        self.assertEqual(d["used_pss_kb"], 1236592)
        self.assertEqual(d["kernel_kb"], 821000)
        self.assertEqual(d["lost_ram_kb"], 189000)
        self.assertEqual(d["free_ram_kb"], 380456 + 6900000 + 511111)
        self.assertEqual((d["zram_physical_kb"], d["swap_used_kb"], d["swap_total_kb"]), (12000, 48000, 4194300))

    def test_a17_rss_and_pss_kept_apart(self):
        d = P.parse_dumpsys_meminfo(fx("dumpsys_meminfo_a17.txt"))
        pss = {p["name"]: p["kb"] for p in d["pss_by_process"]}
        rss = {p["name"]: p["kb"] for p in d["rss_by_process"]}
        self.assertEqual(pss["system"], 301234)
        self.assertEqual(rss["system"], int(301234 * 1.6))
        self.assertEqual(d["pss_by_oom"]["Foreground"], 120000)
        self.assertEqual(d["rss_by_oom"]["Foreground"], int(120000 * 1.6))
        self.assertNotIn("zram_physical_kb", d)
        self.assertEqual(d["used_ram_kb"], 821666 + 700000)

    def test_oom_metrics_and_pss_of(self):
        d = P.parse_dumpsys_meminfo(fx("dumpsys_meminfo_a13.txt"))
        om = P.oom_metrics(d)
        self.assertEqual(om["native"], 250123)
        self.assertEqual(om["persistent"], 432924)
        hals = [r"android\.hardware\..*", r"(vendor\.)?qti\..*", r"vendor\..*-service.*", r".*@\d+\.\d+-service.*"]
        kb, names = P.pss_of(d, hals)
        self.assertEqual(kb, 22345 + 17890 + 9876 + 8765)
        self.assertEqual(len(names), 4)
        kb, names = P.pss_of(d, ["system"])
        self.assertEqual((kb, names), (412345, ["system"]))  # not system_ext, not systemui: fullmatch


class Gfxinfo(unittest.TestCase):
    def test_a17_framestats(self):
        g = P.parse_gfxinfo(fx("gfxinfo_framestats_a17.txt"))
        self.assertEqual(g["uptime_ms"], 900123)
        self.assertEqual(g["summary"]["total_frames"], 40)
        self.assertEqual(g["summary"]["janky_pct"], 12.5)
        self.assertEqual(g["summary"]["p99_ms"], 21)
        self.assertEqual(g["summary"]["number_missed_vsync"], 3)
        self.assertEqual(g["summary"]["number_frame_deadline_missed_legacy"], 7)
        self.assertEqual(len(g["columns"]), 25)
        self.assertEqual(g["windows"][0]["window"], "cocoon.placeholder/cocoon.placeholder.MainActivity")
        self.assertEqual(len(g["windows"][0]["rows"]), 40)
        rows = P.framestats_rows(g)
        self.assertEqual(len(rows), 39)  # the first frame (Flags=1) left out
        m = P.frame_metrics_from_framestats(rows, 8333333)
        # durations repeat [5,6.1,5.5,7,6.2,9.5,5.8,6,12,6.3]; the first 5.0 is the flagged one
        self.assertEqual(m["frames"], 39)
        self.assertEqual(m["janky_pct"], 100.0 * 8 / 39)  # 9.5 and 12 ms miss the 8.33 ms deadline, 4 times each
        self.assertEqual(m["missed_vsyncs"], 8)  # each overran by one vsync
        # sorted: 5.0 x3, 5.5 x4, 5.8 x4, 6.0 x4, 6.1 x4, 6.2 x4 ...: the 20th of 39 is 6.2
        self.assertAlmostEqual(m["p50_ms"], 6.2)

    def test_a13_fewer_columns(self):
        g = P.parse_gfxinfo(fx("gfxinfo_framestats_a13.txt"))
        self.assertEqual(len(g["columns"]), 23)  # FrameInfoNames at android-13.0.0_r1
        self.assertNotIn("WorkloadTarget", g["columns"])
        self.assertLess(g["columns"].index("FrameInterval"), g["columns"].index("FrameStartTime"))
        m = P.frame_metrics_from_framestats(P.framestats_rows(g), 16666666)
        # [12.5, 15, 18, 35, 11, 14, 16] at 60 Hz: 18 and 35 late; 35 ms overran two vsyncs
        self.assertEqual(m["frames"], 7)
        self.assertAlmostEqual(m["janky_pct"], 100.0 * 2 / 7)
        self.assertEqual(m["missed_vsyncs"], 1 + 2)

    def test_no_deadline_uses_period(self):
        rows = [{"Flags": 0, "IntendedVsync": 0 + i * 10 ** 7 + 1, "FrameCompleted": i * 10 ** 7 + 1 + d,
                 "FrameDeadline": 0} for i, d in enumerate([5 * 10 ** 6, 9 * 10 ** 6])]
        m = P.frame_metrics_from_framestats(rows, 8333333)
        self.assertEqual(m["janky_pct"], 50.0)


class SurfaceFlinger(unittest.TestCase):
    def test_latency(self):
        period, recs = P.parse_sf_latency(fx("sf_latency.txt"))
        self.assertEqual(period, 8333333)
        self.assertEqual(len(recs), 30)  # zeros and the pending INT64_MAX row dropped
        m = P.frame_metrics_from_sf(recs, period)
        # gaps (in vsyncs) [1,1,1,2,1,1,1,1,3,1]*3; the first record has no previous one
        self.assertEqual(m["frames"], 29)
        self.assertEqual(m["missed_vsyncs"], 3 * (1 + 2))
        self.assertAlmostEqual(m["janky_pct"], 100.0 * 6 / 29)

    def test_latency_a17(self):
        # LineageOS 24.0: no zero or pending rows, only the surface frames found
        period, recs = P.parse_sf_latency(fx("sf_latency_a17.txt"))
        self.assertEqual((period, len(recs)), (8333333, 12))

    def test_meminfo_swap_column_is_not_part_of_the_name(self):
        text = fx("dumpsys_meminfo_a13.txt").replace("system (pid 1523)",
                                                     "system (pid 1523)" + " " * 43 + "(    1,234K in swap)")
        d = P.parse_dumpsys_meminfo(text)
        self.assertEqual(d["pss_by_process"][0]["name"], "system")
        self.assertEqual(d["pss_by_process"][0]["pid"], 1523)

    def test_merge_dedupes(self):
        _, recs = P.parse_sf_latency(fx("sf_latency.txt"))
        merged = P.merge_sf_records(recs[:20], recs[10:])
        self.assertEqual(merged, recs)

    def test_list_a17(self):
        names = P.parse_sf_list(fx("sf_list_a17.txt"))
        self.assertIn("SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302", names)
        self.assertIn("org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity#299", names)
        self.assertIn("cocoon.placeholder/cocoon.placeholder.MainActivity#245", names)
        mine, svs = P.layers_for_package(names, "org.ppsspp.ppsspp")
        self.assertEqual(len(mine), 3)
        self.assertEqual(len(svs), 2)

    def test_list_a13(self):
        names = P.parse_sf_list(fx("sf_list_a13.txt"))
        self.assertEqual(len(names), 3)
        mine, _ = P.layers_for_package(names, "com.android.launcher3")
        self.assertEqual(len(mine), 1)


class Launches(unittest.TestCase):
    def test_am_start_w(self):
        a = P.parse_am_start_w(fx("am_start_w_cold.txt"))
        self.assertEqual(a, {"status": "ok", "launch_state": "COLD", "activity": "org.ppsspp.ppsspp/.PpssppActivity",
                             "total_ms": 812, "wait_ms": 830, "complete": True})
        h = P.parse_am_start_w(fx("am_start_w_hot_a13.txt"))
        self.assertEqual((h["launch_state"], h["total_ms"]), ("HOT", 96))

    def test_durations(self):
        self.assertEqual(P.parse_duration_ms("+812ms"), 812)
        self.assertEqual(P.parse_duration_ms("+1s34ms"), 1034)
        self.assertEqual(P.parse_duration_ms("+2m3s4ms"), 123004)
        self.assertIsNone(P.parse_duration_ms("+"))

    def test_logcat_displayed_both_forms(self):
        logs = P.parse_logcat_epoch(fx("logcat_epoch.txt"))
        self.assertEqual(len(logs), 4)
        d = P.find_displayed(logs, "org.ppsspp.ppsspp")
        self.assertEqual(d, [(1765000000.913, "org.ppsspp.ppsspp/.PpssppActivity", 812)])
        d = P.find_displayed(logs, "com.android.launcher3/com.android.launcher3.uioverlays.QuickstepLauncher")
        self.assertEqual(d[0][2], 1034)  # Android 13 form, no "for user"
        s = P.find_start(logs, "org.ppsspp.ppsspp/.PpssppActivity")
        self.assertEqual(s[0][0], 1765000000.101)

    def test_component(self):
        self.assertEqual(P.full_component("a.b/.C"), "a.b/a.b.C")
        self.assertEqual(P.parse_resolve_activity_brief(fx("resolve_home.txt")),
                         "cocoon.placeholder/cocoon.placeholder.MainActivity")
        self.assertIsNone(P.parse_resolve_activity_brief("No activity found\n"))


class InputAndClocks(unittest.TestCase):
    def test_getevent_t(self):
        ev = P.parse_getevent_t(fx("getevent_t.txt"))
        self.assertEqual(len(ev), 5)
        self.assertEqual(ev[0], (1234500000000, "/dev/input/event4", 1, 0x66, 1))
        self.assertEqual(ev[-1][4], -1)  # signed

    def test_getevent_t_single_device_form(self):
        ev = P.parse_getevent_t("[    5.000100] 0001 0130 00000001\n")
        self.assertEqual(ev, [(5000100000, None, 1, 0x130, 1)])

    def test_getevent_p(self):
        devs = P.parse_getevent_p(fx("getevent_p.txt"))
        self.assertEqual([d["name"] for d in devs], ["gpio-keys", "Odin Controller", "goodix_ts"])
        self.assertIn(0xC2, devs[0]["caps"][1])
        pad = devs[1]
        self.assertIn(0x13E, pad["caps"][1])  # from the continuation line
        self.assertEqual(pad["caps"][3], {0, 1, 0x10, 0x11})
        self.assertIn(0x35, devs[2]["caps"][3])

    def test_clock_offset(self):
        a = fx("dumpsys_alarm_head.txt")
        self.assertEqual(P.parse_alarm_now(a), (1765048800123, 702500))
        h = "Applications Graphics Acceleration Info:\nUptime: 701000 Realtime: 702500\n"
        # wall - mono = (RTC - ELAPSED) + (ELAPSED - UPTIME) = RTC - UPTIME
        self.assertEqual(P.wall_minus_mono_ms(a, h), 1765048800123 - 701000)
        self.assertIsNone(P.wall_minus_mono_ms("", h))

    def test_getprop(self):
        p = P.parse_getprop(fx("getprop.txt"))
        self.assertEqual(p["ro.build.version.release"], "13")



class LineEndings(unittest.TestCase):
    """An adb without the shell protocol (old platform-tools, some Windows setups) turns the device's \n into
    \r\n. Every parser must read both the same."""

    CASES = [("parse_proc_meminfo", "proc_meminfo_ours.txt"), ("parse_proc_meminfo", "proc_meminfo_stock.txt"),
             ("parse_dumpsys_meminfo", "dumpsys_meminfo_a13.txt"), ("parse_dumpsys_meminfo", "dumpsys_meminfo_a17.txt"),
             ("parse_gfxinfo", "gfxinfo_framestats_a13.txt"), ("parse_gfxinfo", "gfxinfo_framestats_a17.txt"),
             ("parse_sf_latency", "sf_latency.txt"), ("parse_sf_latency", "sf_latency_a17.txt"),
             ("parse_sf_list", "sf_list_a13.txt"), ("parse_sf_list", "sf_list_a17.txt"),
             ("parse_am_start_w", "am_start_w_cold.txt"), ("parse_am_start_w", "am_start_w_hot_a13.txt"),
             ("parse_logcat_epoch", "logcat_epoch.txt"), ("parse_getevent_t", "getevent_t.txt"),
             ("parse_getevent_p", "getevent_p.txt"), ("parse_getprop", "getprop.txt"),
             ("parse_alarm_now", "dumpsys_alarm_head.txt"), ("parse_resolve_activity_brief", "resolve_home.txt")]

    def test_crlf_parses_like_lf(self):
        for fn, name in self.CASES:
            text = fx(name)
            with self.subTest(parser=fn, fixture=name):
                parsed = getattr(P, fn)(text)
                self.assertTrue(parsed, "the fixture parses to nothing")
                self.assertEqual(getattr(P, fn)(text.replace("\n", "\r\n")), parsed)


if __name__ == "__main__":
    unittest.main()
