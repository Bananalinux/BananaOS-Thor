#!/usr/bin/python3 -I
# A stand-in for ROCKNIX's EmulationStation as rocknix-scrape-pilot drives it (system/tests/rocknix-scrape-test.sh):
# its web API (/systems, /systems/<s>/games, /isIdle, /quit), its log (BANANA_ES_LOG), its menus and its scraper. The pad
# file's presses move it through a main menu of 11 rows (SCRAPER the 8th) and a Scraper page of 6 places (SCRAPE NOW the
# 6th), its state in FAKE_ES_STATE ("home", "menu <row>", "page <place>", "other", "dialog"); FAKE_ES_DOUBLE=1 counts
# every press twice. A on SCRAPE NOW closes the page (the main menu again) and scrapes, slowly (FAKE_ES_SLOW seconds a
# game), every game of the private es_systems.cfg's folders as ScreenScraper would: images/<stem>-thumb.png,
# -image.png, videos/<stem>-video.mp4, an entry in recovery/<system>/<stem>.xml; at /quit the entries go into each
# folder's gamelist.xml and recovery is emptied (as EmulationStation saves on exit). A game named *nomatch* isn't found.
# FAKE_ES_FAIL=refused: a message over the page instead (the account refused before it began); =stopped: the first game
# found, then a message (its daily limit). FAKE_ES_NOSAVE=1: quits without saving (recovery left). Its
# config is BANANA_ES_PRIVATE (the pilot's private copy; no namespace in tests).
#   fake-es-scraper.py --grab <state file>|--state "<state>"   the screen as grim -t ppm would give it
import sys
def picture(state):
	w, h = 1280, 720
	px = bytearray(w * h * 3)
	kind, _, n = state.partition(" ")
	if kind == "dialog":	# a message box in the middle
		for y in range(250, 420): px[(y * w + 400) * 3:(y * w + 880) * 3] = bytes([120]) * (480 * 3)
	if kind in ("menu", "page"):
		n = int(n)
		for y in range(110, 550):	# the menu's box: dark, a lit band on the picked row
			lit = (kind == "menu" and 120 + n * 38 <= y < 150 + n * 38) or (kind == "page" and 130 + n * 60 <= y < 175 + n * 60)
			v = 200 if lit else (60 if kind == "page" and y < 125 else 30)
			px[(y * w + 310) * 3:(y * w + 970) * 3] = bytes([v]) * (660 * 3)
	return b"P6\n%d %d\n255\n" % (w, h) + bytes(px)
if len(sys.argv) > 2 and sys.argv[1] in ("--grab", "--state"):
	st = sys.argv[2] if sys.argv[1] == "--state" else (open(sys.argv[2]).read().strip() if __import__("os").path.exists(sys.argv[2]) else "home")
	sys.stdout.buffer.write(picture(st))
	sys.exit(0)
import http.server, json, os, sys, threading, time
import xml.etree.ElementTree as ET

priv = os.environ["BANANA_ES_PRIVATE"]
port = int(os.environ.get("FAKE_ES_PORT", "18234"))
padf = os.environ["BANANA_ES_PAD"][5:]
statef = os.environ["FAKE_ES_STATE"]
state = "home"
def setstate(v):
	global state
	state = v
	with open(statef, "w") as f: f.write(v + "\n")
setstate("home")
log = open(os.environ["BANANA_ES_LOG"], "a", buffering=1)
def L(s): log.write("lvl2: " + s + "\n")

with open(os.path.join(os.environ.get("FAKE_ES_RECORD", "/dev/null")), "a") as r:
	r.write("args %s\n" % " ".join(sys.argv[1:]))
	r.write("pad at start: %s\n" % ("yes" if os.path.exists(os.environ["BANANA_ES_PAD"][5:]) else "no"))
	r.write("env SDL_VIDEODRIVER=%s SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=%s\n" % (os.environ.get("SDL_VIDEODRIVER"), os.environ.get("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT")))
	with open(os.path.join(priv, "es_settings.cfg")) as f: r.write("settings " + " ".join(l.strip() for l in f if ("Scrap" in l or "LogLevel" in l) and "Pass" not in l) + "\n")

systems = []
for s in ET.parse(os.path.join(priv, "es_systems.cfg")).getroot().findall("system"):
	systems.append((s.findtext("name"), s.findtext("path"), s.findtext("extension").split()))
entries = {}
quit_ev = threading.Event()

