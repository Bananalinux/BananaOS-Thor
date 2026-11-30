#!/usr/bin/env python3
# Mockups for the in-game menu design (docs/superpowers/specs/2026-11-30-ingame-menu-design.md): PIL drawings at the
# AYN Thor's panel sizes (top 1920x1080, bottom 1240x1080) in the Thor OLED theme's language (true black, the material
# surfaces, the accent's plate on the selection, Pixelify Sans for titles and numbers, Inter for the rest, the theme's
# own line glyphs). They are pictures of a design, not renders of code: nothing here is built yet. The game pictures are
# synthetic (no game's art). Run: python3 -I mockups.py <repo root> <out dir>
import os
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
FONTS = os.path.join(ROOT, 'ui/assets')
GLYPHS = os.path.join(ROOT, 'system/rootfs/usr/share/banana/themes/thor-oled/ui')
BW, BH, TW, TH = 1240, 1080, 1920, 1080

INK, INK2, DIM = (239, 233, 222), (170, 163, 152), (138, 132, 122)
MAT0, MAT1, MAT2, LIT, HAIR = (31, 30, 27), (20, 19, 17), (16, 15, 14), (47, 46, 42), (42, 40, 36)
ACC, ACC_INK, ACC_TOP, ACC_BOT = (240, 180, 41), (23, 18, 10), (243, 196, 87), (197, 148, 34)
DANGER = (240, 118, 124)


def font(name, size):
    p = {'pix': 'rnds/fonts/PixelifySans-Medium.ttf', 'in': 'banana/fonts/Inter-Regular.ttf',
         'inm': 'banana/fonts/Inter-Medium.ttf', 'ins': 'banana/fonts/Inter-SemiBold.ttf'}[name]
    return ImageFont.truetype(os.path.join(FONTS, p), size)


def glyph(name, size, color):
    g = Image.open(os.path.join(GLYPHS, name + '-88.png')).convert('RGBA').resize((size, size), Image.LANCZOS)
    solid = Image.new('RGBA', g.size, color + (255,))
    solid.putalpha(g.getchannel('A'))
    return solid


def material(im, box, r=22, sel=False, low=False):
    """a card in the material look: a dark gradient with a lit top line and a hairline; sel: the accent's plate"""
    x0, y0, x1, y1 = [int(v) for v in box]
    w, h = x1 - x0, y1 - y0
    grad = Image.new('RGB', (w, h))
    gd = ImageDraw.Draw(grad)
    top, bot = (ACC_TOP, ACC_BOT) if sel else ((MAT1, MAT2) if low else (MAT0, MAT2))
    for y in range(h):
        t = y / max(1, h - 1)
        gd.line([(0, y), (w, y)], fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)))
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], r, fill=255)
    im.paste(grad, (x0, y0), mask)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([x0, y0, x1 - 1, y1 - 1], r, outline=(255, 224, 140) if sel else HAIR, width=2)
    if not sel:
        d.line([(x0 + r, y0 + 2), (x1 - r, y0 + 2)], fill=LIT, width=2)


def ring(im, box, r=24):
    ImageDraw.Draw(im).rounded_rectangle([box[0] - 7, box[1] - 7, box[2] + 6, box[3] + 6], r + 6, outline=ACC, width=4)


def text(im, xy, s, f, color, anchor='la'):
    ImageDraw.Draw(im).text(xy, s, font=f, fill=color, anchor=anchor)


def chip(im, x, y, key, label, right=False):
    """a hint pill: a key shaped like the Thor's button, then its words"""
    f, fk = font('inm', 34), font('pix', 30)
    d = ImageDraw.Draw(im)
    tw = d.textlength(label, font=f)
    kw = 56 if len(key) == 1 else int(d.textlength(key, font=font('inm', 24))) + 36
    w = int(kw + tw + 52)
    if right:
        x -= w
    material(im, (x, y, x + w, y + 70), r=35, low=True)
    d.rounded_rectangle([x + 10, y + 7, x + 10 + kw, y + 63], 28, fill=(255, 250, 240))
    text(im, (x + 10 + kw / 2, y + 35), key, fk if len(key) == 1 else font('inm', 24), (20, 19, 18), 'mm')
    text(im, (x + kw + 28, y + 35), label, f, INK, 'lm')
    return w


