#!/usr/bin/env python3
"""The Thor repository's pictures (docs/thor/), drawn in the Thor OLED theme's own look from its theme file.

    tools/make-thor-readme-art.py <grabs dir> <out dir>
    tools/make-thor-readme-art.py --tokens          # print the design tokens read from the theme, as JSON

Every colour, radius and font comes from system/rootfs/usr/share/banana/themes/thor-oled.json (and the variants'
files for the themes card), so the pictures follow the theme when it changes; docs/thor/DESIGN.md lists the tokens.

<grabs dir> holds <name>-top.png (grim -o DSI-2, 1920x1080) and <name>-bot.png (grim -o DSI-1, 1240x1080) for each
name in SHOTS. Writes, into <out dir>:
  hero.webp             the README's first picture: the BananaOS chip, the title, the Thor with both screens
  social-preview.png    GitHub's social preview (1280x640)
  shot-<name>.webp      each screenshot pair in the Thor, top screen over the bottom one, at their real sizes
  card-<name>.webp      the highlight cards (a crop of a screenshot, or the themes' swatches, in a card)
  nav-<name>.webp       the pills under the hero that link to the README's sections
The output depends only on the grabs, the theme files, the fonts and Pillow's version: same inputs, same bytes."""
import json
import os
import re
import sys
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
THEMES = os.path.join(ROOT, "system", "rootfs", "usr", "share", "banana", "themes")
FONTS = {
    "pixel": os.path.join(ROOT, "ui", "assets", "rnds", "fonts", "PixelifySans-Regular.ttf"),
    "pixel-medium": os.path.join(ROOT, "ui", "assets", "rnds", "fonts", "PixelifySans-Medium.ttf"),
    "inter": os.path.join(ROOT, "ui", "assets", "banana", "fonts", "Inter-Regular.ttf"),
    "inter-medium": os.path.join(ROOT, "ui", "assets", "banana", "fonts", "Inter-Medium.ttf"),
}
SS = 4                      # supersampling of shapes' edges
BOTTOM_PX = 0.875           # one bottom-panel pixel against one top-panel pixel (dot pitch 0.0606 / 0.0692 mm)
# the yellow accent's base colour (ui/rnds/RndsUI.cpp's ACCENTS "yellow"); the theme names it Banana
BANANA = "#f0b429"

SHOTS = [  # (name, caption): the README's screenshot table, in its order
    ("home", "The DS tab: the game's box and its achievements on top, the shelf below"),
    ("gba", "Game Boy Advance: the box in 3D over the game's video"),
    ("ps1", "PlayStation, through ROCKNIX's emulators"),
    ("friends", "The Friends window (R3 or tap): Steam friends and Discord"),
    ("game-page", "A game's page (X): achievements and ROCKNIX's options for it"),
    ("achievements", "Every unlocked and locked achievement"),
    ("quick", "The quick menu (Thor button)"),
    ("settings", "Settings"),
]

# the highlight cards: (name, icon, title, text, (shot, screen, crop box in the grab's pixels) or None); screen "both":
# the two screens side by side, whole
CARDS = [
    ("box3d", "states", "Box art in 3D", "Realistic cases with printed spines, swaying slowly over the game's video.",
     ("gba", "top", (0, 190, 1920, 920))),
    ("achievements", "trophy", "RetroAchievements", "Progress and badges while you browse, every achievement a tap away.",
     ("home", "top", (790, 700, 1790, 1080))),
    ("tabs", "home", "Made for two screens", "System tabs and the game shelf below, the game itself on top.",
     ("home", "both", None)),
    ("quick", "sliders", "Thor button quick menu", "Both screens' brightness, volume, fan, Wi-Fi and Power off, in a game too.",
     ("quick", "bot", (0, 302, 1240, 773))),
    ("settings", "chip", "Settings for ROCKNIX", "Emulators, sleep, battery, USB mode and hotkeys on ROCKNIX's own keys.",
     ("settings", "bot", (0, 0, 1240, 471))),
    ("friends", "user", "Friends on the top screen", "Steam friends online and what they play; Discord opens as an app.",
     ("friends", "top", (290, 90, 1630, 600))),
    ("ds", "play", "Nintendo DS your way", "BananaDS or DraStic for the whole tab or one game, set on its page.",
     ("game-page", "bot", (0, 128, 1240, 599))),
    ("themes", "palette", "Four OLED themes", "True black, so the pixels around each card stay off.", None),
]

