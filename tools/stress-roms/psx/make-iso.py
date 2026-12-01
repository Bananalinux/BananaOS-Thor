#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""psxstress as a disc: a minimal ISO 9660 image (2048-byte sectors) holding SYSTEM.CNF and the PS-X EXE, for systems
whose PS1 list doesn't take .exe content (ROCKNIX's: .bin .cue .iso .chd ...). BIOS-free cores (PCSX-ReARMed's HLE
BIOS) read SYSTEM.CNF and boot the EXE; there is no licence sector, so a real BIOS may refuse it.

    python3 -I make-iso.py out/psxstress.exe out/psxstress.iso

Stdlib only. Reproducible: fixed dates, no host data."""
import struct
import sys

SECTOR = 2048


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


DATE7 = bytes([126, 12, 1, 0, 0, 0, 0])            # 2026-12-01 00:00:00 UTC (years since 1900)
DATE17 = b"2026120100000000" + b"\x00"


def dirrec(name, lba, size, isdir):
    n = name if isinstance(name, bytes) else name.encode("ascii")
    rec = bytearray(33 + len(n) + (1 if len(n) % 2 == 0 else 0))
    rec[0] = len(rec)
    rec[2:10] = both32(lba)
    rec[10:18] = both32(size)
    rec[18:25] = DATE7
    rec[25] = 2 if isdir else 0
    rec[28:32] = both16(1)
    rec[32] = len(n)
    rec[33:33 + len(n)] = n
    return bytes(rec)


def build(exe_path, out_path):
    exe = open(exe_path, "rb").read()
    cnf = b"BOOT = cdrom:\\PSXSTRES.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n"
    # layout: 0-15 system area, 16 PVD, 17 terminator, 18 L path table, 19 M path table, 20 root dir, 21 SYSTEM.CNF,
    # 22.. the EXE
    root_lba, cnf_lba, exe_lba = 20, 21, 22
    exe_secs = (len(exe) + SECTOR - 1) // SECTOR
    total = exe_lba + exe_secs
    root = dirrec(b"\x00", root_lba, SECTOR, True) + dirrec(b"\x01", root_lba, SECTOR, True) + \
        dirrec("PSXSTRES.EXE;1", exe_lba, len(exe), False) + dirrec("SYSTEM.CNF;1", cnf_lba, len(cnf), False)
    root = root.ljust(SECTOR, b"\x00")
    # path table: the root alone
    pt_l = bytes([1, 0]) + struct.pack("<I", root_lba) + struct.pack("<H", 1) + b"\x00\x00"
    pt_m = bytes([1, 0]) + struct.pack(">I", root_lba) + struct.pack(">H", 1) + b"\x00\x00"
    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[8:40] = b"PLAYSTATION".ljust(32)
    pvd[40:72] = b"PSXSTRESS".ljust(32)
    pvd[80:88] = both32(total)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[132:140] = both32(len(pt_l))
    pvd[140:144] = struct.pack("<I", 18)
    pvd[148:152] = struct.pack(">I", 19)
    pvd[156:190] = dirrec(b"\x00", root_lba, SECTOR, True)
    for off in (813, 830):
        pvd[off:off + 17] = DATE17
    pvd[881] = 1
    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1
    img = bytearray(SECTOR * 16) + pvd + term + pt_l.ljust(SECTOR, b"\x00") + pt_m.ljust(SECTOR, b"\x00") + root + \
        cnf.ljust(SECTOR, b"\x00") + exe.ljust(exe_secs * SECTOR, b"\x00")
    assert len(img) == total * SECTOR
    open(out_path, "wb").write(img)
    print(f"{out_path}: {total} sectors, SYSTEM.CNF -> PSXSTRES.EXE ({len(exe)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    build(sys.argv[1], sys.argv[2])
