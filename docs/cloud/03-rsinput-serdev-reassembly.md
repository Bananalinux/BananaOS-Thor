# 03: Upstream fix for ROCKNIX: the Thor's pad driver drops split serial frames

**Not for the owner's device** (the owner's rule: no kernel changes that need a new card). This is a patch offered
to ROCKNIX, whose kernel builds the driver in.

## The bug

The AYN Thor's controls come from an MCU over a serial line, driven by `rsinput`
(ROCKNIX: `projects/ROCKNIX/devices/SM8550/patches/linux/0031_input--Add-driver-for-RSInput-Gamepad.patch`; the
same driver for SM6115/SM4450/SM8750). Its serdev `receive_buf` callback, `rsinput_rx()`, treats **each buffer it is
handed as exactly one frame**: it checks the checksum over `count` bytes and drops the whole buffer on a mismatch
(`dev_warn_ratelimited(... "Checksum mismatch")`). serdev gives no such guarantee: a frame can arrive split over two
callbacks, or two frames in one. Then:

- a split frame fails the checksum twice and is dropped (both halves);
- the driver's own loop over `frame_length` in `rsinput_process_data()` handles several frames in one buffer, but a
  frame that starts in one buffer and ends in the next is lost.

On the owner's Thor: 9 "Checksum mismatch" warnings in ~2 hours of normal use (ratelimited, so possibly more).
A dropped frame that carried a state change (e.g. a trigger's release) is lost until the next change.

## The fix

Reassemble frames across callbacks: keep a per-device rx buffer (bounded, e.g. 2× the largest frame), append each
callback's bytes, then loop: find the 4-byte header (`A5 D3 5A 3D`), wait until the length field says the frame is
complete, check its checksum, process it, consume it; on a bad header or checksum, resync by dropping one byte and
searching for the next header (not the whole buffer). Return `count` (all bytes consumed into the buffer). Reset the
buffer on open/resume (see `1006-input-rsinput-add-pm-resume-...patch`).

## Deliver

- The patch against ROCKNIX's current SM8550 driver patch (and a note for the other SoCs' copies), in ROCKNIX's patch
  style, with a clear commit message.
- A **userspace test** of the reassembly logic: factor the parser into a function testable in a small C harness
  (compiled on the PC) that feeds byte streams split at every possible offset, glued frames, garbage between frames,
  corrupted checksums — the old logic must lose frames (red), the new one must not (green).
- Put it on branch `cloud/03-rsinput` of this repo under `rocknix/upstream/rsinput/` (patch + test + README). The
  owner decides about sending it to ROCKNIX.
