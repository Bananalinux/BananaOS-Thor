# WoW Forever on the AYN Thor with Wine: a guide for cloud agents

**Goal:** World of Warcraft: Forever's native ARM64 Windows client (`_forever_/Wow-ARM64.exe`) starting and reaching
its **login screen** on the AYN Thor under BananaOS (ROCKNIX + the BananaOS menu), through an **aarch64 Wine 11**.
This guide is the hand-over from the on-device work of 2026-12-01: what already works, the exact bug that blocks the
client, the patch that fixes it, and how to build and hand back a Wine with it.

Cloud agents can't reach the handheld. Your job is the **Wine build and its patches** (plus anything checkable off the
device). Device tests are run by the owner's local session from what you hand back (see "Hand-back").

## 1. The hardware and the software around it

- AYN Thor: Snapdragon 8 Gen 2 (aarch64), **8 GB RAM** (7.3 GiB visible), Adreno 740.
- OS: ROCKNIX nightly with BananaOS's menu sideloaded. Graphics: Mesa **Turnip 26.2.4** (Vulkan), msm kernel driver
  (not KGSL). Compositor: sway 1.11 with **Xwayland** started on demand. Two panels: top DSI-2 1920x1080 (a turned
  portrait panel), bottom DSI-1 1240x1080 (touch).
- Windows games in BananaOS: `system/rootfs/usr/libexec/banana/pc-games` and `run-pc`. That path is x86-64 Wine on
  Box64 and is **not** for WoW. WoW uses an arm64-native Wine, started on its own (a `run-wow` launcher is planned).
- Display and pads, already solved for PC games and used the same way for WoW: Wine's **X11 driver through
  Xwayland** (Wine 11's Wayland driver takes the turned panel as 1080x1920 portrait), and Wine's **SDL pad backend**
  (`HKLM\System\CurrentControlSet\Services\winebus`: `DisableHidraw`=1, `Enable SDL`=1), so the Thor's pad
  (InputPlumber's virtual DualSense) is an XInput pad.

## 2. What already works (measured on the Thor)

- Wine 11.0 from the **GE-Proton11-12-aarch64** build (its `files/` tree used as a plain Wine: `files/bin/wine`,
  `WINEPREFIX` set, no Steam, no `proton` script) runs `Wow-ARM64.exe` natively.
- **DXVK aarch64** (`files/lib/wine/dxvk/aarch64-windows/{dxgi,d3d11}.dll` into `system32`, overrides
  `d3d11,dxgi=n,b`) creates a D3D11 device on Turnip: the client's `gx.log` says *"Dx11 Device Create Successful
  (334.5 ms)"*, Adreno 740, feature level 11_1, both monitors seen.
- Environment used: `WINEESYNC=0 WINEFSYNC=0 TU_DEBUG=noconform MESA_VK_WSI_PRESENT_MODE=mailbox`,
  `DISPLAY=:0`, `WAYLAND_DISPLAY` unset, shader caches in the game's folder.
- `Config.wtf`: `gxApi "D3D11"` (the client also started with `-d3d11`), 1920x1080, DS-Forever's low-memory set
  (`worldBaseMip 2`, `graphicsTextureResolution 0`, `componentTextureLevel 1`), `GamePadEnable 1`.
- Memory at the hang: client RSS 1.35 GB, ~4 GB available, no OOM kill.
- The client streams its game data from Blizzard's CDN by itself (~400 MB/min in the background).

## 3. The blocker: copied syscall stubs crash on arm64 Wine

After the device is created, the client's main thread sits at 100 % CPU right after the gx.log line
`<IsGPUDriverOutOfDate> No` (on a PC the next line, "Detected Graphics Defaults", follows within milliseconds). Its X
window (1920x1080) is created but never mapped. No error dialog, no `Errors/` folder.

gdb plus a 45 s `WINEDEBUG=+seh` trace show an endless exception storm:

- 26,261 `EXCEPTION_ILLEGAL_INSTRUCTION` at `Wow-ARM64.exe+0x10E14`, in still-encrypted code of the client's
  protection layer, which never finishes unpacking;
- an access violation at **pc = 0** coming from a **copied** ntdll syscall stub.

Why: the client copies ntdll's `Nt*` syscall stubs and calls the copies (Windows' own stubs work wherever they are
copied). Wine 11's aarch64 stub loads its dispatcher through a **PC-relative literal placed after `ret`**:

```
ldr x16, 1f        // literal relative to the stub's own address
ldr x16, [x16]
...
1: .quad __wine_syscall_dispatcher pointer
```

A copy of the stub is somewhere else, so the literal is read from the wrong place and the call jumps to garbage.

Ruled out (each tried on the Thor, same hang): the PC's residency indices moved aside; `.build.info` install fields
filled in; another arm64 Wine (proton-cachyos 11.0 arm64). The x64 `Wow.exe` under ARM64EC/FEX fails at once
("Wow_loader.dll failed to initialize, c0000005"): stay with `Wow-ARM64.exe`.

## 4. The fix (what DS-Forever's Wine does)

DS-Forever (GPL-3.0, https://github.com/Jreese702/DS-Forever) runs the same client on the same Thor under Android
with a Wine 11 carrying two local patches it calls the **"ARM64 copied-syscall fix"** and the **"NLS fallback
allocation fix"**. Its notices say the patch source isn't archived. Disassembling its published Wine package showed
the first one:

1. **Every `Nt*` stub reads the dispatcher from the thread's TEB**, so it works wherever it's copied:

   ```
   mov  x8, #<syscall id>
   mov  x9, x30
   ldr  x16, [x18, #0x2f8]     // x18 = TEB; dispatcher pointer stored at TEB+0x2f8
   blr  x16
   ret
   ```

   In Wine's source: `include/wine/asm.h`, the aarch64 `__ASM_SYSCALL_FUNC`, replace the literal load with
   `ldr x16, [x18, #0x2f8]` (and drop the literal).

2. **The unix side stores the dispatcher at TEB+0x2f8 for every thread**: `dlls/ntdll/unix/signal_arm64.c`, in
   `signal_init_threading` (the main thread) and `signal_alloc_thread` (every new thread), write
   `__wine_syscall_dispatcher`'s address to TEB offset `0x2f8`.

Check before you patch: that offset `0x2f8` is free in Wine 11's aarch64 TEB layout (`include/winternl.h`; it must
not overlap a field Wine or Windows code uses), or pick another free slot and use it on both sides consistently.
Also check other code that builds or parses stubs (e.g. `dlls/ntdll/loader.c`, `signal_arm64.c`'s syscall frame
handling, `winebuild`'s stub generation in `tools/winebuild/`) for assumptions about the old stub's size or layout.

If the client gets past the hang but fails later, the **NLS fallback allocation** patch is the next suspect (DS-Forever
names it; look at `dlls/ntdll/locale.c` / `unix/env.c` NLS file loading and fallbacks for allocation that fails when
the client's locale data isn't where Wine expects it).

## 5. Build

Base the build on the Wine the device already runs, so only the patch changes:

- **GE-Proton11-12's Wine source** (GloriousEggroll/proton-ge-custom tag `GE-Proton11-12`, its `wine` submodule), or
  upstream `wine-11.0` if GE's tree is impractical: say which, and why.
- Target: **aarch64 Linux** (unix side, glibc) + **aarch64 Windows PE** (`--enable-archs=aarch64`, PE side with
  llvm-mingw / clang `aarch64-w64-mingw32`). ARM64EC isn't needed for WoW.
- Output layout: the same as GE's `files/` tree (`bin/`, `lib/wine/aarch64-unix/`, `lib/wine/aarch64-windows/`,
  `share/wine/`), so it drops in for the GE tree on the device. DXVK aarch64 stays GE's.
- The device's glibc: ROCKNIX nightly (late 2026). Build against an older glibc (e.g. a Debian 12/13 or Ubuntu 24.04
  aarch64 sysroot) so it loads there; list the shared libraries the result needs (`readelf -d`) — the device has
  X11/Xext/Xrandr/Vulkan/SDL2/SDL3/PipeWire libs, not a full desktop.
