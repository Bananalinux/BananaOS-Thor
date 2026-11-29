#!/usr/bin/env python3
# 3dsstress's build (one command, reproducible): the romfs data chunks (LZ77, as src/main.c's lzDecode reads them),
# the phase table, then the .3dsx files through devkitPro's 3DS Makefile, one per variant, into out/.
#   python3 build.py            out/3dsstress.3dsx (realistic, level 5), out/3dsstress-L1.3dsx, out/3dsstress-L10.3dsx,
#                               out/pcverify/3dsstress-pcverify.3dsx (12 s phases, 2 loops, then exits), *.phases.tsv
# DEVKITPRO (default ~/.local/opt/devkitpro) with devkitARM, libctru, citro3d and the 3DS tools (picasso, 3dsxtool).
import os, random, shutil, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DKP = os.environ.get("DEVKITPRO") or os.path.expanduser("~/.local/opt/devkitpro")
SCENES = [("KART-RACE", 60), ("RPG-OVERWORLD", 30), ("BATTLE-FX", 30), ("STREAM-CPU", 30)]

def lz77(data):
    """the format lzDecode reads: a flag byte per 8 items, bit 1 = a 2-byte (offset-1)<<4 | (length-3) copy"""
    out, i, n = bytearray(), 0, len(data)
    while i < n:
        flags, items, f = 0, bytearray(), 0
        while f < 8 and i < n:
            best_len = best_off = 0
            for off in range(1, min(i, 4095) + 1, 7 if i > 2048 else 1):   # (a sparse search: build speed, ratio is not the point)
                l = 0
                while l < 18 and i + l < n and data[i + l - off] == data[i + l]:
                    l += 1
                if l > best_len:
                    best_len, best_off = l, off
                    if l == 18:
                        break
            if best_len >= 3:
                flags |= 1 << f
                items += struct.pack("<H", (best_off - 1) << 4 | (best_len - 3))
                i += best_len
            else:
                items.append(data[i]); i += 1
            f += 1
        out.append(flags); out += items
    return bytes(out)

def chunk(k):
    """a game-like asset: tile/vertex tables with repeats and noise (compresses ~2-3:1, as game archives do)"""
    r = random.Random(1000 + k)
    b = bytearray()
    while len(b) < 192 * 1024:
        kind = r.random()
        if kind < 0.4: b += bytes(r.randrange(16) for _ in range(64))                      # palette-indexed tiles
        elif kind < 0.7: b += struct.pack("<16h", *[r.randrange(-512, 512) for _ in range(16)])  # vertex data
        else: b += bytes([r.randrange(256)]) * r.randrange(8, 64)                          # runs (padding, flat areas)
    return bytes(b[:192 * 1024])

def phases(frames60, loops=1):
    t, out = 0.0, []
    for _ in range(loops):
        for name, fps in SCENES:
            out.append("%.2f\t%s" % (t, name)); t += frames60 / 60.0
    return "\n".join(out) + "\n"

def make(target, defs, build):
    env = dict(os.environ, DEVKITPRO=DKP, DEVKITARM=os.path.join(DKP, "devkitARM"),
               PATH=os.path.join(DKP, "tools/bin") + os.pathsep + os.environ.get("PATH", ""))
    subprocess.run(["make", "-s", "-C", HERE, "TARGET=" + target, "BUILD=" + build, "STRESS_DEFS=" + defs], env=env, check=True)

def main():
    romfs = os.path.join(HERE, "romfs"); os.makedirs(romfs, exist_ok=True)
    for k in range(8):
        p = os.path.join(romfs, "chunk%02d.lz" % k)
        if not os.path.exists(p):
            open(p, "wb").write(lz77(chunk(k)))
    out = os.path.join(HERE, "out"); os.makedirs(os.path.join(out, "pcverify"), exist_ok=True)
    variants = [("3dsstress", "-DLEVEL=5", 1500, out), ("3dsstress-L1", "-DLEVEL=1", 1500, out), ("3dsstress-L10", "-DLEVEL=10", 1500, out),
                ("3dsstress-pcverify", "-DLEVEL=5 -DPHASE_FRAMES60=720 -DLOOPS=2", 720, os.path.join(out, "pcverify"))]
    for name, defs, frames, dest in variants:
        make(name, defs, "build-" + name)
        shutil.copy(os.path.join(HERE, name + ".3dsx"), os.path.join(dest, name + ".3dsx"))
        open(os.path.join(dest, name + ".phases.tsv"), "w").write(phases(frames, 2 if "pcverify" in name else 1))
        for x in (".3dsx", ".elf", ".smdh"):
            p = os.path.join(HERE, name + x)
            if os.path.exists(p): os.remove(p)
    print("3dsstress: built", ", ".join(v[0] for v in variants))

if __name__ == "__main__":
    main()
