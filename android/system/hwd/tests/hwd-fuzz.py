"""Fuzz hypnos-hwd's line parser over its socket (run by tests/hwd-test.sh against a sanitizer build).

    python3 -I hwd-fuzz.py <socket> [iterations] [seed]

Sends each command and sub-command with each extreme argument (the same every run), then random lines: random
bytes (NULs, CRs, high bytes, over-long lines), each command with one of its sub-commands and random, extreme and
malformed arguments, and random sequences of the protocol's own words; also more connections at once than the
daemon takes. Replies are drained, not checked: the test is that the daemon is still there and answers PING at the
end (and, under ASan/UBSan, that it never reported an error, which kills it). The seed makes a failure repeatable.
"""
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
]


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


def main():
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
