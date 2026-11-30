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
| The package's files (`usr/bin/banana-*`, `usr/libexec/banana`, `usr/share/banana`, `etc/banana`, `/data`, `usr/bin/adbd` for adb, `libssh2.so.1` and `libsmb2.so.1` for Files' SFTP and SMB, from the Buildroot sysroot: no ROCKNIX package has them as shared libraries) | `/storage/.banana/root`, the upper directory of an overlay over `/` at `/run/banana-root` |
| BananaDS | `/storage/bananads` (its own folder, as before): `kit/bananads/bananads-install.sh` puts in the binary (`BANANADS_BIN`, default the Thor build `~/Projects/thor-rocknix/bananads/build-quick/bananads` from `~/sd-thor-quick` (KMS, widescreen, the Thor's quick settings)), its launchers (`rocknix/sideload/bananads/`), shaders (`BANANADS_SRC/shaders`, default `~/sd-thor-quick`) and the in-game menu's fonts and sounds; the owner's `bananads.conf`, saves and states stay, the replaced binary is kept as `bananads.prev`. Without that build the kit has no BananaDS and the one on the Thor is left alone |
| The boot animation | `banana-bootsplash.service` (`/storage/.config/system.d`, wanted by `sysinit.target`): `/storage/.banana/bin/banana-bootsplash` draws the OLED boot's banana on the bottom panel's framebuffer until sway starts, and holds the top panel's backlight at 0 meanwhile (`--dark`: the kernel shows the same framebuffer there); the menu's start (`backlight restore`, from `/run/banana/boot-dark-0`) lights the top again, or the unit's own restore 20 s after it stops when the menu doesn't start. The boot options in `/flash/loader/entries/rocknix.conf` get `console=tty3 logo.nologo vt.global_cursor_default=0` (ROCKNIX's logo and its console text off the panel); a ROCKNIX update that writes that file anew brings them back |
| The guard against a ROCKNIX update | `/storage/.banana/bin/banana-libcheck`, `banana-root.service`'s `ExecStartPre`: every ELF file of the sideload (`root/usr/bin`, `root/usr/lib`, `bin/`) must find each library it needs (the overlay's own, then ROCKNIX's `ld.so.conf` dirs, `/lib`, `/usr/lib`), the `GLIBC_2.x`-style symbol versions it asks for, and its program interpreter (read from the ELF files with ROCKNIX's `python3`; no `ldd`). Missing: the overlay stays down, so EmulationStation starts; the reason is in `/storage/.banana/libcheck.failed` (and the journal), and `099-banana` shows a toast (`mako-notify`, 40 s after autostart). A pass is cached in `libcheck.ok` (ROCKNIX's `OS_VERSION` + `BUILD_ID`, each sideload file's size and time): it runs again only when either changes (PC: 25 ms full, 3 ms cached). Tests: `rocknix/tests/libcheck.sh`, `real-image.sh` |
| PokeDaisy, Artemis | `/storage/pokedaisy`, `/storage/artemis` and their Ports scripts, when the kit has them (below) |
| The overlay | `banana-root.service` (`/storage/.config/system.d`, wanted by `rocknix.target`, before ROCKNIX's autostart) |
| Running in that view | `/storage/.banana/bin/banana-ns`: a mount namespace with `/dev /proc /sys /run /tmp /var /storage /flash` bound in, then `chroot` |
| The menu | `bananasway.service` (`banana-ns /usr/bin/start_banana.sh`); essway's drop-in runs the menu too, or EmulationStation when the overlay is missing |
| ROCKNIX's parts the menu doesn't use | `banana-debloat.service` (after `banana-root.service`, before ROCKNIX's autostart) runs `/storage/.banana/bin/banana-debloat boot` while the overlay is mounted and `banana.frontend` isn't 0, for that boot only: touchkeyboard, rpcbind and ROCKNIX's install statistics masked in `/run`; ROCKNIX's `99-input.rules` overridden in `/run/udev/rules.d` so virtual input devices (gptokeyb's keyboard at every game start and quit) don't restart input_sense; an empty file bind-mounted over `/usr/config/system-dirs.conf` (no 145 ROM folders re-created on the card at each boot). `099-banana` runs `learn` (the card's partition into `system.gamesdevice`: no blkid scan at the next boot; a marker `/storage/.banana/gamesdevice.set` says it is BananaOS's) and `sway` (ROCKNIX's bottom-panel on/rotate/off exec becomes `output <bottom> transform 90`). Without the overlay, `boot` only takes BananaOS's `system.gamesdevice` back; `banana-debloat undo` (uninstall) takes it all back now; `banana-debloat status`. Survey: docs/superpowers/specs/2026-11-30-thor-debloat-survey.md |
| The frontend choice | `/storage/.config/autostart/099-banana` writes `profile.d/099-banana-ui_service` (UI_SERVICE) only when the overlay is mounted and `banana.frontend` isn't 0 |

Fallback: no overlay (or `banana.frontend = 0`) means EmulationStation, as ROCKNIX ships it.

## PokeDaisy and Artemis (optional kit parts)

The owner's two apps come along when their builds are on the PC that stages (each left out, with a note, when not;
an empty value leaves one out on purpose). Both are Apps tiles in the Thor menu through their Ports scripts
(`/storage/roms/ports/*.sh`: the `ports` system's entries are Apps tiles), as they were registered by hand; neither has
systems in `es_systems_custom.cfg` any more (the owner took PokeDaisy's out, 2026-11-14).

| App | Staged from | Installed by | Kept |
|---|---|---|---|
| PokeDaisy (Lidor Itzhari, GPL-3.0) | `POKEDAISY_PKG`, default `~/Projects/thor-rocknix/pokedaisy-build/out/pkg/pokedaisy-linux-aarch64` (`pokedaisy-build/build.sh`: the host + its three cores, branch `thor/two-screens`); the launchers `PokeDaisy.sh` (Ports) and `pokedaisy-rom.sh` from `rocknix/sideload/pokedaisy/` | `kit/pokedaisy/pokedaisy-install.sh` into `/storage/pokedaisy`: the package's files, each renamed into place; the replaced host as `pokedaisy-linux.prev` | `roms/`, `saves/`, `states/`, `host.ini`, `launcher.conf`, `DATA/` (never in the package) |
| Artemis | BananaOS' own fork (`rocknix/artemis/README.md`), built by `rocknix/artemis/build.sh` (`tools/rocknix-sideload.sh build` runs it when the Arch Linux ARM sysroot is there) into `ARTEMIS_FORK_BUNDLE` (`~/Projects/thor-rocknix/artemis-bananaos/bundle`); without that build, or with `ARTEMIS_BUNDLE=<bundle>`, the ported one of before (`~/Projects/thor-rocknix/artemis-bundle-androidui`). The Ports script `Artemis.sh` from `rocknix/sideload/artemis/` | `kit/artemis/artemis-install.sh`: the bundle as a whole into `/storage/artemis` (a new folder, then the two renamed: its libraries belong to its binary); the Artemis tab's folder (`/storage/.config/banana-data/artemis`) gets its first tile when it has none | `logs/` and anything else not in the bundle (moved into the new folder); the settings and pairing keys in `/storage/.config/Artemis Desktop Project` aren't touched |

`banana-kit-apply` runs both (install, and banana-swap at a boot that changes versions; Previous version brings the
apps of that version back too). Their Ports scripts are also kept in `/storage/.banana/ports`, and `099-banana`
(autostart, after ROCKNIX's automount has put the games card on `/storage/roms`) copies them to `roms/ports` when
missing or different. They add about 40 MB (PokeDaisy) and 110 MB (Artemis) to the kit, so to an update package and
to `/storage/.banana/kit` and `prev/kit`. Only on the device, not reproduced here: which Artemis bundle is installed
now (the `androidui` one is the newer, `deploy-androidui.sh`), the pairing with the PC, PokeDaisy's `launcher.conf`
(`SHARED_SAVES`), and the apps' tile icons (the menu's own, or scraped).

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
