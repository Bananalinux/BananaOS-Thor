# Verification of review 06 (Buildroot external tree, AYN Thor board): BR-01 .. BR-08, plus BR-V1

Checked against the working tree, including the uncommitted switch to `BR2_PACKAGE_BANANA_WL`. Tools used:

- Buildroot 2026.02.3 (tag clone) with `buildroot-patches/000{1,2,3}` applied: `make banana_thor_defconfig`, `show-info`
  and `printvars`.
- The linux-7.2 tarball. Its sha256 matches kernel.org's `sha256sums.asc` and `board/thor/ROCKNIX`.
- OpenABL v1.2: its README, `LICENSES.md` and release archive.
- ROCKNIX at `6cf94dba`: `devices/SM8550/bootloader/update.sh`, `bootloader/mkimage`, `packages/linux/package.mk`.

## BR-01: DOWNGRADE (low). Implement the merged fix below; SYS-04 (docs/review/05, verify-03-05) is a DUPLICATE

OpenABL v1.2's README (tag `v1.2`, the version `package/openabl` pins) settles what the review left open:

- Boot order on each drive: "Boot Loader Specification entries and unified kernel images, **then** extlinux.conf". So
  the Thor boots `loader/entries/banana.conf`, not extlinux.conf.
- Device model: "the `.dtb` files in `\boot\grub`, `\dtbs`, `\dtbs\qcom`, `\dtb` or `\dtb\qcom` ... **A boot entry's
  own devicetree takes precedence.**"

