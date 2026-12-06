#!/usr/bin/env python3
"""The boot animation for the Thor: the HypnOS mark (branding/hypnos) on black, playful.

Two parts, both of type "p" (frameworks/base cmds/bootanimation/FORMAT.md), so the animation stops within one frame
of the system asking it to (service.bootanim.exit=1, set by WindowManagerService.performEnableScreen):
BootAnimation::shouldStopPlayingPart is checked before every frame of a "p" part, whatever its count (lineage-24.0).

  part0, played once (1.6 s): the cookie pops in with squash and stretch, the spiral whips round as it draws itself,
         the pupil pops, and the letters of "HypnOS" hop in one after another.
  part1, looped (2 s): the cookie crouches, hops (its shadow shrinks under it), flips its spiral round in the air,
         lands with a squash and a jelly wobble of its scallops, and a ripple runs along the wordmark. The scallops
         also roll a ninth of a turn a loop, so every loop ends exactly where the next starts.

LineageOS's default animation instead ends with a "c" part (play to completion) 210 frames long at 60 fps
(vendor/lineage/bootanimation/desc.txt and bootanimation.tar): 3.5 s during which input is not dispatched and
sys.boot_completed is not yet set.

Cost: 20 frames per second on a 320x320 canvas, 16-colour palette PNGs of a few KB each. The looped part's 40 frames
stay as GPU textures until the animation ends (BootAnimation keeps a looping part's textures: some 16 MB, freed
before Home draws); the once-only part's are freed frame by frame.

The frames are committed (part0, part1, desc.txt), so the build needs no Python: Android.bp zips them with
soong_zip. Run this again only to change the look:

    android/homeboot/bootanimation/make-bootanimation.py --hypnos android/homeboot/bootanimation/zip

Two plainer modes remain, for a build without the brand: a short bar sweeping along a dim track (10 frames at 10 fps,
720x160), alone or under a wordmark picture that is scaled up 3x:

    android/homeboot/bootanimation/make-bootanimation.py OUT_DIR
    android/homeboot/bootanimation/make-bootanimation.py --logo LOGO.png OUT_DIR
"""
import glob
import importlib.util
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
MAKE_LOGO = os.path.join(HERE, "..", "..", "..", "branding", "hypnos", "make-logo.py")

# --hypnos
H_FPS = 20
H_INTRO = 32                   # part0: 1.6 s, once
H_LOOP = 40                    # part1: 2 s, looped
H_SIZE = 320                   # canvas, square; bootanimation centres it on each display
H_R = 84                       # the cookie's radius at its tips, px
H_CY = 130                     # the cookie's centre at rest
H_HOP = 26                     # how high it hops
H_SHADOW_Y = 228
H_WORD_CAP = 22                # the wordmark's cap height
H_WORD_BASE = 296              # ... and its baseline
H_SS = 3                       # supersampling
H_COLOURS = 16
SHADOW = (38, 28, 60)          # a dark violet under the cookie

# the bar
FPS = 10
FRAMES = 10                    # one sweep per second
SCALE = 3                      # 214x32 logo -> 642x96
WIDTH, HEIGHT = 720, 160       # canvas
BAR_W, BAR_H = 96, 6
BAR_Y = 132                    # with a logo: under it
TRACK_W = 480                  # without a logo: the track's width, centred on the canvas
ACCENT = (210, 188, 253)       # HypnOS violet: the fallback scheme's primary (D2BCFD)
TRACK = (40, 40, 40)


def write_desc(out_dir, width, height, fps):
    with open(os.path.join(out_dir, "desc.txt"), "w") as f:
        f.write("%d %d %d\n" % (width, height, fps))
        # p <count 0 = loop until exit> <pause 0> <dir>: stops at the next frame once exit is requested
        f.write("p 0 0 part0\n")


def part_dir(out_dir):
    part = os.path.join(out_dir, "part0")
    os.makedirs(part, exist_ok=True)
    for old in glob.glob(os.path.join(out_dir, "part*", "*.png")):   # the modes differ in their parts and frames
        os.remove(old)
    for d in glob.glob(os.path.join(out_dir, "part*")):
        if d != part and not os.listdir(d):
            os.rmdir(d)
    return part


def _spring(t, freq=2.6, damp=0.42):
    """A damped spring from 0 to 1 starting at t = 0 (s): overshoots, then settles."""
    if t <= 0:
        return 0.0
    w = 2 * math.pi * freq
    wd = w * math.sqrt(1 - damp * damp)
    return 1 - math.exp(-damp * w * t) * (math.cos(wd * t) + damp * w / wd * math.sin(wd * t))


