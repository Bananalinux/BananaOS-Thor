#!/usr/bin/env python3
"""Writes the parser fixtures in tests/fixtures/.

No Thor was attached when the harness was written, so these are NOT recordings: they are synthesized with the
exact print statements of the code that produces each dump (cited in benchlib/parse.py) and plausible SM8550
numbers. Package names of AYN's own apps and of Cocoon are placeholders (stock.thor.*, cocoon.placeholder):
the real ones come from `bench discover` on a device. Replace any fixture with a real capture when one exists:
the tests check structure and arithmetic, so they keep working with recorded data if the expected values in
test_parse.py are updated alongside.

Run: python3 tests/gen_fixtures.py   (rewrites the files; the committed fixtures are its output)
"""
import os
import random

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures")


def size9(kb):
    return "{:>9}K".format("{:,}".format(kb))  # stringifySize(kb*1024, 1024) = "%,9dK"


def mem_items(prefix, items, out):
    for label, kb, subs in items:
        out.append("%s%s: %s" % (prefix, size9(kb), label))
        for sl, skb in subs:
            out.append("%s%s: %s" % (prefix + "    ", size9(skb), sl))


def dumpsys_meminfo(with_rss, procs, oom, cats, totals):
    out = ["Applications Memory Usage (in Kilobytes):", "Uptime: %d Realtime: %d" % totals["clock"], ""]
    if with_rss:
        out += ["", "Total RSS by process:"]
        mem_items("  ", [(l, int(k * 1.6), []) for l, k in procs], out)
        out += ["", "Total RSS by OOM adjustment:"]
        mem_items("  ", [(l, int(k * 1.6), [(sl, int(sk * 1.6)) for sl, sk in s]) for l, k, s in oom], out)
        out += ["", "Total RSS by category:"]
        mem_items("  ", [(l, int(k * 1.6), []) for l, k in cats], out)
    else:
        out.append("")
    out += ["", "Total PSS by process:"]
    mem_items("  ", [(l, k, []) for l, k in procs], out)
    out += ["", "Total PSS by OOM adjustment:"]
    mem_items("  ", oom, out)
    out += ["", "Total PSS by category:"]
    mem_items("  ", [(l, k, []) for l, k in cats], out)
    out += ["", "Global Mapped Bitmaps:", "  Mapped: 0 bitmaps,         0K", ""]
    t = totals
    out.append("Total RAM: %s (status normal)" % size9(t["total"]).strip())
    out.append(" Free RAM: %s (%s cached pss + %s cached kernel + %s free)" % (
        size9(t["cached_pss"] + t["cached_kernel"] + t["free"]), size9(t["cached_pss"]),
        size9(t["cached_kernel"]), size9(t["free"])))
    out.append("DMA-BUF: %s (%s mapped + %s unmapped)" % (size9(345678), size9(210000), size9(135678)))
    out.append("DMA-BUF Heaps: %s" % size9(345678))
    out.append("DMA-BUF Heaps pool: %s" % size9(102400))
    out.append("      GPU: %s (%s dmabuf + %s private)" % (size9(80000), size9(60000), size9(20000)))
    out.append(" Used RAM: %s (%s used pss + %s kernel)" % (size9(t["used_pss"] + t["kernel"]),
                                                          size9(t["used_pss"]), size9(t["kernel"])))
    out.append(" Lost RAM: %s" % size9(t["lost"]))
    if t.get("swap_total"):
        out.append("     ZRAM: %s physical used for %s in swap (%s total swap)" % (
            size9(t["zram"]), size9(t["swap_used"]), size9(t["swap_total"])))
    out.append("   Tuning: 256 (large 512), oom   322,560K, restore limit   107,520K (high-end-gfx)")
    return "\n".join(out) + "\n"


def write(name, text):
    with open(os.path.join(HERE, name), "w") as f:
        f.write(text)


