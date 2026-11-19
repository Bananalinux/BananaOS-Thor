#!/usr/bin/env python3
"""n64stress build: generates the data (textures, font, instruments, ADPCM stream, level blob), compiles with clang +
ld.lld for the VR4300 (MIPS III, o32, big-endian), assembles the cart image (header, own boot stub, program, overlay,
data), computes the CIC-6102-style header CRCs and writes out/n64stress.z64 + out/n64stress.phases.tsv.
One command: python3 build.py [--level N] [--phase-seconds S] [--out DIR]. Own code, GPL-3.0."""
import argparse, math, os, random, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "src")
RATE = 32000
# name, vblanks per logic tick; ROM-side scene order (src/scene_audio.c) must match
PHASES = [("racer", 3), ("sprites", 1), ("fillrate", 3), ("audio+cpu", 1)]
VI_HZ = 60.0                       # emulated NTSC field rate (59.94 on hardware; cores run 60)

ROM_MAIN, ROM_OVL, ROM_ASSETS, ROM_LEVEL, ROM_STREAM = 0x1000, 0x100000, 0x120000, 0x1C0000, 0x240000
ROM_SIZE = 0x400000
LEVEL_BYTES = 0x80000

# --------------------------------------------------------------------------------------------- font (own 5x7)
FONT = {
 ' ': [], '!': ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
 ',': [".....", ".....", ".....", ".....", ".##..", "..#..", ".#..."],
 '.': [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
 '%': ["##...", "##..#", "...#.", "..#..", ".#...", "#..##", "...##"],
 '-': [".....", ".....", ".....", "#####", ".....", ".....", "....."],
 ':': [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."],
 '?': [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."],
 '0': [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
 '1': ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
 '2': [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
 '3': ["#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."],
 '4': ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
 '5': ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
 '6': ["..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."],
 '7': ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
 '8': [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
 '9': [".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."],
 'A': [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
 'B': ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
 'C': [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
 'D': ["###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."],
 'E': ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
 'F': ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
 'G': [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
 'H': ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
 'I': [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
 'J': ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
 'K': ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
 'L': ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
 'M': ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
 'N': ["#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"],
 'O': [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
 'P': ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
 'Q': [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
 'R': ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
 'S': [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
 'T': ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
 'U': ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
 'V': ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
 'W': ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."],
 'X': ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
 'Y': ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
 'Z': ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
 '/': ["....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."],
 '>': [".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."],
 '+': [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
 '=': [".....", ".....", "#####", ".....", "#####", ".....", "....."],
 '(': ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
 ')': [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
}


def font_i4():
    """64 glyphs (ASCII 32..95) as an I4 128x32 texture, 16 glyphs a row, 8x8 cells"""
    pix = [[0] * 128 for _ in range(32)]
    for code in range(32, 96):
        rows = FONT.get(chr(code))
        if rows is None:
            rows = [] if chr(code) == ' ' else [".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "....."]
        gx, gy = (code - 32) % 16 * 8, (code - 32) // 16 * 8
        for y, r in enumerate(rows):
            for x, ch in enumerate(r):
                if ch == '#':
                    pix[gy + y][gx + x] = 15
    out = bytearray()
    for y in range(32):
        for x in range(0, 128, 2):
            out.append(pix[y][x] << 4 | pix[y][x + 1])
    return bytes(out)


# --------------------------------------------------------------------------------------------- textures (RGBA5551)
def c16(r, g, b, a=1):
    r, g, b = (max(0, min(255, int(v))) for v in (r, g, b))
    return (r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | (1 if a else 0)


def tex(w, h, fn, seed):
    rnd = random.Random(seed)
    return b''.join(struct.pack('>H', fn(x, y, rnd)) for y in range(h) for x in range(w))


def t_grass(x, y, r):
    n = r.randint(-18, 18)
    blade = 25 if (x * 7 + y * 3) % 11 == 0 else 0
    return c16(60 + n, 140 + n + blade, 50 + n)


def t_road(x, y, r):
    n = r.randint(-10, 10)
    patch = 8 if ((x // 8) * 3 + (y // 8) * 5) % 7 == 0 else 0
    return c16(84 + n + patch, 84 + n + patch, 92 + n)


def t_sand(x, y, r):
    n = r.randint(-14, 14)
    return c16(210 + n, 180 + n, 120 + n)


def t_rock(x, y, r):
    n = r.randint(-12, 12)
    edge = (x % 16 == 0) or (y % 8 == 0)
    return c16(120 + n - (40 if edge else 0), 112 + n - (40 if edge else 0), 100 + n - (40 if edge else 0))


def t_tree(x, y, r):
    cx = 16
    if y >= 24:
        return c16(110, 70, 40) if 14 <= x <= 17 else 0
    half = (y + 2) * 14 // 24
    if abs(x - cx) <= half:
        n = r.randint(-20, 20)
        return c16(30 + n, 120 + n + (30 if (x + y) % 5 == 0 else 0), 40 + n)
    return 0


def t_box(x, y, r):
    if x < 3 or y < 3 or x > 28 or y > 28:
        return c16(250, 170, 30)
    q = ["..####..", ".#....#.", "......#.", ".....#..", "....#...", "....#...", "........", "....#..."]
    gx, gy = (x - 8) // 2, (y - 8) // 2
    if 0 <= gx < 8 and 0 <= gy < 8 and q[gy][gx] == '#':
        return c16(255, 255, 255)
    return c16(60 + (x + y) * 3, 120, 230)


def t_brick(x, y, r):
    row = y // 8
    off = 8 if row % 2 else 0
    mortar = y % 8 == 7 or (x + off) % 16 == 15
    n = r.randint(-15, 15)
    return c16(170, 165, 150) if mortar else c16(150 + n, 70 + n, 50 + n)


def t_water(x, y, r):
    w = math.sin(x * 0.4 + y * 0.2) + math.sin(y * 0.5 - x * 0.1)
    return c16(40 + w * 20, 100 + w * 25, 200 + w * 20)


def t_sprite(k):
    hue = [(240, 80, 80), (80, 200, 90), (90, 120, 250), (240, 200, 60), (200, 90, 220), (80, 220, 220),
           (250, 140, 60), (170, 170, 170), (120, 80, 40), (250, 250, 250), (60, 60, 60), (255, 120, 180)][k]

    def f(x, y, r):
        dx, dy = x - 15.5, y - 17
        rr = (dx * dx) / (14 - k % 3) ** 2 + (dy * dy) / (13 + k % 2) ** 2
        if rr > 1:
            return 0
        if (abs(x - 11) <= 1 or abs(x - 20) <= 1) and 10 <= y <= 14:
            return c16(255, 255, 255) if y < 13 else c16(10, 10, 10)
        sh = 1.15 - 0.5 * rr - dy * 0.01
        return c16(hue[0] * sh, hue[1] * sh, hue[2] * sh)
    return f


def t_tile(k):
    def f(x, y, r):
        n = r.randint(-8, 8)
        if k < 3:      # sky, clouds
            cl = k > 0 and (x - 8) ** 2 + (y - 8 + k) ** 2 * 2 < 40
            return c16(235, 240, 250) if cl else c16(90 + y * 3 + n, 150 + y * 2, 235)
        if k < 6:      # mountains
            peak = abs(x - 8) <= y - (k - 3) * 2
            return c16(110 + n, 100 + n, 140 + n) if peak else c16(120 + y * 2, 170 + y, 235)
        if k < 8:      # far ground
            return c16(70 + n, 110 + n + (k - 6) * 20, 60 + n)
        if k < 11:     # near: holes (unused as cells) / icons
            d = (x - 7.5) ** 2 + (y - 7.5) ** 2
            return c16(250 - k * 20, 200, 60 + k * 15) if d < 40 else 0
        if k < 13:     # near: grass top with transparent sky above
            top = 4 + int(2 * math.sin(x * 0.7 + k))
            return 0 if y < top else (c16(80, 200, 60) if y < top + 3 else c16(140 + n, 100 + n, 60 + n))
        if k < 15:     # near: dirt / rock
            return c16(130 + n, 90 + n, 55 + n) if (x * y + k) % 7 else c16(90, 80, 70)
        return c16(160 + n, 160 + n, 170 + n) if (x // 4 + y // 4) % 2 else 0
    return f


def t_part(x, y, r):
    d = (x - 3.5) ** 2 + (y - 3.5) ** 2
    return c16(255, 255 - d * 12, 200 - d * 20) if d < 13 else 0


def make_assets():
    parts = [("GRASS", tex(32, 32, t_grass, 1)), ("ROAD", tex(32, 32, t_road, 2)), ("SAND", tex(32, 32, t_sand, 3)),
             ("ROCK", tex(32, 32, t_rock, 4)), ("TREE", tex(32, 32, t_tree, 5)), ("BOX", tex(32, 32, t_box, 6)),
             ("BRICK", tex(32, 32, t_brick, 7)), ("WATER", tex(32, 32, t_water, 8))]
    parts.append(("SPR0", b''.join(tex(32, 32, t_sprite(k), 20 + k) for k in range(12))))
    parts.append(("TILE0", b''.join(tex(16, 16, t_tile(k), 40 + k) for k in range(16))))
    parts.append(("FONT", font_i4()))
    parts.append(("PART", tex(8, 8, t_part, 9)))
    blob, offs = bytearray(), {}
    for name, data in parts:
        while len(blob) % 8:
            blob.append(0)
        offs[name] = len(blob)
        blob += data
    while len(blob) % 8:
        blob.append(0)
    return bytes(blob), offs


# --------------------------------------------------------------------------------------------- audio
INS = ["KICK", "SNARE", "HAT", "BASS", "LEAD", "PAD", "ARP", "BOOM"]


def make_instruments():
    rnd = random.Random(77)
    pcm, off, ln, loop, env = [], [], [], [], []

    def add(samples, lp, e):
        off.append(len(pcm)); ln.append(len(samples)); loop.append(lp); env.append(e)
        pcm.extend(max(-32768, min(32767, int(s))) for s in samples)

    def cycle(fn):
        s = [fn(i / 64.0) for i in range(64)]
        return s + [s[0]]
    ph, kick = 0.0, []
    for i in range(4000):
        f = 40 + 90 * math.exp(-i / 500.0)
        ph += 2 * math.pi * f / RATE
        kick.append(26000 * math.sin(ph) * math.exp(-i / 1400.0))
    add(kick, -1, (65535, 0, 65535, 6000))
    lp, snare = 0.0, []
    for i in range(3000):
        lp += (rnd.uniform(-1, 1) - lp) * 0.6
        snare.append((15000 * lp + 7000 * math.sin(2 * math.pi * 185 * i / RATE)) * math.exp(-i / 700.0))
    add(snare, -1, (65535, 0, 65535, 6000))
    prev, hat = 0.0, []
    for i in range(900):
        n = rnd.uniform(-1, 1)
        hat.append(9000 * (n - prev) * math.exp(-i / 180.0)); prev = n
    add(hat, -1, (65535, 0, 65535, 9000))
    add(cycle(lambda t: 14000 * (2 * t - 1) * 0.7 + 6000 * math.sin(2 * math.pi * t)), 0, (30000, 2500, 30000, 6000))
    add(cycle(lambda t: 9000 * (1 if t < 0.5 else -1) + 3000 * math.sin(6 * math.pi * t)), 0, (8000, 1500, 40000, 3000))
    add(cycle(lambda t: 7000 * math.sin(2 * math.pi * t) + 3500 * math.sin(4 * math.pi * t + 1) + 2000 * math.sin(10 * math.pi * t)), 0, (2500, 500, 50000, 1500))
    add(cycle(lambda t: 12000 * (4 * abs(t - 0.5) - 1)), 0, (20000, 4000, 20000, 6000))
    lp, boom = 0.0, []
    for i in range(12000):
        lp += (rnd.uniform(-1, 1) - lp) * 0.08
        boom.append(30000 * lp * math.exp(-i / 4000.0))
    add(boom, -1, (65535, 0, 65535, 3000))
    steps = [int(round(440 * 2 ** ((n - 69) / 12.0) * 64 / RATE * 65536)) for n in range(128)]
    return pcm, off, ln, loop, env, steps


IMA_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


def ima_steps():
    s, v = [], 7.0
    for _ in range(89):
        s.append(min(32767, int(v)))
        v *= 1.1
    return s


def make_stream(seconds):
    """a procedural music bed, IMA-style 4-bit ADPCM (own encoder, matches the ROM's decoder exactly)"""
    steps = ima_steps()
    n = seconds * RATE
    chords = [0, 5, 3, 4]
    out = bytearray()
    pred, idx, nib_hi = 0, 0, None
    ph = [0.0, 0.0, 0.0, 0.0]
    for i in range(n):
        beat = i * 2 // RATE
        root = 220.0 * 2 ** (chords[(beat // 4) % 4] / 12.0)
        s = 0.0
        for k, mul in enumerate((1.0, 1.25, 1.5, 0.5)):
            ph[k] += 2 * math.pi * root * mul / RATE
            s += math.sin(ph[k]) * (3000 if k < 3 else 5000)
        env = 1.0 - ((i * 2) % RATE) / RATE * 0.6
        x = int(s * env)
        st = steps[idx]
        diff = x - pred
        nib = 0
        if diff < 0:
            nib, diff = 8, -diff
        if diff >= st: nib |= 4; diff -= st
        if diff >= st >> 1: nib |= 2; diff -= st >> 1
        if diff >= st >> 2: nib |= 1
        d = st >> 3
        if nib & 1: d += st >> 2
        if nib & 2: d += st >> 1
        if nib & 4: d += st
        pred = pred - d if nib & 8 else pred + d
        pred = max(-32768, min(32767, pred))
        idx = max(0, min(88, idx + IMA_INDEX[nib]))
        if nib_hi is None:
            nib_hi = nib
        else:
            out.append(nib_hi << 4 | nib); nib_hi = None
    while len(out) % 512:
        out.append(0x08)          # zero-ish padding nibbles
    return bytes(out), steps


def make_level():
    """512 KiB of 'level data': mixed literal bytes and runs, parsed by scene 4's RLE-style decoder"""
    rnd = random.Random(1234)
    out = bytearray()
    while len(out) < LEVEL_BYTES:
        if rnd.random() < 0.3:
            out.append(0x80 | rnd.randrange(16)); out.append(rnd.randrange(256))
        else:
            out.append(rnd.randrange(128))
    return bytes(out[:LEVEL_BYTES])


# --------------------------------------------------------------------------------------------- header / CRC
def n64_crc(rom):
    """the public CIC-6102 checksum algorithm (seed 0xF8CA4DDC) over ROM 0x1000..0x100FFF"""
    m = 0xFFFFFFFF
    t1 = t2 = t3 = t4 = t5 = t6 = 0xF8CA4DDC
    for i in range(0x1000, 0x101000, 4):
        d = struct.unpack_from('>I', rom, i)[0]
        if (t6 + d) & m < t6:
            t4 = (t4 + 1) & m
        t6 = (t6 + d) & m
        t3 ^= d
        sh = d & 0x1F
        r = ((d << sh) | (d >> (32 - sh))) & m if sh else d
        t5 = (t5 + r) & m
        t2 = t2 ^ r if t2 > d else t2 ^ t6 ^ d
        t1 = (t1 + (t5 ^ d)) & m
    return t6 ^ t4 ^ t3, t5 ^ t2 ^ t1


def header(name):
    h = bytearray(0x40)
    struct.pack_into('>IIII', h, 0, 0x80371240, 0x0000000F, 0x80001000, 0x0000144C)
    h[0x20:0x34] = name.ljust(20).encode('ascii')[:20]
    h[0x3B] = ord('N')
    h[0x3C:0x3E] = b'ED'          # advanced homebrew header: byte 0x3F high nibble = save type
    h[0x3E] = ord('E')
    h[0x3F] = 0x30                # 3 = SRAM 256 Kbit
    return h


# --------------------------------------------------------------------------------------------- build
def run(cmd):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAILED: " + " ".join(cmd) + "\n" + r.stdout)
    return r.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--level", type=int, default=5, help="load level 1..10 (5 = realistic)")
    ap.add_argument("--phase-seconds", type=int, default=30, help="seconds per phase (default 30, loop = 2 min)")
    ap.add_argument("--out", default=os.path.join(HERE, "out"))
    ap.add_argument("--name", default="n64stress")
    ap.add_argument("--prof", type=int, default=-1, metavar="PHASE", help="profiling build: COUNT per region of PHASE's tick 10 at RDRAM 0x3C6300")
    a = ap.parse_args()
    out, gen = a.out, os.path.join(a.out, "gen")
    obj = os.path.join(out, "obj")
    for d in (out, gen, obj):
        os.makedirs(d, exist_ok=True)
    phase_vbl = int(a.phase_seconds * VI_HZ)
    for _, vpt in PHASES:
        assert phase_vbl % vpt == 0

    assets, aoffs = make_assets()
    level = make_level()
    stream, ima = make_stream(20)
    pcm, ioff, iln, iloop, ienv, steps = make_instruments()
    assert len(assets) <= 0xA0000 and len(stream) <= ROM_SIZE - ROM_STREAM

    with open(os.path.join(gen, "data.h"), "w") as f:
        f.write("/* generated by build.py - do not edit */\n#ifndef GEN_DATA_H\n#define GEN_DATA_H\n#include \"n64.h\"\n")
        f.write("#define NPHASES %d\n#define PHASE_VBL %du\n" % (len(PHASES), phase_vbl))
        f.write("#define ASSETS_BYTES %du\n#define LEVEL_BYTES %du\n#define STREAM_BYTES %du\n" % (len(assets), LEVEL_BYTES, len(stream)))
        for k, v in aoffs.items():
            f.write("#define TEX_%s %du\n" % (k, v))
        for i, n in enumerate(INS):
            f.write("#define INS_%s %d\n" % (n, i))
        f.write("static const s16 ins_pcm[%d] = {%s};\n" % (len(pcm), ",".join(map(str, pcm))))
        f.write("static const u32 ins_off[] = {%s};\n" % ",".join(map(str, ioff)))
        f.write("static const u32 ins_len[] = {%s};\n" % ",".join(map(str, iln)))
        f.write("static const s32 ins_loop[] = {%s};\n" % ",".join(map(str, iloop)))
        f.write("static const s32 ins_env[][4] = {%s};\n" % ",".join("{%d,%d,%d,%d}" % e for e in ienv))
        f.write("static const u32 note_step[128] = {%s};\n" % ",".join(map(str, steps)))
        f.write("static const s32 ima_step[89] = {%s};\n" % ",".join(map(str, ima)))
        f.write("static const s8 ima_index[16] = {%s};\n" % ",".join(map(str, IMA_INDEX)))
        f.write("#endif\n")

    cc = os.environ.get("CC", "clang")
    ld = os.environ.get("LD", "ld.lld")
    objcopy = os.environ.get("OBJCOPY", "llvm-objcopy")
    # VR4300 = MIPS III. The n32 ABI (32-bit pointers, 64-bit registers, FR=1 FPU) is used because clang 23 crashes
    # generating o32 code for a 64-bit ISA, and MIPS II o32 code needs hazard/delay nops the VR4300 does not.
    common = ["--target=mips64-unknown-none-elf", "-mabi=n32", "-march=mips3", "-EB", "-G0", "-mno-abicalls", "-fno-pic",
              "-mhard-float", "-mno-check-zero-division", "-ffreestanding", "-fno-builtin", "-nostdlib",
              "-fno-common", "-ffp-contract=off", "-O2", "-Wall", "-Wno-unused-function", "-DLEVEL=%d" % a.level] + (["-DPROF=%d" % a.prof] if a.prof >= 0 else []) + [
              "-I", SRC, "-I", out]
    objs = []
    for src in ["crt0.S", "pic.S", "mix.S", "main.c", "rdp.c", "g3d.c", "audio.c", "scene_racer.c", "scene_sprites.c",
                "scene_fill.c", "scene_audio.c", "ovl.c", "ovl_smc.S"]:
        o = os.path.join(obj, os.path.splitext(src)[0] + ".o")
        extra = ["-mlong-calls"] if src.startswith("ovl") else []
        run([cc] + common + extra + ["-c", os.path.join(SRC, src), "-o", o])
        objs.append(o)
    elf = os.path.join(out, a.name + ".elf")
    run([ld, "-T", os.path.join(SRC, "link.ld"), "-o", elf, "--no-check-sections"] + objs)
    main_bin, ovl_bin = os.path.join(obj, "main.bin"), os.path.join(obj, "ovl.bin")
    run([objcopy, "-O", "binary", "--only-section=.text", "--only-section=.rodata", "--only-section=.data", elf, main_bin])
    run([objcopy, "-O", "binary", "--only-section=.ovl", elf, ovl_bin])
    prog, ovl = open(main_bin, "rb").read(), open(ovl_bin, "rb").read()
    prog += b'\0' * (-len(prog) % 8)
    assert len(prog) <= ROM_OVL - ROM_MAIN, "program too big"
    assert len(ovl) <= 0x20000, "overlay too big"

    boot_o, boot_elf, boot_bin = (os.path.join(obj, n) for n in ("boot.o", "boot.elf", "boot.bin"))
    run([cc] + common + ["-DPROG_SIZE=%d" % len(prog), "-c", os.path.join(SRC, "boot.S"), "-o", boot_o])
    run([ld, "-Ttext=0xA4000040", "-e", "_boot", "-o", boot_elf, boot_o])
    run([objcopy, "-O", "binary", "--only-section=.text", boot_elf, boot_bin])
    boot = open(boot_bin, "rb").read()
    assert len(boot) <= 0xFC0

    rom = bytearray(ROM_SIZE)
    rom[0:0x40] = header("N64STRESS L%d" % a.level)
    rom[0x40:0x40 + len(boot)] = boot
    rom[ROM_MAIN:ROM_MAIN + len(prog)] = prog
    rom[ROM_OVL:ROM_OVL + len(ovl)] = ovl
    rom[ROM_ASSETS:ROM_ASSETS + len(assets)] = assets
    rom[ROM_LEVEL:ROM_LEVEL + len(level)] = level
    rom[ROM_STREAM:ROM_STREAM + len(stream)] = stream
    c1, c2 = n64_crc(rom)
    struct.pack_into('>II', rom, 0x10, c1, c2)
    z64 = os.path.join(out, a.name + ".z64")
    with open(z64, "wb") as f:
        f.write(rom)
    with open(os.path.join(out, a.name + ".phases.tsv"), "w") as f:
        for i, (name, _) in enumerate(PHASES):
            f.write("%d\t%s\n" % (i * a.phase_seconds, name))
    print("%s: %d bytes, program %d B, overlay %d B, assets %d B, stream %d B, CRC %08X %08X, level %d, %d s/phase"
          % (z64, len(rom), len(prog), len(ovl), len(assets), len(stream), c1, c2, a.level, a.phase_seconds))


if __name__ == "__main__":
    main()
