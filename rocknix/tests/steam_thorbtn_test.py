#!/usr/bin/env python3
# steam-thorbtn.py: an input device that goes away (a test device destroyed, InputPlumber re-creating its keyboard)
# is dropped, not read again and again: on the Thor 2026-11-30 a removed device left select() reporting it readable
# forever and the helper used 50.9 s of CPU in 93 s. Here: a stand-in device whose read fails with ENODEV; the main
# loop is run for a few rounds with stand-ins for select, the keyboard and gamescope's state.
#   steam_thorbtn_test.py <steam-thorbtn.py>
import errno, importlib.util, os, sys

spec = importlib.util.spec_from_file_location('thorbtn', sys.argv[1])
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
GONE = 1001
seen = []          # the fd lists select() was given
rounds = [0]


class Stop(Exception):
    pass


def fake_select(r, w, x, t):
    seen.append(list(r))
    rounds[0] += 1
    if rounds[0] > 20:
        raise Stop()
    return [fd for fd in r if fd == GONE], [], []


def fake_read(fd, n):
    if fd == GONE:
        raise OSError(errno.ENODEV, 'No such device')
    raise BlockingIOError()


m.sources = lambda: [GONE]
m.keyboard = lambda: -1
m.steam_running = lambda: True
m.select.select = fake_select
m.os.read = fake_read
m.time.sleep = lambda s: None
m.fcntl.ioctl = lambda *a: 0
fail = 0
try:
    m.main()
except Stop:
    pass
after = [r for r in seen[1:] if GONE in r]
if after:
    print(f'FAIL steam-thorbtn: a removed device was given to select() again ({len(after)} more times)')
    fail = 1
if not fail:
    print('steam-thorbtn: all passed')
sys.exit(fail)