def game_top(kind='gba', paused=True):
    """a synthetic game picture for the top panel (a made-up scene, nothing from a real game)"""
    im = Image.new('RGB', (TW, TH), (0, 0, 0))
    d = ImageDraw.Draw(im)
    if kind == '3ds':
        gx0, gx1 = 360, 1560
    else:
        gx0, gx1 = 240, 1680  # 4:3-ish pillarbox, black bars at the sides
    for y in range(TH):
        t = y / TH
        d.line([(gx0, y), (gx1, y)], fill=(int(60 + 90 * t), int(110 + 80 * t), int(190 - 40 * t)))
    for i, (cx, h, c) in enumerate([(500, 380, (46, 120, 70)), (1000, 460, (36, 100, 60)), (1450, 340, (52, 130, 78))]):
        d.ellipse([cx - 520, TH - h, cx + 520, TH + h], fill=c)
    d.rectangle([gx0, TH - 140, gx1, TH], fill=(120, 84, 48))
    for x in range(gx0, gx1, 96):
        d.rectangle([x, TH - 140, x + 90, TH - 132], fill=(150, 108, 64))
    d.ellipse([gx1 - 360, 120, gx1 - 200, 280], fill=(255, 230, 150))
    d.rectangle([880, TH - 300, 960, TH - 140], fill=(240, 200, 60))
    d.ellipse([870, TH - 360, 970, TH - 270], fill=(250, 210, 80))
    text(im, ((gx0 + gx1) / 2, 150), 'PEEL QUEST', font('pix', 120), (255, 245, 210), 'mm')
    if paused:
        # the game stopped under the menu: its picture kept as it was, nothing of the menu drawn on this panel
        pass
    return im


def header(im, title, sub):
    text(im, (64, 44), title, font('pix', 52), INK)
    text(im, (64, 112), sub, font('in', 28), INK2)
    text(im, (BW - 64, 50), '14:32', font('pix', 44), INK, 'ra')
    bat = glyph('battery', 34, INK2)
    im.paste(bat, (BW - 64 - 150, 120 - 4), bat)
    text(im, (BW - 64, 117), '78 %', font('in', 28), INK2, 'ra')


TABS = ['Game', 'States', 'Cheats', 'mGBA', 'System']


def tabs(im, sel, labels=TABS, y=176):
    d = ImageDraw.Draw(im)
    f = font('inm', 34)
    # L and R keys at the ends, the tabs between, the chosen one in the accent with a short underline (not a bar)
    for x, k in ((64, 'L'), (BW - 64 - 56, 'R')):
        d.rounded_rectangle([x, y, x + 56, y + 52], 14, fill=(255, 250, 240))
        text(im, (x + 28, y + 26), k, font('pix', 30), (20, 19, 18), 'mm')
    widths = [d.textlength(s, font=f) for s in labels]
    gap = (BW - 2 * 150 - sum(widths)) / (len(labels) - 1)
    x = 150
    for i, s in enumerate(labels):
        c = ACC if i == sel else (DIM if s == 'Cheats' and sel != i and False else INK2)
        text(im, (x, y + 26), s, f, c, 'lm')
        if i == sel:
            d.rounded_rectangle([x, y + 54, x + widths[i], y + 60], 3, fill=ACC)
        x += widths[i] + gap
    d.line([(64, y + 76), (BW - 64, y + 76)], fill=HAIR, width=2)


