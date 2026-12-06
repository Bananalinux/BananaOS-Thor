#!/usr/bin/env python3
"""The HypnOS logo, generated: the mark (a bold spiral in a scalloped Material 3 "cookie"), the horizontal lockup
(mark + "HypnOS" wordmark), as SVG and PNG. Everything in this directory except README.md is this script's output;
change the look here and run it again, never edit the outputs by hand.

    branding/hypnos/make-logo.py                  # rewrite the assets beside this script
    branding/hypnos/make-logo.py --previews DIR   # also render the presentation sheets (hypnos-logo.png, ...) to DIR

Needs Python 3 with Pillow. The wordmark is set in Inter SemiBold (SIL Open Font License; INTER below is where Debian's
fonts-inter puts it): Pillow rasterises it for the PNGs, and fontTools, if installed, converts it to outlines for
the lockup SVGs, so that those need no font where they are shown. Without fontTools the lockup SVGs are left as they
are. The output is deterministic for a given Pillow and font version.

The geometry lives in a unit square: the mark's centre is (0, 0) and the cookie's outermost radius is 1.
android/homeboot/bootanimation/make-bootanimation.py imports this file for its --hypnos mode (render_mark with rot).
"""
import glob
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
INTER = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"

# ---- colour ---------------------------------------------------------------------------------------------------------
# One seed, "trance violet": hue 295 degrees in OKLCH. TONES are its tonal palette, Material-style: the same hue at
# CIE L* 10..98, each at the highest chroma (up to CHROMA) that sRGB can show. tone() derived them; they are written
# out so that the hex values in README.md are the source of truth and do not move with floating point.
HUE, CHROMA = 295, 0.21
TONES = {
    10: "#280058", 20: "#430088", 30: "#5C1BB1", 40: "#733CCD", 50: "#8A58EA", 60: "#A177FF",
    70: "#B69BFF", 80: "#CDBDFF", 90: "#E5DEFF", 95: "#F2EFFF", 98: "#FAF9FF",
}
SEED = TONES[50]
# variant: (cookie, spiral, wordmark "Hypn", wordmark "OS"); spiral None = knocked out (transparent)
VARIANTS = {
    "dark": (TONES[80], TONES[20], "#E7E0EC", TONES[80]),    # for dark backgrounds: primary / on-primary, dark theme
    "light": (TONES[40], TONES[98], "#1D1B20", TONES[40]),   # for light backgrounds: primary / on-primary, light theme
    "white": ("#FFFFFF", None, "#FFFFFF", "#FFFFFF"),
    "black": ("#000000", None, "#000000", "#000000"),
}
SIZES = (48, 96, 192, 512, 1024)


def _oklch_to_linear(L, C, h):
    a, b = C * math.cos(math.radians(h)), C * math.sin(math.radians(h))
    l = (L + 0.3963377774 * a + 0.2158037573 * b) ** 3
    m = (L - 0.1055613458 * a - 0.0638541728 * b) ** 3
    s = (L - 0.0894841775 * a - 1.2914855480 * b) ** 3
    return (4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)


def tone(t, hue=HUE, chroma=CHROMA):
    """'#RRGGBB' of the seed hue at CIE L* = t, at the highest chroma <= `chroma` that is inside sRGB."""
    y = ((t + 16) / 116) ** 3 if t > 8 else t / 903.3
    while True:
        lo, hi = 0.0, 1.0
        for _ in range(40):
            L = (lo + hi) / 2
            r, g, b = _oklch_to_linear(L, chroma, hue)
            if 0.2126 * r + 0.7152 * g + 0.0722 * b < y:
                lo = L
            else:
                hi = L
        rgb = _oklch_to_linear(L, chroma, hue)
        if chroma <= 0 or all(-0.0005 <= v <= 1.0005 for v in rgb):
            enc = lambda u: 12.92 * u if u <= 0.0031308 else 1.055 * u ** (1 / 2.4) - 0.055
            return "#%02X%02X%02X" % tuple(int(round(enc(min(1, max(0, v))) * 255)) for v in rgb)
        chroma -= 0.002