NAV = [  # (name, icon, label): the pills under the hero, each a link to a section of the README
    ("highlights", "list", "Highlights"), ("screenshots", "camera", "Screenshots"), ("install", "load", "Install"),
    ("what-works", "check", "What works"), ("faq", "info", "FAQ"), ("credits", "text", "Credits"),
]


# ---------------------------------------------------------------------------------------------------------------------
# the theme's tokens

def jsonc(path):
    """A theme file: JSON with // comments (outside strings) and trailing commas."""
    src = open(path, encoding="utf-8").read()
    out, i, n, s = [], 0, len(src), False
    while i < n:
        c = src[i]
        if s:
            out.append(c)
            if c == "\\":
                out.append(src[i + 1])
                i += 1
            elif c == '"':
                s = False
        elif c == '"':
            s = True
            out.append(c)
        elif src.startswith("//", i):
            while i < n and src[i] != "\n":
                i += 1
            continue
        else:
            out.append(c)
        i += 1
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", "".join(out)))


def rgba(h):
    h = h.lstrip("#")
    if len(h) == 6:
        h += "ff"
    return tuple(int(h[k:k + 2], 16) for k in (0, 2, 4, 6))


def hexc(c):
    return "#" + "".join(f"{v:02x}" for v in c[:3]) + ("" if c[3] == 255 else f"{c[3]:02x}")


def mix(a, b, t):
    return tuple(round(a[k] + (b[k] - a[k]) * t) for k in range(4))


def evaluate(expr, env):
    """The few expressions the theme's colour vars use: '#hex', 'accent', a var's name, mix(a, b, t)."""
    e = expr.strip()
    if e.startswith("="):
        e = e[1:].strip()
    if e.startswith("'") or e.startswith('"'):
        e = e[1:-1]
    if e.startswith("#"):
        return rgba(e)
    m = re.fullmatch(r"mix\((.*)\)", e)
    if m:
        depth, parts, cur = 0, [], ""
        for ch in m.group(1):
            if ch == "," and depth == 0:
                parts.append(cur)
                cur = ""
                continue
            depth += ch == "("
            depth -= ch == ")"
            cur += ch
        parts.append(cur)
        return mix(evaluate(parts[0], env), evaluate(parts[1], env), float(parts[2]))
    if e in env:
        return env[e]
    raise ValueError(f"can't work out {expr!r}")


def theme_tokens(name):
    """A Thor theme's design tokens: its vars (an 'extends' theme's first), its accent, the plate's colours."""
    t = jsonc(os.path.join(THEMES, name + ".json"))
    base = theme_tokens(t["extends"]) if "extends" in t else None
    raw = dict(base["raw"]) if base else {}
    raw.update(t.get("vars", {}))
    colors = dict(base["colors"]) if base else {}
    colors.update(t.get("colors", {}))
    own = t.get("accents", {}).get("own")
    accent = rgba(own["color"]) if own else rgba(BANANA)
    ink_on = rgba(own["ink"]) if own else rgba(t.get("accents", {}).get("yellow", {}).get("ink") or base["accentInk"])
    env = {"accent": accent, "accent.ink": ink_on}
    tok = {}
    for k, v in raw.items():
        if isinstance(v, str) and (v.startswith("#") or v.startswith("=mix") or v in ("=accent", "=accent.ink")):
            try:
                tok[k] = evaluate(v, dict(env, **tok))
            except ValueError:
                pass
        elif isinstance(v, (int, float)):
            tok[k] = v
    return {"name": t.get("name", name), "raw": raw, "colors": colors, "accent": accent, "accentInk": hexc(ink_on),
            "tok": tok}