def tile(im, box, icon, label, sub=None, sel=False, danger=False, big=False):
    material(im, box, sel=sel)
    if sel:
        ring(im, box)
    x0, y0, x1, y1 = box
    ink = ACC_INK if sel else (DANGER if danger else INK)
    gs = 64 if big else 52
    g = glyph(icon, gs, ACC_INK if sel else (DANGER if danger else ACC))
    if big:
        im.paste(g, (int(x0 + 40), int((y0 + y1) / 2 - gs / 2)), g)
        text(im, (x0 + 40 + gs + 28, (y0 + y1) / 2 - (18 if sub else 0)), label, font('ins', 44), ink, 'lm')
        if sub:
            text(im, (x0 + 40 + gs + 28, (y0 + y1) / 2 + 30), sub, font('in', 28), (60, 46, 20) if sel else INK2, 'lm')
    else:
        im.paste(g, (int((x0 + x1) / 2 - gs / 2), int(y0 + 20)), g)
        text(im, ((x0 + x1) / 2, y0 + 20 + gs + 30), label, font('inm', 32), ink, 'mm')
        if sub:
            text(im, ((x0 + x1) / 2, y0 + 20 + gs + 66), sub, font('in', 24), (60, 46, 20) if sel else INK2, 'mm')


def slot_pic(w, h, seed):
    """a small picture of a save state (the emulator's own thumbnail where it makes one; synthetic here)"""
    im = game_top(paused=False).crop((240, 0, 1680, 1080)).resize((w, h), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    d.rectangle([int(w * (0.2 + 0.12 * seed)), int(h * 0.55), int(w * (0.26 + 0.12 * seed)), int(h * 0.75)], fill=(200, 60, 60))
    return im


def slot(im, box, n, when, sel=False, empty=False, label=None):
    x0, y0, x1, y1 = box
    material(im, box, r=18, sel=False, low=True)
    if sel:
        ring(im, box, r=18)
    pw, ph = int(x1 - x0 - 20), int((x1 - x0 - 20) * 2 / 3)
    if empty:
        ImageDraw.Draw(im).rounded_rectangle([x0 + 10, y0 + 10, x0 + 10 + pw, y0 + 10 + ph], 10, outline=HAIR, width=2)
        text(im, ((x0 + x1) / 2, y0 + 10 + ph / 2), 'Empty', font('in', 24), DIM, 'mm')
    else:
        p = slot_pic(pw, ph, n % 5)
        mask = Image.new('L', p.size, 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, pw - 1, ph - 1], 10, fill=255)
        im.paste(p, (int(x0 + 10), int(y0 + 10)), mask)
    text(im, (x0 + 14, y1 - 22), label or str(n), font('pix', 30), ACC if sel else INK, 'lm')
    text(im, (x1 - 14, y1 - 22), when, font('in', 22), INK2, 'rm')


def foot(im, items):
    x = 64
    for k, l in items[:-1]:
        x += chip(im, x, BH - 100, k, l) + 20
    k, l = items[-1]
    chip(im, BW - 64, BH - 100, k, l, right=True)


def slider(im, box, label, value, frac, icon, sel=False):
    """a slider for OLED: a thin accent fill on a dark track (never a wide bright bar), the number beside it"""
    x0, y0, x1, y1 = box
    material(im, box, r=20, low=not sel)
    if sel:
        ring(im, box, r=20)
    g = glyph(icon, 40, ACC if sel else INK2)
    im.paste(g, (int(x0 + 24), int((y0 + y1) / 2 - 20)), g)
    text(im, (x0 + 84, (y0 + y1) / 2), label, font('inm', 32), INK, 'lm')
    tx0, tx1, ty = x0 + 400, x1 - 150, (y0 + y1) / 2
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([tx0, ty - 4, tx1, ty + 4], 4, fill=(35, 33, 30))
    d.rounded_rectangle([tx0, ty - 4, tx0 + (tx1 - tx0) * frac, ty + 4], 4, fill=ACC if sel else (150, 116, 40))
    cx = tx0 + (tx1 - tx0) * frac
    d.ellipse([cx - 14, ty - 14, cx + 14, ty + 14], fill=ACC if sel else (150, 116, 40))
    text(im, (x1 - 28, ty), value, font('pix', 34), INK, 'rm')


