#!/usr/bin/env python3
# The AYN Thor's bottom-screen touch, checked on the device (guide docs/cloud/07-touch-mapping-tests.md; the headless
# test is ui/tests/touch-thor.sh). For the owner's local session, over ssh on the Thor running ROCKNIX with BananaOS's
# menu sideloaded, the menu on its HOME screen in the Peel theme with the FIRST system (top-left tile) selected:
#
#   python3 thor-touch-check.py            taps injected at Peel's home tiles (raw evdev events written to the bottom
#                                          touchscreen's node), each one read back from the menu's log
#   python3 thor-touch-check.py --finger   the same tiles, touched by a finger when asked: the touchscreen's own numbers
#                                          read and checked too (what the injected taps can't prove: the frame)
#   options: --dev /dev/input/eventN (default: the one named bottom_touchscreen, else event4); --log PATH (default
#   /data/banana/logs/banana-ui.log, or ROCKNIX's /storage/.config/banana-data/banana/logs/banana-ui.log); --transform T
#   (default: the bottom output's, from swaymsg; "90" on the Thor);
#   --shots DIR (a grim picture of the bottom screen after each tap, where grim is there)
#
# What it does: it turns on the menu's touch log (/tmp/banana-touch-log: each tap's canvas point and the selection
# after it, main.cpp), taps tiles 2, 3, 4, then 8, 7, 6, 5 (the bottom row right to left), then 1 - each from another
# tile selected, so a tap only ever SELECTS a system; it never opens one, and nothing it taps starts a game. After each
# tap it reads the log: the selection must be that tile and the view still the home (view 0). Anything else stops it at
# once (press B on the Thor if a page opened). Pass: "ALL 8 TAPS SELECTED THEIR TILE". The log is turned off at the end.
import argparse, fcntl, glob, json, os, struct, subprocess, sys, time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
SYN_REPORT, BTN_TOUCH = 0, 0x14a
ABS_X, ABS_Y, ABS_MT_SLOT, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID = 0x00, 0x01, 0x2f, 0x35, 0x36, 0x39
EVENT = struct.Struct("llHHi")	# struct input_event on aarch64: a timeval (two longs), type, code, value
FLAG = "/tmp/banana-touch-log"

# Peel's home on the 1240x1080 bottom screen: each tile's centre (as the screen shows it, upright) and its system's
# place in the list (row by row, four to a row; ui/tests/touch-thor.sh's numbers)
TILES = [(175, 163), (471, 163), (767, 163), (1063, 163), (175, 460), (471, 460), (767, 460), (1063, 460)]
HALF = (130, 130)	# (a tile is ~280 px square: a finger within 130 px of its centre is on it)
ORDER = [1, 2, 3, 7, 6, 5, 4, 0]
NAMES = ["normal", "90", "180", "270", "flipped", "flipped-90", "flipped-180", "flipped-270"]


def output_touch(t, x, y):
	"""wlroots' turn of a touch on an output of transform t (wlr_cursor.c apply_output_transform; panelfit.cpp's
	outputTouch): the touchscreen's fractions to the shown screen's"""
	return [(x, y), (1 - y, x), (1 - x, 1 - y), (y, 1 - x), (1 - x, y), (y, x), (x, 1 - y), (1 - y, 1 - x)][t]


def raw_for(t, sx, sy, w, h, rng):
	"""the touchscreen's raw numbers for the screen's pixel (sx, sy): output_touch undone (90 and 270 undo each other,
	the rest undo themselves)"""
	inv = {1: 3, 3: 1}.get(t, t)
	nx, ny = output_touch(inv, (sx + 0.5) / w, (sy + 0.5) / h)
	(x0, x1), (y0, y1) = rng
	return int(x0 + nx * (x1 - x0 + 1)), int(y0 + ny * (y1 - y0 + 1))


def absinfo(fd, code):
	buf = bytearray(24)
	fcntl.ioctl(fd, (2 << 30) | (24 << 16) | (ord("E") << 8) | (0x40 + code), buf)
	_, lo, hi, _, _, _ = struct.unpack("6i", buf)
	return lo, hi


def find_dev():
	for p in sorted(glob.glob("/sys/class/input/event*/device/name")):
		try:
			if open(p).read().strip() == "bottom_touchscreen":
				return "/dev/input/" + p.split("/")[4]
		except OSError:
			pass
	return "/dev/input/event4"


