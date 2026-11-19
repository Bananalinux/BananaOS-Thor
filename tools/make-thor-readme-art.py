#!/usr/bin/env python3
"""The Thor README's pictures (docs/thor/): each screenshot pair drawn on an AYN Thor, open, the top screen above the
bottom one, at the panels' real sizes against each other (top 6" 1920x1080, bottom 3.92" 1240x1080: a bottom pixel is
0.875 of a top one), in the look of tools/make-readme-art.py (whose helpers it uses), and a banner.

    tools/make-thor-readme-art.py <grabs dir> <out dir>

<grabs dir> holds <name>-top.png (grim -o DSI-2, 1920x1080) and <name>-bot.png (grim -o DSI-1, 1240x1080) for each
name in SHOTS. Writes <out dir>/banner.webp (from the ds pair) and <out dir>/<name>.webp."""
import importlib.util
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("art", os.path.join(HERE, "make-readme-art.py"))
art = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(art)

SHOTS = ["ds", "gba", "ps1", "game-page", "achievements", "quick", "settings"]
BOTTOM_PX = 0.875           # one bottom-panel pixel against one top-panel pixel (dot pitch 0.0606 / 0.0692 mm)
BODY, RIM, KEY = (26, 25, 30, 255), (62, 59, 68, 255), (44, 42, 50, 255)


def thor(top, bot, tw):
    """The Thor open: the top screen `tw` pixels wide in its lid, the bottom one at the same dot scale in the base,
    with the sticks, the d-pad and the face buttons beside it."""
    s = tw / top.width
    th = round(top.height * s)
    bw, bh = round(bot.width * s * BOTTOM_PX), round(bot.height * s * BOTTOM_PX)
    m = round(tw * 0.035)                      # the bezel around the top screen
    W = tw + 2 * m
    lid_h, base_h, hinge = th + 2 * m, bh + 2 * m, round(tw * 0.03)
    out = Image.new("RGBA", (W, lid_h + hinge + base_h), (0, 0, 0, 0))
    d = ImageDraw.Draw(out)
    r = round(tw * 0.04)
    d.rounded_rectangle([0, 0, W - 1, lid_h - 1], r, fill=BODY, outline=RIM, width=3)
    d.rounded_rectangle([0, lid_h + hinge, W - 1, lid_h + hinge + base_h - 1], r, fill=BODY, outline=RIM, width=3)
    d.rectangle([r, lid_h - 2, W - r, lid_h + hinge + 2], fill=(16, 15, 19, 255))           # the hinge
    d.rectangle([m - 4, m - 4, m + tw + 3, m + th + 3], fill=(0, 0, 0, 255))
    out.alpha_composite(top.convert("RGBA").resize((tw, th), Image.LANCZOS), (m, m))
    bx, by = (W - bw) // 2, lid_h + hinge + m
    d.rectangle([bx - 4, by - 4, bx + bw + 3, by + bh + 3], fill=(0, 0, 0, 255))
    out.alpha_composite(bot.convert("RGBA").resize((bw, bh), Image.LANCZOS), (bx, by))
    # the controls on each side of the bottom screen
    side = bx                                   # the room left and right of it
    cy = by + bh // 4
    st = round(side * 0.22)                     # a stick's radius
    for cx in (side // 2, W - side // 2):
        d.ellipse([cx - st, cy - st, cx + st, cy + st], fill=KEY, outline=RIM, width=3)
        d.ellipse([cx - st // 2, cy - st // 2, cx + st // 2, cy + st // 2], fill=(34, 33, 40, 255))
    py = by + bh * 2 // 3
    a = round(side * 0.09)                      # the d-pad's arm
    cx = side // 2
    d.rectangle([cx - a, py - 3 * a, cx + a, py + 3 * a], fill=KEY)
    d.rectangle([cx - 3 * a, py - a, cx + 3 * a, py + a], fill=KEY)
    cx, b = W - side // 2, round(side * 0.08)
    for dx, dy in ((0, -2.3), (0, 2.3), (-2.3, 0), (2.3, 0)):
        x, y = cx + dx * b, py + dy * b
        d.ellipse([x - b, y - b, x + b, y + b], fill=KEY, outline=RIM, width=2)
    return out


def shot(grabs, name, tw=880):
    return art.drop(thor(Image.open(f"{grabs}/{name}-top.png"), Image.open(f"{grabs}/{name}-bot.png"), tw), 10)


def banner(grabs):
    k = 4
    W, H = 1280, 760
    out = art.up(art.dot_grid(W // k, H // k, 3, art.BG, (25, 24, 31, 255)), k)
    hs = shot(grabs, "ds", 540)
    hx, hy = W - hs.width - 60, (H - hs.height) // 2
    out.alpha_composite(hs, (hx, hy))
    x = 64
    out.alpha_composite(art.up(art.banana(32), 4), (x, 96))
    wm = art.up(art.word([("BANANA", art.BANANA_LIGHT, art.BANANA_DARK), ("OS", art.WHITE, art.CREAM_DARK)]), 7)
    out.alpha_composite(wm, (x, 248))
    y = 344
    for line in ("BananaOS's menu", "for the AYN Thor"):
        out.alpha_composite(art.text(line, art.CREAM, 5), (x + 2, y))
        y += 58
    d = ImageDraw.Draw(out)
    d.rectangle([x + 2, y + 6, x + 420, y + 13], fill=art.LINE)
    d.rectangle([x + 2, y + 6, x + 130, y + 13], fill=art.YELLOW)
    y += 40
    cx = x + 2
    for t, fg, bg, br in (("ALPHA", art.BLACK, art.YELLOW, art.YELLOW_DARK), ("AYN THOR", art.CREAM, art.CARD, art.LINE),
                          ("ON ROCKNIX", art.CREAM, art.CARD, art.LINE)):
        c = art.chip(t, fg, bg, br, 4, 3)
        out.alpha_composite(c, (cx, y))
        cx += c.width + 14
    y += 92
    for line in ("Two screens, one menu.", "ROCKNIX's emulators underneath."):
        out.alpha_composite(art.text(line, art.GREY, 3), (x + 2, y))
        y += 36
    return out


def save(im, path):
    im.save(path, "WEBP", quality=82, method=6)


if __name__ == "__main__":
    grabs, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    save(banner(grabs), f"{out}/banner.webp")
    for n in SHOTS:
        if os.path.exists(f"{grabs}/{n}-top.png"):
            save(shot(grabs, n), f"{out}/{n}.webp")
        else:
            print(f"no {n}-top.png in {grabs}: {n}.webp left out", file=sys.stderr)
