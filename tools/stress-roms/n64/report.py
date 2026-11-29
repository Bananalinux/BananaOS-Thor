#!/usr/bin/env python3
"""n64stress report reader (GPL-3.0). Reads the results block from
  - a RDRAM dump (lrrun -w; mupen64plus keeps RDRAM as native-endian 32-bit words), or
  - the core's save file (.srm of mupen64plus-next: the SRAM copy at offset 0x20800 = EEPROM 0x800 + 4 mempaks;
    mupen64plus keeps SRAM as native-endian 32-bit words too),
  - or a raw 256-byte big-endian SRAM image (--raw).
usage: report.py FILE [--rdram|--srm|--raw] [--tsv out/n64stress.phases.tsv]"""
import struct, sys, os

def words_be(blk):
    """32-bit little-endian host words -> the N64's big-endian byte order"""
    return b''.join(struct.pack('>I', struct.unpack_from('<I', blk, i)[0]) for i in range(0, len(blk), 4))

def load(path, kind):
    d = open(path, "rb").read()
    if kind == "rdram":
        return words_be(d[0x400:0x500])
    if kind == "srm":
        off = 0x800 + 4 * 0x8000
        return words_be(d[off:off + 0x100])
    return d[:0x100]

def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    path = a[0]
    kind = "rdram" if "--rdram" in a else ("raw" if "--raw" in a else ("srm" if "--srm" in a or path.endswith(".srm") else "rdram"))
    names = ["racer", "sprites", "fillrate", "audio+cpu"]
    if "--tsv" in a:
        names = [l.split("\t")[1].strip() for l in open(a[a.index("--tsv") + 1]) if l.strip()]
    b = load(path, kind)
    probe, rep = b[:0x20], b[0x20:]
    if rep[:8] != b"N64STRS1":
        sys.exit("no N64STRS1 block (got %r)" % rep[:8])
    level, loop, phase, bad, epc, cause, vbl, tick, cpv, pvbl = struct.unpack_from(">10I", rep, 8)
    print("probe %s frame %d checksum %08x" % (probe[:8].decode(errors="replace"), struct.unpack_from(">I", probe, 8)[0], struct.unpack_from(">I", probe, 16)[0]))
    print("level %d loop %d phase %d vblanks %d tick %d count/vblank %d phase_vbl %d" % (level, loop, phase, vbl, tick, cpv, pvbl))
    if cause:
        print("EXCEPTION cause %08x epc %08x badvaddr %08x" % (cause, epc, bad))
    print("%-10s %6s %9s %7s %7s %5s %7s %6s %6s %9s" % ("phase", "ticks", "checksum", "cpu%", "max%", "lag", "spike%", "tris", "cmds", "fb-hash"))
    for i, n in enumerate(names):
        t, ck, avg, mx, lag, sp, work, fb = struct.unpack_from(">8I", rep, 0x30 + 32 * i)
        print("%-10s %6d %08x %7.1f %7.1f %5d %7.1f %6d %6d %08x" % (n, t, ck, avg / 10, mx / 10, lag, sp / 10, work & 0xFFFF, work >> 16, fb))
    print("waits per tick in % of a vblank (spinning on RDP idle / PI DMA / SI DMA, part of cpu%):")
    for i, n in enumerate(names):
        r, p, s = struct.unpack_from(">3I", rep, 0xB0 + 12 * i)
        print("  %-10s rdp %5.1f  pi %5.1f  si %5.1f" % (n, r * 100.0 / max(cpv, 1), p * 100.0 / max(cpv, 1), s * 100.0 / max(cpv, 1)))

if __name__ == "__main__":
    main()
