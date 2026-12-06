"""Actions: what the harness does to the device in a scenario, written as a one-line recipe in a profile.

Steps are separated by ';'. A step may end in *N/G (repeat N times, G seconds apart). A step starting with '!'
is the timing anchor (t0); without one, the first input step is.

  key:NAME[@dev]          press and release an evdev key with sendevent (dev = an [input] alias or /dev/input/eventN)
  hold:NAME:SECONDS[@dev] press, hold, release
  hat:up|down|left|right[@dev]   the d-pad as ABS_HAT0X/ABS_HAT0Y (+-1, then 0)
  tap:X,Y[@dev]           a touch at raw touchscreen coordinates (type B multitouch, as getevent -l shows them)
  keyevent:KEYCODE_X      `input keyevent` (Java; slower to start, t0 comes from the wall clock, see below)
  input:ARGS              `input ARGS` (e.g. input:-d 1 tap 300 200)
  am:ARGS                 `am start ARGS`
  sh:COMMAND              any shell command
  sleep:SECONDS
  manual:PROMPT           the harness prints PROMPT and the person does it on the Thor (a real button press;
                          getevent times it)

Timing of t0. sendevent writes to the real input device, so the event goes through the same path as a button
press, and `getevent -t`, running during the action, prints its kernel timestamp in CLOCK_MONOTONIC (toolbox
getevent.c sets EVIOCSCLOCKID to CLOCK_MONOTONIC), the clock SurfaceFlinger's present times and hwui's framestats
use. So for key/hold/hat/tap/manual steps t0 is exact to the microsecond. For keyevent/input/am/sh steps there is
no input event: t0 is the device's wall clock just before the step (date +%s%N), mapped to CLOCK_MONOTONIC with the
offset from `dumpsys alarm` and a dump header (parse.wall_minus_mono_ms; +-2 ms), and it includes the start-up of
the `input`/`am` tool (an app_process, typically 100-300 ms), so it is an upper bound and the report marks it.
"""

import re
import shlex

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
ABS_HAT0X, ABS_HAT0Y = 0x10, 0x11
ABS_MT_SLOT, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID = 0x2F, 0x35, 0x36, 0x39
BTN_TOUCH = 0x14A

# linux/input-event-codes.h
KEYS = {
    "KEY_ESC": 1, "KEY_ENTER": 28, "KEY_HOME": 102, "KEY_UP": 103, "KEY_LEFT": 105, "KEY_RIGHT": 106,
    "KEY_DOWN": 108, "KEY_MUTE": 113, "KEY_VOLUMEDOWN": 114, "KEY_VOLUMEUP": 115, "KEY_POWER": 116,
    "KEY_MENU": 139, "KEY_BACK": 158, "KEY_APPSELECT": 580, "KEY_F24": 194,
    "BTN_SOUTH": 304, "BTN_A": 304, "BTN_EAST": 305, "BTN_B": 305, "BTN_C": 306, "BTN_NORTH": 307, "BTN_X": 307,
    "BTN_WEST": 308, "BTN_Y": 308, "BTN_Z": 309, "BTN_TL": 310, "BTN_TR": 311, "BTN_TL2": 312, "BTN_TR2": 313,
    "BTN_SELECT": 314, "BTN_START": 315, "BTN_MODE": 316, "BTN_THUMBL": 317, "BTN_THUMBR": 318,
    "BTN_DPAD_UP": 544, "BTN_DPAD_DOWN": 545, "BTN_DPAD_LEFT": 546, "BTN_DPAD_RIGHT": 547,
}
HAT = {"left": (ABS_HAT0X, -1), "right": (ABS_HAT0X, 1), "up": (ABS_HAT0Y, -1), "down": (ABS_HAT0Y, 1)}
INPUT_KINDS = ("key", "hold", "hat", "tap", "manual")


class ActionError(ValueError):
    pass


