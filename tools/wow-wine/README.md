# WoW Forever's Wine: aarch64 Wine 11 with the copied-syscall fix

World of Warcraft: Forever's native ARM64 client (`_forever_/Wow-ARM64.exe`) hangs on the AYN Thor under
GE-Proton11-12's aarch64 Wine right after `<IsGPUDriverOutOfDate> No` in its `gx.log`: its protection layer copies
ntdll's `Nt*` syscall thunks and calls the copies, and Wine's aarch64 thunk only works where it was linked (guide:
[docs/cloud/00-wow-wine-copied-syscall.md](../../docs/cloud/00-wow-wine-copied-syscall.md)). This folder builds the
same Wine the Thor runs, plus one patch that makes copied thunks work, and tests it.

| File | What |
|---|---|
| `build.sh` | the whole build: pinned sources, GE's own patch preparation, our patches, cross build, `files/` tree, `.tar.zst` |
| `patches/0001-ntdll-arm64-syscall-thunks-read-the-dispatcher-from-the-TEB.patch` | the fix |
| `test/copied-syscall.c` | regression test: a Windows ARM64 program that copies `Nt*` thunks and calls the copies |
| `test/run-test.sh` | builds the test and runs it under one Wine tree (natively on aarch64, or through qemu-user) |
| `test/results.md` | the red (before) and green (after) runs |

## The bug and the fix

Wine 11's aarch64 thunk (`include/wine/asm.h`, `__ASM_SYSCALL_FUNC`) is

```
mov  x8, #<id>
mov  x9, x30
ldr  x16, 1f          // PC-relative: the literal below
ldr  x16, [x16]       // -> ntdll's __wine_syscall_dispatcher pointer
blr  x16
ret
1: .quad __wine_syscall_dispatcher
```

A Windows ARM64 thunk is `svc #id; ret`, so a program may copy a thunk's instructions up to its `ret` and call the
copy anywhere. Wine's copy then reads its literal from whatever follows the copy: zeros in fresh memory, so
`ldr x16, [x16]` faults at address 0 (or, with other bytes there, the call jumps to garbage: the `pc = 0` seen on
the Thor).

The patch makes every thunk read the dispatcher from the thread's TEB, which works wherever the thunk is:

```
mov  x8, #<id>
mov  x9, x30
ldr  x16, [x18, #0x2f8]   // x18 = TEB
blr  x16
ret
```

and the unix side (`dlls/ntdll/unix/signal_arm64.c`, `signal_alloc_thread`, which runs for the first thread from
`signal_init_process` and for every new TEB from `virtual_alloc_teb`) stores `__wine_syscall_dispatcher` there.

**Why 0x2f8:** in the 64-bit TEB, `GdiTebBatch` (0x2f0) holds Wine's `struct ntdll_thread_data`, whose first member
`cpu_data[16]` is reserved for the CPU backend. On aarch64 that backend (`struct arm64_thread_data`) only used
`cpu_data[0]` (`suspend_pending`), so `cpu_data[1]` = TEB+0x2f8 was free. The patch makes it a named field
(`syscall_dispatcher`) with a `C_ASSERT` that it sits at 0x2f8, next to the existing asserts for 0x370/0x378/0x380.
Windows applications don't use `GdiTebBatch` on ARM64; Wine's i386/x86_64 backends are untouched; the ARM64EC
thunks (`__arm64ec__`) were already position-independent (`adrp`) and are unchanged.

