#!/usr/bin/env python3
"""psxstress build: generates the data (font, sine table, ADPCM instrument bank + streamed music, LZSS "disc data"),
compiles with clang (mipsel, MIPS I) + ld.lld, wraps the image in a PS-X EXE header and writes out/psxstress.exe and
out/psxstress.phases.tsv. One command: python3 build.py. Variants: psxstress (realistic = L5), -L1, -L10, -quick
(10 s phases). Own code, GPL-3.0; no SDK, no BIOS code."""
import math, os, struct, subprocess, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, OUT, GEN = os.path.join(HERE, "src"), os.path.join(HERE, "out"), os.path.join(HERE, "out", "gen")
SCENES = ["racer", "sprites", "field", "audio"]
PHASE_FRAMES = 1500
FPS = 53693175 / (3413 * 263)       # NTSC PS1 non-interlaced: 59.826 Hz
LOAD_ADDR, STACK = 0x80010000, 0x801FFB00
SR = 22050                          # instrument sample rate
STREAM_RATE = 448 * 60              # the streamed voices play 448 samples a frame

# a 5x7 font of our own for ASCII 32..95 (rows top to bottom, '#' = on) - the same font as gbastress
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
}


def font_1bpp():
    out = []
    for code in range(32, 96):
        ch = chr(code)
        rows = FONT.get(ch, [] if ch == ' ' else [".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "....."])
        bits = [0] * 8
        for y, r in enumerate(rows):
            bits[y] = sum(0x80 >> x for x, c in enumerate(r) if c == '#')
        out += bits
    return out


# ---- SPU ADPCM (format from psx-spx: 16-byte blocks, shift/filter header, flags, 28 4-bit samples)
F0, F1 = [0, 60, 115, 98, 122], [0, 0, -52, -55, -60]


def adpcm_encode(samples, loop_start=None, oneshot=True):
    """samples: ints -32768..32767, padded to 28. loop_start: block index of the loop (looped sample)."""
    while len(samples) % 28:
        samples.append(0)
    nblk = len(samples) // 28
    out = bytearray()
    o1 = o2 = 0
    for b in range(nblk):
        blk = samples[b * 28:(b + 1) * 28]
        best = None
        for f in range(5):
            # shift from the prediction residual on the source
            p1, p2, mx = o1, o2, 0
            for x in blk:
                r = x - ((p1 * F0[f] + p2 * F1[f] + 32) >> 6)
                mx = max(mx, abs(r))
                p2, p1 = p1, x
            shift = 12
            while shift > 0 and mx > (7 << (12 - shift)):
                shift -= 1
            # encode with reconstruction feedback
            q1, q2, err, nib = o1, o2, 0, []
            for x in blk:
                pred = (q1 * F0[f] + q2 * F1[f] + 32) >> 6
                n = round((x - pred) / (1 << (12 - shift)))
                n = max(-8, min(7, n))
                s = ((n << 12) >> shift) + pred
                s = max(-32768, min(32767, s))
                err += (s - x) * (s - x)
                nib.append(n & 15)
                q2, q1 = q1, s
            if best is None or err < best[0]:
                best = (err, f, shift, nib, q1, q2)
        _, f, shift, nib, o1, o2 = best
        flags = 0
        if loop_start is not None:
            if b == loop_start:
                flags |= 4
            if b == nblk - 1:
                flags |= 3
        elif b == nblk - 1 and oneshot:
            flags |= 1
        out.append(shift | (f << 4))
        out.append(flags)
        for i in range(0, 28, 2):
            out.append(nib[i] | (nib[i + 1] << 4))
    return bytes(out)


class Rng:
    def __init__(self, seed):
        self.s = seed

    def next(self):
        self.s = (self.s * 1103515245 + 12345) & 0x7fffffff
        return self.s

    def noise(self):
        return ((self.next() >> 8) & 0xffff) / 32768.0 - 1.0


def instruments():
    """12 own synthesized instruments at 22050 Hz: looped melodic ones (period 112 samples) and one-shot drums."""
    P = 112
    rng = Rng(4242)
    insts = []

    def looped(fn, attack_periods=4, loop_periods=4, amp=0.7):
        att = [fn(i) * (min(1.0, i / (P * 1.5))) for i in range(P * attack_periods)]
        lp = [fn(i) for i in range(P * attack_periods, P * (attack_periods + loop_periods))]
        s = [int(max(-32767, min(32767, v * amp * 32767))) for v in att + lp]
        return adpcm_encode(s, loop_start=len(att) // 28)

    def h(i, harm):   # harmonic sum, period P
        return sum(a * math.sin(2 * math.pi * k * i / P) for k, a in harm) / sum(a for _, a in harm)

    insts.append(looped(lambda i: h(i, [(1, 1.0), (2, 0.4), (3, 0.15)])))                      # 0 bass
    piano = [int(32767 * 0.7 * h(i, [(1, 1), (2, .5), (3, .3), (4, .2), (5, .1)]) * math.exp(-i / 5000)) for i in range(int(SR * 0.6))]
    insts.append(adpcm_encode(piano))                                                            # 1 piano
    insts.append(looped(lambda i: h(i, [(k, 1.0 / k) for k in range(1, 12)])))                   # 2 strings (saw)
    insts.append(looped(lambda i: h(i, [(1, 1), (2, .8), (3, .6), (4, .4), (5, .3), (6, .2)])))  # 3 brass
    insts.append(looped(lambda i: 1.0 if (i % P) < P // 4 else -0.33, amp=0.5))                  # 4 lead pulse
    insts.append(looped(lambda i: h(i, [(1, 1), (2, .2), (4, .3), (8, .15)])))                   # 5 pad
    insts.append(looped(lambda i: h(i, [(1, 1), (2, 1), (4, .7), (6, .4), (8, .5)])))            # 6 organ
    kick = []
    ph = 0.0
    for i in range(int(SR * 0.25)):
        ph += 2 * math.pi * (50 + 120 * math.exp(-i / 600)) / SR
        kick.append(int(32767 * 0.9 * math.sin(ph) * math.exp(-i / 2500)))
    insts.append(adpcm_encode(kick))                                                             # 7 kick
    insts.append(adpcm_encode([int(32767 * 0.6 * (rng.noise() * 0.8 + 0.3 * math.sin(i * 0.12)) * math.exp(-i / 1200)) for i in range(int(SR * 0.2))]))  # 8 snare
    prev, hat = 0.0, []
    for i in range(int(SR * 0.08)):
        n = rng.noise()
        hat.append(int(32767 * 0.5 * (n - prev) * 0.5 * math.exp(-i / 400)))
        prev = n
    insts.append(adpcm_encode(hat))                                                              # 9 hihat
    insts.append(adpcm_encode([int(32767 * 0.4 * rng.noise() * math.exp(-i / 6000)) for i in range(int(SR * 0.8))]))  # 10 crash
    tom, ph = [], 0.0
    for i in range(int(SR * 0.3)):
        ph += 2 * math.pi * (90 + 80 * math.exp(-i / 1500)) / SR
        tom.append(int(32767 * 0.8 * math.sin(ph) * math.exp(-i / 3000)))
    insts.append(adpcm_encode(tom))                                                              # 11 tom
    return insts


def adsr(attack, decay, sl, sus_shift, release, drum):
    a1 = (attack << 10) | (decay << 4) | sl
    a2 = (1 << 15) | (1 << 14) | (sus_shift << 8) | (1 << 5) | release
    return a1, a2


def stream_music():
    """3 s of own music (chords + bass + drums) at STREAM_RATE, ADPCM without loop flags (set at run time)."""
    n = STREAM_RATE * 3
    rng = Rng(777)
    chords = [(220.0, 277.18, 329.63), (196.0, 246.94, 293.66), (174.61, 220.0, 261.63), (196.0, 246.94, 311.13)]
    s = []
    for i in range(n):
        t = i / STREAM_RATE
        c = chords[int(t / 0.75) % 4]
        v = sum(math.sin(2 * math.pi * f * t) for f in c) * 0.18
        v += 0.3 * math.sin(2 * math.pi * c[0] / 2 * t)
        beat = t % 0.375
        v += 0.5 * math.sin(2 * math.pi * 60 * beat) * math.exp(-beat * 18)
        if (t % 0.1875) < 0.03:
            v += 0.15 * rng.noise()
        s.append(int(max(-32767, min(32767, v * 20000))))
    data = adpcm_encode(s, oneshot=False)
    assert len(data) % 256 == 0, len(data)
    return data


# ---- LZSS (own format; see src/lz.c)
def lzss(data):
    out = bytearray()
    i, n = 0, len(data)
    table = {}
    while i < n:
        flag_at = len(out)
        out.append(0)
        flags = 0
        for b in range(8):
            if i >= n:
                break
            best_len, best_off = 0, 0
            if i + 3 <= n:
                for j in reversed(table.get(data[i:i + 3], [])[-48:]):
                    off = i - j
                    if off > 4096:
                        break
                    l = 0
                    while l < 18 and i + l < n and data[j + l] == data[i + l]:
                        l += 1
                    if l > best_len:
                        best_len, best_off = l, off
                        if l == 18:
                            break
            if best_len >= 3:
                o = best_off - 1
                out += bytes([o & 255, ((o >> 8) << 4) | (best_len - 3)])
                step = best_len
            else:
                flags |= 1 << b
                out.append(data[i])
                step = 1
            for k in range(step):
                if i + k + 3 <= n:
                    table.setdefault(data[i + k:i + k + 3], []).append(i + k)
            i += step
        out[flag_at] = flags
    return bytes(out)


def lzss_decode(src, size):
    out, sp = bytearray(), 0
    while len(out) < size:
        flags = src[sp]; sp += 1
        for b in range(8):
            if len(out) >= size:
                break
            if flags & (1 << b):
                out.append(src[sp]); sp += 1
            else:
                b0, b1 = src[sp], src[sp + 1]; sp += 2
                off, ln = (((b1 & 0xF0) << 4) | b0) + 1, (b1 & 15) + 3
                for _ in range(ln):
                    out.append(out[-off])
    return bytes(out)


def disc_data(stream):
    """96 KB of game-like level data: tile maps, vertex tables, script text, sound data, noise-ish texture data."""
    rng = Rng(31337)
    d = bytearray()
    for y in range(64):                                     # 64x64 u16 tile map with runs
        run, tile = 0, 0
        for x in range(64):
            if run == 0:
                run, tile = 1 + rng.next() % 9, rng.next() % 48
            d += struct.pack("<H", tile | ((y // 8) << 12))
            run -= 1
    for i in range(3000):                                   # smooth s16 vertex triples
        d += struct.pack("<hhh", int(800 * math.sin(i * 0.05)), int(400 * math.cos(i * 0.031)), i * 3 % 2000)
    words = "the old lighthouse keeper said that the road north is closed until the storm passes over the hills " \
            "you found a small key a potion three coins and a map of the eastern caves bring it back to the inn".split()
    while len(d) < 48 * 1024:
        d += (" ".join(words[rng.next() % len(words)] for _ in range(12)) + ".\n").encode()
    d += stream[:24 * 1024]
    while len(d) < 96 * 1024:
        d.append((rng.next() >> 9) & 0x3F)
    return bytes(d[:96 * 1024])


def carr(name, ctype, vals, per=16):
    lines = [", ".join(str(v) for v in vals[i:i + per]) for i in range(0, len(vals), per)]
    return f"const {ctype} {name}[{len(vals)}] __attribute__((aligned(4))) = {{\n\t" + ",\n\t".join(lines) + "\n};\n"


def gen():
    os.makedirs(GEN, exist_ok=True)
    stamp = os.path.join(GEN, "data.c")
    if os.path.exists(stamp) and os.path.getmtime(stamp) > os.path.getmtime(os.path.abspath(__file__)):
        return                                              # data unchanged since the last build
    sin = [round(4096 * math.sin(2 * math.pi * i / 4096)) for i in range(4096)]
    insts = instruments()
    bank, table = bytearray(), []
    envs = [adsr(6, 8, 10, 20, 12, 0)] * 7 + [adsr(0, 6, 0, 12, 8, 1)] * 5
    for k, data in enumerate(insts):
        table.append((len(bank), len(data), envs[k][0], envs[k][1], 2048, 1 if k < 7 and k != 1 else 0))
        bank += data
    while len(bank) % 64:
        bank.append(0)
    pitch = [min(0xFFFF, round(4096 * 2 ** ((n - 48) / 12))) for n in range(96)]
    stream = stream_music()
    disc = disc_data(stream)
    lz = lzss(disc)
    assert lzss_decode(lz, len(disc)) == disc
    c = ['#include "data.h"\n',
         carr("font_1bpp", "u8", font_1bpp()), carr("sin_q12", "s16", sin),
         carr("adpcm_bank", "u8", list(bank), 32), f"const u32 adpcm_bank_size = {len(bank)};\n",
         "const struct inst inst_table[NINST] = {\n" + ",\n".join(
             "\t{ %d, %d, 0x%04x, 0x%04x, %d, %d }" % t for t in table) + "\n};\n",
         carr("note_pitch", "u16", pitch),
         carr("stream_adpcm", "u8", list(stream), 32), f"const u32 stream_adpcm_size = {len(stream)};\n",
         carr("lz_blob", "u8", list(lz), 32), f"const u32 lz_blob_size = {len(lz)}, lz_blob_out_size = {len(disc)};\n",
         f"const u32 lz_blob_check = 0x{zlib.crc32(disc):08x};\n"]
    open(stamp, "w").write("".join(c))
    print(f"data: ADPCM bank {len(bank)} B ({len(insts)} instruments), stream {len(stream)} B, "
          f"disc data {len(disc)} -> {len(lz)} B LZSS")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(" ".join(cmd) + "\n" + r.stderr[-6000:])
        sys.exit(1)
    if r.stderr.strip():
        sys.stderr.write(r.stderr[-3000:])
    return r.stdout


CFLAGS = ["clang", "--target=mipsel-unknown-none-elf", "-march=mips1", "-mno-abicalls", "-fno-pic", "-G0", "-msoft-float",
          "-O2", "-mno-check-zero-division", "-ffreestanding", "-fno-builtin", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Wno-unused-parameter"]
SOURCES = ["main.c", "gfx.c", "r3d.c", "tex.c", "spu.c", "lz.c", "ovl.c", "scene_racer.c", "scene_sprites.c",
           "scene_field.c", "scene_audio.c"]


def build(name, level, phase_frames):
    obj = os.path.join(OUT, "obj-" + name)
    os.makedirs(obj, exist_ok=True)
    flags = CFLAGS + [f"-DLEVEL={level}", f"-DPHASE_FRAMES={phase_frames}", "-I" + SRC]
    objs = []
    for s in [os.path.join(SRC, f) for f in SOURCES] + [os.path.join(GEN, "data.c")]:
        o = os.path.join(obj, os.path.basename(s) + ".o")
        run(flags + ["-c", s, "-o", o])
        objs.append(o)
    o = os.path.join(obj, "crt0.o")
    run(["clang", "--target=mipsel-unknown-none-elf", "-march=mips1", "-mno-abicalls", "-fno-pic", "-msoft-float", "-c",
         os.path.join(SRC, "crt0.s"), "-o", o])
    elf = os.path.join(obj, name + ".elf")
    run(["ld.lld", "-T", os.path.join(SRC, "psx.ld"), "--no-undefined", "-o", elf, o] + objs)
    binp = os.path.join(obj, name + ".bin")
    run(["llvm-objcopy", "-O", "binary", "--only-section=.text", "--only-section=.rodata", "--only-section=.data",
         "--only-section=.ovla", "--only-section=.ovlb", elf, binp])
    img = bytearray(open(binp, "rb").read())
    syms = {}
    for line in run(["llvm-nm", elf]).splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    end = syms["__image_end"] - LOAD_ADDR
    assert len(img) <= end, (len(img), end)
    img += bytes(end - len(img))
    while len(img) % 2048:
        img.append(0)
    hdr = bytearray(2048)
    hdr[0:8] = b"PS-X EXE"
    struct.pack_into("<IIII", hdr, 0x10, syms["__start"], 0, LOAD_ADDR, len(img))
    struct.pack_into("<II", hdr, 0x30, STACK, 0)
    marker = b"psxstress - BananaOS PS1 stress test (GPL-3.0)"
    hdr[0x4C:0x4C + len(marker)] = marker
    exe = os.path.join(OUT, name + ".exe")
    open(exe, "wb").write(bytes(hdr) + bytes(img))
    with open(os.path.join(OUT, name + ".phases.tsv"), "w") as f:
        for p in range(48):                                  # 48 phases = 12 loops (soak runs keep looping)
            f.write(f"{p * phase_frames / FPS:.1f}\t{SCENES[p % len(SCENES)]}\n")
    return exe, len(img), syms["__bss_end"]


def main():
    gen()
    for name, level, pf in (("psxstress", 5, PHASE_FRAMES), ("psxstress-L1", 1, PHASE_FRAMES),
                            ("psxstress-L10", 10, PHASE_FRAMES), ("psxstress-quick", 5, 600)):
        exe, size, bss_end = build(name, level, pf)
        print(f"{exe}: {size + 2048} bytes (RAM used up to 0x{bss_end:08x})")


if __name__ == "__main__":
    main()