class T:
    """Thor OLED's tokens, by the names the README's pictures use (docs/thor/DESIGN.md)."""

    def __init__(self):
        th = theme_tokens("thor-oled")
        k, c = th["tok"], {n: rgba(v) for n, v in th["colors"].items() if isinstance(v, str) and v.startswith("#")}
        self.theme = th
        self.black = c["screenBg"]
        self.ink, self.ink2, self.muted = k["ink"], k["ink2"], k["muted"]
        self.raised, self.raised2, self.hair, self.hair2 = k["raised"], k["raised2"], k["hair"], k["hair2"]
        self.mat = (k["matLit"], k["mat0"], k["mat1"], k["mat2"])
        self.cardLit = k["cardLit"]
        self.accent, self.aInk = th["accent"], k["aInk"]
        self.plate = (k["pLit"], k["pTop"], k["pMid"], k["pBot"], k["pLow"])
        self.pAt, self.pLitPx, self.pLowPx = k["pAt"], k["pLitPx"], k["pLowPx"]
        self.key = (k["kTop"], k["kMid"], k["kBot"], k["kInk"])
        self.fav, self.ok = k["fav"], k["ok"]
        self.chipBg, self.chipBanana, self.chipOs = rgba("#262219"), rgba("#f0b429"), rgba("#f4f1e8")
        self.dots = c["dots"]
        self.r = {"card": 32, "plate": 48, "window": 16, "cover": 24, "pill": 36, "key": 24, "chip": 13, "track": 4}

    def as_dict(self):
        out = {}
        for n in ("black", "ink", "ink2", "muted", "raised", "raised2", "hair", "hair2", "cardLit", "accent", "aInk",
                  "fav", "ok", "chipBg", "chipBanana", "chipOs", "dots"):
            out[n] = hexc(getattr(self, n))
        out["material"] = dict(zip(("lit", "top", "mid", "low"), map(hexc, self.mat)))
        out["plate"] = dict(zip(("lit", "top", "mid", "bottom", "low"), map(hexc, self.plate)))
        out["key"] = dict(zip(("top", "mid", "bottom", "glyph"), map(hexc, self.key)))
        out["radius"] = self.r
        out["fonts"] = {k: os.path.relpath(v, ROOT) for k, v in FONTS.items()}
        return out


# ---------------------------------------------------------------------------------------------------------------------
# drawing: shapes are drawn SS times larger and scaled down, so their edges are smooth

_fonts = {}


def font(name, size):
    key = (name, round(size))
    if key not in _fonts:
        _fonts[key] = ImageFont.truetype(FONTS[name], round(size))
    return _fonts[key]


def rmask(w, h, r):
    """An anti-aliased rounded rectangle's alpha, w x h, corner radius r."""
    m = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], round(r * SS), fill=255)
    return m.resize((w, h), Image.LANCZOS)


def vgrad(w, h, stops):
    """A top-to-bottom gradient: stops = [(colour, 0..1), ...]."""
    col = Image.new("RGBA", (1, h))
    px = col.load()
    for y in range(h):
        p = (y + 0.5) / h
        for (c0, a), (c1, b) in zip(stops, stops[1:]):
            if a <= p <= b:
                px[0, y] = mix(c0, c1, 0 if b == a else (p - a) / (b - a))
                break
        else:
            px[0, y] = stops[0][0] if p < stops[0][1] else stops[-1][0]
    return col.resize((w, h), Image.NEAREST)


