# WoW Forever's Wine on the Thor: the device checklist

This is for the owner's local session, with the Thor in hand. It follows the `thor-bringup` skill's form: what runs,
how to check it, what to fall back to, then the loop. The setup is the 2026-12-01 run (guide 00, sections 1 and 2):
ROCKNIX nightly + BananaOS's menu, sway + Xwayland, GE-Proton11-12-aarch64's DXVK, the client's
`_forever_/Wow-ARM64.exe`. The only change is the Wine tree.

| Piece | Started by | Check on the Thor | Fallback | Doc |
|---|---|---|---|---|
| Wine with the copied-syscall fix (`wine-wow/files`) | the 2026-12-01 launcher, for now (guide 05's `run-wow` later) | `wine --version` = `wine-11.0 (Staging)`; `ldd` on its unix modules finds everything; WoW's `gx.log` gets past `<IsGPUDriverOutOfDate> No` | GE-Proton11-12-aarch64's own `files/` (the tree before the swap) | `tools/wow-wine/README.md` |
| The fix itself | ntdll in every process | `copied-syscall.exe` prints `PASSED: 0 failure(s)` (step 5) | none: without it the client hangs | `test/results.md` |
| DXVK aarch64 | the prefix (`system32`, overrides `d3d11,dxgi=n,b`) | `gx.log`: "Dx11 Device Create Successful" | unchanged from 2026-12-01 | guide 00, section 2 |

## The loop

1. **Shell.** Connect over SSH as for the 2026-12-01 run. Everything below is busybox `sh`. On ROCKNIX `/data` is
   a folder of `/storage`.

2. **Get the archive and check it.** Build it on a PC with `tools/wow-wine/build.sh`; it can't be published from the
   cloud session. It must come out as SHA-256
   `82a3e0789bfda781fc9e7bf386ce7cce03eca8a2f884226d65ef65c832afb7a6` (the build is bit-reproducible). Copy it to the Thor, then:

   ```sh
   sha256sum wine-GE-Proton11-12-aarch64-wow.tar.zst      # 82a3e0789bfd...b7a6
   mkdir -p /data/pc/runtime
   zstd -dc wine-GE-Proton11-12-aarch64-wow.tar.zst | tar -C /data/pc/runtime -xf -
   W=/data/pc/runtime/wine-wow/files
   $W/bin/wine --version                                   # wine-11.0 (Staging)
   cat $W/share/doc/wine/BUILD-INFO                        # GE-Proton11-12-aarch64-wow, the pins
   ```

   If `zstd` is missing on the Thor, unpack it on the PC and copy the `wine-wow/` folder across.

3. **Libraries.** Expect nothing "not found":

   ```sh
   for f in $W/lib/wine/aarch64-unix/ntdll.so $W/lib/wine/aarch64-unix/winex11.so \
            $W/lib/wine/aarch64-unix/winebus.so $W/lib/wine/aarch64-unix/win32u.so $W/bin/wineserver; do
       echo "== $f"; ldd "$f" | grep -i 'not found'
   done
   ```

   - `amd_ags_x64.so` may lack `libdrm_amdgpu.so.1`. That's harmless: only AMD's AGS uses it.
   - If anything else is missing, report the name. The build links against Debian 12 (glibc 2.36).

4. **Prefix.** First try the 2026-12-01 prefix as it is: the same `WINEPREFIX`, and the launcher's `wine` replaced by
   `$W/bin/wine`. Wine updates a prefix whose Wine changed.
   - If `wineboot` errors, or programs fail with `c0000135`, start a new prefix: `WINEPREFIX=<new> $W/bin/wine
     wineboot -i`. Then redo the 2026-12-01 setup:
     - DXVK aarch64 `dxgi.dll`/`d3d11.dll` from the GE tree's `files/lib/wine/dxvk/aarch64-windows/` into
       `drive_c/windows/system32`;
     - the overrides `d3d11,dxgi=n,b`;
     - `HKLM\System\CurrentControlSet\Services\winebus` `DisableHidraw`=1 and `Enable SDL`=1.
   - Why it might error: GE's prefix was made by a Wine with ARM64EC and i386 parts, and this tree has neither.

5. **The fix, on its own (optional, 1 minute).**
   - Build `copied-syscall.exe` on the PC: `aarch64-w64-mingw32-clang -O2 -o copied-syscall.exe
     tools/wow-wine/test/copied-syscall.c` (llvm-mingw).
   - Copy it into the prefix's `drive_c`, then run:

   ```sh
   WINEDEBUG=-all $W/bin/wine 'C:\copied-syscall.exe'
   ```

   Expect 4 `ok` lines and `PASSED: 0 failure(s)`. With GE's own `files/bin/wine` the same program prints
   `FAILED: 4 failure(s)` (the "red" side, natively).

6. **WoW.** Use the 2026-12-01 environment unchanged (`WINEESYNC=0 WINEFSYNC=0 TU_DEBUG=noconform
   MESA_VK_WSI_PRESENT_MODE=mailbox DISPLAY=:0`, `WAYLAND_DISPLAY` unset), started with `-d3d11`. Watch the client's
   `Logs/gx.log`:
   - `Dx11 Device Create Successful`: as before.
   - **`<IsGPUDriverOutOfDate> No` followed by `Detected Graphics Defaults`**: this line is the fix working.
   - The 1920x1080 window is mapped on the top screen, and the **login screen** appears.
   - `top`: the main thread no longer sits at 100 % CPU after the device is created.

7. **If it still hangs at the same place**, record it:

   ```sh
   WINEDEBUG=+seh,+loaddll $W/bin/wine ... 2>/data/banana/logs/wow-seh.log    # 30-45 s, then stop the client
   grep -c 'EXCEPTION_ILLEGAL_INSTRUCTION\|c000001d' /data/banana/logs/wow-seh.log
   grep -m5 'c0000005' /data/banana/logs/wow-seh.log
   ```

   - An access violation at `pc = 0`, or one coming from a copied stub, means the fix isn't in effect. Check that
     `wine-wow` is really the tree in use (`BUILD-INFO`) and that step 5 passes.
   - A different storm (another address) is a new problem. Report the first 50 exception lines.

8. **If it gets past the hang and fails later**, the next suspect is DS-Forever's other patch, the "NLS fallback
   allocation fix" (guide 00, section 4). Report the last `gx.log` lines and the stderr tail, and grep for `nls`
   (`WINEDEBUG=+nls,+module`).

9. **Report back** (into `docs/thor/` or the PR):
   - the steps that passed;
   - the `ldd` output if anything was missing;
   - the `gx.log` lines after `<IsGPUDriverOutOfDate>`;
   - whether the login screen appeared;
   - the exception counts from step 7 if it didn't.

   Never paste Blizzard files, account data or `Config.wtf` from the real install.

## Sharp edges

- This tree has no ARM64EC, no i386 part and no Wayland driver: WoW uses X11 through Xwayland, as on 2026-12-01.
  Don't point x86 PC games (`run-pc`) at it.
- `winedmo` (Media Foundation decoding) isn't in this tree. WoW plays its own movies; a missing-DLL message for
  `winedmo` is expected and harmless.
- Keep GE's tree in place until the login screen has been reached with this one: switching back is just pointing
  the launcher at GE's `files/bin/wine` again.
