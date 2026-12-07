"""Profiles (one per firmware: configs/stock.ini, configs/ours.ini) and the release targets (configs/targets.ini).

A profile is an INI file. Values may use ${section.key} to refer to other values of the same profile (e.g.
${game.package}); configparser's own % interpolation is off, so % is literal (am start arguments use it)."""

import configparser
import os
import re

DEFAULTS = {
    "device": {"label": "", "serial": "", "edition": "", "notes": ""},
    "packages": {"launcher": "auto", "launcher_bottom": "auto", "menu": "", "systemui": "com.android.systemui"},
    "processes": {
        "system_server": "system",
        "systemui": "com\\.android\\.systemui",
        "surfaceflinger": "surfaceflinger",
        # HAL services: AOSP names (android.hardware.*), Qualcomm's (vendor.qti.*), and hwbinder-style
        # name@version-service; each line one regex, matched against the whole process name
        "hals": "android\\.hardware\\..*\n(vendor\\.)?qti\\..*\nvendor\\..*-service.*\n.*@\\d+\\.\\d+-service.*",
    },
    "displays": {"top_period_ns": "8333333", "bottom_period_ns": "16666667", "expected_on": "2"},
    "input": {"pad": "", "gpio": "gpio-keys", "touch_top": "", "touch_bottom": ""},
    "game": {"package": "", "start": "", "name": ""},
    "app_b": {"package": "", "start": ""},
    "actions": {
        "wake": "keyevent:KEYCODE_WAKEUP; sh:wm dismiss-keyguard",
        "home": "keyevent:KEYCODE_HOME",
        "home_settle_s": "3",
        "tap_game_prepare": "",
        "tap_game": "",
        "resume": "",
        "menu_open": "",
        "menu_close": "keyevent:KEYCODE_BACK",
        "menu_switch_to_b": "",
        "scroll": "keyevent:KEYCODE_DPAD_RIGHT*20/0.15",
        "scroll_bottom": "",
        "scroll_display": "top",
        "menu_display": "bottom",
    },
    "protocol": {
        "ram_runs": "5", "idle_settle_min": "5", "kill_all_before_idle": "yes", "kill_all_settle_s": "30", "radios_on": "yes", "play_min": "10", "reboot_between_ram_runs": "yes",
        "timing_runs": "10", "frame_runs": "5", "first_frame_timeout_s": "20", "after_action_s": "3",
        "poll_interval_s": "0.3", "perfetto": "no", "frame_source": "auto", "frame_window_s": "4",
        "quick": "no",
    },
}


# the settings read as numbers or yes/no (the rest are text: packages, actions, regexes)
VALUE_KINDS = {
    "protocol.ram_runs": "int", "protocol.timing_runs": "int", "protocol.frame_runs": "int",
    "displays.top_period_ns": "int", "displays.bottom_period_ns": "int", "displays.expected_on": "int",
    "protocol.idle_settle_min": "float", "protocol.kill_all_settle_s": "float", "protocol.play_min": "float",
    "protocol.first_frame_timeout_s": "float", "protocol.after_action_s": "float",
    "protocol.poll_interval_s": "float", "protocol.frame_window_s": "float", "actions.home_settle_s": "float",
    "protocol.kill_all_before_idle": "bool", "protocol.radios_on": "bool", "protocol.reboot_between_ram_runs": "bool",
    "protocol.perfetto": "bool", "protocol.quick": "bool",
    # one of: a misspelt frame source ("perfeto") was measured as latency without a word
    "protocol.frame_source": ("auto", "latency", "perfetto"), "actions.menu_display": ("top", "bottom"),
    "device.edition": ("lite", "full"),   # (empty on stock) ours' edition decides which limits apply
}