`banana.conf` and every extlinux `LABEL` name `devicetree`/`FDT /<slot>/qcs8550-ayn-thor.dtb`, and `set_default`
switches both. So the stale `dtbs/qcom/` copy is never loaded. It is also not "not found" (`\dtbs\qcom` is a searched
path). Three parts of the finding are wrong: the OTA kernel/DT mismatch, the rollback mismatch, and "the menu may not
find it". What is left: a dead spare file and a `version` line that goes stale (BLS `version` is optional and only
sorts entries; there is one entry). Copying dtbs on every switch (BR-01 option 2, SYS-04's fix) is unnecessary. Also,
SYS-04's `cmp /boot/b/*.dtb /sys/firmware/fdt` verify step would fail even when correct: OpenABL edits the FDT before
handing it over (memory, `chosen`, splash region).

Merged fix (one change for both IDs; no hardware needed):

```diff
--- a/buildroot/board/thor/post-image.sh
-# EFI application; no LZ4), the boot entry both as extlinux.conf and as a Boot Loader Specification entry
-# (loader/entries/banana.conf: OpenABL reads either), and the device tree a second time in dtbs/ for OpenABL's
-# device-model menu.
+# EFI application; no LZ4), the boot entry both as extlinux.conf and as a Boot Loader Specification entry
+# (loader/entries/banana.conf: OpenABL v1.2 tries BLS entries first, then extlinux.conf). Both name the slot's device
+# tree, which OpenABL prefers to its device-model menu, so there is no copy in dtbs/.
@@
-sed -e "s/@DTB@/$DTB/g" -e "s/@VERSION@/$VERSION/g" "$HERE/banana.conf.in" > banana.conf
+sed -e "s/@DTB@/$DTB/g" "$HERE/banana.conf.in" > banana.conf
@@
-FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n\t\tfile dtbs/qcom/$DTB.dtb { image = \"$DTB.dtb\" }\n"
+FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n"
--- a/buildroot/board/thor/banana.conf.in
 title      BananaOS
-version    @VERSION@
 linux      /a/Image
--- a/system/rootfs/usr/libexec/banana/update   (set_default, BLS block: cards made before this drop the stale line)
-        sed -e "s|^\(linux *\)/[ab]/|\1/$1/|" -e "s|^\(devicetree *\)/[ab]/|\1/$1/|" \
+        sed -e "s|^\(linux *\)/[ab]/|\1/$1/|" -e "s|^\(devicetree *\)/[ab]/|\1/$1/|" -e '/^version[[:space:]]/d' \
--- a/buildroot/board/thor/openabl-README.txt
-Then: power off, put the BananaOS card in, power on. If OpenABL asks for the device model, pick the AYN Thor
-(qcs8550-ayn-thor).
+Then: power off, put the BananaOS card in, power on. Leave OpenABL's "Device model" setting alone: the card's boot
+entry names the Thor's device tree, and OpenABL uses that one.
```

Keep `VERSION=` in post-image.sh, because the update package uses it. Also make these changes:

- In `ui/tests/update-apply.sh` case 5, append `version 0.5.2.2` to the test entry before `run bls switch b`, then
  assert `[ "$(bls '^version')" = 0 ]`. The `@VERSION@` sed there becomes a no-op and can stay.
- Docs: in docs/THOR-PORT.md M0 step 2, say "OpenABL v1.2 boots the BLS entry first; extlinux.conf is the fallback".
  In `.claude/skills/thor-bringup/SKILL.md` lines 33-34, replace "device tree from the entry or its device-model menu
  (`/dtbs`)" with "the entry's devicetree, which wins over the device-model menu".
- Optional: delete `/boot/dtbs/qcom/qcs8550-ayn-thor.dtb` on cards that already have it. It is harmless as long as
  the entry names a devicetree.
- On hardware (M0): `tr -d '\0' < /proc/device-tree/model`, then apply an update whose DT `model` differs and check
  again.

## BR-02: CONFIRMED-WITH-CORRECTED-FIX (medium)

Measured with `show-info`: **68** enabled external packages have no `.hash` (52 of them `libretro-*`; the review's list
undercounts), and `BR_NO_CHECK_HASH_FOR = linux-7.2.tar.xz vita3k-ba5c…-git4.tar.gz`.

- **Kernel step: correct.** `linux.mk:48` exempts a non-"latest" kernel. Buildroot reads
  `<GLOBAL_PATCH_DIR>/linux/linux.hash` beside its own `linux/linux.hash`. The hash line is right (cross-checked
  against kernel.org).
- **Hash format: correct** for 2026.02 (`check-hash` reads `type hash file`). `show-info`'s `version`, `dl_dir` and
  `downloads[].source` fields exist as the script assumes.
- **Script bug: it skips any package that already has a `.hash`.** So vita3k's git archive never gets its line, and
  turning on `BR2_DOWNLOAD_FORCE_CHECK_HASHES` would then stop with "No hash found" for vita3k. It also writes empty
  hash files for packages that have no downloads.

Corrected script: it appends only the missing lines, is idempotent, and was tested against the real `show-info` with a
stand-in dl dir.

```sh
make source-thor && make -s -C output/thor show-info | sed -n '/^{/p' > /tmp/info.json
DL=$(make -s -C output/thor printvars VARS=DL_DIR | sed 's/^DL_DIR=//')
python3 - /tmp/info.json buildroot/package "$DL" <<'EOF'
import json, os, sys, hashlib
info, ext, dl = sys.argv[1:4]
d = json.load(open(info))
for p in sorted(os.listdir(ext)):
    if p not in d or d[p].get('version') == 'local' or not d[p].get('downloads'):
        continue
    hf = f'{ext}/{p}/{p}.hash'
    have = set()
    if os.path.exists(hf):
        have = {l.split()[2] for l in open(hf) if not l.startswith('#') and len(l.split()) == 3}
    new = []
    for s in d[p]['downloads']:
        if s['source'] in have:
            continue
        f = os.path.join(dl, d[p]['dl_dir'], s['source'])
        new.append(f"sha256  {hashlib.sha256(open(f, 'rb').read()).hexdigest()}  {s['source']}")
    if new:
        with open(hf, 'a') as o:
            if not have:
                o.write('# Locally computed after make source-thor\n')
            o.write('\n'.join(new) + '\n')
EOF
```

What `BR2_DOWNLOAD_FORCE_CHECK_HASHES=y` breaks until it is covered:

- the kernel (step 1);
- vita3k's main archive (the corrected script adds it);
- the 68 packages above;
- `openabl`'s `ACTUAL_SOURCE` from BR-04 (legal-info only; see there).

No Buildroot core package in the Thor config is exempt (`printvars` lists only the two above; no U-Boot, ATF, OP-TEE,
linux-headers or custom toolchain). The RG DS defconfigs are unaffected because the option is per defconfig. Note that
these are trust-on-first-download hashes; where upstream publishes checksums, compare against them.

## BR-03: CONFIRMED-WITH-CORRECTED-FIX (low)

The overlap is real: `linux-firmware.mk:462-466` installs the same three ath12k files.

The proposed `ROCKNIX_EXTRA_FIRMWARE_DEPENDENCIES += linux-firmware` does **not** fix the review's own reproduction:
a later `make linux-firmware-reinstall-thor` still overwrites ROCKNIX's files. It also gives no guarantee under
per-package directories, where the final `target/` is one rsync of all packages' dirs in name order, not dependency
order. Use the review's alternative as the fix, because it removes the overlap entirely:

```diff
--- a/buildroot/configs/banana_thor_defconfig
-BR2_PACKAGE_LINUX_FIRMWARE_QUALCOMM_WCN7850=y
```

After that change, the only ath12k files come from ROCKNIX (`amss.bin`, `board-2.bin`, `m3.bin`, `regdb.bin`). The
WCN7850 Bluetooth files still come from `external.mk`'s `LINUX_FIRMWARE_FILES`, which needs only
`BR2_PACKAGE_LINUX_FIRMWARE`. To verify, `make printvars VARS=LINUX_FIRMWARE_FILES` should list no `ath12k/`, and
`amss.bin` in target should equal the extra-firmware file.

## BR-04: CONFIRMED-WITH-CORRECTED-FIX (low)

The breakage is confirmed:

- legal-info copies `$(PKG_DIR)/$(F)` for local packages too (`pkg-generic.mk:1141`). Local packages get
  `_SOURCE = <name>-local.tar.gz`, so they are not skipped.
- `banana-ui-local/../LICENSE` does not exist, so the `cp` fails.

The OpenABL release archive (sha256 `28cb97d1…`, matches `openabl.hash`) unpacks to `openabl-v1.2/{LICENSE,
LICENSES.md,LICENSES/}`, so the proposed `LICENSE_FILES` resolve after strip-components=1. The POST_RSYNC hook is valid
for `local` packages.

One correction is needed. `openabl.hash` already exists, so the new `ACTUAL_SOURCE` (`v1.2.tar.gz`) without a line in
it makes `make legal-info-thor` stop with "No hash found for v1.2.tar.gz" (`check-hash` exit 3, not exempt). Add that
line, computed from a download of
`https://github.com/OpenHandheldCollective/OpenABL/archive/refs/tags/v1.2.tar.gz`:

```
sha256  <computed>  v1.2.tar.gz
```

Give the new `banana-wl` the same licence hook as banana-ui/bananad: `BANANA_WL_LICENSE_FILES = LICENSE` plus the
`cp` of the repository's MIT `LICENSE`. Otherwise legal-info only warns, but the manifest has no licence file for it.
Note in THIRD_PARTY.md that the tag archive lacks what OpenABL's `Scripts/fetch.sh` pulls (Qualcomm LinuxLoader, edk2,
BoringSSL). `LICENSES.md` says the linking exception "still requires its source".