def shape(w, h, r, fill, border=None, bw=0):
    """A rounded rectangle: fill a colour or a w x h image; border (it may be translucent) bw px wide inside its edge,
    laid over the fill as the theme's hairlines are."""
    body = fill if isinstance(fill, Image.Image) else Image.new("RGBA", (w, h), fill)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = rmask(w, h, r)
    out.paste(body, (0, 0), m)
    if border and bw:
        inner = Image.new("L", (w, h), 0)
        inner.paste(rmask(w - 2 * bw, h - 2 * bw, max(0, r - bw)), (bw, bw))
        ring = ImageChops.subtract(m, inner).point(lambda v: v * border[3] // 255)
        line = Image.new("RGBA", (w, h), border[:3] + (255,))
        line.putalpha(ring)
        out.alpha_composite(line)
    return out


def material(t, w, h, r, lit=None, litpx=2, dots=True, scale=1.0):
    """The theme's material: matLit for litpx at the top, mat0 -> mat1 (70 %) -> mat2, a 2 px hairline round it, and
    (a card) the LCD's dots, one every 8 px."""
    L, top, mid, low = t.mat
    L = lit or L
    lp = litpx * scale / h
    g = vgrad(w, h, [(L, 0), (L, lp), (top, lp), (mid, 0.7), (low, 1)])
    if dots:
        tile = Image.open(os.path.join(THEMES, "thor-oled", "dots.png")).convert("RGBA")
        k = max(1, round(scale))
        tile = tile.resize((tile.width * k, tile.height * k), Image.NEAREST)
        over = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        for y in range(0, h, tile.height):
            for x in range(0, w, tile.width):
                over.alpha_composite(tile, (x, y))
        g.alpha_composite(over)
    return shape(w, h, r, g, t.hair, max(1, round(2 * scale)))


def plate(t, w, h, r, scale=1.0):
    """The accent's plate: its lit lip at the top, lighter -> the accent pAt % down -> darker, a low lip at the foot."""
    lit, top, mid, bot, low = t.plate
    a, b = t.pLitPx * scale / h, 1 - t.pLowPx * scale / h
    return shape(w, h, r, vgrad(w, h, [(lit, 0), (lit, a), (top, a), (mid, t.pAt / 100), (bot, b), (low, b), (low, 1)]))


def glyph(name, size, colour):
    """One of the theme's line icons (thor-oled/ui/<name>-88.png) tinted, size px square."""
    im = Image.open(os.path.join(THEMES, "thor-oled", "ui", f"{name}-88.png")).convert("RGBA")
    im = im.resize((size, size), Image.LANCZOS)
    out = Image.new("RGBA", im.size, colour)
    out.putalpha(im.getchannel("A"))
    return out


def keycap(t, letter, d):
    """A round A/B/X/Y key as the theme draws it: the cream cap, its lower lip, the pixel glyph."""
    top, midc, bot, ink = t.key
    cap = shape(d, d, d / 2, vgrad(d, d, [(top, 0), (midc, 0.38), (bot, 0.938), (mix(bot, (0, 0, 0, 255), 0.22), 0.939),
                                          (mix(bot, (0, 0, 0, 255), 0.22), 1)]))
    g = Image.open(os.path.join(THEMES, "thor-oled", f"key-{letter}.png")).convert("RGBA")
    k = d * 21 / 48 / g.height
    g = g.resize((max(1, round(g.width * k)), max(1, round(g.height * k))), Image.NEAREST)
    gi = Image.new("RGBA", g.size, ink)
    gi.putalpha(g.getchannel("A"))
    cap.alpha_composite(gi, ((d - g.width) // 2, (d - g.height) // 2))
    return cap


def text(im, xy, s, fname, size, colour, anchor="la"):
    ImageDraw.Draw(im).text(xy, s, font=font(fname, size), fill=colour, anchor=anchor)


def text_w(s, fname, size):
    return font(fname, size).getlength(s)


def wrap(s, fname, size, width):
    words, lines, cur = s.split(), [], ""
    for w in words:
        nxt = (cur + " " + w).strip()
        if text_w(nxt, fname, size) <= width or not cur:
            cur = nxt
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def logo_chip(t, h):
    """The status bar's logo chip (bananaos-cfw.dev's .logo-chip): the site's banana, BANANA in yellow, OS in cream,
    Pixelify Sans, on a #262219 box with rounded corners. h: its height."""
    v = h / 58                                   # the status bar's chip is 58 px high on the top screen (42 + 2 x 8)
    size = 34 * v
    bw = text_w("BANANA", "pixel", size)
    ow = text_w("OS", "pixel", size)
    w = round(8 * v + 42 * v + 11 * v + bw + ow + 4 * v + 8 * v + 11 * v)
    out = shape(w, h, 13 * v, t.chipBg)
    b = Image.open(os.path.join(THEMES, "thor-oled", "banana-site-32.png")).convert("RGBA")
    b = b.resize((round(42 * v), round(42 * v)), Image.NEAREST)
    out.alpha_composite(b, (round(8 * v), (h - b.height) // 2))
    x = 8 * v + 42 * v + 11 * v
    text(out, (x, h / 2), "BANANA", "pixel", size, t.chipBanana, "lm")
    text(out, (x + bw, h / 2), "OS", "pixel", size, t.chipOs, "lm")
    return out


def round_corners(im, r):
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.paste(im.convert("RGBA"), (0, 0), rmask(im.width, im.height, r))
    return out


def shadow(im, blur, alpha=150, dy=0):
    """im over a soft black shadow of itself (the theme's cover shadow), on a canvas grown to hold it."""
    pad = blur * 2
    out = Image.new("RGBA", (im.width + 2 * pad, im.height + 2 * pad + dy), (0, 0, 0, 0))
    a = im.getchannel("A").point(lambda v: v * alpha // 255)
    sh = Image.new("RGBA", im.size, (0, 0, 0, 255))
    sh.putalpha(a)
    out.alpha_composite(sh, (pad, pad + dy))
    out = out.filter(ImageFilter.GaussianBlur(blur))
    out.alpha_composite(im, (pad, pad))
    return out


# ---------------------------------------------------------------------------------------------------------------------
# the Thor

def load_pair(grabs, name):
    top = Image.open(os.path.join(grabs, f"{name}-top.png")).convert("RGB")
    bot = Image.open(os.path.join(grabs, f"{name}-bot.png")).convert("RGB")
    if bot.height > bot.width:     # a grab of the bottom panel in its native portrait scan-out
        bot = bot.transpose(Image.ROTATE_90)
    return top, bot


def thor(t, top, bot, tw):
    """The AYN Thor open, drawn in the theme's material: the top screen tw px wide in its lid, the bottom one at the
    same dot scale in the base, the sticks, d-pad and face buttons beside it."""
    s = tw / top.width
    th = round(top.height * s)
    bw, bh = round(bot.width * s * BOTTOM_PX), round(bot.height * s * BOTTOM_PX)
    k = tw / 880                                  # the frame's measures are for an 880 px top screen
    m = round(30 * k)
    W = tw + 2 * m
    lid_h, base_h, hinge = th + 2 * m, bh + round(2.2 * m), round(22 * k)
    out = Image.new("RGBA", (W, lid_h + hinge + base_h), (0, 0, 0, 0))
    r = round(40 * k)
    # the hinge: a dark barrel between the halves
    barrel = shape(W - 2 * r, hinge + 2 * r, round(10 * k), vgrad(W - 2 * r, hinge + 2 * r,
                   [(t.mat[3], 0), (t.raised, 0.5), (t.mat[3], 1)]))
    out.alpha_composite(barrel, (r, lid_h - r))
    out.alpha_composite(material(t, W, lid_h, r, litpx=3, dots=False, scale=k * 1.4), (0, 0))
    out.alpha_composite(material(t, W, base_h, r, litpx=3, dots=False, scale=k * 1.4), (0, lid_h + hinge))
    # the screens: black glass, a hairline round it
    for img, x, y, w, h in ((top, m, m, tw, th), (bot, (W - bw) // 2, lid_h + hinge + round(1.1 * m), bw, bh)):
        g = round(6 * k)
        out.alpha_composite(shape(w + 2 * g, h + 2 * g, round(12 * k), t.black, t.hair2, max(1, round(1.5 * k))), (x - g, y - g))
        out.alpha_composite(round_corners(img.resize((w, h), Image.LANCZOS), round(6 * k)), (x, y))
    by = lid_h + hinge + round(1.1 * m)
    bx = (W - bw) // 2
    side = bx
    # the sticks: a ring of the material, the cap darker in it
    cy = by + round(bh * 0.27)
    st = round(min(side * 0.27, 56 * k))
    for cx in (side // 2, W - side // 2):
        out.alpha_composite(shape(2 * st, 2 * st, st, vgrad(2 * st, 2 * st, [(t.raised2, 0), (t.mat[3], 1)]), t.hair2,
                                  max(1, round(2 * k))), (cx - st, cy - st))
        ci = round(st * 0.62)
        out.alpha_composite(shape(2 * ci, 2 * ci, ci, vgrad(2 * ci, 2 * ci, [(t.mat[0], 0), (t.mat[2], 1)]), t.hair,
                                  max(1, round(1.5 * k))), (cx - ci, cy - ci))
    # the d-pad
    py = by + round(bh * 0.7)
    a = round(min(side * 0.1, 20 * k))
    cx = side // 2
    arm = vgrad(2 * a, 6 * a, [(t.raised2, 0), (t.mat[2], 1)])
    out.alpha_composite(shape(2 * a, 6 * a, round(a * 0.4), arm, t.hair2, max(1, round(1.5 * k))), (cx - a, py - 3 * a))
    out.alpha_composite(shape(6 * a, 2 * a, round(a * 0.4), vgrad(6 * a, 2 * a, [(t.raised2, 0), (t.mat[2], 1)]), t.hair2,
                              max(1, round(1.5 * k))), (cx - 3 * a, py - a))
    out.alpha_composite(shape(2 * a - 2, 2 * a - 2, 2, vgrad(2 * a - 2, 2 * a - 2, [(t.raised2, 0), (t.mat[2], 1)])), (cx - a + 1, py - a + 1))
    # the face buttons: dark caps, their letters in the theme's key glyphs
    cx, b = W - side // 2, round(min(side * 0.085, 17 * k))
    for letter, dx, dy in (("X", 0, -2.4), ("B", 0, 2.4), ("Y", -2.4, 0), ("A", 2.4, 0)):
        x, y = round(cx + dx * b), round(py + dy * b)
        cap = shape(2 * b, 2 * b, b, vgrad(2 * b, 2 * b, [(t.raised2, 0), (t.mat[2], 1)]), t.hair2, max(1, round(1.5 * k)))
        gl = Image.open(os.path.join(THEMES, "thor-oled", f"key-{letter}.png")).convert("RGBA")
        q = max(1, round(b * 0.9 / gl.height))
        gl = gl.resize((gl.width * q, gl.height * q), Image.NEAREST)
        gi = Image.new("RGBA", gl.size, t.ink2)
        gi.putalpha(gl.getchannel("A"))
        cap.alpha_composite(gi, ((cap.width - gl.width) // 2, (cap.height - gl.height) // 2))
        out.alpha_composite(cap, (x - b, y - b))
    return out


def glow(top, w, h, strength=0.34):
    """The theme's light behind a cover: the picture's own colours, blurred, saturated, faded out round the edge."""
    g = top.convert("RGB").resize((max(1, w // 8), max(1, h // 8)), Image.BILINEAR)
    g = ImageEnhance.Color(g).enhance(1.25).filter(ImageFilter.GaussianBlur(max(2, w // 80)))
    g = g.resize((w, h), Image.BILINEAR).convert("RGBA")
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).ellipse([w * 0.25, h * 0.25, w * 0.75, h * 0.75], fill=255)
    m = m.filter(ImageFilter.GaussianBlur(min(w, h) // 9)).point(lambda v: round(v * strength))
    g.putalpha(m)
    return g


# ---------------------------------------------------------------------------------------------------------------------
# the pictures

def stat(im, x, y, n, label, t, k):
    text(im, (x, y), n, "pixel", 64 * k, t.ink)
    text(im, (x, y + 76 * k), label, "inter", 30 * k, t.ink2)
    return max(text_w(n, "pixel", 64 * k), text_w(label, "inter", 30 * k))


def tag(t, s, k, on=False):
    """A tag: on the accent's plate (on) or in a pill of the material; Pixelify on the plate, Inter in the pill."""
    h = round(64 * k)
    if on:
        w = round(text_w(s, "pixel", 34 * k) + 56 * k)
        im = plate(t, w, h, h // 2, scale=k)
        text(im, (w / 2, h / 2 - 1 * k), s, "pixel", 34 * k, t.aInk, "mm")
    else:
        w = round(text_w(s, "inter-medium", 28 * k) + 56 * k)
        im = material(t, w, h, h // 2, dots=False, scale=k)
        text(im, (w / 2, h / 2), s, "inter-medium", 28 * k, t.ink, "mm")
    return im


def hero(t, grabs, W=1600, H=900, k=1.0, social=False):
    """The README's first picture (and, social, GitHub's preview): the top screen's layout as the theme lays out a
    system on it (the chip, a caption, the title, three stats) with the Thor on the right."""
    top, bot = load_pair(grabs, "home")
    out = Image.new("RGBA", (W, H), t.black)
    tw = round((H - 2 * 40 * k) / (1080 / 1920 + 1080 / 1920 * BOTTOM_PX + 0.13) * 0.98)
    dev = thor(t, top, bot, tw)
    dx, dy = W - dev.width - round(72 * k), (H - dev.height) // 2
    out.alpha_composite(glow(top, dev.width + round(500 * k), dev.height + round(240 * k), 0.4),
                        (dx - round(250 * k), dy - round(120 * k)))
    out.alpha_composite(shadow(dev, round(28 * k), 200, round(20 * k)), (dx - round(56 * k), dy - round(56 * k)))
    x = round(96 * k)
    out.alpha_composite(logo_chip(t, round(64 * k)), (x, round(80 * k)))
    y = round(232 * k)
    text(out, (x, y), "AYN Thor · on ROCKNIX", "inter", 34 * k, t.ink2)
    y += round(56 * k)
    for line in ("BananaOS for", "the AYN Thor"):
        text(out, (x - 4 * k, y), line, "pixel", 92 * k, t.ink)
        y += round(104 * k)
    y += round(40 * k)
    sx = x
    for n, label in (("2", "Screens"), ("4", "OLED themes"), ("6", "Languages")):
        sx += stat(out, sx, y, n, label, t, k) + round(64 * k)
    y += round(160 * k)
    cx = x
    for s, on in (("Alpha", True), ("Sideloaded on ROCKNIX", False)):
        tg = tag(t, s, k, on)
        out.alpha_composite(tg, (cx, y))
        cx += tg.width + round(16 * k)
    return out if social else round_corners(out, round(32 * k))


def shot(t, grabs, name, tw=900):
    top, bot = load_pair(grabs, name)
    dev = thor(t, top, bot, tw)
    pad = 36
    out = Image.new("RGBA", (dev.width + 2 * pad, dev.height + 2 * pad), (0, 0, 0, 0))
    out.alpha_composite(shadow(dev, 18, 170, 8), (pad - 36, pad - 36))
    return out


def themes_swatches(t, w, h):
    """The four Thor themes side by side: each one's material, a tile on its plate, its name, from their own files."""
    out = Image.new("RGBA", (w, h), t.black)
    names = ["thor-oled", "thor-purple", "thor-rainbow", "thor-white"]
    gap = 20
    cw = (w - gap * (len(names) - 1)) // len(names)
    for i, n in enumerate(names):
        th = theme_tokens(n)
        k = th["tok"]
        x = i * (cw + gap)
        L, a, b, c = k["matLit"], k["mat0"], k["mat1"], k["mat2"]
        g = vgrad(cw, h, [(L, 0), (L, 2 / h), (a, 2 / h), (b, 0.7), (c, 1)])
        card = shape(cw, h, 24, g, k.get("hair", t.hair), 2)
        pw, ph = round(cw * 0.56), round(cw * 0.7)
        pl = vgrad(pw, ph, [(k["pLit"], 0), (k["pLit"], 3 / ph), (k["pTop"], 3 / ph), (k["pMid"], k["pAt"] / 100),
                            (k["pBot"], 1 - 6 / ph), (k["pLow"], 1 - 6 / ph), (k["pLow"], 1)])
        pl = shape(pw, ph, 28, pl)
        win = shape(pw - 32, pw - 32, 12, t.black)
        pl.alpha_composite(win, (16, 14))
        bn = Image.open(os.path.join(THEMES, "thor-oled", "banana-site-32.png")).convert("RGBA")
        q = (pw - 32) // 32 // 2 * 1 or 1
        bn = bn.resize((32 * q, 32 * q), Image.NEAREST)
        pl.alpha_composite(bn, (16 + (pw - 32 - bn.width) // 2, 14 + (pw - 32 - bn.height) // 2))
        text(pl, (pw / 2, ph - 26), "Start", "pixel", 22, k["pInk"], "mm")
        card.alpha_composite(pl, ((cw - pw) // 2, round(h * 0.12)))
        text(card, (cw / 2, h - 36), th["name"].replace("Thor ", ""), "inter-medium", 24, k["ink"], "mm")
        out.alpha_composite(card, (x, 0))
    return out


def card(t, grabs, name, icon, title, body, src, W=960, H=640):
    """A highlight card: the material with the LCD's dots, a black window with a piece of a screenshot (or the themes'
    swatches) in it, the icon on the accent's plate, the title in Pixelify Sans, two lines in Inter."""
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    out.alpha_composite(material(t, W, H, t.r["card"], lit=t.cardLit), (0, 0))
    ww, wh = W - 64, round((W - 64) / 2.63)
    if src:
        sname, screen, box = src
        top, bot = load_pair(grabs, sname)
        if screen == "both":
            g = 48
            bw = round(bot.width * top.height / bot.height)
            img = Image.new("RGB", (top.width + g + bw, top.height), t.black[:3])
            img.paste(top, (0, 0))
            img.paste(bot.resize((bw, top.height), Image.LANCZOS), (top.width + g, 0))
        else:
            img = (top if screen == "top" else bot).crop(box)
        img = img.resize((ww, round(ww * img.height / img.width)), Image.LANCZOS)
        if img.height != wh:
            y0 = max(0, (img.height - wh) // 2)
            img = img.crop((0, y0, ww, y0 + wh)) if img.height > wh else img
        win = Image.new("RGBA", (ww, wh), t.black)
        win.alpha_composite(img.convert("RGBA"), (0, (wh - img.height) // 2))
    else:
        win = themes_swatches(t, ww - 48, wh - 48)
        frame = Image.new("RGBA", (ww, wh), t.black)
        frame.alpha_composite(win, (24, 24))
        win = frame
    out.alpha_composite(shape(ww + 4, wh + 4, t.r["window"] + 2, t.hair2), (30, 30))
    out.alpha_composite(round_corners(win, t.r["window"]), (32, 32))
    iy = 32 + wh + 36
    ic = 72
    pl = plate(t, ic, ic, 20)
    pl.alpha_composite(glyph(icon, 44, t.aInk), (14, 14))
    out.alpha_composite(pl, (32, iy))
    text(out, (32 + ic + 24, iy + ic / 2), title, "pixel", 46, t.ink, "lm")
    y = iy + ic + 24
    for line in wrap(body, "inter", 30, W - 64)[:2]:
        text(out, (32, y), line, "inter", 30, t.ink2)
        y += 42
    return out


def nav(t, icon, label, k=2.0):
    """A pill under the hero: the theme's bottom-screen hint pill (the material, 72 px, round ends) with a line icon
    where the key would be."""
    h = round(36 * k)
    w = round(h + text_w(label, "inter-medium", 15 * k) + 26 * k)
    out = material(t, w, h, h / 2, dots=False, scale=k / 2)
    out.alpha_composite(glyph(icon, round(18 * k), t.accent), (round(12 * k), round(9 * k)))
    text(out, (round(38 * k), h / 2), label, "inter-medium", 15 * k, t.ink, "lm")
    return out


def save_webp(im, path, q=84):
    im.save(path, "WEBP", quality=q, method=6, exact=False)


def main(argv):
    if argv[1:] == ["--tokens"]:
        print(json.dumps(T().as_dict(), indent=2))
        return 0
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    grabs, out = argv[1], argv[2]
    os.makedirs(out, exist_ok=True)
    t = T()
    save_webp(hero(t, grabs), os.path.join(out, "hero.webp"), 86)
    sp = hero(t, grabs, 1280, 640, 0.74, social=True).convert("RGB")
    sp.save(os.path.join(out, "social-preview.png"), "PNG", optimize=True)
    for name, _ in SHOTS:
        if os.path.exists(os.path.join(grabs, f"{name}-top.png")):
            save_webp(shot(t, grabs, name), os.path.join(out, f"shot-{name}.webp"))
        else:
            print(f"no {name}-top.png in {grabs}: shot-{name}.webp left out", file=sys.stderr)
    for name, icon, title, body, src in CARDS:
        if src and not os.path.exists(os.path.join(grabs, f"{src[0]}-top.png")):
            print(f"no {src[0]}-top.png in {grabs}: card-{name}.webp left out", file=sys.stderr)
            continue
        save_webp(card(t, grabs, name, icon, title, body, src), os.path.join(out, f"card-{name}.webp"))
    for name, icon, label in NAV:
        save_webp(nav(t, icon, label), os.path.join(out, f"nav-{name}.webp"), 90)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