def sway_bottom():
	"""the bottom output's transform and logical size, as sway has them: the active output that isn't the top one
	(DSI-2). Over ssh SWAYSOCK isn't set: the socket found as start_banana.sh finds it"""
	env = dict(os.environ)
	if not env.get("SWAYSOCK"):
		socks = sorted(glob.glob("/run/user/*/sway-ipc.*.sock") + glob.glob("/run/sway-ipc.*.sock"))
		if socks: env["SWAYSOCK"] = socks[0]
	try:
		outs = json.loads(subprocess.run(["swaymsg", "-r", "-t", "get_outputs"], capture_output=True, text=True, timeout=5, env=env).stdout)
	except Exception:
		return None
	top = os.environ.get("WLR_CON", "DSI-2")
	want = os.environ.get("BANANA_BOTTOM_OUTPUT", "")
	for o in outs:
		if not o.get("active", True): continue
		if (want and o.get("name") == want) or (not want and o.get("name") != top):
			r = o.get("rect", {})
			return o.get("name"), o.get("transform", "normal"), r.get("width", 1240), r.get("height", 1080)
	return None


def write_tap(fd, x, y):
	ev = []
	def e(t, c, v): ev.append(EVENT.pack(0, 0, t, c, v))
	e(EV_ABS, ABS_MT_SLOT, 0); e(EV_ABS, ABS_MT_TRACKING_ID, 4242); e(EV_ABS, ABS_MT_POSITION_X, x); e(EV_ABS, ABS_MT_POSITION_Y, y)
	e(EV_KEY, BTN_TOUCH, 1); e(EV_ABS, ABS_X, x); e(EV_ABS, ABS_Y, y); e(EV_SYN, SYN_REPORT, 0)
	os.write(fd, b"".join(ev))
	time.sleep(0.08)
	ev.clear()
	e(EV_ABS, ABS_MT_TRACKING_ID, -1); e(EV_KEY, BTN_TOUCH, 0); e(EV_SYN, SYN_REPORT, 0)
	os.write(fd, b"".join(ev))


def mt_slots(fd, code, n=16):
	"""each slot's last value of an ABS_MT axis (EVIOCGMTSLOTS): the kernel sends no position that didn't change"""
	buf = bytearray(4 * (n + 1))
	struct.pack_into("I", buf, 0, code)
	fcntl.ioctl(fd, (2 << 30) | (len(buf) << 16) | (ord("E") << 8) | 0x0a, buf)
	return list(struct.unpack_from("%di" % n, buf, 4))


def read_finger(fd, timeout=20):
	"""the first finger's place when it touched, read from the touchscreen as the menu reads it (type B: the slot its
	tracking id came in, its positions in that slot; one it didn't send is the slot's last), once it lifts"""
	sx, sy = mt_slots(fd, ABS_MT_POSITION_X), mt_slots(fd, ABS_MT_POSITION_Y)
	slot, first, at = 0, None, None
	end = time.time() + timeout
	while time.time() < end:
		try:
			data = os.read(fd, EVENT.size * 64)
		except BlockingIOError:
			time.sleep(0.01)
			continue
		for i in range(0, len(data) - EVENT.size + 1, EVENT.size):
			_, _, t, c, v = EVENT.unpack_from(data, i)
			if t == EV_ABS and c == ABS_MT_SLOT: slot = v
			elif t == EV_ABS and c in (ABS_MT_POSITION_X, ABS_MT_POSITION_Y) and 0 <= slot < 16:
				(sx if c == ABS_MT_POSITION_X else sy)[slot] = v
			elif t == EV_ABS and c == ABS_MT_TRACKING_ID and v >= 0 and first is None: first = slot
			elif t == EV_SYN and c == SYN_REPORT and first is not None and at is None: at = (sx[first], sy[first])
			elif t == EV_ABS and c == ABS_MT_TRACKING_ID and v < 0 and slot == first and at is not None: return at
	return None


def log_lines(path, pos):
	try:
		with open(path, errors="replace") as f:
			f.seek(pos)
			return [l for l in f.read().splitlines() if "touch-log:" in l]
	except OSError:
		return []


