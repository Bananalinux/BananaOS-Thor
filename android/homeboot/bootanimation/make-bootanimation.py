#!/usr/bin/env python3
"""The boot animation for the Thor: the HypnOS mark (branding/hypnos) on black, moving the way Android 17 moves.

Its motion follows Material 3 Expressive, as Compose Material 3 implements it (androidx compose/material3, tokens/
ExpressiveMotionTokens.kt, StandardMotionTokens.kt and LoadingIndicator.kt):
  - springs, not durations: "spatial" springs (position, size, rotation, shape) may overshoot a little; "effects"
    springs (opacity) never do. The {damping ratio, stiffness} pairs are the tokens the launcher uses (Tokens.java).
  - shape morphing, the way the M3 loading indicator moves: the cookie morphs to the next Material shape every 650 ms
    on a bouncy spring (0.6, 200), turning a quarter turn with each morph while the whole mark turns slowly.

  part0, played once (1 s): the mark pops in on the fast spatial spring (0.6, 800) and turns into place on the
         default one (0.8, 380), its outline settling from a soft burst into the cookie; the spiral draws itself
         (emphasized decelerate), the pupil pops, and the wordmark fades in and rises, letter after letter.
  part1, looped (3.25 s): cookie -> soft burst -> pentagon -> sunny -> 4-sided cookie -> cookie, five morphs. Five
         quarter turns and a slow 270-degree turn make two whole turns a loop, so each loop ends where the next starts.

Both parts stop at the next frame once the system asks the animation to (service.bootanim.exit=1, set by
WindowManagerService.performEnableScreen): BootAnimation::shouldStopPlayingPart is checked before every frame of a
"p" or "f" part, whatever its count (lineage-24.0). The loop is an "f" part: it fades out over 8 frames (133 ms)
instead of cutting to black. LineageOS's default animation instead ends with a "c" part (play to completion) 210
frames long at 60 fps: 3.5 s during which input is not dispatched and sys.boot_completed is not yet set.

Cost: 60 frames per second (the pop-in and the morphs at 30 looked stepped on the 60 Hz panel) on a 480x480 canvas
(44% of the top display's height: at 320 the mark looked lost), 16-colour palette PNGs, about 2 MB in all. Each part
has a trim.txt (cmds/bootanimation/FORMAT.md), so every frame is stored and uploaded only as large as what it draws:
BootAnimation keeps a looping part's textures until it ends: about 73 MB for the loop's 195 trimmed frames (180 MB
untrimmed), freed before Home draws. The launcher's entrance starts its mark where this one is (TopView.BOOT_MARK_*:
keep the two in step) and flies it to the bar.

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

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
MAKE_LOGO = os.path.join(HERE, "..", "..", "..", "branding", "hypnos", "make-logo.py")

# --hypnos
H_FPS = 60                     # the intro's pop and the morphs need every frame a 60 Hz panel shows
H_INTRO = H_FPS                # part0: 1 s, once
H_MORPH_S = 0.65               # one morph (LoadingIndicator.kt MorphIntervalMillis)
H_SHAPES = ("cookie9", "softburst", "pentagon", "sunny", "cookie4")   # the loop, back to the cookie
H_LOOP = int(round(len(H_SHAPES) * H_MORPH_S * H_FPS))               # part1: 3.25 s, 195 frames
H_LOOP_TURN = 270.0            # the slow turn a loop, on top of a quarter turn a morph: 720 degrees in all
H_FADE = 8                     # frames the loop fades over when boot completes (133 ms)
H_SIZE = 480                   # canvas, square; bootanimation centres it on each display (44% of 1080)
H_R = 126                      # the shapes' radius, px
H_CY = 201                     # the mark's centre
H_WORD_CAP = 33                # the wordmark's cap height
H_WORD_BASE = 435              # ... and its baseline
H_SS = 3                       # supersampling
H_COLOURS = 16
H_N = 720                      # outline samples

# Material 3 Expressive springs, {damping ratio, stiffness} (ExpressiveMotionTokens.kt, StandardMotionTokens.kt)
SPATIAL_FAST = (0.6, 800.0)
SPATIAL_DEFAULT = (0.8, 380.0)
STANDARD_SPATIAL_DEFAULT = (0.9, 700.0)
EFFECTS_DEFAULT = (1.0, 1600.0)
MORPH = (0.6, 200.0)           # LoadingIndicator.kt's morph spring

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
    for old in glob.glob(os.path.join(out_dir, "part*", "*")):      # the modes differ in their parts and frames
        os.remove(old)
    for d in glob.glob(os.path.join(out_dir, "part*")):
        if d != part and not os.listdir(d):
            os.rmdir(d)
    return part


def _spring(t, spec):
    """A unit-mass spring {damping ratio, stiffness} released at t = 0 (s) from 0 towards 1, at rest."""
    if t <= 0:
        return 0.0
    z, k = spec
    w = math.sqrt(k)
    if z >= 1:                                     # critically damped
        return 1 - math.exp(-w * t) * (1 + w * t)
    wd = w * math.sqrt(1 - z * z)
    return 1 - math.exp(-z * w * t) * (math.cos(wd * t) + z * w / wd * math.sin(wd * t))


def _bezier(x1, y1, x2, y2):
    """A CSS-style cubic-bezier easing."""
    def f(x):
        x = min(max(x, 0.0), 1.0)
        lo, hi = 0.0, 1.0
        for _ in range(40):
            u = (lo + hi) / 2
            bx = 3 * (1 - u) ** 2 * u * x1 + 3 * (1 - u) * u * u * x2 + u ** 3
            lo, hi = (u, hi) if bx < x else (lo, u)
        u = (lo + hi) / 2
        return 3 * (1 - u) ** 2 * u * y1 + 3 * (1 - u) * u * u * y2 + u ** 3
    return f


EMPHASIZED_DECELERATE = _bezier(0.05, 0.7, 0.1, 1.0)   # MotionTokens.kt


# ---- the shapes: each an outline radius r(theta) on H_N angles, its largest radius 1 ----------------------------
def _radial(inside):
    """The outline of a star-shaped region (inside(x, y) -> bool) as its radius at each angle."""
    out = np.empty(H_N)
    for i in range(H_N):
        th = 2 * math.pi * i / H_N
        lo, hi = 0.0, 2.0
        for _ in range(30):
            m = (lo + hi) / 2
            lo, hi = (m, hi) if inside(m * math.cos(th), m * math.sin(th)) else (lo, m)
        out[i] = lo
    return out


def _round(r, width):
    """Corners rounded: the radius smoothed along the outline (a circular Gaussian of `width` radians)."""
    if width <= 0:
        return r
    th = np.arange(H_N) * 2 * math.pi / H_N
    d = np.minimum(th, 2 * math.pi - th)
    k = np.exp(-0.5 * (d / width) ** 2)
    k /= k.sum()
    return np.real(np.fft.ifft(np.fft.fft(r) * np.fft.fft(k)))


def _polygon(n, inner=None, rot=-90.0):
    """A regular polygon (or, with inner, a star with 2n points alternating 1 and inner) as an inside test."""
    pts = []
    for i in range(n * (2 if inner else 1)):
        a = math.radians(rot) + math.pi * i / n * (1 if inner else 2)
        r = (inner if inner and i % 2 else 1.0)
        pts.append((r * math.cos(a), r * math.sin(a)))

    def inside(x, y):
        c = False
        j = len(pts) - 1
        for i in range(len(pts)):
            (xi, yi), (xj, yj) = pts[i], pts[j]
            if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
                c = not c
            j = i
        return c
    return inside


def _shapes(logo):
    th = np.arange(H_N) * 2 * math.pi / H_N
    lobes = lambda n, depth, valley: 1 - depth * (1 - np.sqrt((np.cos(n * (th + math.pi / 2) / 2) ** 2 + valley)
                                                              / (1 + valley)))
    raw = {
        "cookie9": np.array([logo.cookie_radius(t) for t in th]),          # the mark's own cookie
        "softburst": _round(_radial(_polygon(10, inner=0.78)), 0.10),
        "pentagon": _round(_radial(_polygon(5)), 0.16),
        "sunny": _round(_radial(_polygon(8, inner=0.86)), 0.05),
        "cookie4": lobes(4, 0.17, 0.10),
    }
    return {k: v / v.max() for k, v in raw.items()}


# ---- poses --------------------------------------------------------------------------------------------------------
def _pose(**kw):
    p = dict(scale=1.0, rot=0.0, a="cookie9", b="cookie9", morph=1.0, reveal=1.0, dot=1.0, words=[(1.0, 0.0)] * 6)
    p.update(kw)
    return p


def _pose_intro(t):
    words = []
    for i in range(6):
        u = t - 0.30 - 0.035 * i
        words.append((_spring(u, EFFECTS_DEFAULT), 21 * (1 - _spring(u, STANDARD_SPATIAL_DEFAULT))))
    pose = _pose(scale=_spring(t, SPATIAL_FAST), rot=-90 * (1 - _spring(t, SPATIAL_DEFAULT)),
                 a="softburst", b="cookie9", morph=_spring(t - 0.05, MORPH),
                 reveal=EMPHASIZED_DECELERATE((t - 0.08) / 0.5), dot=_spring(t - 0.32, SPATIAL_FAST), words=words)
    # the last frames settle exactly on the loop's first pose (the springs are within 1e-3 of rest by then)
    w = max(0.0, min(1.0, (t - (H_INTRO / H_FPS - 0.13)) / 0.1))
    if w > 0:
        rest = _pose()
        for key in ("scale", "rot", "morph", "reveal", "dot"):
            pose[key] += (rest[key] - pose[key]) * w
        pose["words"] = [(a + (1 - a) * w, y * (1 - w)) for a, y in pose["words"]]
    return pose


def _pose_loop(i):
    t = i / H_FPS
    m = int(t // H_MORPH_S)                         # the morph under way
    u = t - m * H_MORPH_S
    p = _spring(u, MORPH)
    if m == len(H_SHAPES) - 1:                      # the loop's last morph ends exactly at rest
        p += (1 - _spring(H_MORPH_S, MORPH)) * (u / H_MORPH_S)
    rot = 90 * (m + p) + H_LOOP_TURN * i / H_LOOP
    pupil = 1 + 0.18 * math.exp(-SPATIAL_FAST[0] * math.sqrt(SPATIAL_FAST[1]) * u) * math.sin(
        math.sqrt(SPATIAL_FAST[1]) * math.sqrt(1 - SPATIAL_FAST[0] ** 2) * u)
    return _pose(rot=rot, a=H_SHAPES[m], b=H_SHAPES[(m + 1) % len(H_SHAPES)], morph=p, dot=pupil)


# ---- drawing ------------------------------------------------------------------------------------------------------
def _draw(logo, shapes, glyphs, pose):
    n = H_SIZE * H_SS
    k = H_R * H_SS * pose["scale"]
    cx, cy = n / 2, H_CY * H_SS
    rot = math.radians(pose["rot"])
    cookie_c, spiral_c = logo.VARIANTS["dark"][:2]
    frame = Image.new("RGB", (n, n), (0, 0, 0))
    if k > 0.5:
        # the outline: the two shapes' radii mixed by the morph's progress (past 1 when the spring overshoots),
        # in the shape's own frame, then turned
        r = shapes[pose["a"]] + (shapes[pose["b"]] - shapes[pose["a"]]) * pose["morph"]
        th = np.arange(H_N) * 2 * math.pi / H_N + rot
        outline = list(zip((cx + k * r * np.cos(th)).tolist(), (cy + k * r * np.sin(th)).tolist()))
        body = Image.new("L", (n, n), 0)
        ImageDraw.Draw(body).polygon(outline, fill=255)
        ink = Image.new("L", (n, n), 0)
        d = ImageDraw.Draw(ink)
        sp = logo.spiral_points(n=540, rot=pose["rot"])
        keep = int(round(len(sp) * pose["reveal"]))
        rr = logo.SPIRAL_W / 2 * k
        for x, y in sp[len(sp) - keep:]:            # drawn from its outer end inwards
            d.ellipse([cx + x * k - rr, cy + y * k - rr, cx + x * k + rr, cy + y * k + rr], fill=255)
        dr = logo.DOT_R * pose["dot"] * k
        if dr > 0.5:
            d.ellipse([cx - dr, cy - dr, cx + dr, cy + dr], fill=255)
        frame.paste(logo.rgb(cookie_c), (0, 0), body)
        frame.paste(logo.rgb(spiral_c), (0, 0), ImageChops.multiply(ink, body))
    for (img, x0, colour), (alpha, dy) in zip(glyphs, pose["words"]):
        if alpha <= 0.002:
            continue
        mask = img.split()[3].point(lambda a: int(a * min(alpha, 1.0)))
        frame.paste(Image.new("RGB", img.size, colour),
                    (x0, int(round(H_WORD_BASE * H_SS + dy * H_SS - img.info["baseline"]))), mask)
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
        img = Image.new("RGBA", (int(math.ceil(font.getlength(ch))) + 4 * H_SS, int(em * 1.3)), (0, 0, 0, 0))
        ImageDraw.Draw(img).text((2 * H_SS, int(em)), ch, font=font, fill=(255, 255, 255, 255), anchor="ls")
        img.info["baseline"] = int(em)
        out.append((img, int(left + xs[i] - 2 * H_SS), logo.rgb(v[3] if i >= logo.ACCENT_FROM else v[2])))
    return out


def _palette(frames):
    """One palette of H_COLOURS for every frame of the loop, from a strip of a few of them side by side: a frame's own (adaptive)
    palette moved the wordmark's anti-aliased edges from one level to another between frames, a shimmer on letters
    that stand still. With one palette an unchanged pixel is the same colour in every frame."""
    strip = Image.new("RGB", (H_SIZE * len(frames), H_SIZE))
    for i, f in enumerate(frames):
        strip.paste(f, (i * H_SIZE, 0))
    return strip.quantize(colors=H_COLOURS, dither=Image.Dither.NONE)


def _save_trimmed(frame, path, palette):
    """The frame cut to what it draws (its non-black box, never empty); returns trim.txt's line, WxH+X+Y."""
    box = frame.getbbox() or (0, 0, 1, 1)
    if palette is None:
        frame.crop(box).quantize(colors=H_COLOURS, dither=Image.Dither.NONE).save(path, optimize=True)
    else:
        frame.crop(box).quantize(palette=palette, dither=Image.Dither.NONE).save(path, optimize=True)
    return "%dx%d+%d+%d" % (box[2] - box[0], box[3] - box[1], box[0], box[1])