class Step:
    def __init__(self, kind, arg, dev=None, repeat=1, gap=0.0, anchor=False):
        self.kind, self.arg, self.dev, self.repeat, self.gap, self.anchor = kind, arg, dev, repeat, gap, anchor

    def __repr__(self):
        return "Step(%s:%s@%s x%d%s)" % (self.kind, self.arg, self.dev, self.repeat, " !" if self.anchor else "")


def parse_action(text):
    steps = []
    for raw in [s.strip() for s in (text or "").split(";")]:
        if not raw:
            continue
        anchor = raw.startswith("!")
        if anchor:
            raw = raw[1:].strip()
        repeat, gap = 1, 0.0
        m = re.match(r"^(.*)\*(\d+)(?:/([\d.]+))?$", raw)
        if m and not raw.startswith(("sh:", "am:", "input:", "manual:")):
            raw, repeat, gap = m.group(1), int(m.group(2)), float(m.group(3) or 0)
        kind, sep, arg = raw.partition(":")
        if not sep:
            raise ActionError("step without kind: " + raw)
        kind = kind.strip()
        dev = None
        if kind in ("key", "hold", "hat", "tap") and "@" in arg:
            arg, dev = arg.rsplit("@", 1)
        if kind not in ("key", "hold", "hat", "tap", "keyevent", "input", "am", "sh", "sleep", "manual"):
            raise ActionError("unknown step kind: " + kind)
        steps.append(Step(kind, arg.strip(), dev and dev.strip(), repeat, gap, anchor))
    if steps and not any(s.anchor for s in steps):
        first = next((s for s in steps if s.kind not in ("sleep",)), None)
        if first:
            first.anchor = True
    return steps


def key_code(name):
    n = name.strip().upper()
    if n in KEYS:
        return KEYS[n]
    if re.fullmatch(r"\d+", n):
        return int(n)
    if re.fullmatch(r"0X[0-9A-F]+", n):
        return int(n, 16)
    raise ActionError("unknown key " + name + " (use a linux/input-event-codes.h name or a number)")


def resolve_device(alias, aliases, devices):
    """alias -> /dev/input/eventN. aliases: {alias: regex on the device name}; devices: parse_getevent_p()."""
    if alias and alias.startswith("/dev/input/"):
        return alias
    pattern = aliases.get(alias or "", "") if aliases else ""
    if not pattern:
        raise ActionError("input alias '%s' has no device name pattern in the profile's [input]" % alias)
    for d in devices:
        if re.search(pattern, d["name"]):
            return d["path"]
    raise ActionError("no input device named like '%s' (alias %s); `bench discover` lists them" % (pattern, alias))


def _se(path, t, c, v):
    return "sendevent %s %d %d %d" % (path, t, c, v)