def rgb(hexstr):
    return tuple(int(hexstr[i:i + 2], 16) for i in (1, 3, 5))


def contrast(a, b):
    def lum(c):
        v = [x / 255 for x in rgb(c)]
        v = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in v]
        return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


# ---- geometry -------------------------------------------------------------------------------------------------------
LOBES = 9                # scallops of the cookie
SCALLOP = 0.11           # their depth: the radius runs from 1 - SCALLOP (valleys) to 1 (tips)
VALLEY = 0.06            # how far the valleys are rounded off: 0 = sharp cusps between circular lobes
COOKIE_ROT = -90         # degrees: a tip points straight up
DOT_R = 0.115            # the centre dot (the pupil)
SPIRAL_R0 = 0.30         # radius of the spiral's centre line at its inner end
SPIRAL_R = 0.63          # ... and at its outer end
SPIRAL_TURNS = 1.25
SPIRAL_W = 0.15          # stroke width; the gap between turns is (SPIRAL_R - SPIRAL_R0) / SPIRAL_TURNS - SPIRAL_W
SPIRAL_ROT = 205         # degrees: where the outer end points (y is down, so clockwise from 3 o'clock)
MARGIN = 1.04            # half the canvas, in units: 4 % of air around the cookie in the square PNGs and SVGs


def cookie_radius(theta):
    c = math.cos(LOBES * (theta - math.radians(COOKIE_ROT)) / 2) ** 2
    return 1 - SCALLOP * (1 - math.sqrt((c + VALLEY) / (1 + VALLEY)))


def cookie_points(n=1440):
    out = []
    for i in range(n):
        t = 2 * math.pi * i / n
        r = cookie_radius(t)
        out.append((r * math.cos(t), r * math.sin(t)))
    return out


def spiral_points(n=720, rot=0.0):
    """The spiral's centre line, from its inner end outwards: Archimedean, clockwise on screen. rot (degrees) turns
    it about the mark's centre."""
    out = []
    for i in range(n + 1):
        u = i / n
        th = (u - 1) * SPIRAL_TURNS * 2 * math.pi + math.radians(SPIRAL_ROT + rot)
        r = SPIRAL_R0 + (SPIRAL_R - SPIRAL_R0) * u
        out.append((r * math.cos(th), r * math.sin(th)))
    return out


# ---- raster ---------------------------------------------------------------------------------------------------------
def mark_alpha(px, rot=0.0, ss=8):
    """(cookie, spiral): two "L" masks px x px, antialiased by drawing ss times larger and reducing with LANCZOS."""
    n = px * ss
    k = n / 2 / MARGIN
    at = lambda p: (n / 2 + p[0] * k, n / 2 + p[1] * k)
    cookie = Image.new("L", (n, n), 0)
    ImageDraw.Draw(cookie).polygon([at(p) for p in cookie_points()], fill=255)
    spiral = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(spiral)
    r = SPIRAL_W / 2 * k
    for p in spiral_points(rot=rot):          # a round-capped, round-joined stroke is the union of discs along the line
        x, y = at(p)
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    r = DOT_R * k
    d.ellipse([n / 2 - r, n / 2 - r, n / 2 + r, n / 2 + r], fill=255)
    return cookie.resize((px, px), Image.LANCZOS), spiral.resize((px, px), Image.LANCZOS)


def render_mark(px, variant="dark", rot=0.0, ss=8):
    """The mark as an RGBA image px x px on transparent. rot turns the spiral inside the cookie (the boot animation)."""
    cookie_c, spiral_c = VARIANTS[variant][:2]
    cookie, spiral = mark_alpha(px, rot, ss)
    im = Image.new("RGBA", (px, px), rgb(cookie_c) + (0,))
    if spiral_c is None:                      # monochrome: the spiral is a hole
        im.putalpha(ImageChops.multiply(cookie, ImageChops.invert(spiral)))
        return im
    im.putalpha(cookie)
    top = Image.new("RGBA", (px, px), rgb(spiral_c) + (0,))
    top.putalpha(ImageChops.multiply(spiral, cookie))
    return Image.alpha_composite(im, top)


