#!/usr/bin/env python3
"""The boot animation for the Thor: no name or wordmark (the OS is not named yet), just a short bar sweeping left to
right along a dim track, centred on black. Once the OS has a name, a wordmark can be passed with --logo.

It is ONE looping part of type "p" (frameworks/base cmds/bootanimation/FORMAT.md): the animation stops within one
frame of the system asking it to (service.bootanim.exit=1, set by WindowManagerService.performEnableScreen), instead
of LineageOS's default, whose last part is of type "c" (play to completion) and 210 frames long at 60 fps
(vendor/lineage/bootanimation/desc.txt and bootanimation.tar): 3.5 s during which input is not dispatched and
sys.boot_completed is not yet set (WindowManagerService waits for the bootanim service to stop before enabling the
screen and calling ActivityManagerService.bootAnimationComplete()).

10 frames per second is plenty for a sweeping bar and leaves the CPU and GPU to the boot itself.

The frames are committed (part0/*.png, desc.txt), so the build needs no Python: Android.bp zips them with soong_zip.
Run this again only to change the look:

    android/homeboot/bootanimation/make-bootanimation.py android/homeboot/bootanimation/zip
    android/homeboot/bootanimation/make-bootanimation.py --logo LOGO.png android/homeboot/bootanimation/zip
"""
import os
import sys

from PIL import Image, ImageDraw

FPS = 10
FRAMES = 10                    # one sweep per second
SCALE = 3                      # 214x32 logo -> 642x96
WIDTH, HEIGHT = 720, 160       # canvas; bootanimation centres it on each display
BAR_W, BAR_H = 96, 6
BAR_Y = 132                    # with a logo: under it
TRACK_W = 480                  # without a logo: the track's width, centred on the canvas
ACCENT = (255, 222, 82)        # warm yellow, the launcher's fallback primary family
TRACK = (40, 40, 40)


def main():
    args = sys.argv[1:]
    logo = None
    if args[:1] == ["--logo"] and len(args) == 3:
        logo = Image.open(args[1]).convert("RGBA")
        logo = logo.resize((logo.width * SCALE, logo.height * SCALE), Image.NEAREST)
        args = args[2:]
    if len(args) != 1:
        sys.exit(__doc__)
    out_dir = args[0]
    part = os.path.join(out_dir, "part0")
    os.makedirs(part, exist_ok=True)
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
        # few colours: a palette PNG is a few KB and decodes fast
        frame.quantize(colors=32).save(os.path.join(part, "%03d.png" % i), optimize=True)
    with open(os.path.join(out_dir, "desc.txt"), "w") as f:
        f.write("%d %d %d\n" % (WIDTH, HEIGHT, FPS))
        # p <count 0 = loop until exit> <pause 0> <dir>: stops at the next frame once exit is requested
        f.write("p 0 0 part0\n")


if __name__ == "__main__":
    main()
