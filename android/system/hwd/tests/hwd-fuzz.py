"""Fuzz hypnos-hwd's line parser over its socket (run by tests/hwd-test.sh against a sanitizer build).

    python3 -I hwd-fuzz.py <socket> [iterations] [seed]
    python3 -I hwd-fuzz.py --state <state file> <game-profiles file> [seed] [sys root] [boot id]

The second form writes damaged files the daemon reads at start instead (its state, the pad's state, the boot trips,
the owner's game profiles): its own keys with random, extreme, over-long and binary values, random lines, no final
newline. Given the tree's sys root and boot id, the boot trips are, half the time, a record the daemon takes (this
boot, the tree's own trip paths) with random values. hwd-test.sh starts the sanitizer build on each set.

Sends each command and sub-command with each extreme argument (the same every run), then random lines: random
bytes (NULs, CRs, high bytes, over-long lines), each command with one of its sub-commands and random, extreme and
malformed arguments, and random sequences of the protocol's own words; also more connections at once than the
daemon takes. Replies are drained, not checked: the test is that the daemon is still there and answers PING at the
end (and, under ASan/UBSan, that it never reported an error, which kills it). The seed makes a failure repeatable.
"""
import os
import random
import socket
import sys
import time

WORDS = [
    "PING", "VERSION", "CAPS", "STATS", "SUBSCRIBE", "UNSUBSCRIBE", "FAN", "LEDS", "PERF", "GPUBOOST", "BACKLIGHT",
    "GAME", "SUSPEND", "RESUME", "PAD", "TOUCH", "BYPASS", "PROFILE",
    "GET", "MODE", "SET", "CURVE", "TRIPS", "COLOR", "COLOUR", "LEVEL", "BRIGHTNESS", "EFFECT", "SYSTEM", "SCREEN",
    "FOLLOW", "ON", "OFF", "START", "END", "top", "bottom", "REMAP", "MOUSE", "LAYOUT", "TRIGGERS", "THRESHOLD",
    "M1", "M2", "IGNORE", "CALIBRATION", "RESTORE", "FOREGROUND", "LIST", "RESET",
    "quiet", "moderate", "aggressive", "max", "off", "manual", "stock", "custom", "smart", "sports", "battery",
    "system", "color", "screen", "breathe", "none", "ui", "powersave", "balanced", "steady", "performance",
    "superdrastic", "psx", "xbox", "nintendo", "both", "analog", "digital", "half", "full", "all", "buttons",
]
ARGS = [
    "0", "-1", "100", "101", "255", "256", "2147483647", "2147483648", "-2147483649", "4294967346",
    "99999999999999999999999", "0x10", "1e3", "", "#", "#ff00ff", "ff00ff", "-00001", "nan", "%s%n%x", "%%",
    "40:0,55:30,70:60,85:100", "30:0,40:50", "40:50,30:60", ",,,", ":", "1:2:3", ":".join(["7"] * 20),
    ":".join(["7"] * 21), "deadzone=8", "remap=158:304,309:0", "remap=" + ",".join("%d:%d" % (i, i) for i in range(1, 40)),
    "invert=lx,ly,rx,ry", "mouse=1", "mouse_combo=1,2,3,4,5", "dpad=swap", "abxy=1", "home_guard=3001", "a=b=c",
    "perf=performance", "fan=max", "com.example.game", "x" * 300,
    # valid but too long to keep whole: refused, never kept cut short
    "0" * 120 + "30:0,40:100", ":".join(["000000009"] * 20), "invert=" + "lx," * 21 + "ry",
    "mouse_combo=" + "0" * 253 + "310", "fps=" + "0" * 121 + "600",
]

# the keys of the files read at start (hw.c hwd_state_load, parity.c state_load, gameprof.c gp_parse)
STATE_KEYS = ["fan_mode", "fan_manual_pct", "leds_mode", "leds_rgb", "leds_level", "leds_effect", "perf", "gpu_boost",
              "fan_curve", "leds_follow"]
