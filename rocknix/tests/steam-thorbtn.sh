#!/bin/sh
# rocknix/sideload/steam-thorbtn.py at rest (no key pressed, gamescope running): at most one look a second for
# gamescope, not a pidof on every pass (AUX-07)
HERE=$(cd "$(dirname "$0")/.." && pwd)
python3 -I - "$HERE/sideload/steam-thorbtn.py" <<'PY' || exit 1
import importlib.util, os, subprocess, sys, threading, time
spec = importlib.util.spec_from_file_location("btn", sys.argv[1]); b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)
calls, real = [], subprocess.run
def run(cmd, *a, **k):
    if cmd and cmd[0] == "pidof":
        calls.append(time.time()); return subprocess.CompletedProcess(cmd, 0, stdout="%d\n" % os.getpid(), stderr="")
    return real(cmd, *a, **k)
b.subprocess.run = run
r, w = os.pipe()
b.sources = lambda: [r]; b.keyboard = lambda: None
threading.Thread(target=b.main, daemon=True).start(); time.sleep(5)
ok = len(calls) <= 6
print("steam-thorbtn: %d pidof runs in 5 s%s" % (len(calls), "" if ok else " (FAIL: at most 6)"))
sys.exit(0 if ok else 1)
PY
