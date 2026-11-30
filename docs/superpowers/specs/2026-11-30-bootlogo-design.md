# The ROCKNIX logo off the Thor's boot: design

Owner's request (2026-11-30): "remove the ROCKNIX logo from the boot animation (probably means creating and flashing a
new img)." Short answer: no new image and no flashing are needed. The logo is drawn by one program in ROCKNIX's
initramfs. A boot entry can replace that program by adding three small files to the boot partition, without changing
any of ROCKNIX's files. That is still a write to the boot partition, so it waits for the owner's OK.

## 1. What draws what during the boot, in order

| # | Time | Stage | What shows | Where it comes from | Evidence |
|---|---|---|---|---|---|
| 1 | power-on | XBL UEFI (AYN's firmware) | **"ayn"** (white on black), top panel | The `splash` partition (sde63): a `DDPH` header and a 1080x1920 32-bit BMP at offset 16 KiB. AYN's UEFI config: `EnableSecurityHoleForSplashPartition = 0x1`, `EnableDisplayImageFv = 0x0` | dump `bootlogo-work/dev/splash.img` → `splash-preview.png`; strings in `uefi_a.img` |
| 2 | about 1 s | OpenABL v1.2 (abl_a = abl_b = `/flash/openabl/abl_signed-SM8550.elf`, sha256 `2a2808d1…` = the official v1.2) | nothing of its own: keeps the "ayn" logo | Its *Custom boot logo* setting is off by default ("splash: the manufacturer's logo kept (Custom boot logo is off)"). Turned on, it would show BMPs from `\logo\` on the boot drive, or the OpenABL wordmark | OpenABL README + `Menu/BootSplash.c` (GPL-3.0, github.com/OpenHandheldCollective/OpenABL, tag v1.2); strings of the decompressed FV of the device's ABL |
| 3 | 0.41 s | Kernel: msm DRM, built in, takes the panels | black. The kernel logo (`CONFIG_LOGO=y`) is off through `logo.nologo`, and the console is on tty3 (the boot-option change from 2026-11-18) | `fb0` becomes `msmdrmfb` at 0.79 s, before `/init` | `dmesg`: `[0.411] msm_dpu … bound ae96000.dsi`, `[0.786] fb0: msmdrmfb`, `[0.795] Run /init` |
| 4 | about 1-2.6 s | **ROCKNIX initramfs `/init` → `load_splash` → `/usr/bin/rocknix-splash`** | **the ROCKNIX wordmark** ("ROCK" red, "NIX" grey) on fb0, seen on the top panel | ROCKNIX/rocknix-splash: the logo is SVG path data compiled into the program (`main.c`), with no option and no file to swap. `load_splash` runs on every boot, `quiet` or not, between `mount_storage` and `check_update` | ROCKNIX `projects/ROCKNIX/packages/sysutils/busybox/scripts/init` (`load_splash() { /usr/bin/rocknix-splash …`), `virtual/initramfs/package.mk` (`rocknix-splash:init`); the device's own initramfs: see 1a |
| 5 | 2.6 s | BananaOS `banana-bootsplash.service` | the banana on the bottom; top backlight held at 0 | sideload kit (`rocknix/sideload/banana-bootsplash.service`) | `dmesg`: `[2.611] Started banana-bootsplash.service` |
| 6 | ~8 s | sway + menu | the menu; the top lights again | | |

So the ROCKNIX logo the owner sees is **#4**. The note from 2026-11-18 that blamed OpenABL ("binary-only, logo in the
LZMA FV") was wrong. OpenABL's source is public (GPL-3.0), and v1.2 draws no ROCKNIX logo. `banana-bootsplash` can't
hide #4 because it starts after it (systemd is at 2.47 s), and the sideload can't reach it because the initramfs is
inside `/flash/KERNEL`, not on `/storage` or the system image.

### 1a. The device's own initramfs

`/flash/KERNEL` (md5 `3204f808…` = `KERNEL.md5`) is an uncompressed arm64 Image, and its built-in initramfs is a
gzip cpio at offset 28853596 (7.8 MB unpacked; extracted to `~/Projects/thor-rocknix/bootlogo-work/dev/initramfs`).
It contains `/usr/bin/rocknix-splash`, a 68 KB aarch64 ELF holding the ROCKNIX SVG path (`M -0.002 140.106 …`, the
"R"). Its `/init` has `load_splash() { /usr/bin/rocknix-splash …` (line 486), called between `mount_storage` and
`check_update` (lines 1305-1307), with no `set -e`. `usr/bin` is a real directory (`bin` → `usr/bin`), and there is
no `cat` link, only `busybox`, so the stand-in calls `/usr/bin/busybox cat`. Unpacking the stand-in cpio over a copy
of this tree changes exactly one file (`diff -rq`: only `usr/bin/rocknix-splash`).

## 2. Approaches

### A. A BananaOS boot entry with a one-file initrd (recommended)

OpenABL boots ROCKNIX's Boot Loader Specification entry (`/flash/loader/entries/rocknix.conf`) and supports `initrd`
lines: it hands the file to the kernel through `LINUX_EFI_INITRD_MEDIA_GUID` (`Boot/LinuxBoot.c`). The kernel unpacks
its built-in initramfs first, then the initrd over it (`init/initramfs.c`; `CONFIG_BLK_DEV_INITRD=y`, no
`INITRAMFS_FORCE`). A 1.5 KB cpio holding only `usr/bin/rocknix-splash`, a three-line `sh` script that draws nothing,
therefore replaces the program for that entry only.

Three files are **added** to `/flash`; none of ROCKNIX's are changed:

| File | Content |
|---|---|
| `/flash/banana/nologo.cpio` | the stand-in (`rocknix/sideload/bootlogo/make-cpio.sh`, reproducible: md5 `6c895cfa0097f13fa13805ae4feb9957`) |
| `/flash/loader/entries/banana.conf` | `rocknix.conf` line for line, `title BananaOS`, plus `initrd /banana/nologo.cpio` |
| `/flash/loader/loader.conf` | `default banana*` (OpenABL's `BlsLoaderConfDefault`) |

- **Good:** ROCKNIX's entry stays as it is and still boots the old way, as a fallback that needs no PC. If OpenABL can't
  read the initrd, it skips the entry ("can't read initrd", `Booter.c`) and starts the next one, `rocknix.conf`. A
  ROCKNIX update keeps these files: its `update.sh` copies `loader/*` over but deletes nothing. Undo = delete three
  files. The stand-in writes `banana-bootlogo: ROCKNIX's boot logo skipped` to the kernel log, which proves it ran.
- **Bad:** `banana.conf`'s options are a copy. After a ROCKNIX update that changes the boot options, the copy is stale
  until `banana-bootlogo install` runs again (`status` reports it). It is a write to the boot partition, done once.

### B. `/flash/post-flash.sh` (ROCKNIX's own hook)

ROCKNIX's `/init` sources `/flash/post-flash.sh` right after mounting `/flash` (`mount_flash`), before `load_splash`.
A one-line `load_splash() { :; }` in it would remove the logo for **every** entry.

- **Good:** one file, no copied options, so nothing goes stale after an update.
- **Bad:** the file is sourced into PID 1. A mistake in it, or a different `/init` in a later ROCKNIX, can stop
  **both** entries from booting. Then only a ROCKNIX SD card (OpenABL boot source = SD) can delete the file. Being
  shared by every entry also makes this fallback-free. Not recommended.

### C. A rebuilt KERNEL (initramfs without rocknix-splash), or a new image

- **Bad:** a 34 MB kernel replaced on the boot partition. A ROCKNIX update brings the logo back. A kernel that doesn't
  start leaves no ROCKNIX entry to fall back to, unless it goes in as a separate file and entry, which is A with more
  weight. A full image means a reflash and the owner's setup redone. Not recommended. The owner's guess ("a new img")
  isn't needed.

### Not covered: the "ayn" logo (#1)

It lives in AYN's `splash` firmware partition. Changing it means writing a firmware partition that XBL reads before
anything else, with Qualcomm EDL as the only way back. OpenABL's *Custom boot logo* (menu setting plus `\logo\*.bmp`
on `/flash`) can draw over it about a second later, but "ayn" still flashes first. Left alone unless the owner asks.

## 3. Recommendation

**A**, with the stand-in that draws nothing (`--top keep`). The top panel stays black from the msm takeover (0.4 s)
until the menu lights it. The boot is then: "ayn" (firmware) → black top + the banana on the bottom → menu.

## 4. Risk and recovery

| What could go wrong | What happens | Way back |
|---|---|---|
| The cpio can't be read (missing, renamed) | OpenABL skips banana.conf and boots rocknix.conf | none needed; ROCKNIX logo as before |
| The cpio is unpacked but broken | the kernel logs "Initramfs unpacking failed" and goes on with the built-in initramfs | none needed |
| The stand-in fails | `/init` doesn't check `rocknix-splash`'s exit status; at worst it doesn't run | none needed |
| banana.conf boots but something else breaks | | Volume Down at power-on → Boot entries → ROCKNIX (the untouched entry), then `banana-bootlogo uninstall` |
| A write to /flash is cut off | each file goes in as `.new`, md5-checked, then renamed; `rocknix.conf` is never opened for writing | `uninstall`; backup of `/flash/loader` on the Thor (`/storage/.banana/bak/bootlogo-<time>/`) and on the PC |
| OpenABL itself | untouched (no ABL flash) | Android still on Volume Up |

## 5. The prepared change (branch thor/bootlogo, not deployed)

- `rocknix/sideload/bootlogo/rocknix-splash`, `make-cpio.sh`, `banana-bootlogo`, `README.md`
- `rocknix/tests/bootlogo.sh` (in `rocknix/tests/run.sh`): reproducible cpio, cpio unpacked over a stand-in
  initramfs, install / status / uninstall on a made-up `/flash`, rocknix.conf never changed, refusals (wrong md5,
  someone else's loader.conf). Mutation check: removing the initrd line, or the uninstall's `rm`, makes it fail.

Steps on the Thor, **only after the owner's OK** (under `flock /run/thor-panels.lock`, nobody playing):

```sh
# PC
rocknix/sideload/bootlogo/make-cpio.sh /tmp/nologo.cpio          # md5 6c895cfa0097f13fa13805ae4feb9957
ssh root@192.168.50.160 'cp -a /flash/loader /storage/.banana/bak/'   # (install makes its own copy too)
scp -r root@192.168.50.160:/flash/loader ~/Projects/thor-rocknix/bootlogo-work/flash-loader-before/
scp /tmp/nologo.cpio rocknix/sideload/bootlogo/banana-bootlogo root@192.168.50.160:/storage/.banana/
ssh root@192.168.50.160 'sh /storage/.banana/banana-bootlogo install /storage/.banana/nologo.cpio 6c895cfa0097f13fa13805ae4feb9957'
ssh root@192.168.50.160 'sh /storage/.banana/banana-bootlogo status; cat /flash/loader/entries/banana.conf'
# a reboot in its own command, with the coordinator's OK; the owner watches the top panel
# after: dmesg | grep banana-bootlogo:   (the line proves the entry and the stand-in ran)
#        DSI errors 0, both panels' screenshots of the menu
```

## 6. Questions for the owner

1. OK to add the three files to the Thor's boot partition (approach A) and reboot once to check it?
2. The top panel during the boot: black (recommended, as chosen on 2026-11-19), or the banana on the top as well?
   The latter would mean drawing it in the stand-in: more code in the boot path.
3. Should the "ayn" firmware logo stay? (Recommended: yes. Replacing it means writing a firmware partition.)