# ---- approach B (recommended): the game menu, tabs on the bottom panel ------------------------------------------------
def b_game(sel_tile=0):
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest', 'Game Boy Advance  ·  RetroArch, mGBA  ·  paused')
    tabs(im, 0)
    y = 290
    tile(im, (64, y, BW - 64, y + 132), 'play', 'Resume', 'Back to the game', sel=sel_tile == 0, big=True)
    y += 160
    w = (BW - 128 - 3 * 24) / 4
    for i, (ic, l, s, dg) in enumerate([('save', 'Save', 'Slot 3', False), ('load', 'Load', 'Slot 3', False),
                                         ('restart', 'Restart', None, False), ('quit', 'Quit', 'Spot kept', True)]):
        x = 64 + i * (w + 24)
        tile(im, (x, y, x + w, y + 190), ic, l, s, sel=sel_tile == i + 1, danger=dg)
    y += 220
    text(im, (64, y + 10), 'Slot', font('in', 26), INK2, 'lm')
    text(im, (BW - 64, y + 10), 'L2 / R2 change the slot', font('in', 24), DIM, 'rm')
    y += 34
    sw = (BW - 128 - 5 * 16) / 6
    slots = [('Auto', '14:05'), ('1', 'Mon'), ('2', 'Tue'), ('3', '14:20'), ('4', ''), ('Undo', '14:28')]
    for i, (n, when) in enumerate(slots):
        x = 64 + i * (sw + 16)
        slot(im, (x, y, x + sw, y + sw * 2 / 3 + 64), i, when, sel=n == '3', empty=n == '4', label=n)
    foot(im, [('B', 'Resume'), ('A', 'Choose')])
    return im


def b_states():
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest', 'Save states  ·  A loads, X saves over, Y deletes')
    tabs(im, 1)
    cols, gap = 4, 20
    sw = (BW - 128 - (cols - 1) * gap) / cols
    sh = sw * 2 / 3 + 64
    items = [('Auto', 'Today 14:05'), ('Undo', 'Before load'), ('1', 'Mon 21:12'), ('2', 'Tue 08:40'),
             ('3', 'Today 14:20'), ('4', ''), ('5', ''), ('6', '')]
    for i, (n, when) in enumerate(items):
        r, c = divmod(i, cols)
        x, y = 64 + c * (sw + gap), 296 + r * (sh + 28)
        slot(im, (x, y, x + sw, y + sh), i, when.split(' ')[-1] if when else '', sel=n == '3', empty=not when, label=n)
    y = 296 + 2 * (sh + 28) + 10
    material(im, (64, y, BW - 64, y + 120), low=True)
    text(im, (100, y + 40), 'Slot 3  ·  saved today 14:20, 47 min into the game', font('inm', 30), INK, 'lm')
    text(im, (100, y + 84), 'Loading keeps the game as it is now in Undo first.', font('in', 26), INK2, 'lm')
    foot(im, [('B', 'Back'), ('X', 'Save here'), ('A', 'Load')])
    return im


def b_cheats():
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest', 'Cheats  ·  from the cheats work (placeholder)')
    tabs(im, 2)
    rows = [('Infinite health', True), ('Max money', False), ('Walk through walls', False), ('All items', True)]
    y = 300
    for i, (n, on) in enumerate(rows):
        box = (64, y, BW - 64, y + 104)
        material(im, box, low=i != 1)
        if i == 1:
            ring(im, box)
        text(im, (104, y + 52), n, font('inm', 34), INK, 'lm')
        d = ImageDraw.Draw(im)
        sx = BW - 64 - 140
        d.rounded_rectangle([sx, y + 32, sx + 84, y + 72], 20, fill=(150, 116, 40) if on else (35, 33, 30))
        d.ellipse([sx + (48 if on else 4), y + 36, sx + (80 if on else 36), y + 68], fill=INK if on else INK2)
        y += 124
    material(im, (64, y + 10, BW - 64, y + 130), low=True)
    text(im, (100, y + 50), 'This page is the cheats work\'s: the menu gives it the tab,', font('in', 26), INK2, 'lm')
    text(im, (100, y + 92), 'the game and the emulator; it fills the rows and turns them on.', font('in', 26), INK2, 'lm')
    foot(im, [('B', 'Back'), ('A', 'Turn on / off')])
    return im