def hypnos(out_dir):
    spec = importlib.util.spec_from_file_location("make_logo", MAKE_LOGO)
    logo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(logo)
    shapes = _shapes(logo)
    glyphs = _glyphs(logo)
    for d in glob.glob(os.path.join(out_dir, "part*")):
        for old in glob.glob(os.path.join(d, "*")):
            os.remove(old)
    # (the loop's palette: its shapes at rest and mid-morph. The intro keeps a palette per frame: its words fade in,
    # and one palette for all of it would step their fade)
    palette = _palette([_draw(logo, shapes, glyphs, _pose_loop(i)) for i in (0, H_LOOP // 6, H_LOOP // 3, H_LOOP // 2,
                                                                             2 * H_LOOP // 3, 5 * H_LOOP // 6)])
    for name, count, pose in (("part0", H_INTRO, lambda i: _pose_intro(i / H_FPS)), ("part1", H_LOOP, _pose_loop)):
        part = os.path.join(out_dir, name)
        os.makedirs(part, exist_ok=True)
        trim = [_save_trimmed(_draw(logo, shapes, glyphs, pose(i)), os.path.join(part, "%03d.png" % i),
                                palette if name == "part1" else None)
                for i in range(count)]
        with open(os.path.join(part, "trim.txt"), "w") as f:
            f.write("\n".join(trim) + "\n")
    with open(os.path.join(out_dir, "desc.txt"), "w") as f:
        f.write("%d %d %d\n" % (H_SIZE, H_SIZE, H_FPS))
        f.write("p 1 0 part0\n")                           # once; stops at the next frame on exit
        f.write("f 0 0 part1 %d\n" % H_FADE)                # looped; fades out over H_FADE frames on exit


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