# wordmark: Inter SemiBold, tracked in by 2 % of the type size; glyphs are placed one by one on their own advances
# (no kerning pairs), the same way in the PNG and in the SVG, so the two agree
WORD = "HypnOS"
ACCENT_FROM = 4          # "OS" takes the accent colour
TRACKING = -0.02         # em
CAP_H = 0.52             # cap height, as a fraction of the mark's cookie diameter
GAP = 0.30               # space between cookie and wordmark, same unit
INTER_CAP = 0.727        # Inter's cap height in em (OS/2 sCapHeight 1490 of 2048)
LOCKUP_H = 2 * MARGIN    # lockup height in units: the square mark's


def lockup_layout(font_px_per_em, advance):
    """x of each glyph (px, from the wordmark's left edge) and the total width; advance(ch) is in px."""
    xs, x = [], 0.0
    for ch in WORD:
        xs.append(x)
        x += advance(ch) + TRACKING * font_px_per_em
    return xs, x - TRACKING * font_px_per_em


def render_wordmark(cap_px, variant="dark", ss=4):
    """The wordmark alone on transparent, with a cap height of cap_px; .info["baseline"] is its baseline's y."""
    em = cap_px / INTER_CAP
    font = ImageFont.truetype(INTER, int(round(em * ss)))
    xs, width = lockup_layout(em * ss, font.getlength)
    baseline = int(math.ceil(cap_px * 1.1)) + 1
    w, h = int(math.ceil(width / ss)) + 2, baseline + int(math.ceil(em * 0.3))
    text = Image.new("RGBA", (w * ss, h * ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(text)
    v = VARIANTS[variant]
    for i, ch in enumerate(WORD):
        d.text((ss + xs[i], baseline * ss), ch, font=font, fill=rgb(v[3] if i >= ACCENT_FROM else v[2]) + (255,),
               anchor="ls")
    out = text.resize((w, h), Image.LANCZOS)
    out.info["baseline"] = baseline
    return out


def render_lockup(mark_px, variant="dark"):
    """Mark + wordmark on transparent; the image is mark_px high."""
    k = mark_px / 2 / MARGIN                                  # px per unit
    word = render_wordmark(CAP_H * 2 * k, variant)
    x0 = int(round(mark_px - (MARGIN - 1) * k + GAP * 2 * k)) - 1   # cookie's right edge + gap
    out = Image.new("RGBA", (x0 + word.width + int(round((MARGIN - 1) * k)), mark_px), (0, 0, 0, 0))
    out.alpha_composite(render_mark(mark_px, variant), (0, 0))
    # the cap height is centred on the mark
    out.alpha_composite(word, (x0, int(round(mark_px / 2 + CAP_H * k)) - word.info["baseline"]))
    return out


# ---- wallpaper ------------------------------------------------------------------------------------------------------
# The default wallpaper (android/branding installs it, ro.config.wallpaper names it): the mark, very large and very dark, cropped by the screen.
# Flat tonal steps of the seed hue, so it is quiet behind icons, and violet enough that Android's wallpaper colour
# extraction (Monet) seeds the system palette with it: make-palette.py --wallpaper checks that.
WALLPAPER = (1920, 1080)
WALLPAPER_TONES = (5, 9, 14, 7)        # background, cookie, spiral and dot, the small cookie's


def render_wallpaper(size=WALLPAPER, ss=2):
    w, h = size[0] * ss, size[1] * ss
    bg, cookie_c, spiral_c, small_c = (rgb(tone(t, chroma=0.12)) for t in WALLPAPER_TONES)
    im = Image.new("RGB", (w, h), bg)
    d = ImageDraw.Draw(im)

    def mark(cx, cy, k, fill, stroke, rot):
        at = lambda p: (cx + p[0] * k, cy + p[1] * k)
        d.polygon([at(p) for p in cookie_points(2880)], fill=fill)
        if stroke is None:
            return
        r = SPIRAL_W / 2 * k
        for p in spiral_points(1440, rot) + [(0, 0)]:
            x, y = at(p)
            q = r if p != (0, 0) else DOT_R * k
            d.ellipse([x - q, y - q, x + q, y + q], fill=stroke)

    mark(0.045 * w, 0.06 * h, 0.34 * h, small_c, None, 0)
    mark(0.76 * w, 0.58 * h, 0.66 * h, cookie_c, spiral_c, 0)
    return im.resize(size, Image.LANCZOS).quantize(colors=48, dither=Image.Dither.NONE)


# ---- Android vector drawable ----------------------------------------------------------------------------------------
def vector_drawable(note):
    """The mark as a round launcher icon, 48dp: a tone-20 disc with the dark-background mark at 74 % on it."""
    k = 24 * 0.74
    xy = lambda pts: [(24 + x * k, 24 + y * k) for x, y in pts]
    cookie = _smooth_path(xy(cookie_points(LOBES * 8)), True)
    spiral = _smooth_path(xy(spiral_points(int(SPIRAL_TURNS * 24 + 0.5))), False)
    dot = DOT_R * k
    return ('<?xml version="1.0" encoding="utf-8"?>\n<!-- %s -->\n'
            '<vector xmlns:android="http://schemas.android.com/apk/res/android"\n'
            '    android:width="48dp" android:height="48dp" android:viewportWidth="48" android:viewportHeight="48">\n'
            '    <path android:fillColor="%s" android:pathData="M24,0a24,24 0,1 1,0 48a24,24 0,1 1,0 -48z" />\n'
            '    <path android:fillColor="%s" android:pathData="%s" />\n'
            '    <path android:strokeColor="%s" android:strokeWidth="%.2f" android:strokeLineCap="round"\n'
            '        android:strokeLineJoin="round" android:pathData="%s" />\n'
            '    <path android:fillColor="%s" android:pathData="M24,%.2fa%.2f,%.2f 0,1 1,0 %.2fa%.2f,%.2f 0,1 1,0 %.2fz" />\n'
            '</vector>\n' % (note, TONES[20], TONES[80], cookie, TONES[20], SPIRAL_W * k, spiral,
                             TONES[20], 24 - dot, dot, dot, 2 * dot, dot, dot, -2 * dot))


# ---- SVG ------------------------------------------------------------------------------------------------------------
U = 512 / MARGIN         # SVG user units per geometry unit: the mark's viewBox is 1024 x 1024


def _smooth_path(pts, closed):
    """An SVG path of cubic Beziers through pts (Catmull-Rom), coordinates rounded to 0.01."""
    n = len(pts)
    get = (lambda i: pts[i % n]) if closed else (lambda i: pts[min(max(i, 0), n - 1)])
    d = ["M%.2f %.2f" % pts[0]]
    for i in range(n if closed else n - 1):
        p0, p1, p2, p3 = get(i - 1), get(i), get(i + 1), get(i + 2)
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d.append("C%.2f %.2f %.2f %.2f %.2f %.2f" % (c1 + c2 + p2))
    return " ".join(d) + (" Z" if closed else "")


def _svg_xy(pts, dx=0.0):
    return [(512 + dx + x * U, 512 + y * U) for x, y in pts]


def mark_svg_body(variant, uid="m"):
    cookie_c, spiral_c = VARIANTS[variant][:2]
    cookie = _smooth_path(_svg_xy(cookie_points(LOBES * 8)), True)
    spiral = _smooth_path(_svg_xy(spiral_points(int(SPIRAL_TURNS * 24 + 0.5))), False)
    stroke = 'fill="none" stroke-width="%.2f" stroke-linecap="round" stroke-linejoin="round"' % (SPIRAL_W * U)
    dot = '<circle cx="512" cy="512" r="%.2f"' % (DOT_R * U)
    if spiral_c is None:
        return ('  <mask id="%s" maskUnits="userSpaceOnUse" x="0" y="0" width="1024" height="1024">\n'
                '    <rect width="1024" height="1024" fill="#fff"/>\n'
                '    <path d="%s" stroke="#000" %s/>\n    %s fill="#000"/>\n  </mask>\n'
                '  <path d="%s" fill="%s" mask="url(#%s)"/>\n' % (uid, spiral, stroke, dot, cookie, cookie_c, uid))
    return ('  <path d="%s" fill="%s"/>\n  <path d="%s" stroke="%s" %s/>\n  %s fill="%s"/>\n'
            % (cookie, cookie_c, spiral, spiral_c, stroke, dot, spiral_c))


def mark_svg(variant):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">\n'
            '  <title>HypnOS mark (%s)</title>\n%s</svg>\n' % (variant, mark_svg_body(variant)))


def lockup_svg(variant):
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.pens.transformPen import TransformPen
    from fontTools.ttLib import TTFont
    font = TTFont(INTER)
    upm = font["head"].unitsPerEm
    glyphs, cmap = font.getGlyphSet(), font.getBestCmap()
    em = CAP_H * 2 * U / INTER_CAP
    s = em / upm
    xs, width = lockup_layout(em, lambda ch: glyphs[cmap[ord(ch)]].width * s)
    x0 = 1024 - (MARGIN - 1) * U + GAP * 2 * U
    base = 512 + CAP_H * U
    v = VARIANTS[variant]
    paths = []
    for i, ch in enumerate(WORD):
        pen = SVGPathPen(glyphs, lambda f: ("%.2f" % f).rstrip("0").rstrip("."))
        glyphs[cmap[ord(ch)]].draw(TransformPen(pen, (s, 0, 0, -s, x0 + xs[i], base)))
        paths.append('  <path d="%s" fill="%s"/>\n' % (pen.getCommands(), v[3] if i >= ACCENT_FROM else v[2]))
    w = x0 + width + (MARGIN - 1) * U
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %.0f 1024" width="%.0f" height="1024">\n'
            '  <title>HypnOS lockup (%s)</title>\n%s%s</svg>\n'
            % (w, w, variant, mark_svg_body(variant), "".join(paths)))


