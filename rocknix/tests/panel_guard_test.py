import importlib.util, json, os, stat, sys, tempfile

GUARD = sys.argv[1]
T = tempfile.mkdtemp()
fails = []
def bad(msg): fails.append(msg); print("FAIL panel-guard: " + msg)

# a made-up swaymsg: prints $T/tree.json for get_tree, fails when the file is missing
os.makedirs(T + "/bin")
with open(T + "/bin/swaymsg", "w") as f:
    f.write('#!/bin/sh\n[ -f "%s/tree.json" ] || exit 1\ncat "%s/tree.json"\n' % (T, T))
os.chmod(T + "/bin/swaymsg", 0o755)
os.environ["PATH"] = T + "/bin:" + os.environ.get("PATH", "")
rt = T + "/runtime"; os.makedirs(rt)
open(rt + "/wayland-1", "w").close(); open(rt + "/sway-ipc.0.sock", "w").close()
os.environ.update(PANEL_GUARD_RUNTIME=rt, PANEL_GUARD_GAME_PID=T + "/game.pid", PANEL_GUARD_LOG=T + "/log")

spec = importlib.util.spec_from_file_location("pg", GUARD)
pg = importlib.util.module_from_spec(spec); spec.loader.exec_module(pg)

def win(app, pid, visible=True): return {"app_id": app, "name": app, "pid": pid, "visible": visible, "nodes": [], "floating_nodes": []}
def tree(top, bottom=()):
    def out(name, wins): return {"type": "output", "name": name, "nodes": [{"type": "workspace", "name": name, "nodes": list(wins), "floating_nodes": []}], "floating_nodes": []}
    t = {"nodes": [out("__i3", []), out("DSI-2", top), out("DSI-1", bottom)]}
    with open(T + "/tree.json", "w") as f: json.dump(t, f)

# the socket: the one in the runtime dir, not a fixed wayland-1
os.rename(rt + "/wayland-1", rt + "/wayland-0")
env = pg.wl_env()
if env.get("WAYLAND_DISPLAY") != "wayland-0": bad("socket: %r" % env.get("WAYLAND_DISPLAY"))
if env.get("SWAYSOCK") != rt + "/sway-ipc.0.sock": bad("sway socket: %r" % env.get("SWAYSOCK"))

tree([win("banana-ui", 10)], [win("banana-ui", 10)])
if not pg.top_is_menu(): bad("the menu alone on the top: no grab")
tree([win("retroarch", 20)])
if pg.top_is_menu(): bad("RetroArch on the top was grabbed")
# any app the old name list missed (BananaFront, gamescope, wine, mame, PokeDaisy)
for app in ("bananafront", "gamescope", "wine64-preloader", "mame", None):
    tree([win(app, 30)])
    if pg.top_is_menu(): bad("%s on the top was grabbed" % app)
# a game shown over the menu's (still mapped) window
tree([win("banana-ui", 10), win("bananafront", 40)])
if pg.top_is_menu(): bad("a game over the menu was grabbed")
# a hidden app window (the app switcher's hidden workspace) doesn't count
tree([win("banana-ui", 10), win("legcord", 50, visible=False)])
if not pg.top_is_menu(): bad("a hidden app stopped the grab")
# a game started (the menu's game.pid) while its window isn't up yet
tree([win("banana-ui", 10)]); open(T + "/game.pid", "w").write("123\n")
if pg.top_is_menu(): bad("grabbed with a game starting")
os.remove(T + "/game.pid")
# sway not answering: no grab
os.remove(T + "/tree.json")
if pg.top_is_menu(): bad("grabbed with no sway tree")

# the top panel (DSI-2) is never grabbed at all, menu or not: the guard only watches it, and the owner's top panel
# wedged at 15:33 on 2026-11-29 with nothing but the menu on it while the guard grabbed it every 15 s. A made-up grim
# logs every output it is asked for; one sample with only the menu up grabs DSI-1 alone
with open(T + "/bin/grim", "w") as f:
    f.write('#!/bin/sh\necho "$2" >> "%s/grim.log"\nprintf P6\n' % T)
os.chmod(T + "/bin/grim", 0o755)
tree([win("banana-ui", 10)], [win("banana-ui", 10)])
pg.sample_once(pg.panels, 0.0, 0.0)
grabbed = open(T + "/grim.log").read().split() if os.path.exists(T + "/grim.log") else []
if "DSI-2" in grabbed: bad("the top panel was grabbed: %s" % grabbed)
if "DSI-1" not in grabbed: bad("the bottom panel wasn't grabbed: %s" % grabbed)

# the log stays short: past its cap it starts again, the old one kept as .1
pg.LOG_MAX = 1000
for i in range(200): pg.log("line %d with some words" % i)
if os.path.getsize(T + "/log") > 1100: bad("log grew to %d" % os.path.getsize(T + "/log"))
if not os.path.exists(T + "/log.1"): bad("no log.1 kept")

# its loop never asks sway for the tree (sway 1.11 keeps ~90 KB of each reply: every 15 s it grew for good, 2026-12-01)
_src = open(pg.__file__).read()
if [l for l in _src.splitlines() if "top_is_menu()" in l and not l.lstrip().startswith(("def ", "#"))]:
    bad("the guard's loop asks sway for its tree (top_is_menu) again")
if not fails: print("panel-guard: all passed")
sys.exit(1 if fails else 0)