PARITY_KEYS = ["pad_layout", "pad_triggers", "pad_threshold", "pad_m1", "pad_m2", "pad_ignore", "pad_calibration",
               "pad_remap", "bypass"]
PROFILE_KEYS = ["perf", "gpuboost", "fan", "system", "fps", "dnd", "poll_ms", "restore_delay_ms"]


# each command with its sub-commands, so that most structured lines reach the argument parsing
SUBS = {
    "FAN": ["GET", "MODE", "SET", "CURVE", "TRIPS"],
    "LEDS": ["GET", "MODE", "COLOR", "LEVEL", "EFFECT", "SYSTEM", "SCREEN", "FOLLOW"],
    "PERF": ["GET", "SET"], "GPUBOOST": ["ON", "OFF"], "BACKLIGHT": ["top", "bottom"], "GAME": ["START", "END"],
    "PAD": ["GET", "REMAP", "MOUSE", "LAYOUT", "TRIGGERS", "THRESHOLD", "M1", "M2", "IGNORE", "CALIBRATION"],
    "TOUCH": ["GET", "RESTORE", "top", "bottom"], "BYPASS": ["GET", "ON", "OFF"],
    "PROFILE": ["FOREGROUND", "FG", "ACTIVE", "GET", "SET", "CLEAR", "LIST"],
}


def rand_command(rng):
    cmd = rng.choice(sorted(SUBS))
    words = [cmd, rng.choice(SUBS[cmd])]
    if cmd == "PAD" and words[1] == "REMAP":
        words.append(rng.choice(["SET", "OFF", "RESET", "GET"]))
    for _ in range(rng.randrange(0, 4)):
        words.append(rng.choice(ARGS) if rng.random() < 0.8 else rng.choice(WORDS))
    return " ".join(words).encode()


def rand_bytes(rng):
    n = rng.choice([0, 1, 5, 40, 200, 511, 512, 600, 2000])
    return bytes(rng.randrange(256) for _ in range(n)).replace(b"\n", b"")


def rand_words(rng):
    out = []
    for _ in range(rng.randrange(1, 18)):
        r = rng.random()
        if r < 0.45:
            w = rng.choice(WORDS)
            out.append(w.lower() if rng.random() < 0.2 else w)
        elif r < 0.9:
            out.append(rng.choice(ARGS))
        else:
            out.append("".join(chr(rng.randrange(33, 127)) for _ in range(rng.randrange(1, 12))))
    sep = rng.choice([" ", "\t", "  ", " \t "])
    return sep.join(out).encode("utf-8", "replace")


def connect(path):
    for _ in range(200):   # (a full listen backlog answers EAGAIN on a Unix socket: wait for the daemon's accept)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(2)
        try:
            s.connect(path)
            return s
        except BlockingIOError:
            s.close()
            time.sleep(0.01)
    raise OSError("hwd-fuzz: cannot connect to " + path)


def drain(s):
    s.setblocking(False)
    try:
        while s.recv(65536):
            pass
    except (BlockingIOError, OSError):
        pass
    s.settimeout(2)


def rand_value(rng):
    r = rng.random()
    if r < 0.5:
        return rng.choice(ARGS + WORDS)
    if r < 0.7:
        return rng.choice(ARGS + WORDS) * rng.randrange(2, 40)
    return "".join(chr(rng.randrange(1, 256)) for _ in range(rng.choice([1, 20, 300, 1500]))).replace("\n", "")


def rand_file(rng, keys, sections=False):
    lines = []
    for _ in range(rng.randrange(0, 40)):
        r = rng.random()
        if sections and r < 0.15:
            lines.append("[%s]" % rng.choice(["@settings", "com.example.game", "", "x" * 300, rand_value(rng)]))
        elif r < 0.75:
            lines.append("%s%s=%s" % (rng.choice(keys), rng.choice(["", " ", " \t"]), rand_value(rng)))
        else:
            lines.append(rand_value(rng))
    text = "\n".join(lines)
    return (text + ("\n" if rng.random() < 0.7 else "")).encode("latin-1")