def gen_meminfo():
    # stock Android 13 at idle on its launcher: PSS sections only, '/ activities' in labels
    procs13 = [
        ("system (pid 1523)", 412345), ("com.android.systemui (pid 2101 / activities)", 251234),
        ("com.android.launcher3 (pid 2890 / activities)", 141200), ("surfaceflinger (pid 801)", 98123),
        ("stock.thor.menu (pid 2456)", 61234), ("com.google.android.gms.persistent (pid 2345)", 120456),
        ("vendor.qti.hardware.display.composer-service (pid 790)", 22345),
        ("android.hardware.audio.service (pid 702)", 17890),
        ("android.hardware.sensors-service.multihal (pid 712)", 9876),
        ("vendor.qti.hardware.perf2-hal-service (pid 731)", 8765),
        ("zygote64 (pid 630)", 45678), ("com.google.android.gms (pid 3120)", 99999),
    ]
    oom13 = [
        ("Native", 250123, [("surfaceflinger (pid 801)", 98123), ("zygote64 (pid 630)", 45678),
                            ("vendor.qti.hardware.display.composer-service (pid 790)", 22345)]),
        ("System", 412345, [("system (pid 1523)", 412345)]),
        ("Persistent", 432924, [("com.android.systemui (pid 2101 / activities)", 251234),
                                ("com.google.android.gms.persistent (pid 2345)", 120456),
                                ("stock.thor.menu (pid 2456)", 61234)]),
        ("Foreground", 141200, [("com.android.launcher3 (pid 2890 / activities)", 141200)]),
        ("Cached", 380456, [("com.google.android.gms (pid 3120)", 99999)]),
    ]
    cats = [("Native", 401234), ("Dalvik", 301234), ("Unknown", 99876), (".so mmap", 150123), ("GL mtrack", 61234)]
    write("dumpsys_meminfo_a13.txt", dumpsys_meminfo(False, procs13, oom13, cats, {
        "clock": (612345, 612345), "total": 11633384, "cached_pss": 380456, "cached_kernel": 6900000,
        "free": 511111, "used_pss": 1236592, "kernel": 821000, "lost": 189000, "zram": 12000,
        "swap_used": 48000, "swap_total": 4194300}))
    # ours (lineage-24.0): RSS sections first, no swap line, Cocoon as Home
    procs17 = [
        ("system (pid 1402)", 301234), ("com.android.systemui (pid 1980 / activities)", 160321),
        ("cocoon.placeholder (pid 2210 / activities)", 120000), ("surfaceflinger (pid 760)", 90123),
        ("org.bananaos.thormenu (pid 2011)", 30111),
        ("vendor.qti.hardware.display.composer-service (pid 745)", 21000),
        ("android.hardware.audio.service (pid 690)", 16000), ("zygote64 (pid 610)", 40000),
    ]
    oom17 = [
        ("Native", 210000, [("surfaceflinger (pid 760)", 90123), ("zygote64 (pid 610)", 40000)]),
        ("System", 301234, [("system (pid 1402)", 301234)]),
        ("Persistent", 190432, [("com.android.systemui (pid 1980 / activities)", 160321),
                                ("org.bananaos.thormenu (pid 2011)", 30111)]),
        ("Foreground", 120000, [("cocoon.placeholder (pid 2210 / activities)", 120000)]),
        ("Cached", 80000, []),
    ]
    write("dumpsys_meminfo_a17.txt", dumpsys_meminfo(True, procs17, oom17, cats, {
        "clock": (701000, 702500), "total": 11633384, "cached_pss": 80000, "cached_kernel": 7600000,
        "free": 1200000, "used_pss": 821666, "kernel": 700000, "lost": 150000}))


def proc_meminfo(total, free, avail, cached, swap_total, swap_free):
    rows = [("MemTotal", total), ("MemFree", free), ("MemAvailable", avail), ("Buffers", 4096),
            ("Cached", cached), ("SwapCached", 0), ("Active", 1500000), ("Inactive", 2500000),
            ("SwapTotal", swap_total), ("SwapFree", swap_free), ("Dirty", 120), ("AnonPages", 1300000),
            ("Mapped", 900000), ("Shmem", 30000), ("KReclaimable", 200000), ("Slab", 300000),
            ("KernelStack", 40000), ("PageTables", 60000), ("VmallocTotal", 263061440), ("CmaTotal", 0),
            ("CmaFree", 0)]
    return "".join("%-16s%8d kB\n" % (k + ":", v) for k, v in rows)


def gen_proc():
    write("proc_meminfo_stock.txt", proc_meminfo(11633384, 511111, 8020000, 6900000, 4194300, 4146300))
    write("proc_meminfo_ours.txt", proc_meminfo(11633384, 1200000, 9100000, 7600000, 0, 0))


A17_COLS = ["Flags", "FrameTimelineVsyncId", "IntendedVsync", "Vsync", "InputEventId", "HandleInputStart",
            "AnimationStart", "PerformTraversalsStart", "DrawStart", "FrameDeadline", "FrameStartTime",
            "FrameInterval", "WorkloadTarget", "AnimationTime", "SyncQueued", "SyncStart",
            "IssueDrawCommandsStart", "SwapBuffers", "FrameCompleted", "DequeueBufferDuration",
            "QueueBufferDuration", "GpuCompleted", "SwapBuffersCompleted", "DisplayPresentTime",
            "CommandSubmissionCompleted"]
