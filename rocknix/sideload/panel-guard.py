#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# panel-guard: OLED burn-in protection for the AYN Thor's two panels. It runs on its own, whatever else runs (the
# menu, Artemis, a test). The owner, 2026-11-23: "set a timer or something to make sure a still image is not on the
# screens for too long".
#
# Every SAMPLE seconds it takes a tiny grab of each panel (grim at 1/16 scale) and compares it with the last one:
#   - a panel whose picture hasn't changed for STILL seconds, with no input meanwhile, has its backlight turned to 0;
#   - it comes back (the brightness it had) on any input from any device, or when its picture changes.
# The top panel (DSI-2) gets NO backlight writes at all: on 2026-11-23 the guard turned it off during a 120 fps
# Artemis stream and 16 s later the panel wedged ("enc38 frame done timeout"; every brightness command after it
# failed; only a reboot cleared it). Its brightness is a DSI command (0x51) to a command-mode panel that is busy
# taking frames. The top panel's guards are drawn black instead: the menu's screensaver (60 s on a Thor) and Artemis'
# own idle dimming. This guard only watches it: still under the menu, or idle under a full-screen app for APP_IDLE,
# is logged (a missing guard to fix), never acted on. The top is NEVER grabbed (sample_once): both top-panel wedges of
# 2026-11-19 came 0.2-0.4 s after a grab of DSI-2 during a game, and on 2026-11-29 it wedged with only the menu on it
# while the guard grabbed it every 15 s. Whether the menu or an app is on it (top_is_menu) is only for the log.
# Logs to /run/panel-guard.log (kept under LOG_MAX, the one before as .1). Stopping it (SIGTERM) gives every panel its
# brightness back.
import glob, hashlib, json, os, select, signal, subprocess, sys, time

SAMPLE = float(os.environ.get("PANEL_GUARD_SAMPLE", "15"))
STILL = float(os.environ.get("PANEL_GUARD_STILL", "120"))
APP_IDLE = float(os.environ.get("PANEL_GUARD_APP_IDLE", "300"))
LOG = os.environ.get("PANEL_GUARD_LOG", "/run/panel-guard.log")
LOG_MAX = 256 * 1024
RUNTIME = os.environ.get("PANEL_GUARD_RUNTIME", "/var/run/0-runtime-dir")
GAME_PID = os.environ.get("PANEL_GUARD_GAME_PID", "/run/banana/game.pid")	# the menu's: a game it started
MENU = "banana-ui"	# the menu's windows' app_id
APPS = ("artemis", "retroarch", "bananads", "drastic", "legcord", "moonlight")	# (only named in the log)

def wl_env():
    """the compositor's sockets as they are in the runtime dir (not a fixed wayland-1)"""
    e = dict(os.environ, XDG_RUNTIME_DIR=RUNTIME)
    w = sorted(p for p in glob.glob(RUNTIME + "/wayland-*") if not p.endswith(".lock"))
    if w: e["WAYLAND_DISPLAY"] = os.path.basename(w[0])
    s = sorted(glob.glob(RUNTIME + "/sway-ipc.*.sock"))
    if s: e["SWAYSOCK"] = s[0]
    return e

def log(msg):
    try:
        if os.path.getsize(LOG) > LOG_MAX: os.replace(LOG, LOG + ".1")
    except OSError: pass
    with open(LOG, "a") as f:
        f.write(time.strftime("%H:%M:%S ") + msg + "\n")