def main():
	ap = argparse.ArgumentParser(description=__doc__)
	ap.add_argument("--dev")
	ap.add_argument("--log")
	ap.add_argument("--transform")
	ap.add_argument("--finger", action="store_true")
	ap.add_argument("--shots")
	a = ap.parse_args()
	dev = a.dev or find_dev()
	if not a.log:	# (/data is ROCKNIX's link to /storage/.config/banana-data: either way)
		a.log = next((p for p in ("/data/banana/logs/banana-ui.log", "/storage/.config/banana-data/banana/logs/banana-ui.log") if os.path.exists(p)),
			"/data/banana/logs/banana-ui.log")
	sw = sway_bottom()
	name, tname, w, h = sw if sw else ("DSI-1", "90", 1240, 1080)
	if not sw and not a.transform:
		print("NOTE: sway not asked (no swaymsg or socket): DSI-1 1240x1080 at transform 90 assumed (--transform to say)")
	if a.transform: tname = a.transform
	if tname not in NAMES: sys.exit("unknown transform %r" % tname)
	t = NAMES.index(tname)
	fd = os.open(dev, (os.O_RDONLY if a.finger else os.O_WRONLY) | os.O_NONBLOCK)
	rng = (absinfo(fd, ABS_MT_POSITION_X), absinfo(fd, ABS_MT_POSITION_Y))
	print("touchscreen %s: x %d..%d, y %d..%d; bottom output %s %dx%d, transform %s" % (dev, rng[0][0], rng[0][1], rng[1][0], rng[1][1], name, w, h, tname))
	if (w, h) != (1240, 1080):
		print("NOTE: the bottom output isn't 1240x1080 upright: the tile centres below are for 1240x1080")
	input("The menu on its HOME screen, Peel, the FIRST system (top-left tile) selected? Enter to start, Ctrl-C to stop. ")
	open(FLAG, "w").close()
	ok = 0
	try:
		pos = os.path.getsize(a.log) if os.path.exists(a.log) else 0
		sel = 0
		for n, i in enumerate(ORDER):
			if i == sel:
				print("tile %d is selected already: skipped (a tap would open it)" % (i + 1))
				continue
			sx, sy = TILES[i]
			if a.finger:
				print("Touch the CENTRE of tile %d (row %d, column %d) with one finger, then lift." % (i + 1, i // 4 + 1, i % 4 + 1))
				got = read_finger(fd)
				if not got:
					print("no touch read in 20 s: stopped"); break
				rx, ry = got
				ex, ey = raw_for(t, sx, sy, w, h, rng)
				(x0, x1), (y0, y1) = rng
				fx, fy = output_touch(t, (rx - x0) / (x1 - x0 + 1), (ry - y0) / (y1 - y0 + 1))
				px, py = fx * w, fy * h
				on = abs(px - sx) <= HALF[0] and abs(py - sy) <= HALF[1]
				print("  raw %d %d (expected near %d %d): on the screen at %.0f,%.0f (sway's frame) - %s" % (rx, ry, ex, ey, px, py, "on the tile" if on else "OFF THE TILE"))
			else:
				rx, ry = raw_for(t, sx, sy, w, h, rng)
				print("tap tile %d (screen %d,%d): raw %d %d" % (i + 1, sx, sy, rx, ry))
				write_tap(fd, rx, ry)
			time.sleep(0.6)
			lines = log_lines(a.log, pos)
			pos = os.path.getsize(a.log) if os.path.exists(a.log) else pos
			if a.shots and subprocess.run(["sh", "-c", "command -v grim"], capture_output=True).returncode == 0:
				os.makedirs(a.shots, exist_ok=True)
				subprocess.run(["grim", "-o", name, os.path.join(a.shots, "tap-%d-tile-%d.png" % (n + 1, i + 1))])
			if not lines:
				print("  no touch-log line in %s: the menu didn't get the tap (or another log path: --log). Stopped" % a.log); break
			last = lines[-1].split("touch-log:", 1)[1].strip()
			print("  menu: " + last)
			f = last.replace(":", "").split()
			try:
				view, sel = int(f[f.index("view") + 1]), int(f[f.index("sys") + 1])
			except (ValueError, IndexError):
				print("  can't read that line: stopped"); break
			if view != 0:
				print("  STOP: the tap opened a page (view %d): press B on the Thor to go back to the home" % view); break
			if sel != i:
				print("  WRONG: tile %d tapped, tile %d selected" % (i + 1, sel + 1))
				if sel < 0 or sel >= 8: print("  (a system past the first two rows: stopped)"); break
				continue
			ok += 1
		print("ALL 8 TAPS SELECTED THEIR TILE" if ok == 8 else "%d of 8 taps selected their tile" % ok)
	finally:
		try: os.unlink(FLAG)
		except OSError: pass
		os.close(fd)
	return 0 if ok == 8 else 1


if __name__ == "__main__":
	sys.exit(main())