Other code that knows the thunk layout, checked: `dlls/ntdll/tests/virtual.c` (`get_syscall_id`, updated to the
new layout), `dlls/ntdll/loader.c` (its `ldr x16` is the delay-import stub, not a syscall thunk), winebuild (doesn't
generate aarch64 syscall thunks in Wine 11), the unix dispatcher (gets the caller in x9 as before; the thunk's size
isn't assumed anywhere).

**Credit:** the approach is DS-Forever's "ARM64 copied-syscall fix" (https://github.com/Jreese702/DS-Forever, GPL-3.0,
whose Wine patch source isn't published), traced by disassembly of its published Wine package. This is an
independent implementation from that description; no DS-Forever file is used or redistributed.

## Build

On an x86_64 Linux host (tested: Ubuntu 24.04, 4 cores: about 10 minutes and 4 GB of disk):

```sh
sudo apt-get install git curl zstd clang lld llvm flex bison autoconf automake gettext python3 pkg-config \
    mmdebstrap debian-archive-keyring libfreetype-dev libwayland-bin
tools/wow-wine/build.sh                 # -> wow-wine-work/wine-GE-Proton11-12-aarch64-wow.tar.zst (+ .sha256)
STOCK=1 WORK=stock-work tools/wow-wine/build.sh   # the same Wine without patches/ (the "before" build)
```

Pinned inputs (all in `build.sh`; it refuses anything else):

| Input | Pin |
|---|---|
| GE-Proton (patch set and its prep script) | `GloriousEggroll/proton-ge-custom` tag `GE-Proton11-12` = `f85547f0ea51` |
| Wine | `ValveSoftware/wine` `fda79a585939` (GE-Proton11-12's `wine` submodule; Wine 11.0) |
| wine-staging | `wine-staging/wine-staging` `6cc805ea5713` (GE-Proton11-12's submodule) |
| PE toolchain | llvm-mingw `20261104` (ucrt, x86_64 host), SHA-256 `919380403de8…0926` |
| unix sysroot | Debian 12 bookworm arm64 from `snapshot.debian.org` `20261101T000000Z` (glibc 2.36) |

**Why GE's tree, not upstream wine-11.0:** it's the Wine the Thor already runs (GE-Proton11-12-aarch64), so the patch
is the only difference. `build.sh` prepares it exactly as GE does: the "(2) WINE PATCHING" section of GE's
`patches/protonprep-valve-staging.sh` (Valve's Wine + wine-staging + GE's hotfixes, then `autoreconf` and
`make_requests`), then GE's `make_vulkan`/`make_specfiles` step, then `patches/*.patch`.

Configure differences from GE's own aarch64 build, and why:

- `--enable-archs=aarch64` only (GE: `arm64ec,aarch64,i386`). WoW's client is native ARM64; no ARM64EC/x86
  emulation is needed (guide). Smaller and quicker.
- no ffmpeg, vosk, piper, OpenXR: GE builds those from its own submodules; WoW needs none of them. Valve's `winedmo`
  (Media Foundation decoding) links ffmpeg unconditionally, so it is disabled (`--disable-winedmo`); a Debian 12
  ffmpeg wouldn't match ROCKNIX's sonames anyway.
- no `wineopenxr` (`--disable-wineopenxr`): GE adds it and links it against its own OpenXR loader.
- Debian 12 sysroot instead of GE's Steam Runtime 4 (Debian 13): an older glibc floor, so it loads on ROCKNIX.
- no Wayland driver (`--without-wayland`): GE's Wayland-driver patches need libxkbcommon >= 1.8, which GE builds
  and ships itself. WoW on the Thor uses Wine's X11 driver through Xwayland (guide 00, section 1), so the Wayland
  driver is left out rather than adding another library to ship.
- Same optimisation flags as GE (`-O2 -march=armv8.2-a -mtune=cortex-x3`), no `-Werror`, `--disable-tests` (as GE;
  some staging tests don't build).

## Output

`wine-GE-Proton11-12-aarch64-wow.tar.zst` unpacks as `wine-wow/files/` in GE's layout:

```
wine-wow/files/bin/wine, wineserver, ...
wine-wow/files/lib/wine/aarch64-unix/      (ntdll.so, winex11.so, winevulkan.so, winebus.so, ...)
wine-wow/files/lib/wine/aarch64-windows/   (PE DLLs and programs)
wine-wow/files/share/wine/                 (wine.inf, NLS files, fonts)
wine-wow/files/share/doc/wine/             (COPYING.LIB, LICENSE, AUTHORS, the patches, build.sh, BUILD-INFO, NEEDED)
```

On the Thor, the suggested place is next to the PC-games runtime: `tar -C /data/pc/runtime -xf
wine-GE-Proton11-12-aarch64-wow.tar.zst` gives **`/data/pc/runtime/wine-wow/files/bin/wine`** (the path guide 05's
`run-wow` can default to). DXVK aarch64 isn't in this tree: keep using GE's (`files/lib/wine/dxvk/aarch64-windows/`
of the GE tree, copied into the prefix's `system32` as today).

## Results (2026-12-01)

- Build: about 6 minutes for the whole Wine on 4 cores (plus about 3 minutes of fetching and GE's patch
  preparation), 535 MB unpacked.
- `wine-GE-Proton11-12-aarch64-wow.tar.zst`: 37 MB, SHA-256
  `d56f7454a8fa92f7c5a00486406759109ac1e51532ddead6ea6dc449f7ef42ba`.
- Every one of the 258 thunks in the built `ntdll.dll` is the new form (`f9417e50` = `ldr x16, [x18, #0x2f8]`); GE's
  released `ntdll.dll` has the literal form in all of its thunks.
- Regression test: red on GE's own GE-Proton11-12-aarch64 release and on `STOCK=1`, green with the patch, on the main
  thread and on a new thread: [test/results.md](test/results.md). Wine's own ntdll tests: no difference between
  stock and patched within what qemu-user runs (same file).
- glibc floor 2.36 (Debian 12): the tree runs against the bookworm sysroot under qemu-user.
- Shared libraries linked directly (`share/doc/wine/NEEDED` in the archive): `libc.so.6`, `libm.so.6`,
  `libresolv.so.2`, `libX11.so.6`, `libXext.so.6` (winex11), `libudev.so.1` (winebus, mountmgr), `libasound.so.2`
  (winealsa), `libpulse.so.0` (winepulse), `libpcsclite.so.1` (winscard), `libdrm.so.2` + `libdrm_amdgpu.so.1`
  (amd_ags_x64 only: harmless if missing, that module just doesn't load). Loaded at run time with `dlopen` when
  present: libvulkan, libSDL2 (winebus' SDL pad backend), Xrandr/Xi/Xcursor/Xfixes/Xinerama/Xcomposite/Xrender/Xxf86vm,
  libGL/libEGL, freetype, fontconfig, gnutls, dbus.

### What only the Thor can tell

1. Unpack it (`tar -C /data/pc/runtime -xf wine-GE-Proton11-12-aarch64-wow.tar.zst`), point the 2026-12-01 launcher at
   `/data/pc/runtime/wine-wow/files/bin/wine` instead of GE's, same environment (`WINEESYNC=0 WINEFSYNC=0
   TU_DEBUG=noconform MESA_VK_WSI_PRESENT_MODE=mailbox DISPLAY=:0`, `WAYLAND_DISPLAY` unset).
2. Prefix: GE's was made by a Wine that also has ARM64EC and i386 parts. Wine updates a prefix when its version
   changes; if `wineboot` complains, use a fresh prefix (then DXVK aarch64 into `system32` and the overrides
   `d3d11,dxgi=n,b`, and the winebus SDL keys, as before).
3. `ldd /data/pc/runtime/wine-wow/files/lib/wine/aarch64-unix/winex11.so` and `.../ntdll.so`: nothing "not found".
4. The client's `gx.log` gets past `<IsGPUDriverOutOfDate> No` to "Detected Graphics Defaults", the window is
   mapped, and the login screen appears.
5. Optional: run `tools/wow-wine/test/run-test.sh /data/pc/runtime/wine-wow/files` (needs the test exe built on a PC
   with llvm-mingw; it is tiny) and Wine's `ntdll_test.exe virtual` natively, which qemu-user can't.

If it gets past the hang and fails later, the next suspect is DS-Forever's other patch, the "NLS fallback allocation
fix" (guide 00, section 4), not attempted here.

## Licence

Wine is LGPL-2.1-or-later. The binaries built here are Wine with GE-Proton's, wine-staging's and Valve's patches plus
`patches/` in this folder; their complete corresponding source is the pinned revisions above, prepared by `build.sh`
(which is also shipped inside the archive, with the patches and Wine's licence files). The test program is
LGPL-2.1-or-later too.