class H(http.server.BaseHTTPRequestHandler):
	def log_message(self, *a): pass
	def do_GET(self):
		if self.path == "/quit": quit_ev.set()
		body = b"[]"
		if self.path == "/isIdle": body = b"[ false ]" if scraping else b"[ true ]"
		elif self.path.startswith("/systems/") and self.path.endswith("/games"):
			sysname = self.path.split("/")[2]
			body = json.dumps([{"id": str(i), "name": g, "thumbnail": "/x"} for i, g in enumerate(found.get(sysname, []))]).encode()
		self.send_response(201 if body == b"[ false ]" else 200); self.end_headers(); self.wfile.write(body)

srv = http.server.HTTPServer(("127.0.0.1", port), H)
threading.Thread(target=srv.serve_forever, daemon=True).start()
L("fake EmulationStation up")

scraping = False
found = {}
def scrape():
	global scraping
	scraping = True
	try: scrape1()
	finally: scraping = False
def scrape1():
	fail = os.environ.get("FAKE_ES_FAIL")
	for name, path, exts in systems:
		for n in sorted(os.listdir(path)):
			if os.path.splitext(n)[1].lower() not in exts: continue
			stem = os.path.splitext(n)[0]
			L("[Thread 0] ProcessNextGame : " + stem)
			time.sleep(float(os.environ.get("FAKE_ES_SLOW", "0.3")))
			if fail == "stopped" and found:
				setstate("dialog")
				return
			L("[Thread 0] ThreadedScraper::SearchResponse : 200 ")
			if "nomatch" in stem: continue
			for sub, suf, data in (("images", "-thumb.png", b"box"), ("images", "-image.png", b"shot"), ("videos", "-video.mp4", b"vid")):
				os.makedirs(os.path.join(path, sub), exist_ok=True)
				with open(os.path.join(path, sub, stem + suf), "wb") as f: f.write(data)
			g = ("<game><path>./%s</path><name>%s (scraped)</name><desc>About %s.</desc><developer>Dev</developer>"
				"<image>./images/%s-image.png</image><thumbnail>./images/%s-thumb.png</thumbnail><video>./videos/%s-video.mp4</video>"
				'<scrap name="ScreenScraper" date="20261130T120000" /></game>') % (n, stem, stem, stem, stem, stem)
			entries.setdefault(name, []).append(g)
			found.setdefault(name, []).append(stem)
			rd = os.path.join(priv, "recovery", name)
			os.makedirs(rd, exist_ok=True)
			with open(os.path.join(rd, stem + ".xml"), "w") as f: f.write('<?xml version="1.0"?>\n<gameList>' + g + "</gameList>\n")
			L("ThreadedScraper::importScrappedMetadata")
			time.sleep(0.05)
	L("ThreadedScraper::finished")	# (a debug line: the pilot doesn't ask for those)

started = False
t0 = time.time()
try:	# (an old run's presses in the file aren't this one's: the pad is made anew once it is up)
	with open(padf) as f: seen = len(f.read().split())
except OSError: seen = 0
def press(k):
	global started
	kind, _, n = state.partition(" ")
	if kind == "home" and k == "start": setstate("menu 0")
	elif kind == "menu" and k in ("down", "up"): setstate("menu %d" % ((int(n) + (1 if k == "down" else -1)) % 11))
	elif kind == "menu" and k == "a": setstate("page 0" if n == "7" else "other")
	elif kind == "menu" and k == "b": setstate("home")
	elif kind == "page" and k in ("down", "up"): setstate("page %d" % ((int(n) + (1 if k == "down" else -1)) % 6))
	elif kind == "page" and k == "b": setstate("menu 7")
	elif kind == "page" and k == "a" and n == "5" and not started:
		if os.environ.get("FAKE_ES_FAIL") == "refused":
			setstate("dialog")
			return
		started = True
		setstate("menu 7")	# (the page closes: its main menu again, SCRAPER picked)
		threading.Thread(target=scrape, daemon=True).start()
	elif kind == "dialog" and k in ("a", "b"): setstate("menu 7")
	elif kind == "other" and k == "b": setstate("menu 0")
while not quit_ev.is_set() and time.time() - t0 < 60:
	try:
		with open(padf) as f: got = f.read().split()
	except OSError: got = []
	if len(got) < seen: seen = 0	# (the pilot made its pad anew: a new file)
	for k in got[seen:]:
		for _ in range(2 if os.environ.get("FAKE_ES_DOUBLE") == "1" else 1): press(k)
	seen = len(got)
	time.sleep(0.02)
if os.environ.get("FAKE_ES_NOSAVE") != "1":
	for name, path, exts in systems:
		if name in entries:
			with open(os.path.join(path, "gamelist.xml"), "w") as f: f.write('<?xml version="1.0"?>\n<gameList>' + "".join(entries[name]) + "</gameList>\n")
			for n in os.listdir(os.path.join(priv, "recovery", name)): os.unlink(os.path.join(priv, "recovery", name, n))
L("quit")
srv.shutdown()