# ---- outputs --------------------------------------------------------------------------------------------------------
ROOT = os.path.join(HERE, "..", "..")
# the copies of the outputs that the Android build uses
LAUNCHER_ICON = os.path.join(ROOT, "android", "launcher", "src", "main", "res", "drawable", "icon.xml")
WALLPAPER_COPY = os.path.join(ROOT, "android", "branding", "hypnos-wallpaper.png")


def write_assets(out):
    for sub in ("mark", "lockup", "wallpaper"):
        os.makedirs(os.path.join(out, sub), exist_ok=True)
    for variant in VARIANTS:
        with open(os.path.join(out, "mark", "hypnos-mark-%s.svg" % variant), "w") as f:
            f.write(mark_svg(variant))
        for px in SIZES:
            render_mark(px, variant).save(os.path.join(out, "mark", "hypnos-mark-%s-%d.png" % (variant, px)),
                                          optimize=True)
        # 2x of a 96 px high lockup
        render_lockup(192, variant).save(os.path.join(out, "lockup", "hypnos-lockup-%s@2x.png" % variant),
                                         optimize=True)
        try:
            svg = lockup_svg(variant)
        except ImportError:
            print("fontTools not installed: lockup/hypnos-lockup-%s.svg left as it is" % variant, file=sys.stderr)
            continue
        with open(os.path.join(out, "lockup", "hypnos-lockup-%s.svg" % variant), "w") as f:
            f.write(svg)
    wallpaper = render_wallpaper()
    wallpaper.save(os.path.join(out, "wallpaper", "hypnos-wallpaper.png"), optimize=True)
    if os.path.isdir(os.path.dirname(WALLPAPER_COPY)):
        wallpaper.save(WALLPAPER_COPY, optimize=True)
    if os.path.isfile(LAUNCHER_ICON):
        with open(LAUNCHER_ICON, "w") as f:
            f.write(vector_drawable("the launcher's icon: the HypnOS mark. Generated by branding/hypnos/make-logo.py"))


