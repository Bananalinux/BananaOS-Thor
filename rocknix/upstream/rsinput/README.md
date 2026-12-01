# rsinput: frames split across serdev callbacks (a fix offered to ROCKNIX)

The AYN Thor's controls come from an MCU over a serial line, read by ROCKNIX's `rsinput` driver (built into the
kernel). Its serdev callback took each buffer the UART handed it as exactly one frame, so a frame that came in two
pieces, or two frames that came together, failed the checksum and were dropped whole. A dropped frame that carried a
change (a trigger let go) stays lost until the next change. On the owner's Thor: 9 `Checksum mismatch` warnings in
about two hours (ratelimited).

This is a patch for ROCKNIX's kernel, **not** something BananaOS installs: the owner's Thor keeps its kernel. Nothing
here has been sent to ROCKNIX; the owner decides that.

| File | What |
|---|---|
| `1007-input-rsinput-reassemble-frames-split-across-serdev-callbacks.patch` | the fix, in ROCKNIX's patch style, for `projects/ROCKNIX/devices/SM8550/patches/linux/` (after `1006-...pm-resume...`) |
| `base/rsinput.c` | the driver the patch is made against: ROCKNIX's SM8550 `rsinput.c` (`0031` + the `rsinput.c` part of `1003` + `1006`), GPL-2.0 as in the original |
| `base/rebuild.sh` | `base/rsinput.c` again from a ROCKNIX checkout, and whether it still matches |
| `test/run.sh` | the test, red before and green after (below) |
| `test/rsinput-test.c`, `test/kshim.h` | the harness and the bit of kernel API it stands in for |

Made against ROCKNIX `distribution` at `1f458414f03e0ae6ce946c742f1580d1421c93b8` (2026-12-01), whose SM8550 kernel is
Linux 7.3.5. Numbered `1007` to sit after the last rsinput patch (`1006`) in `devices/SM8550/patches/linux/`. Neither
of this repo's pins has `1006`: the frontend's (`rocknix/ROCKNIX`, `4fc79d7c`) is older, and the Buildroot image's
(`buildroot/board/thor/ROCKNIX`, `6cf94dba`, Linux 7.2; its `linux-patches/` has `0031`, `1003`, `1005`) is too, so
there the patch's last hunk (the resume hook) fails. That is fine for an offering to ROCKNIX's current tree. If it is
ever wanted in the Buildroot image, it goes in `buildroot/board/thor/linux-patches-banana/` after a sync that brings
`1006` (the `rocknix-sync` skill: synced patches are never edited in place).

Checked as the `rocknix-sync` skill does: ROCKNIX's whole SM8550 series (`packages/linux/patches/mainline` and `7.3`,
then `devices/SM8550/patches/linux/`) applies to `linux-7.3.5.tar.xz` (sha256 as in ROCKNIX's `package.mk`), then
`1007` applies without fuzz, and the result is byte for byte the file the test builds.

## The bug

`rsinput_rx()` (the serdev `receive_buf`) copied the buffer, checked the checksum over all of it, and on a mismatch
dropped all of it. serdev hands over whatever the UART has, in any cut. So:

- a frame split over two calls fails in both halves: lost;
- two frames in one call (any even number; an odd number passes by luck, the XOR of the extra headers cancels) fail:
  all lost. `rsinput_process_data()` can walk several frames but only runs after the whole buffer passed;
- a call longer than `rx_buf` (1024) is dropped whole;
- one bad byte takes every frame in the same call with it.

## The fix

The driver keeps the bytes in a per-device buffer and takes frames out as they complete: find the header
`A5 D3 5A 3D` (bytes before it are skipped; the start of a header at the end is kept), wait until the length field's
frame is all there, check the checksum, process the frame, consume it. A length past `MCU_PKT_SIZE_MAX` or a bad
checksum drops **one** byte and searches again, so a corrupt frame never takes the good ones after it along. A
corrupted length that is still in range would make the parser wait for that many bytes, and the MCU may go quiet
before they come (if it only sends on change, a trigger's release could sit behind it): so while it waits, a
complete frame with a good checksum further on in the buffer ends the wait and the parser resyncs there. The
callback always consumes everything it gets (a long call is taken in pieces). `MCU_PKT_SIZE_MAX` is 1024, what the
old `rx_buf` held, so no frame the old driver took is refused; the buffer is 2 x 1024 bytes, behind a mutex
(`receive_buf` runs in process context), emptied on resume (`1006`).

Behaviour worth knowing when reviewing:

- A corrupted length field that is still in range holds the frames after it only until the next good one is
  complete (tests: "a wrong length in range", with more traffic after it and with the pad going quiet).
- The checksum is one XOR byte, so a frame cut at a corrupted length passes it one time in 256 and is delivered.
  The old driver has the same exposure; the fuzz test allows corrupted frames through but no good frame lost. A
  stricter `CMD_STATUS` length check (the handler reads 14 data bytes but only asks for 6) would close most of it;
  that is a separate change, left out because other MCUs may send shorter status frames.
- Also left as they are (ROCKNIX's, not this bug): `handle_cmd_status()` reads 14 data bytes after a check for 6, so
  a short status frame takes its right stick from the bytes after it; `handle_cmd_commod()` reads the sub-command
  before checking the payload length, and prints the version with its leading sub-command byte.

**Other SoCs.** The same `rsinput_rx()` and `rsinput_process_data()` are in ROCKNIX's SM8750 copy (identical; this
patch applies there with offsets after `0031`, `0508`, `1002`, `1300`, checked with `patch --dry-run`) and in SM6115
(`0063`) and SM4450 (`0016`), which differ only by `dev_dbg` instead of `dev_warn` and a `valid_frames` counter: the
same change applies by hand, keeping `drv->valid_frames++` in `rsinput_rx_frames()` next to the processed frame.

## The test

```sh
rocknix/upstream/rsinput/test/run.sh        # both; exit 0 when the old driver fails and the patched one passes
rocknix/upstream/rsinput/test/run.sh new    # just the patched driver
```

It builds the real driver file, `base/rsinput.c` and the same file with the patch applied, into a userspace program
(`test/kshim.h` stands in for the kernel; ASan/UBSan when the compiler has them). `rsinput_probe()` sets up the device,
then byte streams go to the `receive_buf` the driver registered. Each status frame carries its number in the left
stick, so what reached `input_sync()` says which frames came through, in order. Cases: one frame per call; 3 frames
split at every offset and at every pair of offsets; one byte per call; 2 to 5 frames glued in one call; 300 frames
(6900 bytes) in one call; garbage, a cut-off header and an out-of-range length between frames (and all of it split
at every offset); a bad checksum; a byte lost inside a frame; a wrong length in range, with more traffic after it and
with the pad going quiet; the version reply and a status frame, split; half a frame, a resume, then whole frames;
20 x 2000 frames cut at random with noise and corrupted frames. ROCKNIX's driver fails 13 of 14 (only one frame per
call passes); the patched one passes all.

The patched file also builds as a module against Linux 7.3.5 (ROCKNIX's SM8550 kernel; x86_64 defconfig, `W=1`) with
no new warnings (the one there, `dev_attr_rumble_enable` defined but not used, is in ROCKNIX's file already and stops
a `CONFIG_WERROR` build of it too).

## What the owner checks

- On a ROCKNIX kernel with the patch (not the owner's Thor, unless they choose to build one): the pad works, the
  `Checksum mismatch` warnings stay away in normal use, sleep and wake leave the pad working.
- The patch carries no `Signed-off-by`: add your own (`git am` then `git commit --amend -s`) if you send it.