# (not called any more: asking sway for its whole tree every 15 s, only for the log's wording, cost sway 1.11 ~90 KB of
# memory a time that it never gave back - 2026-12-01. Kept for a look by hand)
def top_is_menu():
    """True only when every visible window on the top output (DSI-2) is the menu's and no game is starting;
    anything unknown (sway not answering) counts as not the menu: no grab"""
    if os.path.exists(GAME_PID): return False
    try:
        r = subprocess.run(["swaymsg", "-t", "get_tree", "-r"], env=wl_env(), capture_output=True, timeout=5)
        t = json.loads(r.stdout) if r.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired, ValueError): return False
    if not t: return False
    def wins(n):
        for c in n.get("nodes", []) + n.get("floating_nodes", []):
            if c.get("pid") is not None: yield c
            yield from wins(c)
    outs = [o for o in t.get("nodes", []) if o.get("name") == "DSI-2"]
    if not outs: return False
    shown = [w for w in wins(outs[0]) if w.get("visible")]
    return bool(shown) and all(w.get("app_id") == MENU for w in shown)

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
    r = subprocess.run(["grim", "-o", output, "-s", "0.0625", "-t", "ppm", "-"], env=wl_env(), capture_output=True, timeout=10)
    return hashlib.md5(r.stdout).hexdigest() if r.returncode == 0 and r.stdout else None

class Panel:
    def __init__(self, name):
        self.name, self.bl = name, backlight_of(name)
        self.hash, self.since, self.saved = None, time.monotonic(), None  # saved: the brightness while dimmed
    def dim(self, why):
        if self.name == "DSI-2":
            # (watched only: see the top of this file)
            if self.saved is None: log("%s: would be dark (%s); left to the menu's screensaver / the app" % (self.name, why)); self.saved = -1
            return
        if self.saved is not None or not self.bl: return
        cur = rd(self.bl + "/brightness")
        if cur is None or cur == 0: return
        if wr(self.bl + "/brightness", 0):
            self.saved = cur
            log("%s: backlight off (%s; was %d)" % (self.name, why, cur))
    def wake(self, why):
        if self.saved is None: return
        if self.saved == -1: self.saved = None; return
        # (the brightness someone set meanwhile wins: only ours, 0, is undone)
        if rd(self.bl + "/brightness") == 0: wr(self.bl + "/brightness", self.saved)
        log("%s: backlight back (%s; %d)" % (self.name, why, self.saved))
        self.saved = None

panels = {n: Panel(n) for n in ("DSI-1", "DSI-2")}

# The bottom panel's floor (the owner, 2026-12-01: "the screen brightness can never reach 0% by accident or by
# glitch"): its backlight at 0 is right only while this guard dimmed it, or while a game runs that the game hook
# darkened it for (its mark, RUN/backlight-off-1, holding the level before). Any other 0 - a launcher that ended without
# its hook, a crash, a stalled game, a script's mistake - is undone after FLOOR_AFTER s: the level the hook kept, else
# the last one seen, else 30 %; a mark left with no game is removed with it. The top panel is never written (above).
RUN = os.environ.get("PANEL_GUARD_RUN", "/run/banana")
FLOOR_AFTER = float(os.environ.get("PANEL_GUARD_FLOOR_AFTER", "3"))
GAMES = tuple(os.environ["PANEL_GUARD_GAMES"].split()) if "PANEL_GUARD_GAMES" in os.environ else (
    "retroarch", "retroarch32", "bananads", "drastic", "azahar", "melonDS", "PPSSPPSDL", "duckstation-qt", "dolphin-emu",
    "flycast", "mupen64plus", "yabasanshiro", "steam", "box64", "wine", "wine64", "FEXInterpreter", "pokedaisy-linux")	# (PANEL_GUARD_GAMES: the tests')

def game_running():
    try:
        pid = int(open(GAME_PID).read().split()[0])
        if os.path.exists("/proc/%d" % pid): return True
    except (OSError, ValueError, IndexError): pass
    for g in GAMES:
        if subprocess.run(["pidof", g], stdout=subprocess.DEVNULL).returncode == 0: return True
    return False