## BR-05: CONFIRMED-WITH-CORRECTED-FIX (low)

I ran the step here exactly as written:

- `LLVM=1`, 4 cores: kernel.org download 6 s, extract 29 s, 79 patches 1 s, merge + olddefconfig 5 s, dtb 4 s (144 KB).
  Every Thor-fragment line is kept.
- With GCC (`aarch64-linux-gnu-gcc` 13.3), every line is also kept.

This is well within a CI job's limits and needs only cdn.kernel.org.

Corrections:

- **Use GCC, not `LLVM=1`.** Buildroot builds the kernel with GCC, so GCC-dependent symbols are evaluated the same
  way. The cross compiler is already on the runner (the "Packages" step installs `g++-aarch64-linux-gnu`). Only
  `flex bison bc` need installing.
- **Mirror `external.mk`'s `dts-patches` loop.** It is empty today, but a future one would otherwise go untested.
- **Pin the sort order.** Use `LC_ALL=C sort`, which matches make's `$(sort)` byte order.

```yaml
      - name: The AYN Thor's kernel (ROCKNIX's patches and Banana's apply, the fragments hold, the device tree compiles)
        run: |
          sudo apt-get install -y flex bison bc
          v=$(sed -n 's/^linux=//p' buildroot/board/thor/ROCKNIX); s=$(sed -n 's/^linux_sha256=//p' buildroot/board/thor/ROCKNIX)
          curl -fsSLo /tmp/k.tar.xz https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-$v.tar.xz
          echo "$s  /tmp/k.tar.xz" | sha256sum -c
          mkdir /tmp/k && tar -xJf /tmp/k.tar.xz -C /tmp/k --strip-components=1 && cd /tmp/k
          B=$GITHUB_WORKSPACE/buildroot/board
          for p in $(ls $B/thor/linux-patches/*.patch | LC_ALL=C sort) $(ls $B/thor/linux-patches-banana/*.patch | LC_ALL=C sort); do
            patch -p1 -N --no-backup-if-mismatch -s < $p > /dev/null || { echo "FAILED $p"; exit 1; }; done
          K="ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-"
          cp $B/thor/linux-rocknix.config .config
          ARCH=arm64 scripts/kconfig/merge_config.sh -m .config $B/rgds/linux-banana.fragment $B/thor/linux-thor.fragment
          make $K olddefconfig
          grep -hE '^CONFIG_|^# CONFIG_.* is not set' $B/thor/linux-thor.fragment | while IFS= read -r l; do
            grep -qxF "$l" .config || { echo "not kept: $l"; exit 1; }; done
          cp $B/thor/dts/* arch/arm64/boot/dts/qcom/
          for p in $(ls $B/thor/dts-patches/*.patch 2>/dev/null | LC_ALL=C sort); do
            patch -p1 -N -d arch/arm64/boot/dts/qcom < $p || exit 1; done
          echo 'dtb-$(CONFIG_ARCH_QCOM) += qcs8550-ayn-thor.dtb' >> arch/arm64/boot/dts/qcom/Makefile
          make $K qcom/qcs8550-ayn-thor.dtb
```