def _ease_in_out(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def _bump(x, a, b):
    """0 outside [a, b], a smooth hump of height 1 inside."""
    if x <= a or x >= b:
        return 0.0
    return math.sin(math.pi * (x - a) / (b - a)) ** 2


def _pose_intro(t):
    """t in seconds from 0 to the intro's end: the pose (see _draw), at rest at the end."""
    s = _spring(t, 2.0, 0.5)                       # overshoots by about 16 %
    v = (_spring(t + 0.01, 2.0, 0.5) - _spring(t - 0.01, 2.0, 0.5)) / 0.02 if t > 0.01 else 6.0
    stretch = max(-0.14, min(0.14, v * 0.04))
    reveal = _ease_in_out((t - 0.12) / 0.55)
    spin = -540 * (1 - _spring(t - 0.12, 1.4, 0.55))
    letters = []
    for i in range(6):
        k = _spring(t - 0.42 - 0.06 * i, 3.0, 0.5)
        letters.append((-28 * (1 - k), max(0.0, min(1.0, (t - 0.42 - 0.06 * i) * 10)), 0.6 + 0.4 * k))
    pose = dict(scale=s, sx=1 - 0.6 * stretch, sy=1 + stretch, rot=-40 * (1 - s), lift=0.0, spin=spin,
                reveal=reveal, dot=_spring(t - 0.5, 3.0, 0.45), wobble=0.0, roll=0.0, letters=letters)
    # the last 0.25 s settle exactly into the loop's first pose, so nothing jumps when part1 starts
    return _blend(pose, _pose_loop(0.0), _ease_in_out((t - (H_INTRO - 1) / H_FPS + 0.25) / 0.25))


def _blend(a, b, w):
    if w <= 0:
        return a
    out = {}
    for key, x in a.items():
        y = b[key]
        if key == "letters":
            out[key] = [tuple(p + (q - p) * w for p, q in zip(u, v)) for u, v in zip(x, y)]
        else:
            out[key] = x + (y - x) * w
    return out


def _pose_loop(p):
    """p in [0, 1): the loop's pose; the same at p = 0 and p = 1."""
    lift = 0.0
    sy = 1.0
    if p < 0.10:                                   # crouch
        sy = 1 - 0.12 * _bump(p, 0.0, 0.20)
    elif p < 0.34:                                 # in the air: up and down, stretched
        x = (p - 0.10) / 0.24
        lift = H_HOP * 4 * x * (1 - x)
        sy = 1 + 0.09 * math.sin(math.pi * x) ** 0.5 * (1 - x)
    else:                                          # landing: squash, then spring back
        x = (p - 0.34) * 2.0
        sy = 1 - 0.16 * math.exp(-6 * x) * math.cos(14 * x)
    spin = 360 * _ease_in_out((p - 0.10) / 0.30)    # a flip in the air
    wob_t = max(0.0, p - 0.34)
    wobble = 0.05 * math.exp(-7 * wob_t) * math.sin(30 * wob_t) if p >= 0.34 else 0.0
    dot = 1 + 0.35 * _bump(p, 0.33, 0.50)
    letters = []
    for i in range(6):
        h = _bump(p, 0.36 + 0.055 * i, 0.52 + 0.055 * i)
        letters.append((-8 * h, 1.0, 1 + 0.12 * h))
    return dict(scale=1.0, sx=1 / math.sqrt(sy) if sy > 0 else 1, sy=sy, rot=0.0, lift=lift, spin=spin,
                reveal=1.0, dot=dot, wobble=wobble, roll=40.0 * p, letters=letters)


def _draw(logo, glyphs, pose):
    n = H_SIZE * H_SS
    k = H_R * H_SS * pose["scale"]
    frame = Image.new("RGB", (n, n), (0, 0, 0))
    d = ImageDraw.Draw(frame)
    # the shadow: smaller and fainter the higher the cookie is
    air = pose["lift"] / H_HOP
    sw = H_R * H_SS * pose["scale"] * (0.85 - 0.35 * air) * pose["sx"]
    sh = 9 * H_SS * (1 - 0.4 * air) * pose["scale"]
    shade = tuple(int(c * (1 - 0.55 * air)) for c in SHADOW)
    sy0 = H_SHADOW_Y * H_SS
    d.ellipse([n / 2 - sw, sy0 - sh, n / 2 + sw, sy0 + sh], fill=shade)
    # the cookie is squashed about its bottom, so it stays on the ground while it squashes
    bottom = (H_CY + H_R) * H_SS - pose["lift"] * H_SS
    cy = bottom - k * pose["sy"]
    rot = math.radians(pose["rot"])
    cr, sr = math.cos(rot), math.sin(rot)

    def at(x, y):
        x, y = x * cr - y * sr, x * sr + y * cr
        return (n / 2 + x * k * pose["sx"], cy + y * k * pose["sy"])

    pts = []
    for i in range(720):
        th = 2 * math.pi * i / 720
        r = logo.cookie_radius(th - math.radians(pose["roll"])) * (1 + pose["wobble"] * math.sin(3 * th + 1.0))
        pts.append(at(r * math.cos(th), r * math.sin(th)))
    cookie_c, spiral_c, word_c, accent_c = logo.VARIANTS["dark"][:4]
    d.polygon(pts, fill=logo.rgb(cookie_c))
    sp = logo.spiral_points(n=540, rot=pose["spin"])
    keep = int(round(len(sp) * pose["reveal"]))
    rx, ry = logo.SPIRAL_W / 2 * k * pose["sx"], logo.SPIRAL_W / 2 * k * pose["sy"]
    for x, y in sp[len(sp) - keep:]:               # drawn from the outer end inwards
        X, Y = at(x, y)
        d.ellipse([X - rx, Y - ry, X + rx, Y + ry], fill=logo.rgb(spiral_c))
    dr = logo.DOT_R * pose["dot"]
    if dr > 0.005:
        X, Y = at(0, 0)
        d.ellipse([X - dr * k * pose["sx"], Y - dr * k * pose["sy"], X + dr * k * pose["sx"], Y + dr * k * pose["sy"]],
                  fill=logo.rgb(spiral_c))
    # the letters, each on its own: dy (px), alpha, scale about its baseline centre
    for (img, x0, colour), (dy, alpha, sc) in zip(glyphs, pose["letters"]):
        if alpha <= 0 or sc <= 0.05:
            continue
        g = img.resize((max(1, int(img.width * sc)), max(1, int(img.height * sc))), Image.LANCZOS)
        mask = g.split()[3].point(lambda a: int(a * alpha))
        x = int(x0 + (img.width - g.width) / 2)
        y = int(H_WORD_BASE * H_SS + dy * H_SS - img.info["baseline"] * sc)
        frame.paste(Image.new("RGB", g.size, colour), (x, y), mask)
    return frame.resize((H_SIZE, H_SIZE), Image.LANCZOS)


def _glyphs(logo):
    """Each letter of the wordmark as (supersampled RGBA image, x on the canvas, colour)."""
    em = H_WORD_CAP / logo.INTER_CAP * H_SS
    font = ImageFont.truetype(logo.INTER, int(round(em)))
    xs, width = logo.lockup_layout(em, font.getlength)
    left = (H_SIZE * H_SS - width) / 2
    v = logo.VARIANTS["dark"]
    out = []
    for i, ch in enumerate(logo.WORD):
        w = int(math.ceil(font.getlength(ch))) + 4 * H_SS
        h = int(em * 1.3)
        base = int(em)
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(img).text((2 * H_SS, base), ch, font=font, fill=(255, 255, 255, 255), anchor="ls")
        img.info["baseline"] = base
        out.append((img, int(left + xs[i] - 2 * H_SS), logo.rgb(v[3] if i >= logo.ACCENT_FROM else v[2])))
    return out


def hypnos(out_dir):
    spec = importlib.util.spec_from_file_location("make_logo", MAKE_LOGO)
    logo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(logo)
    glyphs = _glyphs(logo)
    parts = (("part0", H_INTRO, lambda i: _pose_intro(i / H_FPS)),
             ("part1", H_LOOP, lambda i: _pose_loop(i / H_LOOP)))
    for name, count, pose in parts:
        part = os.path.join(out_dir, name)
        os.makedirs(part, exist_ok=True)
        for old in glob.glob(os.path.join(part, "*.png")):
            os.remove(old)
        for i in range(count):
            # few colours: a palette PNG is a few KB and decodes fast. No dithering: flat shapes stay flat
            _draw(logo, glyphs, pose(i)).quantize(colors=H_COLOURS, dither=Image.Dither.NONE).save(
                os.path.join(part, "%03d.png" % i), optimize=True)
    with open(os.path.join(out_dir, "desc.txt"), "w") as f:
        f.write("%d %d %d\n" % (H_SIZE, H_SIZE, H_FPS))
        # p <count> <pause> <dir>: "p" parts stop at the next frame once exit is requested, whatever their count
        f.write("p 1 0 part0\n")
        f.write("p 0 0 part1\n")


def bar(out_dir, logo):
    part = part_dir(out_dir)
    if logo is not None:
        bar_y = BAR_Y
        track_x0 = (WIDTH - logo.width) // 2
        track_x1 = track_x0 + logo.width
    else:
        bar_y = (HEIGHT - BAR_H) // 2
        track_x0 = (WIDTH - TRACK_W) // 2
        track_x1 = track_x0 + TRACK_W
    for i in range(FRAMES):
        frame = Image.new("RGB", (WIDTH, HEIGHT), (0, 0, 0))
        if logo is not None:
            frame.paste(logo, ((WIDTH - logo.width) // 2, (BAR_Y - logo.height) // 2), logo)
        draw = ImageDraw.Draw(frame)
        draw.rectangle([track_x0, bar_y, track_x1 - 1, bar_y + BAR_H - 1], fill=TRACK)
        span = (track_x1 - track_x0) - BAR_W
        x = track_x0 + span * i // (FRAMES - 1)
        draw.rectangle([x, bar_y, x + BAR_W - 1, bar_y + BAR_H - 1], fill=ACCENT)
        frame.quantize(colors=32).save(os.path.join(part, "%03d.png" % i), optimize=True)
    write_desc(out_dir, WIDTH, HEIGHT, FPS)


def main():
    args = sys.argv[1:]
    if args[:1] == ["--hypnos"] and len(args) == 2:
        hypnos(args[1])
    elif args[:1] == ["--logo"] and len(args) == 3:
        logo = Image.open(args[1]).convert("RGBA")
        bar(args[2], logo.resize((logo.width * SCALE, logo.height * SCALE), Image.NEAREST))
    elif len(args) == 1 and not args[0].startswith("-"):
        bar(args[0], None)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
