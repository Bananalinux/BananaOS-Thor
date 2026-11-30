#!/usr/bin/python3 -I
# A stand-in for ROCKNIX's EmulationStation as rocknix-scrape-pilot drives it (system/tests/rocknix-scrape-test.sh):
# its web API (/systems, /isIdle, /quit), its log (es_log.txt in --log-path), and its scraper: once the pad file has the
# expected presses (FAKE_ES_SEQ), every game of the private es_systems.cfg's folders is "scraped" as ScreenScraper
# would: images/<stem>-thumb.png, -image.png, videos/<stem>-video.mp4, an entry in recovery/<system>/<stem>.xml; at
# /quit the entries go into each folder's gamelist.xml and recovery is emptied (as EmulationStation saves on exit).
# A game named *nomatch* isn't found. FAKE_ES_FAIL=<http code>: the first search answers that. FAKE_ES_NOSAVE=1: quits
# without saving (recovery left). Its config is BANANA_ES_PRIVATE (the pilot's private copy; no namespace in tests).
import http.server, os, sys, threading, time
import xml.etree.ElementTree as ET

logdir = sys.argv[sys.argv.index("--log-path") + 1]
priv = os.environ["BANANA_ES_PRIVATE"]
port = int(os.environ.get("FAKE_ES_PORT", "18234"))
padf = os.environ["BANANA_ES_PAD"][5:]
seq = os.environ.get("FAKE_ES_SEQ", "").split()
log = open(os.path.join(logdir, "es_log.txt"), "a", buffering=1)
def L(s): log.write("lvl2: " + s + "\n")

with open(os.path.join(os.environ.get("FAKE_ES_RECORD", "/dev/null")), "a") as r:
	r.write("env SDL_VIDEODRIVER=%s SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=%s\n" % (os.environ.get("SDL_VIDEODRIVER"), os.environ.get("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT")))
	with open(os.path.join(priv, "es_settings.cfg")) as f: r.write("settings " + " ".join(l.strip() for l in f if "Scrap" in l and "Pass" not in l) + "\n")

systems = []
for s in ET.parse(os.path.join(priv, "es_systems.cfg")).getroot().findall("system"):
	systems.append((s.findtext("name"), s.findtext("path"), s.findtext("extension").split()))
entries = {}
quit_ev = threading.Event()

class H(http.server.BaseHTTPRequestHandler):
	def log_message(self, *a): pass
	def do_GET(self):
		if self.path == "/quit": quit_ev.set()
		self.send_response(200); self.end_headers(); self.wfile.write(b"[]")

srv = http.server.HTTPServer(("127.0.0.1", port), H)
threading.Thread(target=srv.serve_forever, daemon=True).start()
L("fake EmulationStation up")

def scrape():
	fail = os.environ.get("FAKE_ES_FAIL")
	for name, path, exts in systems:
		for n in sorted(os.listdir(path)):
			if os.path.splitext(n)[1].lower() not in exts: continue
			stem = os.path.splitext(n)[0]
			L("[Thread 0] ProcessNextGame : " + stem)
			if fail:
				L("[Thread 0] ThreadedScraper::SearchResponse : %s error" % fail)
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
			rd = os.path.join(priv, "recovery", name)
			os.makedirs(rd, exist_ok=True)
			with open(os.path.join(rd, stem + ".xml"), "w") as f: f.write('<?xml version="1.0"?>\n<gameList>' + g + "</gameList>\n")
			L("ThreadedScraper::importScrappedMetadata")
			time.sleep(0.05)
	L("ThreadedScraper::finished")

started = False
t0 = time.time()
while not quit_ev.is_set() and time.time() - t0 < 60:
	if not started and seq:
		with open(padf) as f: got = f.read().split()
		if got == seq:
			started = True
			threading.Thread(target=scrape, daemon=True).start()
	time.sleep(0.05)
if os.environ.get("FAKE_ES_NOSAVE") != "1":
	for name, path, exts in systems:
		if name in entries:
			with open(os.path.join(path, "gamelist.xml"), "w") as f: f.write('<?xml version="1.0"?>\n<gameList>' + "".join(entries[name]) + "</gameList>\n")
			for n in os.listdir(os.path.join(priv, "recovery", name)): os.unlink(os.path.join(priv, "recovery", name, n))
L("quit")
srv.shutdown()
