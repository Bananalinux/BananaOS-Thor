# HypnOS logo

The mark is a spiral around a dot, inside a nine-lobed scalloped "cookie" in the Material 3 Expressive shape
language. The spiral says "hypnotise"; with the dot it also reads as an eye. It is drawn in two flat colours, with
no gradient and no outline. The design is original to this project.

Every file here except this one is written by `make-logo.py` (Python 3 with Pillow; fontTools and the Inter font
for the lockup). Change the script and run it again; don't edit the outputs.

    branding/hypnos/make-logo.py                 # rewrite the assets
    branding/hypnos/make-logo.py --previews DIR  # also render presentation sheets to DIR
    branding/hypnos/make-palette.py --check      # the UI's fallback scheme and the wallpaper still match the seed

## Files

| File | What |
|------|------|
| `mark/hypnos-mark-{dark,light,white,black}.svg` | The mark, 1024x1024 viewBox |
| `mark/hypnos-mark-{variant}-{48,96,192,512,1024}.png` | The same on transparent, 4 % margin |
| `lockup/hypnos-lockup-{variant}.svg` | Mark and wordmark side by side; the wordmark is outlines, no font needed |
| `lockup/hypnos-lockup-{variant}@2x.png` | The lockup 192 px high (2x of 96), on transparent |
| `wallpaper/hypnos-wallpaper.png` | The default wallpaper, 1920x1080 (copied to `android/branding/`) |

Variants: **dark** is for dark backgrounds and is the primary one (the OS is dark by default). **light** is for
light backgrounds. **white** and **black** are one-colour glyphs with the spiral and dot cut out, for the places
that allow one colour only (a notification-style icon, an engraving, a watermark).

The script also writes the launcher's icon (`android/launcher/src/main/res/drawable/icon.xml`), and the boot
animation is drawn from it (`android/homeboot/bootanimation/make-bootanimation.py --hypnos`).

## Colours

The seed is **trance violet, `#8A58EA`**. The logo uses tones of that one hue (OKLCH hue 295°, each tone at the
highest chroma sRGB can show):

| Tone | Hex | Used for |
|------|-----|----------|
| 20 | `#430088` | spiral and dot of the dark variant; the round app icon's disc |
| 40 | `#733CCD` | cookie of the light variant; "OS" in the light lockup |
| 50 | `#8A58EA` | the seed |
| 80 | `#CDBDFF` | cookie of the dark variant; "OS" in the dark lockup |
| 98 | `#FAF9FF` | spiral and dot of the light variant |

Other tones, for related artwork: 10 `#280058`, 30 `#5C1BB1`, 60 `#A177FF`, 70 `#B69BFF`, 90 `#E5DEFF`,
95 `#F2EFFF`. The wordmark's "Hypn" is `#E7E0EC` on dark and `#1D1B20` on light.

Contrast (WCAG):

| Pair | Ratio |
|------|-------|
| dark variant's cookie on black | 12.3:1 |
| dark variant's cookie on a dark surface `#141218` | 10.9:1 |
| dark variant's spiral on its cookie | 7.7:1 |
| light variant's cookie on a light surface `#FDF7FF` | 6.1:1 |
| light variant's spiral on its cookie | 6.2:1 |

The interface's colours are a separate, softer scheme from the same seed: Material 3 SchemeTonalSpot, dark
(`make-palette.py`; primary `#D2BCFD`, surface `#151218`). The launcher and the Thor menu use it where there is no
system palette.

## Wordmark

"HypnOS" in Inter SemiBold (SIL Open Font License), tracked in by 2 % of the type size, "OS" in the accent colour.
In the lockup its cap height is 52 % of the cookie's diameter, it is centred on the mark, and it starts 30 % of the
cookie's diameter to the right of the cookie. Write the name "HypnOS" in text, with a capital H, O and S.

## Clear space and minimum size

- **Clear space:** keep a quarter of the cookie's diameter free on every side of the mark or lockup. The PNGs'
  own 4 % margin is not the clear space.
- **Minimum size:** the mark 32 px (or 6 mm in print); 48 px wherever there is room. Below 32 px the gap between
  the spiral and the dot closes up. The lockup 24 px high.
- **As an app icon:** the dark variant at 74 % of a tone-20 disc (`icon.xml`), so that it survives a round mask.

## Do

- Use the dark variant on black and dark surfaces, and the light variant on white and light surfaces.
- Use the white or black glyph when only one colour is available, or on a photograph or a busy background.
- Scale it uniformly, from the SVG when you can.
- Turn the spiral, and only the spiral, when it has to move (the boot animation does: one turn in 2 s).

## Don't

- Don't recolour it outside the tones above, add a gradient, a shadow, a glow or an outline.
- Don't change the spiral's weight or number of turns, or remove the dot or the cookie.
- Don't rotate the cookie, stretch it or crop it (the wallpaper's oversized, cropped mark is the one exception).
- Don't put the dark variant on a light background, or the reverse.
- Don't set the wordmark in another typeface, or bundle a font that isn't free to redistribute.
- Don't place it beside another project's logo in a way that suggests that project endorses HypnOS.
