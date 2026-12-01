#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The systems' cards: each picture tools/system-icons/map.tsv names, from libretro's "Systematic" icon set (the .ico
files of the owner's "Emulation images" zip, 2026-12-01), framed as a 384 x 384 card - a dark rounded frame with a light
edge, the system's name on a top band, the picture in a window on a grey gradient, the maker and the year at the foot -
in ui/assets/rnds/icons/sys/, and ui/assets/rnds/systems.cfg gets its section of lines between the two markers below
(each system keeps the accent colour its earlier line gave it). Run again after changing map.tsv or the set.

    python3 -I tools/system-icons/make-icons.py <the zip, or the folder it was unpacked into> [--preview <dir>]
    python3 -I tools/system-icons/make-icons.py --cfg      # systems.cfg's section alone, without the set

--cfg writes systems.cfg's section again from map.tsv as the cards already are (after tools/import-rnds.sh, or an
accent changed above it); it refuses a changed year, which the cards print: that needs the whole run, with the set.

Each card also gets its small variant, sys/small/<file>.png (the window and the picture, no words: banana-ui draws it
wherever a card would be drawn under 100 px, where the words don't read), and its line in systems.cfg carries the
system's year (year=NNNN: sys.year in the themes, the menu's one source of systems' years). --preview also writes, in
<dir>: sheet.png (every card) and small-sheet.png (every small variant), for a look; they don't go into the build.

The card's look is our own drawing in the manner of the "SNES mini" theme's system cards (no part of that theme is
used). Words: Creato Display (ui/assets/rnds/fonts, SIL OFL 1.1): the name in Black, the maker in Medium, the year in
Bold; names and makers are the menu's own (etc/banana/systems.conf, the Thor's board/thor/systems.conf), map.tsv's
only for a card neither lists. Needs ImageMagick 7 (magick). The zip is read as data: its files are only converted,
never run. The same set gives the same files (no dates or metadata in them)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "ui/assets/rnds/icons/sys")
CFG = os.path.join(ROOT, "ui/assets/rnds/systems.cfg")
FONTS = os.path.join(ROOT, "ui/assets/rnds/fonts")
ICONS = os.path.join(ROOT, "ui/assets/rnds/icons")   # the menu's own pixel icons (@<file> in map.tsv)
# the menu's systems: the RG DS's list, then the Thor's (a system both list: the RG DS's words, which are the same)
SYSTEMS = [os.path.join(ROOT, "system/rootfs/etc/banana/systems.conf"), os.path.join(ROOT, "buildroot/board/thor/systems.conf")]
BEGIN = "# --- the systems' pictures (tools/system-icons/make-icons.py; libretro Systematic, CC BY 4.0) ---"
END = "# --- end of the systems' pictures ---"
# our section of systems.cfg, the lines between the two markers (group 1)
SECTION = re.compile(r"\n?" + re.escape(BEGIN) + r"(.*?)" + re.escape(END) + r"\n?", re.S)
SIZE = 256
# changes made to a picture (CC BY: noted in THIRD_PARTY.md): the set's only DS device, "DS Decrypted", has a
# padlock on its top screen - painted over with the screen's own grey (its screen at 256 px: 72,24 to 183,111)
EDITS = {"nds": ["-fill", "srgb(127,140,141)", "-draw", "rectangle 72,24 183,111"]}

# ---- the card: 384 x 384, its parts' places and colours (neutral greys: the same card on every theme's ground and
# the Thor's OLED black; the light edge keeps it apart from a black screen)
W, H = 384, 384             # square: the card is the menu's system tile (Peel's grid, Thor OLED's shelf), edge to edge
RADIUS = 28                 # its corners: the tiles' own (Peel's 20 of 280, Thor OLED's 16 of 200)
EDGE = "#c4c7cc"            # the light outer edge (5 px)
FRAME = "#151619"           # the dark frame and the foot
BAND = ("#0c0d0f", "#43464d")   # the top band, dark at the top to mid grey
BAND_H = 100                # the band's height inside the frame
WIN = (26, 112, 358, 306)   # the window's frame: x0, y0, x1, y1
WIN_RIM = 7                 # its dark rim
WIN_BG = ("#5d6168", "#a3a7ae")  # the window's gradient, top to bottom
NAME_INK = "#f5f4f0"
MAKER_INK = "#aeb2b9"
PILL, PILL_INK = "#d8dbe0", "#141518"
FOOT_Y = 343                # the foot's middle line
# the small variant: square, the window and the picture
SMALL = 160


