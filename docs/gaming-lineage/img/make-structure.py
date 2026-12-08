#!/usr/bin/env python3
"""The two diagrams of docs/gaming-lineage/structure.md, drawn with Pillow in the HypnOS dark violet scheme.

    python3 docs/gaming-lineage/img/make-structure.py [out-dir]     (default: this folder)

Writes hypnos-structure-map.png (every place in the OS, marked exists / partial / missing) and
hypnos-structure-nav.png (the proposed navigation model and the button rules). The content is the lists below:
change them when structure.md changes. Fonts: Roboto if the PC has it (FONT_DIR), else Pillow's default.
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
FONT_DIR = os.environ.get("FONT_DIR", "/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF")

# the fallback palette of the launcher and the Thor menu (Tokens.java, Theme17.java)
BG, LOW, CONT, HIGH, HIGHEST = "#141218", "#1D1B20", "#211F26", "#2B2930", "#36343B"
PRIMARY, ON_PRIMARY, SECONDARY_C = "#D2BCFD", "#38265C", "#4A4458"
ON, VARIANT, OUTLINE, OUTLINE_V = "#E6E0E9", "#CAC4D0", "#938F99", "#49454F"
AMBER, RED = "#F5CF7A", "#FFB4AB"
STATE = {"E": PRIMARY, "P": AMBER, "M": RED}


def font(size, medium=False):
    try:
        return ImageFont.truetype(os.path.join(FONT_DIR, "Roboto-Medium.ttf" if medium else "Roboto-Regular.ttf"), size)
    except OSError:
        return ImageFont.load_default()


def text_w(d, s, f):
    return d.textlength(s, font=f)


def wrap(d, s, f, width):
    lines, line = [], ""
    for word in s.split(" "):
        t = (line + " " + word).strip()
        if text_w(d, t, f) <= width or not line:
            line = t
        else:
            lines.append(line)
            line = word
    if line:
        lines.append(line)
    return lines


def legend(d, x, y):
    f = font(26)
    for key, label in (("E", "Exists"), ("P", "Partial"), ("M", "Missing")):
        node_mark(d, x, y + 4, key)
        d.text((x + 40, y), label, font=f, fill=VARIANT)
        x += 60 + text_w(d, label, f) + 40
    d.rounded_rectangle((x, y + 2, x + 64, y + 34), 16, fill=ON_PRIMARY)
    d.text((x + 9, y + 4), "new", font=font(22, True), fill=PRIMARY)
    d.text((x + 80, y), "Added or changed with this document", font=f, fill=VARIANT)


def node_mark(d, x, y, state):
    c = STATE[state]
    if state == "E":
        d.ellipse((x, y, x + 24, y + 24), fill=c)
    elif state == "P":
        d.ellipse((x, y, x + 24, y + 24), outline=c, width=3)
        d.pieslice((x, y, x + 24, y + 24), 90, 270, fill=c)
    else:
        d.ellipse((x, y, x + 24, y + 24), outline=c, width=3)


# ---- the map: columns of places; (state, label, new?) ----------------------------------------------------------------
MAP = [
    ("Boot and first run", [
        ("E", "Boot animation straight into Home: no chooser, no lock screen"),
        ("E", "Launcher entrance after the boot animation"),
        ("P", "First run: language, Wi-Fi, time zone, card (helper built, pages not)"),
        ("P", "Emulator install at first boot (status kept, shown nowhere)"),
        ("M", "Welcome: the buttons, where games go"),
    ]),
    ("Home, top screen: games", [
        ("E", "Header: time, date, battery, Wi-Fi"),
        ("E", "Hero: name, A Play, system, play time"),
        ("E", "Jump back in: the ten last played"),
        ("E", "One shelf per system"),
        ("E", "Dock of pinned apps (R1)"),
        ("E", "Button hints: L1, R1, Select", True),
        ("P", "No games yet (no rescan, no action)"),
        ("M", "Game page: details, options, per-game settings"),
        ("M", "Favourites and collections"),
        ("M", "Search across games; recently added"),
        ("M", "Box art and metadata download"),
    ]),
    ("Home, bottom screen: apps", [
        ("E", "Tabs: Apps, Running (L1, R1)"),
        ("E", "Apps grid, search (Y), pin to dock (X)"),
        ("E", "Running: resume (A), close (X), close all"),
        ("E", "Select: over to the other screen", True),
        ("E", "Foot line of button hints", True),
        ("E", "On a TV: the games layout instead"),
        ("E", "HypnOS settings hub (START, Thor menu)", True),
        ("M", "Notifications and downloads list"),
        ("M", "App info and uninstall from the grid"),
    ]),
    ("Playing a game", [
        ("E", "Start from the launch table, on the screen picked from"),
        ("E", "Loading indicator on the card"),
        ("E", "Running game is resumed, not restarted"),
        ("E", "Home button: Home, and back to the game"),
        ("E", "Per-game profile: performance, fan, refresh, DND"),
        ("E", "Play time and last played"),
        ("P", "A start that fails says nothing"),
        ("P", "Save states: the emulator's own menu only"),
        ("M", "Performance overlay (FPS, temperature) in game"),
        ("M", "Achievements and accounts"),
    ]),
    ("Thor menu (bottom screen)", [
        ("E", "Thor: open, close. Hold: bottom screen off"),
        ("E", "Quick: performance, brightness, fan, volume, screens", True),
        ("E", "Apps: running, switch, close all others"),
        ("E", "Device: controller, display, power, connections", True),
        ("E", "Bar: B Resume, Home, Y Screenshot, X Close game", True),
        ("E", "Foot line: help and button hints", True),
        ("E", "All settings: Android's Settings", True),
        ("P", "Statistics: no FPS"),
        ("P", "Per-game profile: performance only"),
        ("P", "Recording: video without sound"),
        ("E", "Remap, dead zones, back buttons (HypnOS settings)", True),
        ("M", "Fan curve, stick light colour (daemon ready)"),
    ]),
    ("Settings, storage, system", [
        ("E", "Android Settings: network, display, sound, apps"),
        ("E", "Stick calibration wizard (device settings)"),
        ("E", "Sleep by power key or lid; wake into the game"),
        ("E", "Dock: games on the TV, panels dark (not seen on a TV)"),
        ("P", "Updates: only with an update feed set at build"),
        ("P", "Store: per edition, optional"),
        ("P", "SD card and roms folders: Files only, no guide"),
        ("P", "Power menu: the long press is not set for it"),
        ("P", "Accessibility: font scale kept; no high contrast"),
        ("E", "Help: button guide (HypnOS settings)", True),
        ("M", "Backup of saves and settings"),
    ]),
]


def draw_map(path):
    W, H = 3000, 1830
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.text((70, 48), "HypnOS on the AYN Thor: every place in the OS", font=font(56, True), fill=ON)
    d.text((70, 122), "Top screen 1920x1080, bottom screen 1240x1080 (touch), gamepad, Home button, Thor button, TV when docked",
           font=font(28), fill=VARIANT)
    legend(d, 70, 176)
    cols = len(MAP)
    gap, left, top = 24, 70, 250
    cw = (W - 2 * left - gap * (cols - 1)) // cols
    title_f, node_f = font(30, True), font(24)
    for i, (title, nodes) in enumerate(MAP):
        x = left + i * (cw + gap)
        d.rounded_rectangle((x, top, x + cw, H - 60), 40, fill=CONT)
        ty = top + 28
        for line in wrap(d, title, title_f, cw - 56):
            d.text((x + 28, ty), line, font=title_f, fill=PRIMARY)
            ty += 38
        y = top + 122
        for node in nodes:
            state, label = node[0], node[1]
            new = len(node) > 2
            lines = wrap(d, label, node_f, cw - 28 - 24 - 14 - 20 - 24 - (70 if new else 0))
            h = 24 + 30 * len(lines)
            box = (x + 14, y, x + cw - 14, y + h)
            if state == "M":
                d.rounded_rectangle(box, 22, outline=RED, width=2)
            else:
                d.rounded_rectangle(box, 22, fill=HIGH)
            node_mark(d, x + 30, y + 14, state)
            for k, line in enumerate(lines):
                d.text((x + 68, y + 11 + 30 * k), line, font=node_f, fill=ON if state != "M" else VARIANT)
            if new:
                d.rounded_rectangle((x + cw - 90, y + 10, x + cw - 28, y + 40), 15, fill=ON_PRIMARY)
                d.text((x + cw - 81, y + 12), "new", font=font(20, True), fill=PRIMARY)
            y += h + 10
    d.text((70, H - 44), "Host-side review: nothing in this map has been seen on a Thor. Sources: docs/gaming-lineage/structure.md",
           font=font(22), fill=OUTLINE)
    img.save(path)


# ---- the navigation model ----------------------------------------------------------------------------------------------
def box(d, xy, title, lines, fill=CONT, title_fill=PRIMARY, outline=None, dashed=False):
    x0, y0, x1, y1 = xy
    if dashed:
        d.rounded_rectangle(xy, 36, outline=RED, width=3)
    else:
        d.rounded_rectangle(xy, 36, fill=fill, outline=outline, width=3 if outline else 0)
    d.text((x0 + 28, y0 + 22), title, font=font(32, True), fill=title_fill)
    y = y0 + 74
    for line in lines:
        for part in wrap(d, line, font(24), x1 - x0 - 56):
            d.text((x0 + 28, y), part, font=font(24), fill=ON if not dashed else VARIANT)
            y += 31
        y += 5


def key(d, x, y, name, fill=HIGHEST, ink=ON):
    f = font(22, True)
    w = max(40, text_w(d, name, f) + 26)
    d.rounded_rectangle((x, y, x + w, y + 40), 20, fill=fill)
    d.text((x + (w - text_w(d, name, f)) / 2, y + 7), name, font=f, fill=ink)
    return w


def arrow(d, a, b, label_keys, label, both=False, color=OUTLINE, side=0):
    d.line((a, b), fill=color, width=4)
    for (p, q) in ((a, b),) + (((b, a),) if both else ()):
        (x0, y0), (x1, y1) = p, q
        dx, dy = x1 - x0, y1 - y0
        n = max(1.0, (dx * dx + dy * dy) ** 0.5)
        ux, uy = dx / n, dy / n
        d.polygon([(x1, y1), (x1 - 20 * ux - 10 * uy, y1 - 20 * uy + 10 * ux), (x1 - 20 * ux + 10 * uy, y1 - 20 * uy - 10 * ux)], fill=color)
    mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    f = font(22)
    w = sum(max(40, text_w(d, k, font(22, True)) + 26) + 8 for k in label_keys) + text_w(d, label, f) + 16
    x, y = mx - w / 2, my - 20 + side
    d.rounded_rectangle((x - 10, y - 6, x + w + 4, y + 46), 24, fill=BG)
    for k in label_keys:
        x += key(d, x, y, k, fill=SECONDARY_C) + 8
    d.text((x + 4, y + 7), label, font=f, fill=VARIANT)


def draw_nav(path):
    W, H = 3000, 1900
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.text((70, 48), "HypnOS navigation model", font=font(56, True), fill=ON)
    d.text((70, 122), "The top screen is what you play. The bottom screen is what you manage. One place for each thing, B always goes back.",
           font=font(28), fill=VARIANT)
    f = font(26)
    x = 70
    for fill, outline, label in ((CONT, None, "Exists"), (None, RED, "Proposed (roadmap)")):
        if fill:
            d.rounded_rectangle((x, 180, x + 56, 212), 12, fill=HIGH)
        else:
            d.rounded_rectangle((x, 180, x + 56, 212), 12, outline=outline, width=3)
        d.text((x + 70, 178), label, font=f, fill=VARIANT)
        x += 110 + text_w(d, label, f)

    # the places
    home_top = (760, 270, 1480, 590)
    home_bot = (760, 760, 1480, 1090)
    game = (1830, 270, 2500, 590)
    menu = (1830, 760, 2400, 1160)
    settings = (2640, 760, 2940, 1160)
    details = (70, 270, 600, 590)
    hub = (70, 760, 600, 1090)
    box(d, home_top, "Home, top screen", ["Hero, Jump back in, a shelf per system, the dock.",
                                           "A plays. Up and down change shelf, L1 the first row, R1 the dock."], outline=PRIMARY)
    box(d, home_bot, "Home, bottom screen", ["Apps (search with Y, pin with X) and Running (A resume, X close).",
                                              "L1 and R1 change the tab."], outline=PRIMARY)
    box(d, game, "Game", ["On the top screen (or a TV when docked).",
                          "Every button is the game's, except Home and Thor."])
    box(d, menu, "Thor menu", ["Over the game, on the bottom screen.", "Quick, Apps, Device with L1 and R1.",
                               "Y screenshot, X X close the game.", "Rows: left and right change, A acts."])
    box(d, settings, "Android Settings", ["Everything else. Opens on the bottom (touch) screen."])
    box(d, details, "Game page", ["Y on a game: details, favourite, per-game performance and controls, the emulator to use."], dashed=True)
    box(d, hub, "HypnOS settings", ["Start on Home: library and storage, controller, display and dock, updates, help.",
                                    "One hub; each page holds what the Thor menu's Device tab does not."], dashed=True)

    arrow(d, (1120, 590), (1120, 760), ["Select"], "other screen", both=True)
    arrow(d, (1480, 380), (1830, 380), ["A"], "play, or resume")
    arrow(d, (1830, 500), (1480, 500), ["Home"], "back Home")
    arrow(d, (2115, 590), (2115, 760), ["Thor"], "open; Thor or B: close", both=True)
    arrow(d, (2400, 960), (2640, 960), [], "All settings", side=-44)
    arrow(d, (760, 430), (600, 430), ["Y"], "", color=RED)
    arrow(d, (600, 500), (760, 500), ["B"], "", color=RED)
    arrow(d, (760, 925), (600, 925), ["Start"], "", color=RED)
    arrow(d, (1830, 1040), (1480, 1040), [], "Home button on the bar", side=0)

    # the button rules
    rules = [
        ("A", "Do the focused thing. It is always named on screen (Play, Open, Select)."),
        ("B", "Back one level. In the Thor menu: back to the game. At Home's root: nothing."),
        ("X", "The focused thing's second action: close, pin. In the Thor menu: Close game, asked once."),
        ("Y", "Find or look closer: search apps, the game page (proposed). In the Thor menu: screenshot."),
        ("L1 R1", "The tabs of where you are (bottom screen, Thor menu). On the top screen: first row, dock."),
        ("L2 R2", "Proposed: a page at a time (next shelf, next group in the Device tab)."),
        ("Select", "Home only: the pad moves to the other screen."),
        ("Start", "Proposed: HypnOS settings from Home. Never used by the OS inside a game."),
        ("Home", "Home from anywhere; again: back to the game. Hold: the app before."),
        ("Thor", "The quick menu over anything; again: close it. Hold 2 s: bottom screen off or on."),
        ("Power", "Tap: sleep, and wake into the same game. Hold: the power menu."),
    ]
    y0 = 1230
    d.rounded_rectangle((70, y0, W - 70, H - 70), 40, fill=LOW)
    d.text((104, y0 + 24), "The buttons, everywhere", font=font(34, True), fill=PRIMARY)
    colw = (W - 140 - 60) // 2
    for i, (k, what) in enumerate(rules):
        cx = 104 + (i % 2) * (colw + 30)
        cy = y0 + 92 + (i // 2) * 84
        key(d, cx, cy, k, fill=SECONDARY_C)
        lines = wrap(d, what, font(24), colw - 190)
        for j, line in enumerate(lines[:2]):
            d.text((cx + 170, cy + 5 - (14 if len(lines) > 1 else 0) + 30 * j), line, font=font(24), fill=ON)
    d.text((70, H - 50), "Depth: any game is 1 press from Home, any quick setting 2 from a game (Thor, then the row), any other setting at most 3 levels down.",
           font=font(22), fill=OUTLINE)
    img.save(path)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    draw_map(os.path.join(OUT, "hypnos-structure-map.png"))
    draw_nav(os.path.join(OUT, "hypnos-structure-nav.png"))
    print(OUT)
