#!/usr/bin/env python3
"""BananaOS's boot animation for the Thor: the BANANAOS wordmark (ui/assets/overrides/logo@1.6x.png, scaled up with
whole-pixel steps so the pixel art stays sharp) over black, with a short bar under it sweeping left to right.

It is ONE looping part of type "p" (frameworks/base cmds/bootanimation/FORMAT.md): the animation stops within one
frame of the system asking it to (service.bootanim.exit=1, set by WindowManagerService.performEnableScreen), instead
of LineageOS's default, whose last part is of type "c" (play to completion) and 210 frames long at 60 fps
(vendor/lineage/bootanimation/desc.txt and bootanimation.tar): 3.5 s during which input is not dispatched and
sys.boot_completed is not yet set (WindowManagerService waits for the bootanim service to stop before enabling the
screen and calling ActivityManagerService.bootAnimationComplete()).

10 frames per second is plenty for a sweeping bar and leaves the CPU and GPU to the boot itself.

The frames are committed (part0/*.png, desc.txt), so the build needs no Python: Android.bp zips them with soong_zip.
Run this again only to change the look:

    android/homeboot/bootanimation/make-bootanimation.py ui/assets/overrides/logo@1.6x.png android/homeboot/bootanimation/zip
"""
import os
import sys

from PIL import Image, ImageDraw

FPS = 10
FRAMES = 10                    # one sweep per second
SCALE = 3                      # 214x32 logo -> 642x96
WIDTH, HEIGHT = 720, 160       # canvas; bootanimation centres it on each display
BAR_W, BAR_H = 96, 6
BAR_Y = 132
BANANA = (255, 222, 82)        # the wordmark's light banana tone (tools/make-logo.py LIGHT)
TRACK = (40, 40, 40)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    logo_path, out_dir = sys.argv[1], sys.argv[2]
    logo = Image.open(logo_path).convert("RGBA")
    logo = logo.resize((logo.width * SCALE, logo.height * SCALE), Image.NEAREST)
    part = os.path.join(out_dir, "part0")
    os.makedirs(part, exist_ok=True)
    lx = (WIDTH - logo.width) // 2
    ly = (BAR_Y - logo.height) // 2
    track_x0 = (WIDTH - logo.width) // 2
    track_x1 = track_x0 + logo.width
    for i in range(FRAMES):
        frame = Image.new("RGB", (WIDTH, HEIGHT), (0, 0, 0))
        frame.paste(logo, (lx, ly), logo)
        draw = ImageDraw.Draw(frame)
        draw.rectangle([track_x0, BAR_Y, track_x1 - 1, BAR_Y + BAR_H - 1], fill=TRACK)
        span = (track_x1 - track_x0) - BAR_W
        x = track_x0 + span * i // (FRAMES - 1)
        draw.rectangle([x, BAR_Y, x + BAR_W - 1, BAR_Y + BAR_H - 1], fill=BANANA)
        # few colours: a palette PNG is a few KB and decodes fast
        frame.quantize(colors=32).save(os.path.join(part, "%03d.png" % i), optimize=True)
    with open(os.path.join(out_dir, "desc.txt"), "w") as f:
        f.write("%d %d %d\n" % (WIDTH, HEIGHT, FPS))
        # p <count 0 = loop until exit> <pause 0> <dir>: stops at the next frame once exit is requested
        f.write("p 0 0 part0\n")


if __name__ == "__main__":
    main()