class Profile:
    def __init__(self, path=None, text=None):
        self.cp = configparser.ConfigParser(interpolation=None)  # comments only on their own lines: ";" separates action steps
        self.cp.optionxform = str
        self.cp.read_dict(DEFAULTS)
        self.path = None
        if path:
            # [device] include = other.ini (relative to this file) is read first, so this file overrides it
            probe = configparser.ConfigParser(interpolation=None)
            with open(path) as f:
                probe.read_file(f)
            for inc in probe.get("device", "include", fallback="").split():
                with open(os.path.join(os.path.dirname(os.path.abspath(path)), inc)) as f:
                    self.cp.read_file(f)
            with open(path) as f:
                self.cp.read_file(f)
            self.path = path
        elif text is not None:
            self.cp.read_string(text)
            self.path = "<string>"
        self.overrides = {}

    def set(self, section, key, value):
        if not self.cp.has_section(section):
            self.cp.add_section(section)
        self.cp.set(section, key, str(value))

    def get(self, section, key, default=""):
        if not self.cp.has_option(section, key):
            return default
        return self.expand(self.cp.get(section, key))

    def getint(self, section, key, default=0):
        v = self.get(section, key, "")
        return int(v) if v.strip() else default

    def getfloat(self, section, key, default=0.0):
        v = self.get(section, key, "")
        return float(v) if v.strip() else default

    def getbool(self, section, key, default=False):
        v = self.get(section, key, "").strip().lower()
        if not v:
            return default
        return v in ("1", "yes", "true", "on")

    def getlist(self, section, key):
        return [l.strip() for l in self.get(section, key, "").splitlines() if l.strip()]

    def expand(self, value, depth=0):
        if depth > 10:
            raise ValueError("${} references too deep in: " + value)

        def rep(m):
            sec, _, key = m.group(1).partition(".")
            return self.get(sec, key) if key else m.group(0)

        new = re.sub(r"\$\{([A-Za-z0-9_]+\.[A-Za-z0-9_]+)\}", rep, value)
        return new if new == value else self.expand(new, depth + 1)

    def vars(self):
        """Every value as SECTION_KEY (upper case) for the parity checks' ${...} placeholders."""
        out = {}
        for sec in self.cp.sections():
            for key in self.cp.options(sec):
                out["%s_%s" % (sec.upper(), key.upper())] = self.get(sec, key)
                out["%s.%s" % (sec, key)] = self.get(sec, key)
        return out

    def bad_values(self):
        """'section.key = value: why' for each setting that would not read as what the code takes. getbool reads
        anything but yes/true/1/on as no, so "kill_all_before_idle = yse" would change the protocol silently;
        "ram_runs = five" would stop a run with a traceback."""
        out = []
        for key, kind in VALUE_KINDS.items():
            sec, _, k = key.partition(".")
            v = self.get(sec, k, "").strip()
            if not v:
                continue
            if isinstance(kind, tuple):
                ok = v in kind
            elif kind == "bool":
                ok = v.lower() in ("1", "yes", "true", "on", "0", "no", "false", "off")
            else:
                try:
                    n = (int if kind == "int" else float)(v)
                    ok = n > 0 if kind == "int" else n >= 0
                except ValueError:
                    ok = False
            if not ok:
                out.append("%s = %s: want %s" % (key, v, " or ".join(kind) if isinstance(kind, tuple) else
                                                 {"bool": "yes or no", "int": "a whole number above 0",
                                                  "float": "a number"}[kind]))
        # the action recipes, compiled as the run will (input devices aside, which only the device knows): a
        # misspelt step or key would otherwise stop the run at that scenario, hours in
        from .actions import compile_action, parse_action
        for k in self.cp.options("actions"):
            if k in ("home_settle_s", "scroll_display", "menu_display"):
                continue
            try:
                steps = parse_action(self.get("actions", k))
                for st in steps:
                    st.dev = "/dev/input/event0"
                compile_action(steps)
            except ValueError as e:
                out.append("actions.%s: %s" % (k, e))
        return out

    def unknown(self):
        """section.key names this profile sets that nothing reads (misspelt: the default is used instead)."""
        known = dict((sec, set(keys)) for sec, keys in DEFAULTS.items())
        known["device"] = known["device"] | {"include"}
        return ["%s.%s" % (sec, key) for sec in self.cp.sections() for key in self.cp.options(sec)
                if key not in known.get(sec, ())]

    @property
    def label(self):
        return self.get("device", "label") or os.path.splitext(os.path.basename(self.path or "device"))[0]


# ------------------------------------------------------------------------------------------------------ targets