The `grep | while … exit 1` pattern fails the step correctly under GitHub's `bash -e`, because the pipeline's status is
the loop's.

## BR-06: CONFIRMED-WITH-CORRECTED-FIX (low)

`gzip -kf9` (post-image.sh:25) and `tar -cf` (:32) are as described; the review's line numbers are a few off. The tar
fix is correct for GNU tar on the build host, and BusyBox tar on the handheld reads such a tar fine.

The Verify step needs correcting: running post-image twice gives an identical `.update.tar` only. The `.img.gz` still
differs, because post-image re-runs genimage, and the FAT volume ID and timestamps change unless `SOURCE_DATE_EPOCH`
is set (`BR2_REPRODUCIBLE`). A published update also still differs from a rebuild until `BR2_REPRODUCIBLE` makes
`Image` (build timestamp) and the squashfs reproducible. So the tar/gzip change is a necessary first step, not the
whole fix. Make the Verify step compare only the `.update.tar`.

## BR-07: CONFIRMED (low)

- `pipewire.mk` in 2026.02 has switches only for opus, aac (fdk-aac) and lc3. LDAC is on meson `auto`.
- The Thor has `SBC=y` and `OPUS=y`, no `LDACBT` and no bluez-alsa. Defconfig lines 137-147 still promise bluez-alsa,
  aptX, LDAC and FastStream.

Two additions to the fix:

- **aptX can't come from `libopenaptx`.** PipeWire's aptX codec needs `libfreeaptx`, which Buildroot 2026.02 does not
  package. Drop aptX from the comment rather than enabling `LIBOPENAPTX`.
- **The order-only prerequisite in the optional LDAC block does not reach pipewire's staging under
  `BR2_PER_PACKAGE_DIRECTORIES`.** The Thor doesn't use per-package directories, and the existing bluez-alsa block
  has the same limitation. Fine as written; say so in its comment.

Main fix: correct the comment, which should say PipeWire with SBC (and FastStream, built into its SBC plugin) and
Opus.

## BR-08: CONFIRMED (low, optional)

