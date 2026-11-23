#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# panel-guard: OLED burn-in protection for the AYN Thor's two panels. It runs on its own, whatever else runs (the
# menu, Artemis, a test). The owner, 2026-11-23: "set a timer or something to make sure a still image is not on the
# screens for too long".
#
# Every SAMPLE seconds it takes a tiny grab of each panel (grim at 1/16 scale) and compares it with the last one:
#   - a panel whose picture hasn't changed for STILL seconds, with no input meanwhile, has its backlight turned to 0;
#   - it comes back (the brightness it had) on any input from any device, or when its picture changes.
# The top panel (DSI-2) isn't grabbed while a full-screen app runs on it (Artemis, RetroArch, BananaDS, DraStic,
# Legcord): a grab then has wedged the panel. Its stand-in then is input: none for APP_IDLE seconds and its backlight
# goes to 0 too, back on the next input.
# Logs to /run/panel-guard.log. Stopping it (SIGTERM) gives every panel its brightness back.
import glob, hashlib, os, select, signal, subprocess, sys, time

SAMPLE = float(os.environ.get("PANEL_GUARD_SAMPLE", "15"))
STILL = float(os.environ.get("PANEL_GUARD_STILL", "120"))
APP_IDLE = float(os.environ.get("PANEL_GUARD_APP_IDLE", "300"))
LOG = os.environ.get("PANEL_GUARD_LOG", "/run/panel-guard.log")
APPS = ("artemis", "retroarch", "bananads", "drastic", "legcord", "moonlight")
ENV = dict(os.environ, XDG_RUNTIME_DIR="/var/run/0-runtime-dir", WAYLAND_DISPLAY="wayland-1")

def log(msg):
    with open(LOG, "a") as f:
        f.write(time.strftime("%H:%M:%S ") + msg + "\n")

def backlight_of(output):
    """the backlight under a panel: sway's output DSI-1 is the first DSI host (ae94000), DSI-2 the second (ae96000)"""
    want = {"DSI-1": "ae94000", "DSI-2": "ae96000"}[output]
    for b in glob.glob("/sys/class/backlight/*"):
        if os.path.basename(b).startswith(want):
            return b
    return None

def rd(p):
    try:
        with open(p) as f: return int(f.read().strip())
    except (OSError, ValueError): return None

def wr(p, v):
    try:
        with open(p, "w") as f: f.write(str(v))
        return True
    except OSError: return False

def app_running():
    for a in APPS:
        if subprocess.run(["pidof", a], stdout=subprocess.DEVNULL).returncode == 0:
            return a
    return None

def grab(output):
    r = subprocess.run(["grim", "-o", output, "-s", "0.0625", "-t", "ppm", "-"], env=ENV, capture_output=True, timeout=10)
    return hashlib.md5(r.stdout).hexdigest() if r.returncode == 0 and r.stdout else None

class Panel:
    def __init__(self, name):
        self.name, self.bl = name, backlight_of(name)
        self.hash, self.since, self.saved = None, time.monotonic(), None  # saved: the brightness while dimmed
    def dim(self, why):
        if self.saved is not None or not self.bl: return
        cur = rd(self.bl + "/brightness")
        if cur is None or cur == 0: return
        if wr(self.bl + "/brightness", 0):
            self.saved = cur
            log("%s: backlight off (%s; was %d)" % (self.name, why, cur))
    def wake(self, why):
        if self.saved is None: return
        # (the brightness someone set meanwhile wins: only ours, 0, is undone)
        if rd(self.bl + "/brightness") == 0: wr(self.bl + "/brightness", self.saved)
        log("%s: backlight back (%s; %d)" % (self.name, why, self.saved))
        self.saved = None

panels = {n: Panel(n) for n in ("DSI-1", "DSI-2")}

def restore_all(*_):
    for p in panels.values(): p.wake("panel-guard stopped")
    sys.exit(0)

signal.signal(signal.SIGTERM, restore_all)
signal.signal(signal.SIGINT, restore_all)

def open_inputs():
    fds = {}
    for e in glob.glob("/dev/input/event*"):
        try: fds[os.open(e, os.O_RDONLY | os.O_NONBLOCK)] = e
        except OSError: pass
    return fds

def main():
    log("started: sample %gs, still %gs, app idle %gs; backlights %s" % (SAMPLE, STILL, APP_IDLE, {n: p.bl for n, p in panels.items()}))
    fds = open_inputs()
    last_input = time.monotonic()
    next_sample = 0.0
    next_rescan = time.monotonic() + 30
    while True:
        r, _, _ = select.select(list(fds), [], [], 1.0)
        now = time.monotonic()
        if r:
            for fd in r:
                try:
                    while os.read(fd, 4096): pass
                except BlockingIOError: pass
                except OSError:
                    os.close(fd); fds.pop(fd, None)
            last_input = now
            for p in panels.values():
                p.since = now
                p.wake("input")
        if now >= next_rescan:  # (a pad connected later)
            known = set(fds.values())
            for e in glob.glob("/dev/input/event*"):
                if e not in known:
                    try: fds[os.open(e, os.O_RDONLY | os.O_NONBLOCK)] = e
                    except OSError: pass
            next_rescan = now + 30
        if now < next_sample: continue
        next_sample = now + SAMPLE
        app = app_running()
        for p in panels.values():
            if p.name == "DSI-2" and app:
                # (no grab over a full-screen app: input stands in)
                p.hash = None
                if now - last_input >= APP_IDLE: p.dim("%s, no input for %ds" % (app, now - last_input))
                continue
            try: h = grab(p.name)
            except subprocess.TimeoutExpired: h = None
            if h is None: continue
            if h != p.hash:
                p.hash, p.since = h, now
                p.wake("picture changed")
            elif now - p.since >= STILL and now - last_input >= STILL:
                p.dim("still for %ds" % (now - p.since))

if __name__ == "__main__":
    main()