class Target:
    """One release criterion. rule is one of:
      reduce_pct N    ours <= stock * (1 - N/100)   (lower is better: RAM, times)
      increase_pct N  ours >= stock * (1 + N/100)   (higher is better: MemAvailable)
      not_worse N     ours <= stock * (1 + N/100)   (N = tolerance %, 0 = must not be worse)
      not_lower N     ours >= stock * (1 - N/100)
      reduce_by N     ours <= stock - N             (an absolute saving, in the metric's unit)
      max N           ours <= N  (absolute, in the metric's unit)
      min N           ours >= N
    stat: which statistic is compared (median by default; p90 etc. of the K runs also allowed)
    gate: yes = a failure fails the release; no = reported only
    level: limit (the hard line; gate yes) or goal (what we aim for; gate no, reported as met / not met)
    edition, variant_gb: the target applies only when ours' edition (meta.json) / RAM variant (MemTotal
      rounded up to 8, 12, 16 or 24 GB) is that; empty = always"""

    def __init__(self, pattern, rule, value, stat="median", gate=True, note="", level="limit", edition="",
                 variant_gb=""):
        self.pattern, self.rule, self.value, self.stat, self.gate, self.note = pattern, rule, value, stat, gate, note
        self.level, self.edition, self.variant_gb = level, edition, variant_gb
        if level == "goal":
            self.gate = False

    def applies(self, ctx):
        """ctx: {'edition': str, 'variant_gb': int or None}"""
        if self.edition and (ctx.get("edition") or "") != self.edition:
            return False
        if self.variant_gb and str(ctx.get("variant_gb") or "") != str(self.variant_gb):
            return False
        return True

    def matches(self, metric):
        import fnmatch
        return fnmatch.fnmatchcase(metric, self.pattern)

    def evaluate(self, stock, ours):
        """(passed: bool or None, the bound ours was held to). None when a needed side is missing."""
        v = self.value
        if ours is None:
            return None, None
        if self.rule == "max":
            return ours <= v, v
        if self.rule == "min":
            return ours >= v, v
        if stock is None:
            return None, None
        if self.rule == "reduce_by":
            bound = stock - v
            return ours <= bound, bound
        if self.rule == "reduce_pct":
            bound = stock * (1 - v / 100.0)
            return ours <= bound, bound
        if self.rule == "increase_pct":
            bound = stock * (1 + v / 100.0)
            return ours >= bound, bound
        if self.rule == "not_worse":
            bound = stock * (1 + v / 100.0)
            return ours <= bound, bound
        if self.rule == "not_lower":
            bound = stock * (1 - v / 100.0)
            return ours >= bound, bound
        raise ValueError("unknown rule " + self.rule)


RULES = ("reduce_pct", "reduce_by", "increase_pct", "not_worse", "not_lower", "max", "min")


def ram_variant_gb(mem_total_kb):
    """The Thor's RAM variant from MemTotal (the kernel reserves some, so 12 GB reads about 11.1 GiB)."""
    if not mem_total_kb:
        return None
    gib = mem_total_kb / 1024.0 / 1024.0
    for v in (8, 12, 16, 24):
        if gib <= v:
            return v
    return int(round(gib))


class TargetsError(ValueError):
    pass


def load_targets(path):
    """Every value is checked: a misspelt gate, edition or variant would otherwise drop the limit silently
    (gate = yse: not gating; edition = lte: never applies), and a report without it can PASS."""
    cp = configparser.ConfigParser(interpolation=None)  # comments only on their own lines: ";" separates action steps
    cp.optionxform = str
    with open(path) as f:
        cp.read_file(f)
    out = []
    for sec in cp.sections():
        # a misspelt section ([targt ...]) or key (edtion =) would drop the limit, or its scope, without a word
        if not sec.startswith("target ") or not sec[len("target "):].strip():
            raise TargetsError("%s: [%s] is not a [target METRIC-PATTERN] section" % (path, sec))
        extra = sorted(set(cp.options(sec)) - TARGET_KEYS)
        if extra:
            raise TargetsError("%s [%s]: unknown key(s) %s (the keys: %s)" % (path, sec, ", ".join(extra),
                                                                              ", ".join(sorted(TARGET_KEYS))))
        pattern = re.sub(r"\s+#\d+$", "", sec[len("target "):].strip())

        def get(key, default, allowed=None, what=None):
            v = cp.get(sec, key, fallback=default).strip()
            if allowed is not None and v.lower() not in allowed:
                raise TargetsError("%s [%s]: %s must be %s, not %r" % (path, sec, key, what or " or ".join(allowed),
                                                                        v))
            return v
        rule, _, val = get("rule", "").partition(" ")
        if rule not in RULES:
            raise TargetsError("%s [%s]: unknown rule %r (one of %s)" % (path, sec, rule, ", ".join(RULES)))
        try:
            value = float(val)
        except ValueError:
            raise TargetsError("%s [%s]: rule %s needs a number, not %r" % (path, sec, rule, val.strip()))
        stat = get("stat", "median")
        if stat not in ("median", "mean", "min", "max") and not re.fullmatch(r"p\d+(\.\d+)?", stat):
            raise TargetsError("%s [%s]: stat must be median, mean, min, max or pNN, not %r" % (path, sec, stat))
        gate = get("gate", "yes", ("yes", "no", "true", "false", "1", "0"), "yes or no").lower()
        out.append(Target(pattern, rule, value, stat, gate in ("yes", "true", "1"), get("note", ""),
                          get("level", "limit", ("limit", "goal")),
                          get("edition", "", ("", "lite", "full"), "lite or full"),
                          get("variant_gb", "", ("", "8", "12", "16", "24"), "8, 12, 16 or 24")))
    if not out:
        raise TargetsError("%s: no [target ...] section: a report with no limit would PASS" % path)
    return out


TARGET_KEYS = {"rule", "stat", "gate", "note", "level", "edition", "variant_gb"}
