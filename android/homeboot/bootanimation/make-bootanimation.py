#!/usr/bin/env python3
"""The boot animation for the Thor: the HypnOS mark (branding/hypnos) on black, its spiral turning slowly inside the
cookie, with the "HypnOS" wordmark under it.

It is ONE looping part of type "p" (frameworks/base cmds/bootanimation/FORMAT.md): the animation stops within one
frame of the system asking it to (service.bootanim.exit=1, set by WindowManagerService.performEnableScreen), instead
of LineageOS's default, whose last part is of type "c" (play to completion) and 210 frames long at 60 fps
(vendor/lineage/bootanimation/desc.txt and bootanimation.tar): 3.5 s during which input is not dispatched and
sys.boot_completed is not yet set (WindowManagerService waits for the bootanim service to stop before enabling the
screen and calling ActivityManagerService.bootAnimationComplete()).

Kept cheap, because the boot itself needs the CPU and the GPU: 8 frames per second, 16 frames (one turn of the
spiral in 2 s), a 240x240 canvas (half the pixels per frame of the 720x160 bar it replaces), 12-colour palette PNGs
of about 4 KB each, some 65 KB in all. Only the spiral moves, so nothing jumps when the loop wraps or when the
animation stops mid-turn.

The frames are committed (part0/*.png, desc.txt), so the build needs no Python: Android.bp zips them with soong_zip.
Run this again only to change the look:

    android/homeboot/bootanimation/make-bootanimation.py --hypnos android/homeboot/bootanimation/zip

Two plainer modes remain, for a build without the brand: a short bar sweeping along a dim track (10 frames at 10 fps,
720x160), alone or under a wordmark picture that is scaled up 3x:

    android/homeboot/bootanimation/make-bootanimation.py OUT_DIR
    android/homeboot/bootanimation/make-bootanimation.py --logo LOGO.png OUT_DIR
"""
import glob
import importlib.util
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
MAKE_LOGO = os.path.join(HERE, "..", "..", "..", "branding", "hypnos", "make-logo.py")

# --hypnos
H_FPS = 8
H_FRAMES = 16                  # one turn of the spiral: 22.5 degrees a frame, 2 s a turn
H_SIZE = 240                   # canvas, square; bootanimation centres it on each display
H_MARK = 160                   # the mark's square (the cookie is 4 % smaller)
H_MARK_Y = 14
H_WORD_CAP = 18                # the wordmark's cap height
H_WORD_BASE = 214              # ... and its baseline
H_COLOURS = 12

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
    for old in glob.glob(os.path.join(part, "*.png")):      # the modes differ in their number of frames
        os.remove(old)
    return part


def hypnos(out_dir):
    spec = importlib.util.spec_from_file_location("make_logo", MAKE_LOGO)
    logo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(logo)
    part = part_dir(out_dir)
    word = logo.render_wordmark(H_WORD_CAP, "dark")
    for i in range(H_FRAMES):
        frame = Image.new("RGBA", (H_SIZE, H_SIZE), (0, 0, 0, 255))
        frame.alpha_composite(logo.render_mark(H_MARK, "dark", rot=360.0 * i / H_FRAMES),
                              ((H_SIZE - H_MARK) // 2, H_MARK_Y))
        frame.alpha_composite(word, ((H_SIZE - word.width) // 2, H_WORD_BASE - word.info["baseline"]))
        # few colours: a palette PNG is a few KB and decodes fast. No dithering: flat shapes stay flat
        frame.convert("RGB").quantize(colors=H_COLOURS, dither=Image.Dither.NONE).save(
            os.path.join(part, "%03d.png" % i), optimize=True)
    write_desc(out_dir, H_SIZE, H_SIZE, H_FPS)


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
