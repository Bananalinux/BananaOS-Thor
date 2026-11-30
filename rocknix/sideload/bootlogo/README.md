# The ROCKNIX logo off the Thor's boot

ROCKNIX's initramfs runs `/usr/bin/rocknix-splash` at every boot (`/init`'s `load_splash`). That program draws the
ROCKNIX wordmark on `/dev/fb0`, which shows on the top panel until `banana-bootsplash` turns it dark at about 2.6 s.
It isn't on the read-only system or in `/storage`, so the sideload can't reach it. What can reach it is the boot
entry: OpenABL boots ROCKNIX's Boot Loader Specification entries and passes their `initrd` lines to the kernel, and
the kernel unpacks that initrd over its built-in initramfs. A cpio holding only `usr/bin/rocknix-splash` replaces the
program for the entry that names it.

| File | What it is |
|---|---|
| `rocknix-splash` | The stand-in: draws nothing (or clears fb0: `--top black`), writes one line to the kernel log, exits 0 |
| `make-cpio.sh` | PC: builds `nologo.cpio` (newc, root, 0755, times 0: the same bytes each time) and prints its md5 and sha256 |
| `banana-bootlogo` | Thor: `status`, `install <cpio> <md5>`, `uninstall` |

`banana-bootlogo install` ADDS three files to the boot partition and changes none of ROCKNIX's:

- `/flash/banana/nologo.cpio`
- `/flash/loader/entries/banana.conf`: ROCKNIX's `rocknix.conf` line for line, titled BananaOS, with
  `initrd /banana/nologo.cpio` after `linux`
- `/flash/loader/loader.conf`: `default banana*`, so OpenABL starts that entry first

It copies `/flash/loader` to `/storage/.banana/bak/bootlogo-<time>/` first, writes each file as `.new`, compares its md5,
renames it, and mounts `/flash` read-only again. `uninstall` removes the three files.

If it goes wrong: OpenABL skips an entry whose initrd it can't read and starts `rocknix.conf`, unchanged, by itself. For
anything else, hold Volume Down at power-on, choose Boot entries, then ROCKNIX: that boots exactly as before. From
there, `banana-bootlogo uninstall`.

A ROCKNIX update rewrites `rocknix.conf` but not these files: `banana-bootlogo status` says when the two entries' options
differ, and `install` again copies the new ones.

Test: `rocknix/tests/bootlogo.sh` (in `rocknix/tests/run.sh`).