`linux-rocknix.config:8355-8358` has `DEBUG_INFO=y` with `DWARF_TOOLCHAIN_DEFAULT`. I checked that the proposed
fragment lines work: `CONFIG_DEBUG_INFO_NONE=y` and `# CONFIG_DRM_VIRTIO_GPU is not set`, appended to the Thor
fragment, survive merge_config + olddefconfig. The other choice members flip to "not set".

The QEMU symbols come from the shared fragment's section for `tools/qemu-boot.sh`. Turning them off on the Thor
conflicts with THOR-PORT's "worth taking later" plan to boot the Thor kernel on QEMU `virt` in CI. If that plan is
kept, leave the virtio items. Nothing here is required.

## BR-V1 (new): the switch to banana-wl is consistent; two stale doc lines

What was checked:

- **Config.in.** `buildroot/Config.in` sources `package/banana-wl/Config.in`.
- **Defconfig.** `make banana_thor_defconfig` gives no Kconfig warnings and keeps every defconfig line, including
  `BR2_PACKAGE_BANANA_WL=y` and `# BR2_PACKAGE_SWAY_LITE is not set`.
- **Dependencies.** banana-wl's `depends on` mirrors wlroots' own, so its `select BR2_PACKAGE_WLROOTS` is safe. Its
  build dependencies resolve: host-wayland for wayland-scanner, wlroots 0.19.2, and wayland-protocols 1.45 (meson
  asks ≥ 1.32; xdg-shell, tearing-control and content-type are all in it).
- **Xwayland.** Off, as before. The source guards all Xwayland code with `WLR_HAS_XWAYLAND`.
- **Build directory.** Buildroot's meson builds in `buildroot-build/`, so a developer's `build/` in `system/banana-wl`
  can't clash.
- **Packages sway-lite used to select.** Cairo and pango stay enabled through wvkbd; json-c and pcre2 nothing on the
  Thor needs.
- **The image's sway users.** Nothing in the image needs sway: run-wayland prefers `/usr/bin/banana-wl` and falls back
  to sway. Every `swaymsg` call outside run-wayland's sway branch is in the ROCKNIX-only paths (`HW_SERVICES=systemd`,
  `BANANA_RA_CMD`) and is silenced. The compositor provides what wvkbd needs (layer-shell, virtual keyboard).

Problems found (low):

- docs/BUILD-THOR-IMAGE.md:57 and :85 still list `sway-lite` as part of the Thor image. Change them to
  `banana-wl (system/banana-wl; sway-lite is the optional fallback)`.
- `banana-wl.mk` has no `LICENSE_FILES`. This is covered under BR-04.

## Summary

| ID | Verdict | Note |
|---|---|---|
| BR-01 | DOWNGRADE (low) | OpenABL v1.2 boots the BLS entry first and its `devicetree` beats the `dtbs/` menu: drop the copy and the `version` line (merged fix above) |
| SYS-04 | DUPLICATE of BR-01 | implement BR-01's merged fix only |
| BR-02 | CONFIRMED-WITH-CORRECTED-FIX (medium) | 68 packages; the script skipped vita3k (existing `.hash`); corrected script appends missing lines |
| BR-03 | CONFIRMED-WITH-CORRECTED-FIX (low) | the dependency doesn't stop a reinstall overwrite: drop `LINUX_FIRMWARE_QUALCOMM_WCN7850` |
| BR-04 | CONFIRMED-WITH-CORRECTED-FIX (low) | add the `v1.2.tar.gz` line to openabl.hash or legal-info stops; same licence hook for banana-wl |
| BR-05 | CONFIRMED-WITH-CORRECTED-FIX (low) | ran in ~45 s; use the GCC cross compiler already on the runner, `LC_ALL=C sort`, dts-patches loop |
| BR-06 | CONFIRMED-WITH-CORRECTED-FIX (low) | only the update tar becomes reproducible; `.img.gz` needs `BR2_REPRODUCIBLE` |
| BR-07 | CONFIRMED (low) | also: PipeWire aptX needs libfreeaptx, not in Buildroot |
| BR-08 | CONFIRMED (low, optional) | fragment lines checked; keep virtio if the QEMU-CI plan stands |
| BR-V1 | new, low | banana-wl switch consistent; BUILD-THOR-IMAGE.md still names sway-lite |