def rand_trips(rng, sysroot, bootid):
    """a record of this boot's trips, as the daemon writes it, with values from plausible to absurd"""
    th = os.path.join(sysroot, "class/thermal")
    paths = sorted(os.path.join(th, z, t) for z in os.listdir(th) if z.startswith("thermal_zone")
                   for t in os.listdir(os.path.join(th, z)) if t.startswith("trip_point_") and t.endswith("_temp"))
    lines = ["boot " + bootid]
    for p in paths:
        if rng.random() < 0.8:
            v = rng.choice([rng.randrange(0, 150001), -1, -1000000, 150001, 999999999, 2 ** 31, 2 ** 63 - 1,
                            rng.randrange(-2 ** 40, 2 ** 40)])
            lines.append("%s %s" % (p, rng.choice([str(v), str(v) + "x", hex(abs(v)), ""])))
    return ("\n".join(lines) + "\n").encode()


def write_state(state, profiles, seed, sysroot=None, bootid=None):
    rng = random.Random(seed)
    with open(state, "wb") as f:
        f.write(rand_file(rng, STATE_KEYS))
    with open(state + ".parity", "wb") as f:
        f.write(rand_file(rng, PARITY_KEYS))
    with open(state + ".trips", "wb") as f:   # "boot <id>", then "<path> <value>" lines
        if sysroot and bootid and rng.random() < 0.5:
            f.write(rand_trips(rng, sysroot, bootid))
        else:
            f.write(rand_file(rng, ["boot ", "/sys/class/thermal/thermal_zone1/trip_point_2_temp "]))
    with open(profiles, "wb") as f:
        f.write(rand_file(rng, PROFILE_KEYS, sections=True))
    return 0


def main():
    if sys.argv[1] == "--state":
        return write_state(sys.argv[2], sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 1,
                           *sys.argv[5:7])
    path = sys.argv[1]
    iters = int(sys.argv[2]) if len(sys.argv) > 2 else 2000
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    rng = random.Random(seed)
    s = connect(path)
    # first a sweep, the same every run: each command and sub-command with each extreme argument once
    for cmd in sorted(SUBS):
        for sub in SUBS[cmd]:
            for arg in ARGS:
                try:
                    s.sendall(("%s %s %s\n" % (cmd, sub, arg)).encode())
                    drain(s)
                except OSError:
                    s.close()
                    s = connect(path)
    for i in range(iters):
        if rng.random() < 0.02:   # a fresh connection now and then (the old one may have been dropped)
            s.close()
            s = connect(path)
        r = rng.random()
        line = rand_bytes(rng) if r < 0.2 else rand_command(rng) if r < 0.6 else rand_words(rng)
        if b"QUIT" in line.upper():
            line = line.upper().replace(b"QUIT", b"QUIZ")
        end = rng.choice([b"\n", b"\r\n", b"\n\n"])
        try:
            if rng.random() < 0.1:   # split across writes
                cut = rng.randrange(len(line) + 1)
                s.sendall(line[:cut])
                time.sleep(0.001)
                s.sendall(line[cut:] + end)
            else:
                s.sendall(line + end)
            if i % 8 == 0:
                drain(s)
        except OSError:   # dropped (a line too long, or not read in time): carry on with a new connection
            s.close()
            s = connect(path)
    s.close()
    # more connections than the daemon keeps: the extra ones get "ERR busy", the daemon carries on
    many = [connect(path) for _ in range(24)]
    for c in many:
        c.close()
    time.sleep(0.2)
    s = connect(path)
    s.sendall(b"PING\n")
    reply = b""
    while not reply.endswith(b"\n"):
        chunk = s.recv(4096)
        if not chunk:
            break
        reply += chunk
    s.close()
    if not reply.startswith(b"OK pong"):
        print("hwd-fuzz: no pong after %d lines (seed %d): %r" % (iters, seed, reply))
        return 1
    print("hwd-fuzz: %d lines (seed %d), still answering" % (iters, seed))
    return 0


if __name__ == "__main__":
    sys.exit(main())