def font(f):
    return os.path.join(FONTS, f"CreatoDisplay-{f}.otf")


def read_map():
    rows = []
    with open(os.path.join(HERE, "map.tsv"), encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            if not line.strip() or line.startswith("#"):
                continue
            c = line.rstrip("\n").split("\t")
            if len(c) not in (4, 6):
                raise SystemExit(f"map.tsv:{n}: 4 or 6 columns, not {len(c)}")
            year = "" if c[3] == "-" else c[3]
            if year and not re.fullmatch(r"(19|20)\d\d", year):
                raise SystemExit(f"map.tsv:{n}: the year {c[3]!r} isn't one")
            rows.append({"file": c[0], "src": c[1], "ids": c[2].split(","), "year": year,
                         "name": c[4] if len(c) == 6 else "", "maker": c[5] if len(c) == 6 else ""})
    return rows


def read_systems():
    """each system id the menu lists -> (name, maker), from systems.conf (the first file that names it)"""
    out = {}
    for p in SYSTEMS:
        sid, name, maker = None, "", ""
        with open(p, encoding="utf-8") as f:
            for line in list(f) + ["[]"]:
                line = line.strip()
                m = re.fullmatch(r"\[(.*)\]", line)
                if m:
                    if sid and name and sid not in out:
                        out[sid] = (name, maker)
                    sid, name, maker = m.group(1), "", ""
                elif "=" in line and not line.startswith("#"):
                    k, v = (x.strip() for x in line.split("=", 1))
                    if k == "name":
                        name = v
                    elif k == "maker":
                        maker = v
    return out


def words(row, systems):
    """the card's name and maker: the menu's for the first of its ids systems.conf lists, else map.tsv's"""
    for i in row["ids"]:
        if i in systems:
            return systems[i]
    if not row["name"]:
        raise SystemExit(f"map.tsv: {row['file']}: no systems.conf lists {','.join(row['ids'])}, so it needs a name and maker")
    return row["name"], row["maker"]


def find_icons(top):
    """every .ico under top by its name without .ico (a name twice: the first found)"""
    found = {}
    for d, _, fs in sorted(os.walk(top)):
        for f in sorted(fs):
            if f.lower().endswith(".ico"):
                found.setdefault(f[:-4], os.path.join(d, f))
    return found


def accents(cfg_text):
    """each system id's accent from the lines before our section (a name listed twice: its last line, as the menu)"""
    acc = {}
    for line in cfg_text.splitlines():
        if line.startswith(BEGIN):
            break
        if not line.strip() or line.startswith("#") or line.startswith("@") or line.startswith("*"):
            continue
        parts = line.split()
        if len(parts) >= 3 and re.fullmatch(r"#[0-9a-fA-F]{6}", parts[2]):
            for i in parts[0].split(","):
                acc[i] = parts[2]
    return acc


_ink = {}
CAP = 0.71  # Creato Display's cap height (an H at 100 pt is 71 px tall, in every weight the card uses)


def ink(text, face):
    """text's ink at 100 pt drawn from x = 0: (its width, where it starts) - words scale with the size"""
    k = (text, face)
    if k not in _ink:
        r = subprocess.run(["magick", "-size", "3000x400", "xc:none", "-font", font(face), "-pointsize", "100", "-fill", "white",
                            "-annotate", "+200+300", text, "-format", "%@", "info:"], check=True, capture_output=True, text=True)
        m = re.fullmatch(r"(\d+)x(\d+)\+(\d+)\+(\d+)", r.stdout.strip())
        _ink[k] = (int(m.group(1)), int(m.group(3)) - 200)
    return _ink[k]


def width(text, face, size):
    return ink(text, face)[0] * size / 100


def name_lines(name, maxw=W - 60, big=56, small=38, two=40):
    """the name on one line as large as fits (up to big pt); below small pt, on two lines split where they come out
    most even (up to two pt); one long word that still doesn't fit is made smaller. -> (lines, pt)"""
    one = min(big, big * maxw / width(name, "Black", big))
    if one >= small or " " not in name:
        return [name], one
    best = None
    for i in [i for i, ch in enumerate(name) if ch == " "]:
        a, b = name[:i], name[i + 1:]
        wa, wb = width(a, "Black", two), width(b, "Black", two)
        pt = min(two, two * maxw / max(wa, wb))
        # (the largest; of equals, the most even: "Game Boy / Advance", not "Game / Boy Advance")
        key = (round(pt, 2), -abs(wa - wb))
        if best is None or key > best[2]:
            best = ([a, b], pt, key)
    return best[:2]


def text(line, face, size, colour, x, mid, align="left"):
    """draw commands for one line of words: its capitals' middle on y = mid (the same baseline whatever the letters),
    starting at x (align left) or centred on it"""
    w, off = ink(line, face)
    x0 = x - off * size / 100 - (w * size / 200 if align == "center" else 0)
    base = mid + CAP * size / 2
    return ["+gravity", "-font", font(face), "-pointsize", f"{size:.2f}", "-fill", colour, "-annotate", f"+{x0:.1f}+{base:.1f}", line]


def window(x0, y0, x1, y1, rim, r, pic, pad, pixel=None):
    """the window's draw commands onto the current image: its dark rim, the grey gradient, the picture fitted with a soft
    shadow (the set's pictures are drawn on nothing: the shadow keeps a white or grey device off the grey).
    pixel: a pixel-art icon's size without its margin (w, h): grown in whole multiples, nearest neighbour, so its pixels
    stay square and sharp"""
    w, h = x1 - x0, y1 - y0
    iw, ih = w - 2 * rim, h - 2 * rim
    fit_w, fit_h = iw - 2 * pad, ih - 2 * pad
    return [
        "-fill", "#050506", "-draw", f"roundrectangle {x0},{y0} {x1 - 1},{y1 - 1} {r},{r}",
        "(", "-size", f"{iw}x{ih}", f"gradient:{WIN_BG[0]}-{WIN_BG[1]}",
        "(", "-size", f"{iw}x{ih}", "xc:black", "-fill", "white", "-draw", f"roundrectangle 0,0 {iw - 1},{ih - 1} {r - rim},{r - rim}", ")",
        "-alpha", "off", "-compose", "CopyOpacity", "-composite", "-compose", "Over",
        "(", pic, "-trim", "+repage",
        *(["-resize", f"{fit_w}x{fit_h}"] if not pixel else
          ["-filter", "point", "-resize", f"{max(1, min(fit_w // pixel[0], fit_h // pixel[1])) * 100}%"]),
        "(", "+clone", "-background", "black", "-shadow", "45x5+0+4", ")", "+swap", "-background", "none", "-layers", "merge", "+repage", ")",
        "-gravity", "center", "-geometry", "+0+2", "-composite", "-gravity", "NorthWest", ")",
        "-geometry", f"+{x0 + rim}+{y0 + rim}", "-composite",
    ]


def card(pic, name, maker, year, dest, pixel=None):
    lines, npt = name_lines(name)
    fi = 5  # the frame's inside starts here
    cmd = ["magick", "-size", f"{W}x{H}", "xc:none",
           "-fill", EDGE, "-draw", f"roundrectangle 0,0 {W - 1},{H - 1} {RADIUS},{RADIUS}",
           # the frame's inside: the band's gradient on top, the dark below, cut to the inner corners
           "(", "-size", f"{W - 2 * fi}x{H - 2 * fi}", f"xc:{FRAME}",
           "(", "-size", f"{W - 2 * fi}x{BAND_H}", f"gradient:{BAND[0]}-{BAND[1]}", ")", "-geometry", "+0+0", "-composite",
           "(", "-size", f"{W - 2 * fi}x{H - 2 * fi}", "xc:black", "-fill", "white",
           "-draw", f"roundrectangle 0,0 {W - 2 * fi - 1},{H - 2 * fi - 1} {RADIUS - 4},{RADIUS - 4}", ")",
           "-alpha", "off", "-compose", "CopyOpacity", "-composite", "-compose", "Over", ")",
           "-geometry", f"+{fi}+{fi}", "-composite"]
    cmd += window(*WIN, WIN_RIM, 20, pic, 12, pixel)
    # the name, centred on the band (two lines: their capitals' middles 1.5 cap heights apart)
    mid = fi + BAND_H / 2
    step = CAP * npt * 1.5
    for k, line in enumerate(lines):
        cmd += text(line, "Black", npt, NAME_INK, W / 2, mid + (k - (len(lines) - 1) / 2) * step, "center")
    # the foot: the maker on the left, the year in a light pill on the right
    pill_w = 0
    if year:
        ypt = 36
        pill_w, pill_h = int(width(year, "Bold", ypt) + 28), 46
        px1, py0 = WIN[2], FOOT_Y - pill_h // 2
        cmd += ["-fill", PILL, "-draw", f"roundrectangle {px1 - pill_w},{py0} {px1 - 1},{py0 + pill_h - 1} 14,14"]
        cmd += text(year, "Bold", ypt, PILL_INK, px1 - pill_w / 2, FOOT_Y, "center")
    if maker:
        room = WIN[2] - WIN[0] - pill_w - 16
        mpt = min(30, 30 * room / width(maker, "Medium", 30))
        cmd += text(maker, "Medium", mpt, MAKER_INK, WIN[0] + 2, FOOT_Y)
    cmd += ["-depth", "8", "-strip", "-define", "png:exclude-chunks=date,time", dest]
    subprocess.run(cmd, check=True)


def small_card(pic, dest, pixel=None):
    """the small variant: a square of the window alone - rim, gradient, picture - with the card's light edge"""
    s = SMALL
    cmd = ["magick", "-size", f"{s}x{s}", "xc:none", "-fill", EDGE, "-draw", f"roundrectangle 0,0 {s - 1},{s - 1} 22,22"]
    cmd += window(3, 3, s - 3, s - 3, 5, 19, pic, 6, pixel)
    cmd += ["-depth", "8", "-strip", "-define", "png:exclude-chunks=date,time", dest]
    subprocess.run(cmd, check=True)


def sheet(files, dest, tile, cols):
    subprocess.run(["magick", "montage", *files, "-tile", f"{cols}x", "-geometry", f"{tile}+12+12", "-background", "#000000",
                    "-strip", dest], check=True)


def cfg_years():
    """each card's year as systems.cfg's section has it now, by its file ("" none): what the cards were made with"""
    out = {}
    if not os.path.isfile(CFG):
        return out
    with open(CFG, encoding="utf-8") as f:
        text = f.read()
    m = SECTION.search(text)
    for line in (m.group(1).splitlines() if m else []):
        c = re.match(r"\S+\s+sys/(\S+)\.png\s+#[0-9a-fA-F]{6}(?:\s+year=(\d{4}))?\s*$", line)
        if c:
            out[c.group(1)] = c.group(2) or ""
    return out


def write_cfg(rows):
    """systems.cfg's section of lines between BEGIN and END: each card's ids, its file, the accent the ids' earlier line
    gave them, and year=NNNN when map.tsv has one (the menu's one table of systems' years: sys.year in the themes)"""
    with open(CFG, encoding="utf-8") as f:
        text = f.read()
    acc = accents(text)
    text = SECTION.sub("\n", text)
    lines = [BEGIN,
             "# (after the lines above: a name listed twice keeps its last line. Systems the set has no picture for",
             "# keep the icon above; map.tsv says which)"]
    for r in rows:
        ids = r["ids"]
        a = next((acc[i] for i in ids if i in acc), "#3d8ec4")
        year = f"  year={r['year']}" if r["year"] else ""
        lines.append(f"{','.join(ids):<55} sys/{r['file']}.png  {a}{year}")
    lines.append(END)
    text = text.rstrip("\n") + "\n\n" + "\n".join(lines) + "\n"
    with open(CFG, "w", encoding="utf-8") as f:
        f.write(text)


def main():
    args = sys.argv[1:]
    if args == ["--cfg"]:
        # (systems.cfg's section alone, from map.tsv; the cards' PNGs need the set, so are left as they are - and a year
        # map.tsv changed since the cards were made would then disagree with the card that prints it)
        rows = read_map()
        was = cfg_years()
        changed = [f"{r['file']} ({was[r['file']] or '-'} -> {r['year'] or '-'})" for r in rows
                   if r["file"] in was and was[r["file"]] != r["year"]]
        if changed:
            print("map.tsv's years differ from the cards' (" + ", ".join(changed) + "): the cards print them, so make "
                  "them again with the set (the whole run), not --cfg", file=sys.stderr)
            return 1
        write_cfg(rows)
        print("systems.cfg updated")
        return 0
    preview = None
    if "--preview" in args:
        i = args.index("--preview")
        if i + 1 >= len(args):
            print(__doc__)
            return 2
        preview = args[i + 1]
        del args[i:i + 2]
    if len(args) != 1:
        print(__doc__)
        return 2
    src = args[0]
    tmp = tempfile.mkdtemp(prefix="sysicons-")
    try:
        if os.path.isfile(src):
            unz = os.path.join(tmp, "set")
            os.makedirs(unz)
            with zipfile.ZipFile(src) as z:
                for m in z.namelist():
                    # (only the .ico files, each by its base name in our own folder: no path from the zip is used)
                    if m.lower().endswith(".ico") and not m.endswith("/"):
                        dest = os.path.join(unz, os.path.basename(m))
                        if not os.path.exists(dest):
                            with z.open(m) as i, open(dest, "wb") as o:
                                shutil.copyfileobj(i, o)
            src = unz
        icons = find_icons(src)
        rows = read_map()
        files = {r["file"] for r in rows}
        missing = [r["src"] for r in rows if r["src"][0] not in "=@" and r["src"] not in icons]
        missing += [r["src"] for r in rows if r["src"].startswith("@") and not os.path.isfile(os.path.join(ICONS, r["src"][1:]))]
        missing += [r["src"] for r in rows if r["src"].startswith("=") and r["src"][1:] not in files]
        if missing:
            print("not in the set (or map.tsv): " + ", ".join(missing), file=sys.stderr)
            return 1
        systems = read_systems()
        # the pictures, 256 px (the .ico's largest), each made once
        pics, pixel = {}, {}
        for r in rows:
            if r["src"].startswith("="):
                continue
            if r["src"].startswith("@"):
                # (no picture in the set: the menu's own pixel icon for the system stands in)
                p = os.path.join(ICONS, r["src"][1:])
                got = subprocess.run(["magick", p, "-trim", "-format", "%w %h", "info:"], check=True, capture_output=True, text=True)
                pics[r["file"]], pixel[r["file"]] = p, tuple(int(x) for x in got.stdout.split())
                continue
            p = os.path.join(tmp, r["file"] + ".png")
            subprocess.run(["magick", icons[r["src"]] + "[0]", "-resize", f"{SIZE}x{SIZE}", *EDITS.get(r["file"], []), p], check=True)
            pics[r["file"]] = p
        os.makedirs(OUT, exist_ok=True)
        wanted = {r["file"] + ".png" for r in rows}
        os.makedirs(os.path.join(OUT, "small"), exist_ok=True)
        for d in (OUT, os.path.join(OUT, "small")):
            for f in sorted(os.listdir(d)):
                if f.endswith(".png") and f not in wanted:
                    os.remove(os.path.join(d, f))
        for r in rows:
            k = r["src"][1:] if r["src"].startswith("=") else r["file"]
            small_card(pics[k], os.path.join(OUT, "small", r["file"] + ".png"), pixel.get(k))
        for r in rows:
            name, maker = words(r, systems)
            k = r["src"][1:] if r["src"].startswith("=") else r["file"]
            card(pics[k], name, maker, r["year"], os.path.join(OUT, r["file"] + ".png"), pixel.get(k))
        write_cfg(rows)
        print(f"{len(rows)} cards in {os.path.relpath(OUT, ROOT)}, systems.cfg updated")
        if preview:
            os.makedirs(preview, exist_ok=True)
            cards = [os.path.join(OUT, r["file"] + ".png") for r in rows]
            sheet(cards, os.path.join(preview, "sheet.png"), f"{W // 2}x{H // 2}", 10)
            smalls = [os.path.join(OUT, "small", r["file"] + ".png") for r in rows]
            sheet(smalls, os.path.join(preview, "small-sheet.png"), f"{SMALL}x{SMALL}", 10)
            print(f"previews in {preview}")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
