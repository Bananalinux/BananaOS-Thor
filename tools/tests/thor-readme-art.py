#!/usr/bin/env python3
# thor-readme-art.py: tools/make-thor-readme-art.py reads Thor OLED's tokens from the theme file, makes every README
# picture from a set of grabs, and makes the same bytes twice. The grabs here are made up (flat colours at the
# panels' sizes), so it needs no Thor. Exit 1 on a failure. Run with python3 -I.
import hashlib, json, os, subprocess, sys, tempfile
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "make-thor-readme-art.py")
NAMES = ["home", "gba", "ps1", "friends", "game-page", "achievements", "quick", "settings"]
fails = 0


def check(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    fails += not ok


tok = json.loads(subprocess.run([sys.executable, "-I", TOOL, "--tokens"], capture_output=True, text=True, check=True).stdout)
check(tok["black"] == "#000000", "the background is the theme's true black")
check(tok["accent"] == "#f0b429" and tok["aInk"] == "#17120a", "the accent is Banana's yellow with its ink")
check(tok["material"] == {"lit": "#2f2e2a", "top": "#1f1e1b", "mid": "#141311", "low": "#100f0e"}, "the material's stops")
check(tok["plate"]["top"] == "#f3c250" and tok["plate"]["bottom"] == "#c59422", "the plate worked out as the theme does")

with tempfile.TemporaryDirectory() as d:
    grabs = os.path.join(d, "grabs")
    os.makedirs(grabs)
    for i, n in enumerate(NAMES):
        Image.new("RGB", (1920, 1080), (40 + 20 * i, 30, 60)).save(os.path.join(grabs, f"{n}-top.png"))
        Image.new("RGB", (1240, 1080), (20, 40 + 20 * i, 30)).save(os.path.join(grabs, f"{n}-bot.png"))
    sums = []
    for run in ("a", "b"):
        out = os.path.join(d, run)
        r = subprocess.run([sys.executable, "-I", TOOL, grabs, out], capture_output=True, text=True)
        check(r.returncode == 0, f"run {run} exits 0 ({r.stderr.strip()[-200:]})")
        sums.append({f: hashlib.sha256(open(os.path.join(out, f), "rb").read()).hexdigest() for f in sorted(os.listdir(out))})
    want = {"hero.webp", "social-preview.png"} | {f"shot-{n}.webp" for n in NAMES} | \
           {f"card-{n}.webp" for n in ("box3d", "achievements", "tabs", "quick", "settings", "friends", "ds", "themes")} | \
           {f"nav-{n}.webp" for n in ("highlights", "screenshots", "install", "what-works", "faq", "credits")}
    check(set(sums[0]) == want, f"every picture made ({len(sums[0])} of {len(want)})")
    check(sums[0] == sums[1], "the same bytes twice")
    sp = Image.open(os.path.join(d, "a", "social-preview.png"))
    check(sp.size == (1280, 640) and os.path.getsize(os.path.join(d, "a", "social-preview.png")) < 1_000_000,
          "the social preview is 1280x640 and under 1 MB")
    # a bottom grab in the panel's portrait scan-out is turned to the screen's landscape
    Image.new("RGB", (1080, 1240), (0, 0, 0)).save(os.path.join(grabs, "home-bot.png"))
    r = subprocess.run([sys.executable, "-I", TOOL, grabs, os.path.join(d, "c")], capture_output=True, text=True)
    check(r.returncode == 0, "a 1080x1240 bottom grab is taken too")

sys.exit(1 if fails else 0)