# ---- presentation sheets (not committed) ----------------------------------------------------------------------------
DARK_BG, LIGHT_BG = "#141218", "#FDF7FF"       # Material 3 baseline surfaces, dark and light


def _label(d, xy, text, fill, size=15):
    d.text(xy, text, font=ImageFont.truetype(INTER, size), fill=fill)


def write_previews(out):
    os.makedirs(out, exist_ok=True)
    # hypnos-logo.png: the mark large, and a size ladder with the monochrome glyph, on dark and on light
    w, h = 1000, 760
    sheet = Image.new("RGBA", (2 * w, h), DARK_BG)
    d = ImageDraw.Draw(sheet)
    d.rectangle([w, 0, 2 * w, h], fill=LIGHT_BG)
    for col, (variant, mono, ink) in enumerate((("dark", "white", "#CAC4D0"), ("light", "black", "#49454F"))):
        x = col * w + 40
        sheet.alpha_composite(render_mark(512, variant), (x, 40))
        lx = x + 512 + 50
        y = 60
        for px in (192, 96, 48):
            sheet.alpha_composite(render_mark(px, variant), (lx, y))
            sheet.alpha_composite(render_mark(px, mono), (lx + 210, y))
            _label(d, (lx, y + px + 6), "%d px" % px, ink)
            y += px + 50
        sheet.alpha_composite(render_mark(24, variant), (lx, y))
        sheet.alpha_composite(render_mark(24, mono), (lx + 210, y))
        _label(d, (lx, y + 30), "24 px (below the minimum)", ink)
        cookie_c, spiral_c = VARIANTS[variant][:2]
        bg = DARK_BG if variant == "dark" else LIGHT_BG
        _label(d, (x, 600), "cookie %s   spiral %s" % (cookie_c, spiral_c), ink, 20)
        _label(d, (x, 634), "contrast: cookie on background %.1f:1, spiral on cookie %.1f:1%s"
               % (contrast(cookie_c, bg), contrast(spiral_c, cookie_c),
                  ", cookie on black %.1f:1" % contrast(cookie_c, "#000000") if variant == "dark" else ""), ink, 16)
        _label(d, (x, 664), "512 px, then 192 / 96 / 48 px in colour and as the one-colour glyph", ink, 16)
    sheet.convert("RGB").save(os.path.join(out, "hypnos-logo.png"), optimize=True)

    # hypnos-lockup.png: the four lockups, each on a background it is meant for
    rows = (("dark", DARK_BG), ("light", LIGHT_BG), ("white", "#000000"), ("black", "#FFFFFF"))
    lock = [render_lockup(192, v) for v, _ in rows]
    w = lock[0].width + 160
    sheet = Image.new("RGBA", (2 * w, 2 * 320), DARK_BG)
    d = ImageDraw.Draw(sheet)
    for i, (variant, bg) in enumerate(rows):
        x, y = (i % 2) * w, (i // 2) * 320
        d.rectangle([x, y, x + w, y + 320], fill=bg)
        sheet.alpha_composite(lock[i], (x + 80, y + 64))
    sheet.convert("RGB").save(os.path.join(out, "hypnos-lockup.png"), optimize=True)

    # hypnos-icon-context.png: the mark as a round launcher icon among neutral placeholders, on a dark M3 surface
    cols, rows_n, cell, icon = 5, 2, 150, 96
    w, h = cols * cell + 80, rows_n * (cell + 20) + 80
    ss = 4
    big = Image.new("RGBA", (w * ss, h * ss), DARK_BG)
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([20 * ss, 20 * ss, (w - 20) * ss, (h - 20) * ss], radius=36 * ss, fill="#211F26")
    names = ["Files", "Camera", "HypnOS", "Clock", "Music", "Settings", "Gallery", "Phone", "Maps", "Notes"]
    for i, name in enumerate(names):
        cx = (40 + (i % cols) * cell + cell // 2) * ss
        cy = (40 + (i // cols) * (cell + 20) + 60) * ss
        r = icon // 2 * ss
        if name == "HypnOS":
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=TONES[20])
            continue
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="#36343B")
        g, q = "#938F99", r * 0.42
        kind = i % 4
        if kind == 0:
            d.rounded_rectangle([cx - q, cy - q, cx + q, cy + q], radius=q * 0.35, fill=g)
        elif kind == 1:
            d.ellipse([cx - q, cy - q, cx + q, cy + q], fill=g)
        elif kind == 2:
            d.rounded_rectangle([cx - q * 1.2, cy - q * 0.6, cx + q * 1.2, cy + q * 0.6], radius=q * 0.6, fill=g)
        else:
            d.regular_polygon((cx, cy, q * 1.2), 6, fill=g)
    sheet = big.resize((w, h), Image.LANCZOS)
    d = ImageDraw.Draw(sheet)
    font = ImageFont.truetype(INTER, 15)
    for i, name in enumerate(names):
        cx = 40 + (i % cols) * cell + cell // 2
        cy = 40 + (i // cols) * (cell + 20) + 60
        if name == "HypnOS":                   # adaptive-icon proportions: the mark fills the 66 % safe zone
            m = render_mark(int(icon * 0.74), "dark")
            sheet.alpha_composite(m, (cx - m.width // 2, cy - m.height // 2))
        d.text((cx, cy + icon // 2 + 26), name, font=font, fill="#E6E0E9", anchor="ms")
    sheet.convert("RGB").save(os.path.join(out, "hypnos-icon-context.png"), optimize=True)


    # hypnos-wallpaper-preview.png: the wallpaper at half size, and with a row of placeholder icons and a clock on it
    wp = render_wallpaper().convert("RGBA")
    half = wp.resize((960, 540), Image.LANCZOS)
    sheet = Image.new("RGBA", (960 * 2 + 60, 540 + 40), "#000000")
    sheet.alpha_composite(half, (20, 20))
    home = half.copy()
    d = ImageDraw.Draw(home)
    d.text((60, 60), "21:07", font=ImageFont.truetype(INTER, 72), fill="#E7E0E8")
    d.text((62, 150), "Sunday 6 December", font=ImageFont.truetype(INTER, 20), fill="#CBC4CF")
    for i in range(6):
        cx = 180 + i * 120
        d.ellipse([cx - 32, 420, cx + 32, 484], fill="#36343A" if i != 2 else TONES[20])
        if i == 2:
            m = render_mark(48, "dark")
            home.alpha_composite(m, (cx - 24, 428))
    sheet.alpha_composite(home, (960 + 40, 20))
    sheet.convert("RGB").save(os.path.join(out, "hypnos-wallpaper-preview.png"), optimize=True)


    # hypnos-bootanim.png: six of the boot animation's committed frames, as they are
    frames = sorted(glob.glob(os.path.join(ROOT, "android", "homeboot", "bootanimation", "zip", "part0", "*.png")))
    if frames:
        pick = [Image.open(frames[i * len(frames) // 6]).convert("RGB") for i in range(6)]
        fw, fh = pick[0].size
        sheet = Image.new("RGB", (6 * fw, fh), "#000000")
        for i, f in enumerate(pick):
            sheet.paste(f, (i * fw, 0))
        sheet.save(os.path.join(out, "hypnos-bootanim.png"), optimize=True)


def main():
    args = sys.argv[1:]
    previews = None
    if args[:1] == ["--previews"] and len(args) == 2:
        previews = args[1]
    elif args:
        sys.exit(__doc__)
    for t, h in TONES.items():
        assert tone(t) == h, "TONES[%d] is %s, tone() says %s" % (t, h, tone(t))
    write_assets(HERE)
    if previews:
        write_previews(previews)


if __name__ == "__main__":
    main()
