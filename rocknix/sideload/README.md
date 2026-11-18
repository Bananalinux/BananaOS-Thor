# BananaOS's menu sideloaded onto a running ROCKNIX (AYN Thor)

The quick way to get the dual-screen menu onto a Thor that already runs ROCKNIX's SM8550 image, without building a
ROCKNIX image (the full route, with Banana's own emulators: `docs/THOR-ROCKNIX.md`). Only the menu, its helpers and
its scripts; games run in ROCKNIX's own emulators through `runemu.sh`.

```sh
tools/rocknix-sideload.sh build                  # aarch64 build (CROSS=<Buildroot host dir>, default the make thor one)
tools/rocknix-sideload.sh install <thor-ip>      # copies, sets up, switches the frontend now
tools/rocknix-sideload.sh uninstall <thor-ip> [--purge]
tools/rocknix-sideload.sh package <out.tar>      # the same files as an update package for the menu (below)
```

How it fits on ROCKNIX's read-only root:

| Piece | Where |
|---|---|
| The package's files (`usr/bin/banana-*`, `usr/libexec/banana`, `usr/share/banana`, `etc/banana`, `/data`, `libssh2.so.1`) | `/storage/.banana/root`, the upper directory of an overlay over `/` at `/run/banana-root` |
| BananaDS | `/storage/bananads` (its own folder, as before): `kit/bananads/bananads-install.sh` puts in the binary (`BANANADS_BIN`, default the KMS + widescreen build `~/Projects/thor-rocknix/bananads/build-wide/bananads` from `~/sd-thor-wide`, branch `bananads/widescreen`), its launchers (`rocknix/sideload/bananads/`), shaders (`BANANADS_SRC/shaders`, default `~/sd-thor-wide`) and the in-game menu's fonts and sounds; the owner's `bananads.conf`, saves and states stay, the replaced binary is kept as `bananads.prev`. Without that build the kit has no BananaDS and the one on the Thor is left alone |
| The boot animation | `banana-bootsplash.service` (`/storage/.config/system.d`, wanted by `sysinit.target`): `/storage/.banana/bin/banana-bootsplash` draws the OLED boot's banana on the bottom panel's framebuffer until sway starts. The boot options in `/flash/loader/entries/rocknix.conf` get `console=tty3 logo.nologo vt.global_cursor_default=0` (ROCKNIX's logo and its console text off the panel); a ROCKNIX update that writes that file anew brings them back |
| The guard against a ROCKNIX update | `/storage/.banana/bin/banana-libcheck`, `banana-root.service`'s `ExecStartPre`: every ELF file of the sideload (`root/usr/bin`, `root/usr/lib`, `bin/`) must find each library it needs (the overlay's own, then ROCKNIX's `ld.so.conf` dirs, `/lib`, `/usr/lib`), the `GLIBC_2.x`-style symbol versions it asks for, and its program interpreter (read from the ELF files with ROCKNIX's `python3`; no `ldd`). Missing: the overlay stays down, so EmulationStation starts; the reason is in `/storage/.banana/libcheck.failed` (and the journal), and `099-banana` shows a toast (`mako-notify`, 40 s after autostart). A pass is cached in `libcheck.ok` (ROCKNIX's `OS_VERSION` + `BUILD_ID`, each sideload file's size and time): it runs again only when either changes (PC: 25 ms full, 3 ms cached). Tests: `rocknix/tests/libcheck.sh`, `real-image.sh` |
| The overlay | `banana-root.service` (`/storage/.config/system.d`, wanted by `rocknix.target`, before ROCKNIX's autostart) |
| Running in that view | `/storage/.banana/bin/banana-ns`: a mount namespace with `/dev /proc /sys /run /tmp /var /storage /flash` bound in, then `chroot` |
| The menu | `bananasway.service` (`banana-ns /usr/bin/start_banana.sh`); essway's drop-in runs the menu too, or EmulationStation when the overlay is missing |
| The frontend choice | `/storage/.config/autostart/099-banana` writes `profile.d/099-banana-ui_service` (UI_SERVICE) only when the overlay is mounted and `banana.frontend` isn't 0 |

Fallback: no overlay (or `banana.frontend = 0`) means EmulationStation, as ROCKNIX ships it.

## Updates from the card

No network host: a new version is a file put on the card, and the menu installs it.

- **The package**: `tools/rocknix-sideload.sh package <out.tar>` (`--from <staged dir>` packs one `stage` made) writes
  `banana-rocknix-<version>.sideload.tar`, an uncompressed tar of two files: `payload.tar.gz` (`root/` and `kit/`,
  what `install` copies) and `manifest` (`key=value` lines: `format=1`, `kind=banana-rocknix-sideload`, `version`,
  `arch=aarch64`, `commit`, `built`, `sha256` and `size` of `payload.tar.gz`, `kbytes` unpacked). The version is the
  staged root's `/etc/banana/version`: `SIDELOAD_VERSION`, by default `VERSION-sideload.<UTC yyyymmddHHMM>` (ranked
  below the release `VERSION` itself and by build time among themselves).
- **Where it goes**: `banana/updates` on the card, `/storage/.config/banana-data/banana/updates` (Samba: the `config`
  share, `banana-data/banana/updates`). Never `/storage/.update`: ROCKNIX's own boot installs whatever tar is there as
  a ROCKNIX update.
- **Installing**: Settings > System > Updates > Update lists it as "Install Banana <version> from the card" (Newer /
  Older / This version). A twice runs `update apply`: the manifest's kind and arch, room on the card, the payload's
  SHA-256, unpacked into `/storage/.banana/new.tmp`, its programs through `banana-libcheck` against the running ROCKNIX,
  then renamed to `/storage/.banana/new` (with the manifest). Nothing running is touched; A restarts.
- **The swap, at the next boot**: `banana-swap`, `banana-root.service`'s first `ExecStartPre` (before
  `banana-libcheck` and before the overlay mounts, so the upper directory is never swapped under a mount). It runs the
  lib check on `new/` (`LIBCHECK_UPPER`/`LIBCHECK_BIN`, its results kept apart); passed: `root` + `kit` move to
  `prev/`, `new/` becomes `root` + `kit` (the overlay's old `work` goes with it), then the new kit is applied
  (`banana-kit-apply`: `/storage/.banana/bin`, the units, autostart; units changed take effect at the boot after).
  Failed: `root` stays, `new/` is dropped, and the reason is in `/storage/.banana/update.failed` (shown on the Update
  page). Every outcome is a line in `/storage/.banana/update.log`.
- **Previous version**: the row is there when `/storage/.banana/prev` holds a version. A twice runs `update switch`
  (`/storage/.banana/rollback`, an update staged meanwhile dropped) and restarts; `banana-swap` swaps `root` and `prev`
  (after the same lib check), so Previous version then goes forward again. `install` from the PC also keeps the version
  it replaces as `prev`.
- **Power gone half way**: each swap writes its operation and step to `/storage/.banana/swap` before the step; the next
  boot finishes it from there (every step can run again after being cut off). No `root` at all and nothing to finish:
  `prev` is brought back. The unit's condition is `/storage/.banana` itself, so it still runs then.
- ROCKNIX's `/flash` and its own update are never touched.

Not included against the package: `usb-debug up` at boot (it reconfigures ROCKNIX's USB gadget). Settings > Network > USB
(File transfer, Network + SSH, Off) sets ROCKNIX's usbgadget mode through `usb-debug mode`; usbgadget keeps it for the
next boot itself (`/storage/.cache/usbgadget/usbgadget.conf`, restored by ROCKNIX's autostart `081-usbgadget`).
A ROCKNIX update replaces `/usr` under the overlay; the sideload stays in `/storage` and keeps working as long as the
libraries the binaries need are still there. `banana-libcheck` checks that at the first boot after the update and falls
back to EmulationStation when they aren't (`cat /storage/.banana/libcheck.failed`); install a sideload built for that
ROCKNIX, or put the old ROCKNIX back. The menu itself doesn't offer ROCKNIX updates (`HW_UPDATE=local`).
