#!/usr/bin/env python3
# The AYN Thor button in Steam (Big Picture under gamescope, started from the BananaOS menu's Apps): ROCKNIX's
# InputPlumber doesn't forward the button (KEY_F24 on gpio-keys), so Steam never sees it. This reads it (without
# grabbing) and types Steam's own keyboard shortcuts on a uinput keyboard: a tap Ctrl+2 (the Quick Access menu), held
# 0.6 s Ctrl+1 (the Steam menu); held 3 s Steam closes (gamescope ended: start_steam.sh then brings the BananaOS menu
# back; the owner had to restart the Thor to leave Steam). It ends by itself once gamescope has been gone for 5 s.
#   steam-thorbtn.py            (Steam.sh starts it beside start_steam.sh)
import fcntl, glob, os, select, struct, subprocess, sys, time

EV_SYN, EV_KEY = 0, 1
KEY_F24, KEY_LEFTCTRL, KEY_1, KEY_2 = 194, 29, 2, 3
HOLD = 0.6
QUIT = 3.0
UI_SET_EVBIT, UI_SET_KEYBIT, UI_DEV_CREATE, UI_DEV_DESTROY = 0x40045564, 0x40045565, 0x5501, 0x5502
EVENT = struct.Struct('llHHi')


def has_key(fd, code):
    bits = bytearray(96)
    try:
        fcntl.ioctl(fd, 0x80604521, bits)  # EVIOCGBIT(EV_KEY, 96)
    except OSError:
        return False
    return bool(bits[code // 8] >> (code % 8) & 1)


def name_of(fd):
    buf = bytearray(256)
    try:
        fcntl.ioctl(fd, 0x81004506, buf)  # EVIOCGNAME(256)
    except OSError:
        return ''
    return buf.split(b'\0')[0].decode(errors='replace')


def sources():
    out = []
    for p in sorted(glob.glob('/dev/input/event*')):
        try:
            fd = os.open(p, os.O_RDONLY | os.O_NONBLOCK)
        except OSError:
            continue
        if has_key(fd, KEY_F24) and name_of(fd) != 'steam-thorbtn':
            out.append(fd)
        else:
            os.close(fd)
    return out


def keyboard():
    f = os.open('/dev/uinput', os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(f, UI_SET_EVBIT, EV_KEY)
    for c in (KEY_LEFTCTRL, KEY_1, KEY_2):
        fcntl.ioctl(f, UI_SET_KEYBIT, c)
    os.write(f, struct.pack('80sHHHHi', b'steam-thorbtn', 3, 1, 1, 1, 0) + b'\0' * (4 * 64 * 4))
    fcntl.ioctl(f, UI_DEV_CREATE)
    return f


def chord(f, key):
    def ev(t, c, v):
        os.write(f, EVENT.pack(0, 0, t, c, v))
    for c, v in ((KEY_LEFTCTRL, 1), (key, 1)):
        ev(EV_KEY, c, v); ev(EV_SYN, 0, 0); time.sleep(0.03)
    time.sleep(0.05)
    for c, v in ((key, 0), (KEY_LEFTCTRL, 0)):
        ev(EV_KEY, c, v); ev(EV_SYN, 0, 0); time.sleep(0.03)


def gamescope_pid():
    r = subprocess.run(['pidof', '-s', 'gamescope'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    return int(r.stdout.split()[0]) if r.returncode == 0 and r.stdout.split() else None


def main():
    srcs = sources()
    if not srcs:
        print('steam-thorbtn: no input device has KEY_F24', file=sys.stderr)
        return 1
    kb = keyboard()
    time.sleep(1)
    down, held, quit, gone = 0.0, False, False, None
    started = time.monotonic()
    # (gamescope looked up once, then only whether it is still there, once a second: pidof five times a second kept a
    # core awake for the whole Steam session; while the button is down, short waits keep the hold times exact)
    gs, checked = None, 0.0
    try:
        while True:
            r, _, _ = select.select(srcs, [], [], 0.05 if down else 1.0)
            now = time.monotonic()
            for fd in r:
                try:
                    data = os.read(fd, EVENT.size * 64)
                except OSError:
                    continue
                for i in range(0, len(data) - EVENT.size + 1, EVENT.size):
                    _, _, t, c, v = EVENT.unpack_from(data, i)
                    if t != EV_KEY or c != KEY_F24:
                        continue
                    if v == 1:
                        down, held, quit = now, False, False
                    elif v == 0 and down:
                        if not held:
                            chord(kb, KEY_2)
                        down = 0.0
            if down and not held and now - down >= HOLD:
                held = True
                chord(kb, KEY_1)
            if down and not quit and now - down >= QUIT:
                quit = True
                subprocess.run(['killall', '-TERM', 'gamescope'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            # (Steam not up yet in its first 60 s; after that, gone for 5 s: the end)
            if now - checked >= 1.0:
                checked = now
                alive = gs is not None and os.path.exists('/proc/%d' % gs)
                if not alive:
                    gs = gamescope_pid()
                    alive = gs is not None
                if alive:
                    gone = None
                elif now - started > 60:
                    gone = gone or now
                    if now - gone > 5:
                        return 0
    finally:
        try:
            fcntl.ioctl(kb, UI_DEV_DESTROY)
        except OSError:
            pass


if __name__ == '__main__':
    sys.exit(main())
