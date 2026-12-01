#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The systems' pictures from libretro's "Systematic" icon set (the .ico files of the owner's "Emulation images"
zip, 2026-12-01): each picture tools/system-icons/map.tsv names is made a 256 px PNG in ui/assets/rnds/icons/sys/,
and ui/assets/rnds/systems.cfg gets its section of lines between the two markers below (each system keeps the accent
colour its earlier line gave it). Run again after changing map.tsv or the set.

    python3 -I tools/system-icons/make-icons.py <the zip, or the folder it was unpacked into>

Needs ImageMagick 7 (magick). The zip is read as data: its files are only converted, never run."""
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
BEGIN = "# --- the systems' pictures (tools/system-icons/make-icons.py; libretro Systematic, CC BY 4.0) ---"
END = "# --- end of the systems' pictures ---"
SIZE = 256
# changes made to a picture (CC BY: noted in THIRD_PARTY.md): the set's only DS device, "DS Decrypted", has a
# padlock on its top screen - painted over with the screen's own grey (its screen at 256 px: 72,24 to 183,111)
EDITS = {"nds": ["-fill", "srgb(127,140,141)", "-draw", "rectangle 72,24 183,111"]}


def read_map():
    rows = []
    with open(os.path.join(HERE, "map.tsv"), encoding="utf-8") as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            name, src, ids = line.rstrip("\n").split("\t")
            rows.append((name, src, ids.split(",")))
    return rows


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


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    src = sys.argv[1]
    tmp = None
    if os.path.isfile(src):
        tmp = tempfile.mkdtemp(prefix="sysicons-")
        with zipfile.ZipFile(src) as z:
            for m in z.namelist():
                # (only the .ico files, each by its base name in our own folder: no path from the zip is used)
                if m.lower().endswith(".ico") and not m.endswith("/"):
                    dest = os.path.join(tmp, os.path.basename(m))
                    if not os.path.exists(dest):
                        with z.open(m) as i, open(dest, "wb") as o:
                            shutil.copyfileobj(i, o)
        src = tmp
    try:
        icons = find_icons(src)
        rows = read_map()
        missing = [s for _, s, _ in rows if s not in icons]
        if missing:
            print("not in the set: " + ", ".join(missing), file=sys.stderr)
            return 1
        os.makedirs(OUT, exist_ok=True)
        for name, s, _ in rows:
            dest = os.path.join(OUT, name + ".png")
            # (the .ico's largest picture, made SIZE px, metadata left out so the same set gives the same files)
            subprocess.run(["magick", icons[s] + "[0]", "-resize", f"{SIZE}x{SIZE}", *EDITS.get(name, []), "-strip",
                            "-define", "png:exclude-chunks=date,time", dest], check=True)
        with open(CFG, encoding="utf-8") as f:
            text = f.read()
        acc = accents(text)
        text = re.sub(r"\n?" + re.escape(BEGIN) + r".*?" + re.escape(END) + r"\n?", "\n", text, flags=re.S)
        lines = [BEGIN,
                 "# (after the lines above: a name listed twice keeps its last line. Systems the set has no picture for",
                 "# keep the icon above; map.tsv says which)"]
        for name, _, ids in rows:
            a = next((acc[i] for i in ids if i in acc), "#3d8ec4")
            lines.append(f"{','.join(ids):<56}sys/{name}.png  {a}")
        lines.append(END)
        text = text.rstrip("\n") + "\n\n" + "\n".join(lines) + "\n"
        with open(CFG, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"{len(rows)} pictures in {os.path.relpath(OUT, ROOT)}, systems.cfg updated")
        return 0
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