- Keep the build reproducible: one script in the repo (e.g. `tools/wow-wine/build.sh`) with pinned source revisions
  and checksums, the patches as files (`tools/wow-wine/patches/*.patch`), and a README.

Tests you can run without the Thor:

- Build Wine's own `ntdll` tests for aarch64 and, if you have an aarch64 machine (or qemu-user), run them.
- Add a **regression test for the bug**: a tiny aarch64 Windows test program that copies an `Nt*` stub (e.g.
  `NtQuerySystemTime`) into fresh executable memory, calls the copy and checks the result — it must crash (or return
  garbage) on stock Wine 11 and pass with the patch. Show both runs (red before, green after), under qemu-user or on
  any aarch64 Linux box.

## 6. Hand-back

Push your work to a branch of this repo (one branch per agent, e.g. `wow-wine/<topic>`), and open a **draft PR**:

- the build script, the patches, the regression test and its red/green output;
- the built Wine as a `.tar.zst` (GE `files/` layout) **only if** it fits as a release asset or CI artifact — never
  committed into git; give its SHA-256;
- notes: Wine source revision, toolchain, glibc floor, `readelf -d` needs, anything you changed beyond the two
  patches, and what to try next on the device.

The owner's local session then runs it on the Thor: the same prefix and launcher as the 2026-12-01 run, with the Wine
tree swapped, and checks the client's `gx.log` gets past `<IsGPUDriverOutOfDate>` and the login screen appears.

## 7. Rules

- **No Blizzard files** anywhere in git, CI artifacts or releases: no client binaries, game data, `.build.info`,
  `Config.wtf` from a real install, logs containing account data. Test with your own test programs.
- **No credentials** of any kind, and nothing that handles them in this work.
- **Don't redistribute DS-Forever's Wine package** or any part of it. Implement the patch from the description above.
  DS-Forever's own GPL code and notices stay with DS-Forever.
- **Wine is LGPL-2.1+**: any Wine binary we publish must come with its full source and our patches (the build script
  + pinned revisions + patch files satisfy this; say so in the README).
- Credit the finding: the approach comes from DS-Forever's Wine ("ARM64 copied-syscall fix"), traced by disassembly
  of its published package.
- Keep the repo's house rules (`docs/` style; commit identity and attribution lines as the repo already uses them).

## 8. Later (not for this hand-over, for context)

- A Turnip from Mesa **26.3+** may be needed for WoW alone (an Adreno 740 shader-scheduler fix, Mesa commit
  `2f8dc9eaba06`, isn't in 26.2.x): userspace only, loaded with `VK_ICD_FILENAMES`.
- Storage: the client's background download grows to ~50 GB; a cap or the SD card will be needed before real play.
- The bottom-screen companion: DS-Forever's own, ported to run on Linux with **exactly the same behaviour as in
  DS-Forever** (the owner's requirement), after the client runs.