def compile_action(steps, aliases=None, devices=None, default_dev="pad"):
    """Device shell script for the steps, and the anchor description.

    The script prints 'BENCH_MARK <wall ns> <step index>' right before each step, so the host knows when each
    started on the device clock. Returns (script, anchor) where anchor = {index, kind, path, type, code, value}
    (path/type/code/value only for evdev steps, used to find the anchor's event in getevent's output)."""
    lines = []
    anchor = None
    for i, s in enumerate(steps):
        body = []
        evinfo = None
        if s.kind in ("key", "hold"):
            name, _, secs = s.arg.partition(":")
            path = resolve_device(s.dev or default_dev, aliases, devices or [])
            code = key_code(name)
            hold = float(secs) if (s.kind == "hold" and secs) else 0.05
            body = [_se(path, EV_KEY, code, 1), _se(path, EV_SYN, 0, 0), "sleep %g" % hold,
                    _se(path, EV_KEY, code, 0), _se(path, EV_SYN, 0, 0)]
            evinfo = {"path": path, "type": EV_KEY, "code": code, "value": 1}
        elif s.kind == "hat":
            if s.arg not in HAT:
                raise ActionError("hat direction must be up/down/left/right: " + s.arg)
            axis, val = HAT[s.arg]
            path = resolve_device(s.dev or default_dev, aliases, devices or [])
            body = [_se(path, EV_ABS, axis, val), _se(path, EV_SYN, 0, 0), "sleep 0.05",
                    _se(path, EV_ABS, axis, 0), _se(path, EV_SYN, 0, 0)]
            evinfo = {"path": path, "type": EV_ABS, "code": axis, "value": val}
        elif s.kind == "tap":
            m = re.fullmatch(r"\s*(\d+)\s*,\s*(\d+)\s*", s.arg)
            if not m:
                raise ActionError("tap needs X,Y: " + s.arg)
            x, y = int(m.group(1)), int(m.group(2))
            path = resolve_device(s.dev or "touch_top", aliases, devices or [])
            body = [_se(path, EV_ABS, ABS_MT_SLOT, 0), _se(path, EV_ABS, ABS_MT_TRACKING_ID, 4242),
                    _se(path, EV_ABS, ABS_MT_POSITION_X, x), _se(path, EV_ABS, ABS_MT_POSITION_Y, y),
                    _se(path, EV_KEY, BTN_TOUCH, 1), _se(path, EV_SYN, 0, 0), "sleep 0.05",
                    _se(path, EV_ABS, ABS_MT_TRACKING_ID, -1), _se(path, EV_KEY, BTN_TOUCH, 0),
                    _se(path, EV_SYN, 0, 0)]
            evinfo = {"path": path, "type": EV_KEY, "code": BTN_TOUCH, "value": 1}
        elif s.kind == "keyevent":
            body = ["input keyevent " + " ".join(shlex.quote(k) for k in s.arg.split())]
        elif s.kind == "input":
            body = ["input " + s.arg]
        elif s.kind == "am":
            body = ["am start " + s.arg]
        elif s.kind == "sh":
            body = [s.arg]
        elif s.kind == "sleep":
            body = ["sleep %g" % float(s.arg)]
        elif s.kind == "manual":
            # the host prompts; on the device side nothing happens but the mark
            body = [":"]
            evinfo = {"path": None, "type": EV_KEY, "code": None, "value": 1}
        for r in range(s.repeat):
            lines.append('echo "BENCH_MARK $(date +%%s%%N) %d"' % i)
            lines.extend(body)
            if s.gap and r < s.repeat - 1:
                lines.append("sleep %g" % s.gap)
        if s.anchor and anchor is None:
            anchor = dict(index=i, kind=s.kind, **(evinfo or {"path": None, "type": None, "code": None,
                                                              "value": None}))
    return "\n".join(lines) + "\n", anchor


def has_manual(steps):
    return any(s.kind == "manual" for s in steps)


def parse_marks(output):
    """{step index: [wall ns, ...]} from the script's BENCH_MARK lines."""
    marks = {}
    for line in output.splitlines():
        m = re.match(r"^BENCH_MARK (\d+) (\d+)$", line.strip())
        if m:
            marks.setdefault(int(m.group(2)), []).append(int(m.group(1)))
    return marks


def find_anchor_event(events, anchor, mark_wall_ns, wall_minus_mono_ms, window_ns=2000000000):
    """The anchor's input event in getevent's output: the first event on the anchor's device with its type, code
    and value at or after the step's mark (mapped to CLOCK_MONOTONIC; 50 ms of slack for the offset's error),
    within window_ns. For a manual step, the first key press on any device after the prompt.
    Returns mono ns or None."""
    if anchor is None or anchor.get("type") is None:
        return None
    start = None
    if mark_wall_ns is not None and wall_minus_mono_ms is not None:
        start = mark_wall_ns - int(round(wall_minus_mono_ms)) * 1000000 - 50000000
    for ns, dev, t, c, v in events:
        if start is not None and (ns < start or ns > start + window_ns + 50000000):
            continue
        if anchor["kind"] == "manual":
            if t == EV_KEY and v == 1:
                return ns
            continue
        if dev is not None and anchor["path"] and dev != anchor["path"]:
            continue
        if t == anchor["type"] and c == anchor["code"] and v == anchor["value"]:
            return ns
    return None
