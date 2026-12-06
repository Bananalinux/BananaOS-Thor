#!/usr/bin/env python3
"""The HypnOS fallback colour scheme: the Material 3 dark roles from the HypnOS seed, as the launcher's Tokens.java
and the Thor menu's Theme17.java hold them (their FALLBACK; on the device the roles come from the system palette).

    pip install material-color-utilities        # Google's HCT / dynamic colour library, Python binding
    branding/hypnos/make-palette.py             # prints the roles
    branding/hypnos/make-palette.py --check     # compares them with the two Java files, and checks the wallpaper

The scheme is SchemeTonalSpot at standard contrast (0.0), dark: Android's default Monet style, so the fallback is what
a device shows whose wallpaper's dominant colour is the seed.

The wallpaper check runs the library's wallpaper colour extraction (the quantizer and scoring Android's Monet uses)
on wallpaper/hypnos-wallpaper.png: the colour it picks must have the seed's hue, within 15 degrees.
"""
import os
import re
import sys

import material_color_utilities as mcu

SEED = "#8A58EA"
# Theme17.ROLES order; surface_dim is in neither list of Tokens' older versions but is a role of both now
ROLES = ("primary", "on_primary", "primary_container", "on_primary_container",
         "secondary", "secondary_container", "on_secondary_container",
         "tertiary", "tertiary_container", "on_tertiary_container",
         "surface", "surface_dim", "surface_container_lowest", "surface_container_low",
         "surface_container", "surface_container_high", "surface_container_highest",
         "on_surface", "on_surface_variant", "outline", "outline_variant", "error", "scrim")


def scheme():
    dark = mcu.theme_from_color(SEED, contrast_level=0.0, variant=mcu.Variant.TONALSPOT).schemes.dark
    out = {}
    for role in ROLES:
        v = getattr(dark, role)
        v = v if isinstance(v, str) else mcu.hex_from_argb(v)
        out[role] = "0xFF" + v.lstrip("#").upper()[-6:]
    return out


def camel(role):
    parts = role.split("_")
    return parts[0] + "".join(p.capitalize() for p in parts[1:])


def main():
    s = scheme()
    if sys.argv[1:] == ["--check"]:
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
        tokens = open(os.path.join(root, "android/launcher/src/main/java/org/bananaos/launcher/Tokens.java")).read()
        fallback = tokens[tokens.index("public static Tokens fallback()"):]
        bad = [r for r in ROLES if not re.search(r"t\.%s = %s;" % (camel(r), s[r]), fallback)]
        theme = open(os.path.join(root, "android/thormenu/src/org/bananaos/thormenu/Theme17.java")).read()
        block = theme[theme.index("int[] FALLBACK = {"):]
        if re.findall(r"0xFF[0-9A-F]{6}", block[:block.index("};")]) != [s[r] for r in ROLES]:
            bad.append("Theme17.FALLBACK")
        if bad:
            sys.exit("not the generated scheme: " + ", ".join(bad))
        print("Tokens.fallback() and Theme17.FALLBACK are the generated scheme")
        from PIL import Image
        here = os.path.dirname(os.path.abspath(__file__))
        theme = mcu.theme_from_image(Image.open(os.path.join(here, "wallpaper", "hypnos-wallpaper.png")).convert("RGB"),
                                     0.0, mcu.Variant.TONALSPOT)
        got, want = mcu.Hct(theme.source), mcu.Hct(SEED)
        if abs((got.hue - want.hue + 180) % 360 - 180) > 15 or got.chroma < 16:
            sys.exit("the wallpaper's extracted colour %s (hue %.0f, chroma %.0f) is not the seed's hue %.0f"
                     % (theme.source, got.hue, got.chroma, want.hue))
        print("the wallpaper's extracted colour is %s (hue %.0f; the seed's is %.0f): dark primary %s"
              % (theme.source, got.hue, want.hue, theme.schemes.dark.primary))
        return
    for role in ROLES:
        print("%-26s %s" % (role, s[role]))


if __name__ == "__main__":
    main()