class Floor:
    def __init__(self, panel):
        self.p, self.zero_since, self.good = panel, None, None
    def check(self, now):
        bl = self.p.bl
        if not bl: return
        cur = rd(bl + "/brightness")
        if cur is None: return
        if cur > 0:
            self.good, self.zero_since = cur, None
            return
        if self.p.saved is not None: self.zero_since = None; return	# (ours: input or a change brings it back)
        mark = RUN + "/backlight-off-1"
        if os.path.exists(mark) and game_running(): self.zero_since = None; return
        if self.zero_since is None: self.zero_since = now; return
        if now - self.zero_since < FLOOR_AFTER: return
        level = None
        try:
            kept = int(open(mark).read().split()[0])	# (the hook's: thousandths of the panel's max)
            mx = rd(bl + "/max_brightness")
            if kept > 0 and mx: level = max(1, (mx * kept + 500) // 1000)
        except (OSError, ValueError, IndexError): pass
        if not level: level = self.good
        if not level:
            mx = rd(bl + "/max_brightness") or 255
            level = max(1, mx * 30 // 100)
        if wr(bl + "/brightness", level):
            log("%s: backlight was 0 for %.0fs with nothing keeping it dark (game %s, hook mark %s): back to %d" %
                (self.p.name, now - self.zero_since, "running" if game_running() else "none", "kept" if os.path.exists(mark) else "none", level))
            try: os.unlink(mark)
            except OSError: pass
        self.zero_since = None

floor = Floor(panels["DSI-1"])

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

def sample_once(panels, now, last_input):
    """one look at the panels: the bottom one (DSI-1) grabbed and compared; the top one (DSI-2) NEVER grabbed - the
    guard only watches it, and its own picture isn't needed for that: no input for APP_IDLE is logged. A grab of the
    top panel came before its wedges (2026-11-19: 0.2-0.4 s after a grab during a game; 2026-11-29 15:33: the menu
    alone on it, the guard grabbing it every 15 s), and it bought nothing here."""
    for p in panels.values():
        if p.name == "DSI-2":
            p.hash = None
            if now - last_input >= APP_IDLE: p.dim("%s, no input for %ds" % (app_running() or "no app", now - last_input))
            continue
        try: h = grab(p.name)
        except subprocess.TimeoutExpired: h = None
        if h is None: continue
        if h != p.hash:
            p.hash, p.since = h, now
            p.wake("picture changed")
        elif now - p.since >= STILL and now - last_input >= STILL:
            p.dim("still for %ds" % (now - p.since))

# Input only has to be seen once a second: a pad held in a game sends its sticks and the virtual DualSense its motion
# sensors hundreds of times a second, and the guard woke (and ran Python) for every one of them. After an input the
# devices aren't watched for INPUT_QUIET s, then what came meanwhile is read in one go (docs/THOR-QOL-PERF-2026-12.md
# Q5). A dimmed panel has had no input for STILL s, so its wake on a press is as quick as before.
try: INPUT_QUIET = float(os.environ.get("PANEL_GUARD_INPUT_QUIET", "1"))
except ValueError: INPUT_QUIET = 1.0	# (a bad value must not stop the guard: the panels' floor is its job too)

def watch(fds, now, last_input):
    """what the next select waits on: the input devices and 1 s, or, within INPUT_QUIET of the last input, none of
    them and the rest of that time"""
    quiet = last_input + INPUT_QUIET - now
    if quiet > 0: return [], min(1.0, quiet)
    return list(fds), 1.0

def main():
    log("started: sample %gs, still %gs, app idle %gs; backlights %s" % (SAMPLE, STILL, APP_IDLE, {n: p.bl for n, p in panels.items()}))
    fds = open_inputs()
    last_input = time.monotonic()
    next_sample = 0.0
    next_floor = 0.0
    next_rescan = time.monotonic() + 30
    while True:
        wait_on, timeout = watch(fds, time.monotonic(), last_input)
        r, _, _ = select.select(wait_on, [], [], timeout)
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
        if now >= next_floor:
            next_floor = now + 2
            floor.check(now)
        if now < next_sample: continue
        next_sample = now + SAMPLE
        sample_once(panels, now, last_input)

if __name__ == "__main__":
    main()
