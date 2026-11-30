# GAME-01 reproducer and proposed fuzz harness (from verify-04.md)

- `game01.bin`: a crafted ROM that makes `NarcFile::open` (ui/src/nds/nitro.cpp) allocate ~4 GiB and abort with an uncaught `std::bad_alloc`.
- `gamerom.cpp`: the proposed libFuzzer harness (`ui/fuzz/gamerom.cpp`) covering NARC, BLZ, LZ, ARM9 unpacking, `Rom::openMemory` + `NarcFile`, `loadRom`, the GBA gen3 reader and `decompressPic`.
- `driver.cpp`: a small main() that runs the harness without libFuzzer (for g++ with -fsanitize=address,undefined when clang's compiler-rt is missing).

After fixing GAME-01, add `game01.bin` to ui/fuzz/regressions/ (or wherever the repo keeps reproducers) and the harness to ui/fuzz/.
