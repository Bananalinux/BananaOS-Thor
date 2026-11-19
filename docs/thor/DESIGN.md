# The Thor repository's look

Every picture on the [README](../../README.md) is drawn in the look of the menu's own theme for the AYN Thor,
**Thor OLED** (`system/rootfs/usr/share/banana/themes/thor-oled.json`). Nothing here is a second design: the tokens
below are read from that file by [`tools/make-thor-readme-art.py`](../../tools/make-thor-readme-art.py) each time it
runs, so a change to the theme changes the pictures the next time they are made.

`tools/make-thor-readme-art.py --tokens` prints them as JSON.

## Principles (the theme's own)

- **True black.** The OLED panels' pixels stay off around every card, so the picture's background is `#000000`, not
  a near-black.
- **One material.** Every card, pill and the Thor's body is the same dark gradient with a lit line along its top and
  a 2 px hairline round it. Cards carry the LCD's dot texture (`thor-oled/dots.png`, a dot every 8 px).
- **Colour only where it means something.** The accent's plate marks the selected or main thing (the Alpha tag, a
  card's icon). Everything else is warm greys. The games' own art brings the rest of the colour.
- **Pixelify Sans for names, titles and numbers; Inter for everything else.** As the menu does.

## Colours

| Token | Value | Theme var | Used for |
|---|---|---|---|
| black | `#000000` | `colors.screenBg` | every picture's background, the screens' glass |
| ink | `#efe9de` | `ink` | titles, numbers, pill labels |
| ink2 | `#aaa398` | `ink2` | captions, card text, stat labels |
| muted | `#8a847a` | `muted` | (counts, quiet text) |
| raised / raised2 | `#181715` / `#23211e` | `raised`, `raised2` | the Thor's sticks, d-pad and keys, tracks |
| hair / hair2 | `#efe9de` at 8 % / 14 % | `hair`, `hair2` | the hairline round the material; round the screens |
| material | lit `#2f2e2a`, top `#1f1e1b`, middle `#141311` (70 %), low `#100f0e` | `matLit`, `mat0`, `mat1`, `mat2` | cards, pills, the Thor's lid and base |
| card lit line | `#2f2e2a`, 2 px | `cardLit`, `cardLitPx` | the top edge of a card |
| dots | `#fffaf0` at 4 % | `colors.dots` | the cards' LCD texture |
| accent (Banana) | `#f0b429` | the `yellow` accent (`ui/rnds/RndsUI.cpp`) | the plate, the nav pills' icons |
| accent ink | `#17120a` | `accents.yellow.ink` | text and icons on the plate |
| plate | lit lip `#f8da96` (3 px), top `#f3c250`, accent at 38 %, bottom `#c59422`, low lip `#a57c1d` (6 px) | `pLit`, `pTop`, `pMid`, `pAt`, `pBot`, `pLow`, `pLitPx`, `pLowPx` | the Alpha tag, a card's icon square |
| key cap | `#fffaf0` -> `#f9f4e9` (38 %) -> `#efe9de`, glyph `#141312` | `kTop`, `kMid`, `kBot`, `kInk` | (the menu's button hints) |
| logo chip | box `#262219`, BANANA `#f0b429`, OS `#f4f1e8` | the status bar's chip | the BANANAOS chip |
| fav / ok | `#f27fb2` / `#4cc38a` | `fav`, `ok` | (not used in the pictures yet) |

The plate's colours are worked out the way the theme does it: `pTop = mix(accent, white, 0.18)`,
`pBot = mix(accent, black, 0.18)`, `pLit = mix(pTop, white, 0.4)`, `pLow = mix(pBot, black, 0.16)`.

The themes card draws the four Thor themes from their own files (`thor-purple.json`, `thor-rainbow.json`,
`thor-white.json` extend `thor-oled.json`): each one's material and plate.

## Type

| Role | Font | Size in the pictures (design px) |
|---|---|---|
| Title (hero) | Pixelify Sans Regular (`ui/assets/rnds/fonts/PixelifySans-Regular.ttf`) | 92 |
| Card title | Pixelify Sans Regular | 46 |
| Stat number | Pixelify Sans Regular | 64 (the theme's `stat`, `big` 64) |
| Caption, stat label, card text | Inter Regular (`ui/assets/banana/fonts/Inter-Regular.ttf`) | 34 / 30 / 30 |
| Pill and tag labels | Inter Medium (`Inter-Medium.ttf`) | 28-30 |
| BANANAOS chip | Pixelify Sans Regular | 34 at a 58 px chip (the status bar's) |

Sentence case everywhere; no all-caps labels except the chip's BANANAOS, which is the logo.

## Shapes

| Shape | Radius (design px) | From |
|---|---|---|
| Card | 32 | `card` |
| Plate (tile) | 48 | `tile` |
| Window in a card (the screenshot) | 16 | the selected tile's black window |
| Cover | 24 | the top screen's cover |
| Pill | 36 at 72 high (round ends) | `pill` |
| Key cap | 24 at 48 (round) | `key` |
| Logo chip | 13 at 58 | `statusbar` |

## The pictures

| File | Size | What |
|---|---|---|
| `hero.webp` | 1600x900 | the README's first picture: the chip, a caption, the title, three stats (the theme's home layout on the top screen), the Thor on the right with the top screen's own colours as a soft light behind it |
| `social-preview.png` | 1280x640 | the same for GitHub's social preview (PNG, under 1 MB) |
| `nav-*.webp` | 72 px high | the pills under the hero: the bottom screen's hint pill, an accent line icon where the key would be; each links to a section |
| `card-*.webp` | 960x640 | the highlights: a card with a crop of a screenshot in its window, the icon on the plate, title and two lines |
| `shot-*.webp` | about 1000 wide | each screenshot pair in the Thor, the top screen above the bottom one at their real sizes against each other (a bottom pixel is 0.875 of a top one) |

The Thor's frame is the material too: the lid and base with the lit line and hairline, the screens as black glass
with a hairline, the sticks, d-pad and face buttons in `raised2` -> `mat2` with the theme's own key glyphs.

## Making them again

1. Take the grabs on the Thor (both screens, for each name in `SHOTS` in the tool): `grim -o DSI-2 <name>-top.png`
   (1920x1080) and `grim -o DSI-1 <name>-bot.png` (1240x1080), with `XDG_RUNTIME_DIR=/var/run/0-runtime-dir
   WAYLAND_DISPLAY=wayland-1`. Check each for private data (account names, Wi-Fi names, file names) first.
2. `tools/make-thor-readme-art.py <grabs dir> docs/thor`
3. The same grabs and the same theme give the same bytes (Pillow 13, libwebp 1.6 here).

The highlight cards crop fixed areas of the grabs (`CARDS` in the tool), which follow the theme's layout: if the
layout moves, move the crop boxes with it.
