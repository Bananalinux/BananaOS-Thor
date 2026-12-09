"""The measurement protocol: the same steps on the stock firmware and on ours, driven over adb.

Every raw dump is kept under <results>/raw/ so any figure can be re-derived or audited later; metrics go to
<results>/metrics.jsonl, one JSON object per line: {"metric", "value", "unit", "run", "info"}.
"""

import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
import threading
import time

from . import actions as A
from . import parse as P
from .stats import describe

QUIET_NS = 300 * 1000000  # a layer counts as newly shown if it presented nothing in the 300 ms before t0


class Session:
    def __init__(self, adb, profile, outdir, log=None, dry=False):
        self.adb, self.p, self.outdir, self.dry = adb, profile, outdir, dry
        self.log = log or (lambda s: sys.stderr.write(s + "\n"))
        os.makedirs(os.path.join(outdir, "raw"), exist_ok=True)
        self._metrics = open(os.path.join(outdir, "metrics.jsonl"), "a")
        self._devices = None
        self._offset = None
        self._launcher = None
        self._fsrc = None

    def close(self):
        self._metrics.close()

    # ----------------------------------------------------------------------------------------- bookkeeping

    def record(self, metric, value, unit, run, **info):
        if value is None:
            self.log("  %s: (no value) %s" % (metric, info.get("why", "")))
        else:
            self.log("  %s = %s %s" % (metric, round(value, 2) if isinstance(value, float) else value, unit))
        self._metrics.write(json.dumps({"metric": metric, "value": value, "unit": unit, "run": run,
                                        "info": info}, sort_keys=True) + "\n")
        self._metrics.flush()

    def raw(self, name, text):
        safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", name)
        with open(os.path.join(self.outdir, "raw", safe), "w") as f:
            f.write(text)
        return text

    def sh(self, cmd, name=None, timeout=180):
        out = self.adb.shell(cmd, timeout=timeout)
        if name:
            self.raw(name, out)
        return out

    # --------------------------------------------------------------------------------------------- device

    def meta(self):
        props = P.parse_getprop(self.sh("getprop"))
        keep = {k: v for k, v in props.items() if k.startswith(("ro.build.", "ro.product.", "ro.lineage.",
                                                                 "ro.hypnos.", "ro.surface_flinger.",
                                                                 "ro.config.", "persist.sys.", "ro.boot.hardware"))}
        m = {"profile": self.p.label, "profile_path": self.p.path, "edition": self.p.get("device", "edition"),
             "props": keep, "time": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
             "launcher": self.launcher(), "launcher_top": self.launchers()["top"][1],
             "launcher_bottom": self.launchers()["bottom"][1], "menu": self.p.get("packages", "menu"),
             "game": self.p.get("game", "package"), "game_name": self.p.get("game", "name"),
             "quick": self.p.getbool("protocol", "quick"), "frame_source": self.frame_source(),
             "runs": {k: self.p.getint("protocol", k + "_runs", 0) for k in ("ram", "timing", "frame")}}
        with open(os.path.join(self.outdir, "meta.json"), "w") as f:
            json.dump(m, f, indent=1, sort_keys=True)
        return m

    def launcher(self):
        """The HOME package (top panel)."""
        return self.launchers()["top"][0]

    def launchers(self):
        """{'top': (pkg, component), 'bottom': (pkg, component)}: the HOME activity (display 0) and the
        SECONDARY_HOME activity (the bottom panel), each from the profile's [packages] launcher /
        launcher_bottom, or with 'auto' resolved on the device (cmd package resolve-activity). Ours by default:
        HypnosLauncher (.HomeActivity top, .BottomActivity bottom); stock: AYN's launcher."""
        if self._launcher:
            return self._launcher
        res = {}
        for screen, key, cat in (("top", "launcher", "HOME"), ("bottom", "launcher_bottom", "SECONDARY_HOME")):
            v = self.p.get("packages", key, "auto")
            comp = None
            if not v or v == "auto":
                out = self.sh("cmd package resolve-activity --brief -a android.intent.action.MAIN "
                              "-c android.intent.category.%s" % cat)
                comp = P.parse_resolve_activity_brief(out)
                v = comp.split("/")[0] if comp else ""
            elif "/" in v:
                comp, v = v, v.split("/")[0]
            res[screen] = (v, P.full_component(comp) if comp else None)
        if not res["bottom"][0]:
            res["bottom"] = res["top"]
        self._launcher = res
        return res

    def frame_source(self):
        """Where present times come from: 'latency' (dumpsys SurfaceFlinger --latency, polled) or 'perfetto' (a
        frame-timeline trace around each timed action, read with trace_processor_shell on the host).
        [protocol] frame_source = auto picks by SDK: up to 33 (Android 13, stock) --latency reads each layer's own
        128-frame FrameTracker; on LineageOS 24.0 (Android 17) --latency is answered from FrameTimeline's last 64
        display frames, oldest first, so it can miss a new window's first frames (release-criteria.md, "Frame
        sources"). SDK 34-36 were not checked; auto treats them like 17."""
        if not self._fsrc:
            self._fsrc = pick_frame_source(self.p, self.adb)
        return self._fsrc

    def input_devices(self):
        if self._devices is None:
            self._devices = P.parse_getevent_p(self.sh("getevent -p", "getevent-p.txt"))
        return self._devices

    def aliases(self):
        return {k: self.p.get("input", k) for k in self.p.cp.options("input")}

    def calibrate(self):
        """wall - CLOCK_MONOTONIC in ms (parse.wall_minus_mono_ms); median of three readings."""
        vals = []
        for _ in range(3):
            a = self.sh("dumpsys alarm | grep -m1 nowRTC=")
            h = self.sh("dumpsys gfxinfo %s | grep -m1 Uptime:" % shlex.quote(self.p.get("packages", "systemui")))
            v = P.wall_minus_mono_ms(a, h)
            if v is not None:
                vals.append(v)
        self._offset = sorted(vals)[len(vals) // 2] if vals else None
        return self._offset

    def prepare(self):
        """Screens on and staying on, keyguard gone, on Home: the state every scenario starts from."""
        self.run_steps(self.p.get("actions", "wake"))
        self.sh("svc power stayon true")
        if self.p.getbool("protocol", "radios_on", True):
            # Wi-Fi and Bluetooth on, as both firmwares ship (docs/gaming-lineage/ram-budget.md, Method)
            self.sh("svc wifi enable; svc bluetooth enable 2>/dev/null || cmd bluetooth_manager enable; true")
        self.go_home()

    def go_home(self):
        self.run_steps(self.p.get("actions", "home"))
        time.sleep(self.p.getfloat("actions", "home_settle_s", 3))

    def screens_on(self):
        out = self.sh("dumpsys display | grep -E 'mScreenState=|mState='")
        return len(re.findall(r"(?:mScreenState|mState)=ON", out))

    def run_steps(self, action):
        """Run an action without measuring it."""
        if not action:
            return ""
        steps = A.parse_action(action)
        script, _ = A.compile_action(steps, self.aliases(), self.input_devices() if self._needs_dev(steps) else [])
        return self.adb.shell(script)

    @staticmethod
    def _needs_dev(steps):
        return any(s.kind in ("key", "hold", "hat", "tap") for s in steps)

    def start_game(self, cold=False):
        args = self.p.get("game", "start")
        if not args:
            raise RuntimeError("profile [game] start is empty")
        return self.sh("am start -W %s%s" % ("-S " if cold else "", args))

    # ----------------------------------------------------------------------------------- one timed action

    def timed_action(self, name, action, watch, after_s=None, until_frame_of=None, timeout_s=None):
        """Run `action` with getevent and SurfaceFlinger polling around it.

        watch: packages whose layers are polled. until_frame_of: keep polling (up to timeout_s) until that
        package has a newly shown layer with a present after t0, then after_s more.
        Returns {t0, t0_source, layers: {layer: records}, marks, events, output}."""
        steps = A.parse_action(action)
        script, anchor = A.compile_action(steps, self.aliases(),
                                          self.input_devices() if self._needs_dev(steps) else [])
        if self._offset is None:
            self.calibrate()
        after_s = self.p.getfloat("protocol", "after_action_s", 3) if after_s is None else after_s
        timeout_s = timeout_s or self.p.getfloat("protocol", "first_frame_timeout_s", 20)
        poll = self.p.getfloat("protocol", "poll_interval_s", 0.3)

        fsrc = self.frame_source()
        trace = self.perfetto_start(name, None, light=True) if fsrc == "perfetto" else None
        window_s = self.p.getfloat("protocol", "frame_window_s", 4)
        evf = tempfile.NamedTemporaryFile(prefix="bench-ev-", suffix=".txt", delete=False)
        ev = self.adb.popen_shell("getevent -t", evf)
        poller = SfPoller(self.adb, watch, latency=(fsrc != "perfetto"))
        time.sleep(0.5)  # getevent opens every device first
        poller.poll()
        time.sleep(poll)
        poller.poll()

        if A.has_manual(steps):
            for s in steps:
                if s.kind == "manual":
                    self.log(">>> " + s.arg)
        act_out = {}

        def run():
            try:
                act_out["out"] = self.adb.shell(script, timeout=600)
            except Exception as e:  # re-raised below in the caller's thread: a lost device must stop the run
                act_out["error"] = e

        th = threading.Thread(target=run)
        th.start()
        t_end = None
        t_done = None
        hard_end = time.time() + timeout_s + after_s + (60 if A.has_manual(steps) else 0)
        while time.time() < hard_end:
            time.sleep(poll)
            poller.poll()
            if th.is_alive():
                continue
            if "error" in act_out:
                break
            t_done = t_done or time.time()
            if t_end is None:
                if until_frame_of is None:
                    t_end = time.time() + after_s
                elif trace is not None:
                    # no live present times while tracing: stop once the package shows a new layer, or after
                    # frame_window_s (a window that already existed, e.g. the launcher coming back)
                    if poller.new_layer(until_frame_of) or time.time() - t_done >= window_s:
                        t_end = time.time() + max(after_s, 1.0)
                else:
                    t0 = self._t0(act_out.get("out", ""), anchor, evf.name)[0]
                    if t0 is not None and first_new_present(poller.layers, until_frame_of, t0) is not None:
                        t_end = time.time() + after_s
            if t_end is not None and time.time() >= t_end:
                break
        th.join()
        try:
            ev.terminate()
        except Exception:
            pass
        if "error" in act_out:
            evf.close()
            os.unlink(evf.name)
            raise act_out["error"]
        self.adb.shell("pkill -f 'getevent -t' 2>/dev/null; true")
        evf.close()
        with open(evf.name, "rb") as f:
            evtext = f.read().decode("utf-8", "replace")
        os.unlink(evf.name)
        out = act_out.get("out", "")
        self.raw(name + ".action.txt", script + "\n# output\n" + out)
        self.raw(name + ".getevent.txt", evtext)
        layers, rows, why = poller.layers, None, None
        if trace is not None:
            rows = self.perfetto_rows(self.perfetto_finish(trace))
            if rows is None:
                why = "frame_source perfetto needs trace_processor_shell on the host (PATH or TRACE_PROCESSOR)"
                layers = {}
            else:
                layers = layers_from_frametimeline(rows)
        self.raw(name + ".sf.json", json.dumps({k: v for k, v in layers.items()}))
        t0, src = self._t0(out, anchor, evf.name, evtext)
        return {"t0": t0, "t0_source": src, "layers": layers, "events": P.parse_getevent_t(evtext),
                "output": out, "marks": A.parse_marks(out), "ft_rows": rows, "frame_source": fsrc, "why": why}

    def _t0(self, out, anchor, evpath, evtext=None):
        marks = A.parse_marks(out)
        if anchor is None:
            return None, None
        wall = (marks.get(anchor["index"]) or [None])[0]
        if evtext is None:
            try:
                with open(evpath, "rb") as f:
                    evtext = f.read().decode("utf-8", "replace")
            except OSError:
                evtext = ""
        if anchor.get("type") is not None:
            window = 120 * 10**9 if anchor["kind"] == "manual" else 2 * 10**9
            ns = A.find_anchor_event(P.parse_getevent_t(evtext), anchor, wall, self._offset, window)
            if ns is not None:
                return ns, "getevent"
        if wall is not None and self._offset is not None:
            return wall - int(round(self._offset)) * 1000000, "wall"
        return None, None

    # ------------------------------------------------------------------------------------------------- RAM

    def ram_snapshot(self, phase, run, extra_procs=None):
        mi = P.parse_proc_meminfo(self.sh("cat /proc/meminfo", "%s-run%d-proc-meminfo.txt" % (phase, run)))
        s = P.meminfo_summary(mi)
        for k in ("used_kb", "mem_available_kb", "swap_used_kb", "mem_total_kb"):
            self.record("ram.%s.%s" % (phase, k), s[k], "kB", run)
        dm = P.parse_dumpsys_meminfo(self.sh("dumpsys meminfo", "%s-run%d-dumpsys-meminfo.txt" % (phase, run),
                                             timeout=300))
        for k in ("used_ram_kb", "lost_ram_kb", "free_ram_kb"):
            if k in dm:
                self.record("ram.%s.dumpsys_%s" % (phase, k), dm[k], "kB", run)
        for k, v in sorted(P.oom_metrics(dm).items()):
            self.record("ram.%s.oom.%s_kb" % (phase, k), v, "kB", run)
        procs = {
            "system_server": [self.p.get("processes", "system_server")],
            "systemui": [self.p.get("processes", "systemui")],
            "surfaceflinger": [self.p.get("processes", "surfaceflinger")],
            "hals": self.p.getlist("processes", "hals"),
            # the launcher's process(es) on both panels (one package for HypnosLauncher, maybe two elsewhere)
            "launcher": sorted({re.escape(p) + "(:.*)?" for p, _ in self.launchers().values() if p}),
            "menu": [re.escape(self.p.get("packages", "menu"))] if self.p.get("packages", "menu") else [],
        }
        procs.update(extra_procs or {})
        for key, pats in procs.items():
            if not pats:
                continue
            kb, names = P.pss_of(dm, pats)
            self.record("ram.%s.pss.%s_kb" % (phase, key), kb if names else None, "kB", run,
                        processes=names, why="" if names else "no process matched %s" % pats)
        self.record("ram.%s.screens_on" % phase, self.screens_on(), "count", run)
        return s, dm

    def ram(self):
        """K boots; on each: Home, settle, `am kill-all` (the background processes Android would keep cached),
        idle snapshot; then the game for M minutes, play snapshot (the protocol of docs/gaming-lineage/
        ram-budget.md: same Thor and RAM variant, median of the boots)."""
        runs = self.p.getint("protocol", "ram_runs", 3)
        settle = self.p.getfloat("protocol", "idle_settle_min", 5) * 60
        play = self.p.getfloat("protocol", "play_min", 10) * 60
        reboot = self.p.getbool("protocol", "reboot_between_ram_runs", True)
        kill_all = self.p.getbool("protocol", "kill_all_before_idle", True)
        game = self.p.get("game", "package")
        for run in range(1, runs + 1):
            self.log("RAM run %d/%d" % (run, runs))
            if reboot:
                self.adb.reboot()
                time.sleep(10)
            self.prepare()
            self.log("  settling %.0f s on Home" % settle)
            time.sleep(settle)
            if kill_all:
                self.sh("am kill-all")
                time.sleep(self.p.getfloat("protocol", "kill_all_settle_s", 30))
            self.ram_snapshot("idle", run)
            if game:
                self.ram_play(run, play)

    def ram_play(self, run, play_s):
        game = self.p.get("game", "package")
        self.start_game(cold=True)
        time.sleep(3)
        since = self._device_epoch()
        pid_before = self.sh("pidof %s" % shlex.quote(game)).strip()
        self.log("  playing %.0f s" % play_s)
        time.sleep(play_s)
        pid_after = self.sh("pidof %s" % shlex.quote(game)).strip()
        _, dm = self.ram_snapshot("play", run, {"game": [re.escape(game) + "(:.*)?"]})
        game_kb, _ = P.pss_of(dm, [re.escape(game) + "(:.*)?"])
        if "used_ram_kb" in dm:
            self.record("ram.play.system_overhead_kb", dm["used_ram_kb"] - game_kb if game_kb else None, "kB", run,
                        why="" if game_kb else "the game's process was not in dumpsys meminfo")
        killed = 1 if pid_before != pid_after else 0
        logs = self.sh("logcat -d -b main -b system -b events -v epoch -t %.3f" % since,
                       "play-run%d-logcat.txt" % run)
        kill_lines = count_kill_lines(logs, game, pid_before)
        # a game that was not running after its start was never played: no verdict on kills, not a kill
        self.record("ram.play.game_killed", max(killed, 1 if kill_lines else 0) if pid_before else None, "count",
                    run, pid_before=pid_before, pid_after=pid_after, kill_log_lines=kill_lines,
                    why="" if pid_before else "the game was not running 3 s after am start (pidof found nothing)")
        self.sh("am force-stop " + shlex.quote(game))
        self.go_home()

    # ------------------------------------------------------------------------------------------------- boot

    def boot(self):
        """K cold boots; the milestones from agent 8's android/homeboot/tools/boot-markers.sh (reused, not
        duplicated: this captures the three logs it reads right after boot, then runs it with --from)."""
        script = find_boot_markers()
        if not script:
            raise RuntimeError("android/homeboot/tools/boot-markers.sh not found in this checkout")
        runs = self.p.getint("protocol", "ram_runs", 3)
        for run in range(1, runs + 1):
            self.log("boot run %d/%d" % (run, runs))
            self.adb.reboot()
            d = os.path.join(self.outdir, "raw", "boot-run%d" % run)
            os.makedirs(d, exist_ok=True)
            time.sleep(20)  # let Home draw; the ring buffers still hold the boot
            for name, cmd in (("events.log", "logcat -b events -d -v uptime"),
                              ("main.log", "logcat -b main -b system -d -v uptime"),
                              ("bootstat.txt", "bootstat -p 2>/dev/null; true")):
                with open(os.path.join(d, name), "w") as f:
                    f.write(self.adb.shell(cmd))
            out = subprocess.run(["sh", script, "--from", d, "--home", self.launcher()], stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT).stdout.decode("utf-8", "replace")
            self.raw("boot-run%d-markers.txt" % run, out)
            for key, ms in parse_boot_markers(out).items():
                self.record("boot.%s_ms" % key, ms, "ms", run)

    # ---------------------------------------------------------------------------------------------- timings

    def _logcat_since(self, epoch_s, name):
        t = "%.3f" % epoch_s
        return P.parse_logcat_epoch(self.sh("logcat -d -v epoch -t %s" % t, name))

    def _device_epoch(self):
        out = self.sh("date +%s%N").strip()
        return int(out) / 1e9 if out.isdigit() else time.time()

    def launch(self, kind, run):
        """am start -W from the shell, cold (-S: the process killed first) or warm (game in the background)."""
        game = self.p.get("game", "package")
        args = self.p.get("game", "start")
        if kind == "warm":
            self.start_game()
            time.sleep(5)
            self.go_home()
            time.sleep(2)
        else:
            self.go_home()
        since = self._device_epoch() - 0.5
        if self._offset is None:
            self.calibrate()
        res = self.timed_action("launch_%s-run%d" % (kind, run), "am:-W %s%s" % ("-S " if kind == "cold" else "",
                                                                                 args),
                                [game], until_frame_of=game)
        am = P.parse_am_start_w(res["output"])
        m = "timing.launch_%s" % kind
        self.record(m + ".am_total_ms", am.get("total_ms"), "ms", run, launch_state=am.get("launch_state"),
                    status=am.get("status"))
        self.record(m + ".am_wait_ms", am.get("wait_ms"), "ms", run)
        logs = self._logcat_since(since, "launch_%s-run%d-logcat.txt" % (kind, run))
        disp = P.find_displayed(logs, game)
        self.record(m + ".displayed_ms", disp[-1][2] if disp else None, "ms", run,
                    why="" if disp else "no Displayed line (hot launches may not log one)")
        start = P.find_start(logs, game)
        t_start = None
        if start and self._offset is not None:
            t_start = int(round(start[-1][0] * 1000)) * 1000000 - int(round(self._offset)) * 1000000
        for label, svonly in (("first_window_frame_ms", False), ("first_surface_frame_ms", True)):
            ref = t_start if t_start is not None else res["t0"]
            fp = first_new_present(res["layers"], game, ref, surfaceview_only=svonly) if ref else None
            self.record(m + "." + label, (fp[0] - ref) / 1e6 if fp else None, "ms", run,
                        t0="START log line" if t_start is not None else res["t0_source"],
                        layer=fp[1] if fp else None)

    def action_to_frame(self, metric, run, action, pkg, prepare=None, settle=True, surfaceview_only=False,
                        name_has=None):
        if prepare:
            self.run_steps(prepare)
            time.sleep(1.5)
        if not action:
            self.record(metric + ".frame_ms", None, "ms", run, why="no action configured")
            return None
        res = self.timed_action("%s-run%d" % (metric, run), action, [pkg], until_frame_of=pkg)
        t0 = res["t0"]
        fp = first_new_present(res["layers"], pkg, t0, surfaceview_only=surfaceview_only,
                               name_has=name_has) if t0 else None
        self.record(metric + ".frame_ms", (fp[0] - t0) / 1e6 if fp else None, "ms", run,
                    t0_source=res["t0_source"], layer=fp[1] if fp else None, frame_source=res["frame_source"],
                    **({"why": res["why"]} if res.get("why") and not fp else {}))
        if settle and fp:
            st = settle_time(res["layers"][fp[1]], t0)
            self.record(metric + ".settled_ms", (st - t0) / 1e6 if st else None, "ms", run)
        return res

    def timing(self, only=None):
        runs = self.p.getint("protocol", "timing_runs", 10)
        game = self.p.get("game", "package")
        launcher = self.launcher()
        menu_pkg = self.p.get("packages", "menu")
        b = self.p.get("app_b", "package")
        want = (lambda n: only is None or n in only)
        self.prepare()
        self.calibrate()
        for run in range(1, runs + 1):
            self.log("timing run %d/%d" % (run, runs))
            if want("launch_cold"):
                self.launch("cold", run)
            if want("launch_warm"):
                self.launch("warm", run)
            if want("tap_launch"):
                self.sh("am force-stop " + shlex.quote(game))
                self.go_home()
                self.action_to_frame("timing.tap_to_game", run, self.p.get("actions", "tap_game"), game,
                                     prepare=self.p.get("actions", "tap_game_prepare"), surfaceview_only=False)
            if want("home"):
                self.start_game()
                time.sleep(5)
                # the top panel's HOME activity (the bottom panel's launcher may already be on screen)
                top = self.launchers()["top"][1]
                self.action_to_frame("timing.home", run, self.p.get("actions", "home"), launcher,
                                     name_has=top.split("/", 1)[1] if top else None)
                time.sleep(2)
            if want("resume"):
                resume = self.p.get("actions", "resume") or "am:" + self.p.get("game", "start")
                self.action_to_frame("timing.resume", run, resume, game)
                time.sleep(2)
            if b and want("switch_intent"):
                self.sh("am start -W " + self.p.get("app_b", "start"))
                time.sleep(3)
                self.start_game()
                time.sleep(3)
                res = self.timed_action("switch_intent-run%d" % run, "am:-W " + self.p.get("app_b", "start"), [b],
                                        until_frame_of=b)
                am = P.parse_am_start_w(res["output"])
                self.record("timing.switch_intent.am_total_ms", am.get("total_ms"), "ms", run,
                            launch_state=am.get("launch_state"))
                fp = first_new_present(res["layers"], b, res["t0"]) if res["t0"] else None
                self.record("timing.switch_intent.frame_ms", (fp[0] - res["t0"]) / 1e6 if fp else None, "ms", run,
                            t0_source="%s (includes am's start-up)" % res["t0_source"],
                            frame_source=res["frame_source"])
            if b and want("switch_menu"):
                self.start_game()
                time.sleep(3)
                self.action_to_frame("timing.switch_menu", run, self.p.get("actions", "menu_switch_to_b"), b)
            if menu_pkg and want("menu_open"):
                self.start_game()
                time.sleep(3)
                self.action_to_frame("timing.menu_open", run, self.p.get("actions", "menu_open"), menu_pkg)
                self.run_steps(self.p.get("actions", "menu_close"))
                time.sleep(1)

    # ------------------------------------------------------------------------------------------ frame pacing

    def period_for(self, which):
        return self.p.getint("displays", "%s_period_ns" % which, 8333333 if which == "top" else 16666667)

    def frames_scenario(self, name, pkgs, action, run, screens, before=None, after=None):
        """Frame pacing of `pkgs` while `action` runs. screens: [(screen, activity class or None, period_ns)];
        each window (gfxinfo) and layer (SurfaceFlinger) is put on the screen whose activity class it names
        (the first screen when none matches), and measured against that screen's vsync period. Metrics:
        frames.<name>.<screen>.hwui.* and frames.<name>.<screen>.sf.* ."""
        if before:
            self.run_steps(before)
            time.sleep(1.5)
        pkgs = [p for p in dict.fromkeys(pkgs) if p]
        for pkg in pkgs:
            self.sh("dumpsys gfxinfo %s reset" % shlex.quote(pkg))
        self.sh("dumpsys SurfaceFlinger --latency-clear")
        # with frame_source perfetto, timed_action's own trace gives the frame-timeline figures
        trace = self.perfetto_start(name, run) if (self.p.getbool("protocol", "perfetto") and
                                                   self.frame_source() != "perfetto") else None
        res = self.timed_action("%s-run%d" % (name, run), action, pkgs, after_s=1.5)
        windows = []
        for pkg in pkgs:
            g = P.parse_gfxinfo(self.sh("dumpsys gfxinfo %s framestats" % shlex.quote(pkg),
                                        "%s-run%d-gfxinfo-%s.txt" % (name, run, pkg)))
            windows += g["windows"]
        t0 = res["t0"] or 0
        for screen, rows, layers, period in split_by_screen(windows, res["layers"], screens):
            base = "frames.%s.%s" % (name, screen)
            fm = P.frame_metrics_from_framestats(rows, period)
            # the frame times themselves, per panel, for the HTML report's distribution charts
            self.raw("%s-run%d-frametimes-%s.json" % (name, run, screen), json.dumps({
                "period_ns": period, "ms": [(r["FrameCompleted"] - r["IntendedVsync"]) / 1e6 for r in rows
                                            if r.get("FrameCompleted", 0) > r.get("IntendedVsync", 0) > 0]}))
            for k in ("p50_ms", "p90_ms", "p99_ms", "janky_pct", "missed_vsyncs", "frames"):
                self.record("%s.hwui.%s" % (base, k), fm[k], _unit(k), run, period_ns=period)
            # SurfaceFlinger: the screen's layer that presented most during the scenario
            best = max(layers, key=lambda l: len(res["layers"][l]), default=None)
            if best:
                recs = [r for r in res["layers"][best] if r[1] >= t0]
                sm = P.frame_metrics_from_sf(recs, period)
                for k in ("p50_ms", "p90_ms", "p99_ms", "janky_pct", "missed_vsyncs", "frames"):
                    self.record("%s.sf.%s" % (base, k), sm[k], _unit(k), run, layer=best, period_ns=period)
        if trace:
            self.perfetto_stop(trace, name, run, pkgs[0] if pkgs else "", screens[0][2])
        elif res.get("ft_rows"):
            for k, v in frametimeline_metrics(res["ft_rows"], pkgs[0] if pkgs else "").items():
                self.record("frames.%s.ft.%s" % (name, k), v, _unit(k), run)
        if after:
            self.run_steps(after)
            time.sleep(1)

    def frames(self, only=None):
        runs = self.p.getint("protocol", "frame_runs", 5)
        L = self.launchers()
        cls = lambda comp: comp.split("/", 1)[1] if comp else None
        launcher_screens = [("top", cls(L["top"][1]), self.period_for("top")),
                            ("bottom", cls(L["bottom"][1]), self.period_for("bottom"))]
        menu = self.p.get("packages", "menu")
        self.prepare()
        for run in range(1, runs + 1):
            self.log("frames run %d/%d" % (run, runs))
            # the launcher on both panels: one scenario per panel's own scroll action; both panels measured in each
            for scen, key in (("launcher_scroll", "scroll"), ("launcher_scroll_bottom", "scroll_bottom")):
                act = self.p.get("actions", key)
                if act and (only is None or key in only):
                    self.go_home()
                    self.frames_scenario(scen, [L["top"][0], L["bottom"][0]], act, run, launcher_screens)
            if menu and (only is None or "menu" in only) and self.p.get("actions", "menu_open"):
                self.start_game()
                time.sleep(3)
                d = self.p.get("actions", "menu_display", "bottom")
                self.frames_scenario("menu_open", [menu], self.p.get("actions", "menu_open"), run,
                                     [(d, None, self.period_for(d))], after=self.p.get("actions", "menu_close"))

    # -------------------------------------------------------------------------------------------- perfetto

    PERFETTO_DIR = "/data/misc/perfetto-traces"

    def perfetto_start(self, name, run, light=False):
        """light: configs/perfetto-frames.pbtxt (frame timeline only, for timed actions: no atrace overhead in
        what is being timed); otherwise configs/perfetto-frametimeline.pbtxt (with scheduling and atrace)."""
        base = "perfetto-frames" if light else "perfetto-frametimeline"
        cfg = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "configs", base + ".pbtxt")
        remote_cfg = "/data/local/tmp/bench-%s.pbtxt" % base
        self.adb.run(["push", cfg, remote_cfg], timeout=60)
        out = "%s/bench-%s%s.pftrace" % (self.PERFETTO_DIR, name, "" if run is None else "-run%d" % run)
        traced_was_off = self.traced_on()
        # perfetto can't open a config file under /data/local/tmp on user builds (SELinux), so it is piped
        pid = self.sh("cat %s | perfetto --txt -c - -o %s --background" % (remote_cfg, out)).strip().split()
        time.sleep(1.5)
        return {"remote": out, "pid": pid[-1] if pid and pid[-1].isdigit() else None,
                "traced_was_off": traced_was_off}

    def traced_on(self):
        """A build with HYPNOS_PERF_TRACED=ondemand (docs/gaming-lineage/perf.md) keeps perfetto's traced and
        traced_probes stopped (persist.traced.enable=0); perfetto needs them. Started here for the trace and
        stopped again by perfetto_finish, so later RAM runs still see the build as shipped. True if it was off."""
        if (self.adb.getprop("persist.traced.enable") or "").strip() != "0":
            return False
        self.log("  persist.traced.enable=0 on this build: traced started for the trace, stopped after")
        self.sh("setprop persist.traced.enable 1")
        for _ in range(20):
            if (self.adb.getprop("init.svc.traced") or "").strip() == "running":
                break
            time.sleep(0.25)
        return True

    def perfetto_finish(self, trace):
        """Stop the trace (SIGTERM makes perfetto stop tracing and finish the file), pull it; the local path."""
        self.sh("kill -TERM %s" % trace["pid"] if trace.get("pid") else "pkill -TERM -x perfetto")
        time.sleep(3)
        local = os.path.join(self.outdir, "raw", os.path.basename(trace["remote"]))
        self.adb.pull(trace["remote"], local)
        self.sh("rm -f %s" % shlex.quote(trace["remote"]))
        if trace.get("traced_was_off"):
            self.sh("setprop persist.traced.enable 0")
        return local

    def perfetto_rows(self, local):
        """configs/frametimeline.sql's rows from a pulled trace; None without trace_processor_shell or trace."""
        tp = find_trace_processor()
        if not tp or not os.path.exists(local):
            self.log("  perfetto trace kept at %s (no trace_processor_shell: open it in ui.perfetto.dev)" % local)
            return None
        sql = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "configs",
                           "frametimeline.sql")
        p = subprocess.run([tp, "-q", sql, local], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return parse_tp_csv(p.stdout.decode("utf-8", "replace"))

    def perfetto_stop(self, trace, name, run, pkg, period):
        rows = self.perfetto_rows(self.perfetto_finish(trace))
        if rows is None:
            return
        ft = frametimeline_metrics(rows, pkg)
        for k, v in ft.items():
            self.record("frames.%s.ft.%s" % (name, k), v, _unit(k), run)


# ----------------------------------------------------------------------------------------------- helpers


def pick_frame_source(profile, adb):
    """[protocol] frame_source, with auto resolved by the device's SDK (Session.frame_source)."""
    v = (profile.get("protocol", "frame_source", "auto") or "auto").strip()
    if v != "auto":
        return v
    try:
        sdk = int(adb.getprop("ro.build.version.sdk"))
    except (TypeError, ValueError):
        sdk = 0
    return "perfetto" if sdk >= 34 else "latency"


def _unit(k):
    return "ms" if k.endswith("_ms") else "%" if k.endswith("_pct") else "count"


class SfPoller:
    """Polls `dumpsys SurfaceFlinger --list` and, with latency=True, `--latency <layer>` for every layer of the
    watched packages, merging the records (on Android 13 a layer's FrameTracker keeps its last 127 frames, about
    1 s at 120 Hz). With latency=False it only notes which layers appear (new_layer)."""

    def __init__(self, adb, pkgs, latency=True):
        self.adb, self.pkgs, self.latency = adb, [p for p in pkgs if p], latency
        self.layers = {}
        self.period = None
        self.first_seen = None  # {pkg: set of layer names at the first poll}
        self.seen = {}

    def new_layer(self, pkg):
        return bool(self.seen.get(pkg, set()) - (self.first_seen or {}).get(pkg, set()))

    def poll(self):
        if not self.pkgs:
            return
        names = P.parse_sf_list(self.adb.shell("dumpsys SurfaceFlinger --list"))
        now = {}
        for pkg in self.pkgs:
            mine, _ = P.layers_for_package(names, pkg)
            now[pkg] = set(mine)
            if not self.latency:
                continue
            for layer in mine:
                period, recs = P.parse_sf_latency(self.adb.shell("dumpsys SurfaceFlinger --latency " +
                                                                 shlex.quote(layer)))
                self.period = self.period or period
                if recs:
                    self.layers[layer] = P.merge_sf_records(self.layers.get(layer, []), recs)
        self.seen = now
        if self.first_seen is None:
            self.first_seen = now


def first_new_present(layers, pkg, t0, surfaceview_only=False, quiet_ns=QUIET_NS, name_has=None):
    """(mono ns, layer) of the earliest present after t0 on a layer of pkg that presented nothing in the
    quiet_ns before t0 (so a window that was already on screen, e.g. the launcher on the other panel, doesn't
    count). None if none."""
    best = None
    for layer, recs in layers.items():
        if not ((pkg + "/") in layer or layer.startswith(pkg + "#")):
            continue
        if surfaceview_only and "SurfaceView" not in layer:
            continue
        if name_has and name_has not in layer:
            continue
        if any(t0 - quiet_ns <= r[1] < t0 for r in recs):
            continue
        after = [r[1] for r in recs if r[1] >= t0]
        if after and (best is None or min(after) < best[0]):
            best = (min(after), layer)
    return best


def settle_time(records, t0, quiet_ns=250 * 1000000):
    """Present time of the last frame of the first burst after t0 (the next present is quiet_ns or more later,
    or there is none): when the transition stopped drawing."""
    after = [r[1] for r in records if r[1] >= t0]
    if not after:
        return None
    for a, b in zip(after, after[1:]):
        if b - a >= quiet_ns:
            return a
    return after[-1]


def count_kill_lines(logcat_text, pkg, pid=""):
    """Lines in which lmkd or ActivityManager report killing the game (lmkd: 'lowmemorykiller: Kill <name>
    (pid ...)'; events: am_kill / lmk_kill_occurred with the process name; ActivityManager: 'Killing <pid>:<pkg>')."""
    n = 0
    for line in logcat_text.splitlines():
        low = line.lower()
        if pkg not in line and not (pid and (" %s:" % pid) in line):
            continue
        if "kill" in low and ("lowmemorykiller" in low or "lmk" in low or "am_kill" in low or "killing" in low):
            n += 1
    return n


def find_boot_markers():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # tools/gaming-lineage/bench
    p = os.path.normpath(os.path.join(here, "..", "..", "..", "android", "homeboot", "tools", "boot-markers.sh"))
    return p if os.path.exists(p) else None


def parse_boot_markers(text):
    """boot-markers.sh's table ('<ms>  <marker>') -> {slug: ms}; the slug is the marker's text before ' ('.
    The script prints one "home first frame (<component>)" per HOME activity drawn (both panels'
    launchers): home_first_frame is the first, home_all_panels the last of them."""
    out = {}
    for line in text.splitlines():
        m = re.match(r"^\s*(\d+)\s{2}(.+)$", line)
        if not m:
            continue
        name = m.group(2).split(" (")[0].strip().lower()
        if name == "home first frame":
            out["home_all_panels"] = max(out.get("home_all_panels", 0), int(m.group(1)))
        slug = re.sub(r"[^a-z0-9]+", "_", name).strip("_")
        out.setdefault(slug, int(m.group(1)))
    return out


def split_by_screen(windows, layers, screens):
    """[(screen, framestats rows, layer names, period)] for screens = [(screen, activity class, period)].
    A gfxinfo window or SurfaceFlinger layer belongs to the screen whose activity class appears in its name;
    with no match (or no class known), to the first screen. Screens with nothing are left out."""
    def which(name):
        for screen, act, _ in screens:
            if act and name and act in name:
                return screen
        return screens[0][0]
    out = []
    for screen, act, period in screens:
        rows = []
        for w in windows:
            if which(w.get("window") or "") == screen:
                rows += [r for r in w["rows"] if r.get("Flags", 0) == 0]
        rows.sort(key=lambda r: r.get("IntendedVsync", 0))
        mine = [l for l in layers if which(l) == screen]
        if rows or mine:
            out.append((screen, rows, mine, period))
    return out


def find_trace_processor():
    for c in (os.environ.get("TRACE_PROCESSOR"), "trace_processor_shell", "trace_processor"):
        if not c:
            continue
        if os.path.isabs(c) and os.access(c, os.X_OK):
            return c
        for d in os.environ.get("PATH", "").split(os.pathsep):
            f = os.path.join(d, c)
            if os.access(f, os.X_OK):
                return f
    return None


def parse_tp_csv(text):
    import csv
    lines = [l for l in text.splitlines() if l.strip()]
    if not lines:
        return []
    return list(csv.DictReader(lines))


def layers_from_frametimeline(rows):
    """{layer: [(start, present, present)]} from configs/frametimeline.sql's rows, the shape SfPoller.layers has,
    so first_new_present and settle_time work on either source. An actual surface-frame slice runs from the
    frame's start to its present (perfetto's frame-timeline documentation; not checked against a Thor trace), so
    ts + dur is the present time, on CLOCK_MONOTONIC because the trace configs set primary_trace_clock
    (SurfaceFlinger writes BOOTTIME; trace_processor converts with the trace's clock snapshots). The layer name
    SurfaceFlinger writes is the transaction name, "TX - <layer>"; the prefix is dropped. Dropped frames are
    left out."""
    out = {}
    for r in rows:
        name = r.get("layer_name") or ""
        if name.startswith("TX - "):
            name = name[5:]
        try:
            ts, dur = int(r.get("ts")), int(r.get("dur"))
        except (TypeError, ValueError):
            continue
        if dur <= 0 or r.get("present_type") == "Dropped Frame":
            continue
        out.setdefault(name, []).append((ts, ts + dur, ts + dur))
    for v in out.values():
        v.sort(key=lambda x: x[1])
    return out


def frametimeline_metrics(rows, pkg):
    """From the rows of configs/frametimeline.sql (actual_frame_timeline_slice): the app's frames, their
    durations, and the jank SurfaceFlinger itself attributed (jank_type other than None, present_type)."""
    from .stats import percentile
    mine = [r for r in rows if pkg and pkg in (r.get("layer_name") or "")]
    if not mine:
        return {}
    durs = [int(r["dur"]) / 1e6 for r in mine if r.get("dur") not in (None, "", "-1")]
    janky = [r for r in mine if (r.get("jank_type") or "None") not in ("None", "Buffer Stuffing")]
    dropped = [r for r in mine if r.get("present_type") == "Dropped Frame"]
    late = [r for r in mine if r.get("present_type") == "Late Present"]
    n = len(mine)
    return {"frames": n, "p50_ms": percentile(durs, 50), "p90_ms": percentile(durs, 90),
            "p99_ms": percentile(durs, 99), "janky_pct": 100.0 * len(janky) / n,
            "late_present_pct": 100.0 * len(late) / n, "dropped": len(dropped)}


def load_metrics(path):
    """{metric: [values]} from one or more results directories' metrics.jsonl."""
    out = {}
    paths = path if isinstance(path, (list, tuple)) else [path]
    for p in paths:
        f = os.path.join(p, "metrics.jsonl") if os.path.isdir(p) else p
        with open(f) as fh:
            for line in fh:
                line = line.strip()
                if not line:
                    continue
                r = json.loads(line)
                if r.get("value") is not None:
                    out.setdefault(r["metric"], []).append(r["value"])
    return out


def summarize(metrics):
    return {k: describe(v) for k, v in metrics.items()}