# libs/hwui/FrameInfo.cpp FrameInfoNames at android-13.0.0_r1 (23 columns; note FrameInterval before
# FrameStartTime there, the other way round at lineage-24.0, which also adds WorkloadTarget and AnimationTime)
A13_COLS = ["Flags", "FrameTimelineVsyncId", "IntendedVsync", "Vsync", "InputEventId", "HandleInputStart",
            "AnimationStart", "PerformTraversalsStart", "DrawStart", "FrameDeadline", "FrameInterval",
            "FrameStartTime", "SyncQueued", "SyncStart", "IssueDrawCommandsStart", "SwapBuffers", "FrameCompleted",
            "DequeueBufferDuration", "QueueBufferDuration", "GpuCompleted", "SwapBuffersCompleted",
            "DisplayPresentTime", "CommandSubmissionCompleted"]


def frames(cols, durations_ms, period_ns, start_ns, flags_first=True):
    rows = []
    t = start_ns
    for i, d in enumerate(durations_ms):
        dn = int(d * 1e6)
        v = {c: 0 for c in cols}
        v["Flags"] = 1 if (flags_first and i == 0) else 0
        v["FrameTimelineVsyncId"] = 100000 + i
        v["IntendedVsync"] = t
        v["Vsync"] = t
        v["HandleInputStart"] = t + 200000
        v["AnimationStart"] = t + 300000
        v["PerformTraversalsStart"] = t + 400000
        v["DrawStart"] = t + 500000
        v["FrameDeadline"] = t + period_ns
        v["FrameStartTime"] = t
        v["FrameInterval"] = period_ns
        if "WorkloadTarget" in v:
            v["WorkloadTarget"] = period_ns
        v["SyncQueued"] = t + 900000
        v["SyncStart"] = t + 1000000
        v["IssueDrawCommandsStart"] = t + 1200000
        v["SwapBuffers"] = t + dn - 500000
        v["FrameCompleted"] = t + dn
        v["DequeueBufferDuration"] = 30000
        v["QueueBufferDuration"] = 50000
        v["GpuCompleted"] = t + dn - 100000
        v["SwapBuffersCompleted"] = t + dn - 400000
        rows.append(",".join(str(v[c]) for c in cols) + ",")
        t += period_ns * max(1, -(-dn // period_ns))
    return rows


def gfxinfo(pkg, cols, durations, period_ns, start_ns, summary):
    out = ["Applications Graphics Acceleration Info:", "Uptime: 900123 Realtime: 901623", "",
           "** Graphics info for pid 2210 [%s] **" % pkg, "",
           "Stats since: 880000000000ns",
           "Total frames rendered: %d" % summary[0], "Janky frames: %d (%.2f%%)" % (summary[1], summary[2]),
           "Janky frames (legacy): %d (%.2f%%)" % (summary[1] + 2, summary[2] + 1.0),
           "50th percentile: 6ms", "90th percentile: 9ms", "95th percentile: 12ms", "99th percentile: 21ms",
           "Number Missed Vsync: 3", "Number High input latency: 0", "Number Slow UI thread: 4",
           "Number Slow bitmap uploads: 0", "Number Slow issue draw commands: 1", "Number Frame deadline missed: 5",
           "Number Frame deadline missed (legacy): 7",
           "HISTOGRAM: 5ms=60 6ms=20 7ms=10 8ms=5 9ms=3 10ms=1 12ms=1",
           "50th gpu percentile: 3ms", "90th gpu percentile: 5ms", "95th gpu percentile: 6ms",
           "99th gpu percentile: 9ms", "GPU HISTOGRAM: 1ms=10 2ms=40 3ms=30", "",
           "Pipeline=Skia (Vulkan)", "", "Layout Cache Info:", "  Generation: 3", "",
           "Window: %s/%s.MainActivity" % (pkg, pkg), "Stats since: 880000000000ns",
           "Total frames rendered: %d" % summary[0], "Janky frames: %d (%.2f%%)" % (summary[1], summary[2]),
           "", "", "---PROFILEDATA---", ",".join(cols) + ","]
    out += frames(cols, durations, period_ns, start_ns)
    out += ["---PROFILEDATA---", "", "View hierarchy:", "", "  %s/%s.MainActivity/android.view.ViewRootImpl@1" %
            (pkg, pkg), "  45 views, 60.12 kB of render nodes", ""]
    return "\n".join(out) + "\n"


def gen_gfx():
    random.seed(7)
    # 120 Hz top screen: 8.333 ms period; 40 frames, a few slow ones
    d = [5.0, 6.1, 5.5, 7.0, 6.2, 9.5, 5.8, 6.0, 12.0, 6.3] * 4
    write("gfxinfo_framestats_a17.txt", gfxinfo("cocoon.placeholder", A17_COLS, d, 8333333,
                                                 900000000000, (40, 5, 12.5)))
    d13 = [10.0, 12.5, 15.0, 18.0, 35.0, 11.0, 14.0, 16.0]
    write("gfxinfo_framestats_a13.txt", gfxinfo("stock.thor.menu", A13_COLS, d13, 16666666,
                                                 500000000000, (8, 2, 25.0)))


def gen_sf():
    period = 8333333
    lines = [str(period)]
    t = 900000000000
    recs = []
    gaps = [1, 1, 1, 2, 1, 1, 1, 1, 3, 1] * 3  # in vsyncs
    for g in gaps:
        t += g * period
        recs.append((t - 2000000, t, t - 4000000))
    # Android 13 (frameworks/native android-13.0.0_r1, FrameTracker::dumpStats): the layer's own tracker prints 127
    # rows, oldest first; unused ones are zeros, a frame whose fences are pending is INT64_MAX
    rows = ["0\t0\t0"] * (126 - len(recs)) + ["%d\t%d\t%d" % r for r in recs] + \
           ["%d\t9223372036854775807\t%d" % (t + period, t)]
    write("sf_latency.txt", "\n".join(lines + rows) + "\n\n")
    # LineageOS 24.0 (FrameTimeline::generateFrameStats): only the layer's presented surface frames found in the
    # oldest <frames latched since --latency-clear> of the last 64 display frames; desired, actual, ready
    write("sf_latency_a17.txt", "\n".join(lines + ["%d\t%d\t%d" % r for r in recs[:12]]) + "\n\n")
    # trace_processor_shell -q configs/frametimeline.sql: a quoted CSV. The emulator's SurfaceView starts
    # presenting 180 ms after 1,000,000,000,000 ns; the launcher's window presented before and after.
    ft = ['"ts","dur","layer_name","jank_type","present_type","on_time_finish","gpu_composition"']
    lay = "TX - SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302"
    home = "TX - org.bananaos.launcher/org.bananaos.launcher.HomeActivity#245"
    for i in range(6):
        ft.append('%d,%d,"%s","None","On-time Present",1,0' % (999700000000 + i * 8333333, 12000000, home))
    for i, (j, pt) in enumerate([("None", "On-time Present")] * 5 + [("App Deadline Missed", "Late Present"),
                                                                       ("None", "Dropped Frame"),
                                                                       ("None", "On-time Present")]):
        ts = 1000000000000 + 160000000 + i * 8333333
        ft.append('%d,%d,"%s","%s","%s",%d,0' % (ts, 20000000 if i else 20000000, lay, j, pt, 0 if j != "None" else 1))
    write("tp_frametimeline.csv", "\n".join(ft) + "\n")
    write("sf_list_a17.txt", "\n".join([
        "RequestedLayerState{Display 0 name=\"Built-in Screen\"#1}",
        "RequestedLayerState{cocoon.placeholder/cocoon.placeholder.MainActivity#245 parentId=244}",
        "RequestedLayerState{SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity]#301 parentId=300 z=-2}",
        "RequestedLayerState{SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302 parentId=301}",
        "RequestedLayerState{org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity#299 parentId=298 !handle}",
        "RequestedLayerState{StatusBar#88 parentId=87 layerStack=1}",
    ]) + "\n")
    write("sf_list_a13.txt", "\n".join([
        "com.android.launcher3/com.android.launcher3.uioverlays.QuickstepLauncher#120",
        "SurfaceView[org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity](BLAST)#302",
        "StatusBar#88",
    ]) + "\n")


def gen_misc():
    write("am_start_w_cold.txt", "\n".join([
        "Starting: Intent { act=android.intent.action.VIEW dat=content://org.bananaos.files/... "
        "cmp=org.ppsspp.ppsspp/.PpssppActivity }",
        "Status: ok", "LaunchState: COLD", "Activity: org.ppsspp.ppsspp/.PpssppActivity", "TotalTime: 812",
        "WaitTime: 830", "Complete"]) + "\n")
    write("am_start_w_hot_a13.txt", "\n".join([
        "Starting: Intent { cmp=org.ppsspp.ppsspp/.PpssppActivity }",
        "Warning: Activity not started, its current task has been brought to the front",
        "Status: ok", "LaunchState: HOT", "Activity: org.ppsspp.ppsspp/.PpssppActivity", "TotalTime: 96",
        "WaitTime: 101", "Complete"]) + "\n")
    write("logcat_epoch.txt", "\n".join([
        "--------- beginning of main",
        "1765000000.101  1402  1500 I ActivityTaskManager: START u0 {act=android.intent.action.VIEW "
        "cmp=org.ppsspp.ppsspp/.PpssppActivity} with LAUNCH_SINGLE_TOP from uid 2000 (BAL_ALLOW_PERMISSION) result code=0",
        "1765000000.250  1402  1420 I ActivityManager: Start proc 4321:org.ppsspp.ppsspp/u0a150 for next-top-activity "
        "{org.ppsspp.ppsspp/org.ppsspp.ppsspp.PpssppActivity}",
        "1765000000.913  1402  1460 I ActivityTaskManager: Displayed org.ppsspp.ppsspp/.PpssppActivity for user 0: +812ms",
        "1765000005.000  1523  1560 I ActivityTaskManager: Displayed com.android.launcher3/.uioverlays.QuickstepLauncher: +1s34ms",
    ]) + "\n")
    write("getevent_t.txt", "\n".join([
        "add device 1: /dev/input/event4",
        "  name:     \"Odin Controller\"",
        "[    1234.500000] /dev/input/event4: 0001 0066 00000001",
        "[    1234.500001] /dev/input/event4: 0000 0000 00000000",
        "[    1234.560000] /dev/input/event4: 0001 0066 00000000",
        "[    1234.560001] /dev/input/event4: 0000 0000 00000000",
        "[    1235.000000] /dev/input/event4: 0003 0010 ffffffff",
    ]) + "\n")
    write("getevent_p.txt", "\n".join([
        "add device 1: /dev/input/event2",
        "  bus:      0019", "  vendor    0001", "  product   0001", "  version   0100",
        "  name:     \"gpio-keys\"", "  location: \"gpio-keys/input0\"", "  id:       \"\"",
        "  version:  1.0.1",
        "  events:", "    KEY (0001): 0072  0073  00c2", "    SW  (0005): 0000",
        "  input props:", "    <none>",
        "add device 2: /dev/input/event4",
        "  name:     \"Odin Controller\"",
        "  events:",
        "    KEY (0001): 0066  009e  0130  0131  0133  0134  0136  0137  013a  013b",
        "                013c  013d  013e",
        "    ABS (0003): 0000  : value 0, min -32768, max 32767, fuzz 0, flat 0, resolution 0",
        "                0001  : value 0, min -32768, max 32767, fuzz 0, flat 0, resolution 0",
        "                0010  : value 0, min -1, max 1, fuzz 0, flat 0, resolution 0",
        "                0011  : value 0, min -1, max 1, fuzz 0, flat 0, resolution 0",
        "  input props:", "    <none>",
        "add device 3: /dev/input/event1",
        "  name:     \"goodix_ts\"",
        "  events:", "    KEY (0001): 014a", "    ABS (0003): 0035  : value 0, min 0, max 1079, fuzz 0, flat 0, resolution 0",
        "                0036  : value 0, min 0, max 1919, fuzz 0, flat 0, resolution 0",
        "                0039  : value 0, min 0, max 65535, fuzz 0, flat 0, resolution 0",
        "  input props:", "    INPUT_PROP_DIRECT",
    ]) + "\n")
    write("dumpsys_alarm_head.txt", "\n".join([
        "Current Alarm Manager state:",
        "  Settings:", "    min_futurity=+5s0ms", "",
        "  Current time: 2026-12-06 19:20:00.123",
        "nowRTC=1765048800123=2026-12-06 19:20:00.123 nowELAPSED=702500",
        "mLastTimeChangeClockTime=1765040000000=2026-12-06 16:53:20.000",
    ]) + "\n")
    write("getprop.txt", "\n".join([
        "[ro.build.fingerprint]: [AYN/Thor/Thor:13/TKQ1.221114.001/20260112.215904:user/release-keys]",
        "[ro.product.model]: [AYN Thor]", "[ro.build.version.release]: [13]", "[sys.boot_completed]: [1]",
    ]) + "\n")
    write("resolve_home.txt", "priority=0 preferredOrder=0 match=0x108000 specificIndex=-1 isDefault=true\n"
                              "cocoon.placeholder/cocoon.placeholder.MainActivity\n")


if __name__ == "__main__":
    os.makedirs(HERE, exist_ok=True)
    gen_meminfo()
    gen_proc()
    gen_gfx()
    gen_sf()
    gen_misc()
    print("fixtures written to", HERE)