def b_emulator_3ds():
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest 3D', 'Nintendo 3DS  ·  AzaharPlus  ·  paused')
    tabs(im, 3, labels=['Game', 'States', 'Cheats', '3DS screen', 'System'])
    rows = [('For', 'This game'), ('Internal resolution', '3x'), ('Screen layout', 'Separate windows'),
            ('Swap screens', 'Off'), ('Aspect ratio', 'Default')]
    y = 296
    for i, (n, v) in enumerate(rows):
        box = (64, y, BW - 64, y + 96)
        material(im, box, low=i != 1)
        if i == 1:
            ring(im, box)
        text(im, (104, y + 48), n, font('inm', 32), INK, 'lm')
        text(im, (BW - 104, y + 48), '‹  ' + v + '  ›' if i == 1 else v, font('in', 30), ACC if i == 1 else INK2, 'rm')
        y += 112
    text(im, (64, y + 20), 'Changes apply at once (AzaharPlus reads them again; the game goes on).', font('in', 24), DIM, 'lm')
    foot(im, [('B', 'Back'), ('A', 'Change')])
    return im


def b_system():
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest', 'System  ·  changes apply at once')
    tabs(im, 4)
    y = 296
    for i, (l, v, f, ic) in enumerate([('Top screen', '62 %', 0.62, 'sun'), ('Bottom screen', '40 %', 0.40, 'sun'),
                                        ('Volume', '50 %', 0.5, 'speaker')]):
        slider(im, (64, y, BW - 64, y + 80), l, v, f, ic, sel=i == 0)
        y += 94
    y += 10
    w = (BW - 128 - 2 * 24) / 3
    tl = [('rocket', 'Game mode', 'Balanced'), ('fast', 'Refresh rate', '120 Hz'), ('fan', 'Fan', 'Auto'),
          ('wifi', 'Wi-Fi', 'On'), ('camera', 'Screenshot', 'Both screens'), ('power', 'Power off', 'Saves first')]
    for i, (ic, l, s) in enumerate(tl):
        r, c = divmod(i, 3)
        x, yy = 64 + c * (w + 24), y + r * 178
        tile(im, (x, yy, x + w, yy + 160), ic, l, s)
    foot(im, [('B', 'Back'), ('A', 'Change')])
    return im


# ---- approach A: the quick menu made a game sheet, one page ----------------------------------------------------------
def a_sheet():
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    header(im, 'Peel Quest', 'RetroArch, mGBA  ·  paused')
    y = 176
    w = (BW - 128 - 4 * 18) / 5
    for i, (ic, l, dg) in enumerate([('play', 'Resume', False), ('save', 'Save', False), ('load', 'Load', False),
                                      ('restart', 'Restart', False), ('quit', 'Quit', True)]):
        x = 64 + i * (w + 18)
        tile(im, (x, y, x + w, y + 170), ic, l, None, sel=i == 1, danger=dg)
    y += 196
    sw = (BW - 128 - 5 * 14) / 6
    for i, (n, when) in enumerate([('Auto', '14:05'), ('1', 'Mon'), ('2', 'Tue'), ('3', '14:20'), ('4', ''), ('Undo', '14:28')]):
        x = 64 + i * (sw + 14)
        slot(im, (x, y, x + sw, y + sw * 2 / 3 + 56), i, when, sel=n == '3', empty=n == '4', label=n)
    y += sw * 2 / 3 + 80
    for i, (l, v, f, ic) in enumerate([('Brightness', '62 %', 0.62, 'sun'), ('Volume', '50 %', 0.5, 'speaker')]):
        slider(im, (64, y, BW - 64, y + 76), l, v, f, ic)
        y += 90
    w3 = (BW - 128 - 3 * 18) / 4
    for i, (ic, l) in enumerate([('list', 'Cheats'), ('sliders', 'mGBA'), ('fast', 'Fast'), ('menu', 'More')]):
        x = 64 + i * (w3 + 18)
        tile(im, (x, y + 6, x + w3, y + 150), ic, l)
    foot(im, [('B', 'Resume'), ('A', 'Choose')])
    return im


