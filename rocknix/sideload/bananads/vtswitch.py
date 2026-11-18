#!/usr/bin/env python3
# vtswitch.py to <vt> <target>: make <vt> (e.g. 12) the foreground VT in graphics mode (KD_GRAPHICS: the console
# doesn't draw or modeset over the panels), or back <vt> <target>: switch from <vt> to <target> (e.g. 1, sway's) and
# put <vt> back to text/VT_AUTO. The kernel ignores a switch away from a KD_GRAPHICS VT in VT_AUTO mode (a plain
# chvt hangs), so the way back goes through VT_PROCESS: VT_ACTIVATE, then VT_RELDISP allows it.
import fcntl, os, signal, struct, sys, time
VT_SETMODE, VT_RELDISP, VT_ACTIVATE, VT_WAITACTIVE, KDSETMODE = 0x5602, 0x5605, 0x5606, 0x5607, 0x4B3A
op, vt, target = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
signal.signal(signal.SIGUSR1, lambda *a: None)
signal.signal(signal.SIGALRM, lambda *a: sys.exit("vtswitch: timed out"))
signal.alarm(10)
fd = os.open("/dev/tty%d" % vt, os.O_RDWR)
if op == "to":
    fcntl.ioctl(fd, KDSETMODE, 1)
    fcntl.ioctl(fd, VT_ACTIVATE, vt)
    fcntl.ioctl(fd, VT_WAITACTIVE, vt)
else:
    fcntl.ioctl(fd, VT_SETMODE, struct.pack("bbhhh", 1, 0, signal.SIGUSR1, signal.SIGUSR1, 0))
    fcntl.ioctl(fd, VT_ACTIVATE, target)
    time.sleep(0.2)
    fcntl.ioctl(fd, VT_RELDISP, 1)
    fcntl.ioctl(fd, VT_WAITACTIVE, target)
    fcntl.ioctl(fd, VT_SETMODE, struct.pack("bbhhh", 0, 0, 0, 0, 0))
    fcntl.ioctl(fd, KDSETMODE, 0)
