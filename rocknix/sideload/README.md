# BananaOS's menu sideloaded onto a running ROCKNIX (AYN Thor)

The quick way to get the dual-screen menu onto a Thor that already runs ROCKNIX's SM8550 image, without building a
ROCKNIX image (the full route, with Banana's own emulators: `docs/THOR-ROCKNIX.md`). Only the menu, its helpers and
its scripts; games run in ROCKNIX's own emulators through `runemu.sh`.

```sh
tools/rocknix-sideload.sh build                  # aarch64 build (CROSS=<Buildroot host dir>, default the make thor one)
tools/rocknix-sideload.sh install <thor-ip>      # copies, sets up, switches the frontend now
tools/rocknix-sideload.sh uninstall <thor-ip> [--purge]
```

How it fits on ROCKNIX's read-only root:

| Piece | Where |
|---|---|
| The package's files (`usr/bin/banana-*`, `usr/libexec/banana`, `usr/share/banana`, `etc/banana`, `/data`, `usr/bin/adbd` for adb, `libssh2.so.1` and `libsmb2.so.1` for Files' SFTP and SMB, from the Buildroot sysroot: no ROCKNIX package has them as shared libraries) | `/storage/.banana/root`, the upper directory of an overlay over `/` at `/run/banana-root` |
| BananaDS | `/storage/bananads` (its own folder, as before): `kit/bananads/bananads-install.sh` puts in the binary (`BANANADS_BIN`, default the KMS + widescreen build `~/Projects/thor-rocknix/bananads/build-wide/bananads` from `~/sd-thor-wide`, branch `bananads/widescreen`), its launchers (`rocknix/sideload/bananads/`), shaders (`BANANADS_SRC/shaders`, default `~/sd-thor-wide`) and the in-game menu's fonts and sounds; the owner's `bananads.conf`, saves and states stay, the replaced binary is kept as `bananads.prev`. Without that build the kit has no BananaDS and the one on the Thor is left alone |
| The boot animation | `banana-bootsplash.service` (`/storage/.config/system.d`, wanted by `sysinit.target`): `/storage/.banana/bin/banana-bootsplash` draws the OLED boot's banana on the bottom panel's framebuffer until sway starts. The boot options in `/flash/loader/entries/rocknix.conf` get `console=tty3 logo.nologo vt.global_cursor_default=0` (ROCKNIX's logo and its console text off the panel); a ROCKNIX update that writes that file anew brings them back |
| The guard against a ROCKNIX update | `/storage/.banana/bin/banana-libcheck`, `banana-root.service`'s `ExecStartPre`: every ELF file of the sideload (`root/usr/bin`, `root/usr/lib`, `bin/`) must find each library it needs (the overlay's own, then ROCKNIX's `ld.so.conf` dirs, `/lib`, `/usr/lib`), the `GLIBC_2.x`-style symbol versions it asks for, and its program interpreter (read from the ELF files with ROCKNIX's `python3`; no `ldd`). Missing: the overlay stays down, so EmulationStation starts; the reason is in `/storage/.banana/libcheck.failed` (and the journal), and `099-banana` shows a toast (`mako-notify`, 40 s after autostart). A pass is cached in `libcheck.ok` (ROCKNIX's `OS_VERSION` + `BUILD_ID`, each sideload file's size and time): it runs again only when either changes (PC: 25 ms full, 3 ms cached). Tests: `rocknix/tests/libcheck.sh`, `real-image.sh` |
| The overlay | `banana-root.service` (`/storage/.config/system.d`, wanted by `rocknix.target`, before ROCKNIX's autostart) |
| Running in that view | `/storage/.banana/bin/banana-ns`: a mount namespace with `/dev /proc /sys /run /tmp /var /storage /flash` bound in, then `chroot` |
| The menu | `bananasway.service` (`banana-ns /usr/bin/start_banana.sh`); essway's drop-in runs the menu too, or EmulationStation when the overlay is missing |
| The frontend choice | `/storage/.config/autostart/099-banana` writes `profile.d/099-banana-ui_service` (UI_SERVICE) only when the overlay is mounted and `banana.frontend` isn't 0 |

Fallback: no overlay (or `banana.frontend = 0`) means EmulationStation, as ROCKNIX ships it.
Not included against the package: `usb-debug up` at boot (it reconfigures ROCKNIX's USB gadget). Settings > Network > USB
(File transfer, Network + SSH, adb, Off) sets ROCKNIX's usbgadget mode through `usb-debug mode`; usbgadget keeps it for the
next boot itself (`/storage/.cache/usbgadget/usbgadget.conf`, restored by ROCKNIX's autostart `081-usbgadget`).
The fourth choice, adb, is the sideload's own: Buildroot's android-tools `adbd` (4.2.2, from the Thor Buildroot's
`output/thor/target`, `ADBD=` to point elsewhere) in the overlay's `usr/bin`. `usb-debug mode adb` turns usbgadget's mode
off, makes a gadget of its own (`banana-adb`: FunctionFS's `adb` instance, high speed) and starts the transient unit
`banana-adbd` in ROCKNIX's view (`systemd-run`): FunctionFS mounted at `/dev/usb-ffs/adb`, `/storage/.banana/root/usr/bin/adbd`,
its endpoints waited for, then the bind to the UDC. Its shell is ROCKNIX's root shell, with no key prompt (this adbd has no
adb auth): anyone with a cable gets root while it is on. It isn't kept: a restart brings back usbgadget's own kept
mode (Off after adb). Uninstall takes it down first. Logs: `journalctl -u banana-adbd`, `/data/banana/logs/usb-debug.log`.
A ROCKNIX update replaces `/usr` under the overlay; the sideload stays in `/storage` and keeps working as long as the
libraries the binaries need are still there. `banana-libcheck` checks that at the first boot after the update and falls
back to EmulationStation when they aren't (`cat /storage/.banana/libcheck.failed`); install a sideload built for that
ROCKNIX, or put the old ROCKNIX back. The menu itself doesn't offer ROCKNIX updates (`HW_UPDATE=local`).