# ---- approach C: a slim action bar, the emulators' own menus behind it -----------------------------------------------
def c_bar(under):
    im = under.copy()
    # (what the bottom panel had - a DS game's bottom screen - dimmed under the bar, which takes its lower part only)
    im = Image.blend(im, Image.new('RGB', im.size, (0, 0, 0)), 0.6)
    y0 = BH - 300
    ImageDraw.Draw(im).rectangle([0, y0, BW, BH], fill=(0, 0, 0))
    material(im, (32, y0 + 20, BW - 32, BH - 32), r=36)
    items = [('save', 'Save'), ('load', 'Load'), ('fast', 'Fast'), ('camera', 'Shot'), ('menu', 'Emulator menu'),
             ('sliders', 'Quick'), ('quit', 'Quit')]
    w = (BW - 64 - 40) / len(items)
    for i, (ic, l) in enumerate(items):
        cx = 52 + w * i + w / 2
        if i == 4:
            ImageDraw.Draw(im).ellipse([cx - 62, y0 + 56, cx + 62, y0 + 180], fill=ACC)
        g = glyph(ic, 60, ACC_INK if i == 4 else (DANGER if ic == 'quit' else INK))
        im.paste(g, (int(cx - 30), int(y0 + 88)), g)
        text(im, (cx, y0 + 214), l if i != 4 else 'Emulator', font('inm', 26), ACC if i == 4 else INK2, 'mm')
    text(im, (BW / 2, y0 + 250), 'Emulator: opens the emulator\'s own menu (RetroArch, DraStic, PPSSPP...)', font('in', 22), DIM, 'mm')
    return im


def ds_bottom():
    """a synthetic DS bottom screen (touch menu of a made-up game), scaled to the bottom panel"""
    im = Image.new('RGB', (BW, BH), (0, 0, 0))
    d = ImageDraw.Draw(im)
    gx0, gw = (BW - 1440 * BH // 1080) // 2, 1440 * BH // 1080
    d.rectangle([max(0, gx0), 0, min(BW, gx0 + gw), BH], fill=(40, 60, 110))
    for i in range(4):
        d.rounded_rectangle([200, 160 + i * 200, BW - 200, 300 + i * 200], 30, fill=(70, 100, 170))
        text(im, (BW / 2, 230 + i * 200), ['ITEMS', 'MAP', 'TEAM', 'SAVE'][i], font('pix', 64), (230, 240, 255), 'mm')
    return im


def device(top, bottom, path, note=None):
    """both panels as the Thor holds them: the top over the bottom, at half size, on a dark shell"""
    s = 0.5
    t = top.resize((int(TW * s), int(TH * s)), Image.LANCZOS)
    b = bottom.resize((int(BW * s), int(BH * s)), Image.LANCZOS)
    W, H = t.width + 80, t.height + b.height + 140
    im = Image.new('RGB', (W, H), (24, 24, 26))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([20, 20, W - 21, 40 + t.height + 20], 30, fill=(8, 8, 9))
    im.paste(t, (40, 40))
    bx = (W - b.width) // 2
    d.rounded_rectangle([bx - 20, 80 + t.height, bx + b.width + 20, H - 20], 30, fill=(8, 8, 9))
    im.paste(b, (bx, 100 + t.height))
    if note:
        text(im, (40, 80 + t.height + 10), note, font('in', 20), (150, 150, 150))
    im.save(path)


top = game_top()
shots = {
    'B-game': b_game(), 'B-states': b_states(), 'B-cheats': b_cheats(), 'B-3ds-screen': b_emulator_3ds(),
    'B-system': b_system(), 'A-sheet': a_sheet(), 'C-bar': c_bar(ds_bottom()),
}
for k, v in shots.items():
    v.save(os.path.join(OUT, k + '-bottom.png'))
device(top, shots['B-game'], os.path.join(OUT, 'B-device.png'), 'top: the game, stopped, untouched')
device(top, shots['A-sheet'], os.path.join(OUT, 'A-device.png'), 'top: the game, untouched')
device(game_top('3ds'), shots['C-bar'], os.path.join(OUT, 'C-device.png'), 'top: the game, still running')
print('wrote', len(shots) + 3, 'pictures to', OUT)
