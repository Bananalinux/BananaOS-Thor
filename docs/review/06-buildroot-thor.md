# Review 06: the Buildroot external tree for the AYN Thor (AREA BR)

Scope: `buildroot/` (configs/banana_thor_defconfig, external.mk, Config.in, board/thor/*, the parts of board/rgds the
Thor uses, package/*, patches/, pending-patches/, buildroot-patches/).

## How this was checked (so the local agent need not redo it)

Everything below was run in a scratch directory and passes unless a finding says otherwise:

| Check | How | Result |
|---|---|---|
| defconfig loads and keeps every line | Buildroot 2026.02.3 + `buildroot-patches/000{1,2,3}` (`git apply --check`, then applied), `make banana_thor_defconfig`, every `BR2_` / `# BR2_ is not set` line grepped in `.config` | all kept, no Kconfig warnings (no unmet `select` dependencies); checked again after the working tree switched the compositor to `BR2_PACKAGE_BANANA_WL` (uncommitted change seen during this review): still all kept |
| SVE-off compiler setting really reaches the wrapper | `make printvars VARS="GCC_TARGET_CPU TOOLCHAIN_EXTERNAL_TOOLCHAIN_WRAPPER_ARGS FFMPEG_CONF_OPTS"` | `-DBR_CPU='"cortex-a710+nosve+nosve2"'`, ffmpeg `--cpu="cortex-a710+nosve+nosve2"` |
| packages that have a `.hash` list every download | `make show-info` sources vs each `.hash` (and `BR_NO_CHECK_HASH_FOR`) | none missing (no "No hash found" build stop) |
| kernel tarball | downloaded `linux-7.2.tar.xz`, sha256 | `f9fef3d1...02b3`, equals `board/thor/ROCKNIX` |
| kernel patches | the 71 `linux-patches` then the 8 `linux-patches-banana`, sorted, `patch -p1 -N` as `external.mk` does | all apply (fuzz ≤ 2 in 4 patches; the fuzzed rsinput FF hunk checked by eye: lands before `input_register_device`, correct) |
| kernel config | `merge_config.sh -m linux-rocknix.config rgds/linux-banana.fragment thor/linux-thor.fragment`, `make ARCH=arm64 LLVM=1 olddefconfig`, every fragment line checked | every Thor-fragment line kept; "not kept" lines are only RK3566/Realtek symbols absent on this config, the Thor fragment's deliberate overrides, and `BT_HCIUART_H4` (selected by `BT_HCIUART_QCA`) |
| SM8550 hardware coverage in the merged config | grep of ~150 symbols | DPU/DSI/both panel drivers `y`; GPU `DRM_MSM=y` with devfreq and IFPC patch; ath12k `m` + MHI/QRTR_MHI + PCI pwrctrl/pwrseq (modules, udev loads them); hci_uart QCA; q6apm/AudioReach, WCD938x, LPASS macros, SoundWire, AW88166, sc8280xp sndcard (sm8550-sndcard); TSENS, LMh, ADC-TM5, CPU/devfreq cooling; cpufreq-hw, PSCI cpuidle, `SUSPEND`, `QCOM_STATS`; battmgr/UCSI over pmic_glink; HV haptics; HTR3212; pwm-fan via LPG; UFS, SDHCI-MSM, eUSB2; ZRAM multi-comp, LRU_GEN, THP, NTSYNC, binfmt_misc, loop+ext4; USB gadget NCM/ACM/FFS. No gap found |
| device tree | Thor `.dts/.dtsi` copied into the patched 7.2 tree, `make qcom/qcs8550-ayn-thor.dtb` | compiles (144 KB) |
| firmware paths | `ROCKNIX/extra-firmware@55718b86` tree listing vs the DT's `firmware-name`s and the `.mk` globs; `linux-firmware` tags 20251011/20260622 listings | every path the DT names is installed; Adreno files exist only in 20260622 (package premise correct); `qca/hmtbtfw20.tlv`, `qca/hmtnv20.*`, `LICENSE.qcom`, `qcom/NOTICE.txt` exist in Buildroot's 20251011 |
| package patches (Buildroot's `patch -F0`) | applied in order to the pinned sources (sparse git fetch at the pinned commit) | all apply: `patches/` mesa3d (5), sdl2 (2), alsa-ucm-conf (1), retroarch (6), wpewebkit (1); package dirs dolphin (17), azahar (3), flycast (3, incl. the glslang submodule one), ppsspp (6), vita3k (5), armsx2 (1), libretro-ppsspp (3), swanstation, parallel-n64, stella, crocods, same-cdi, yabasanshiro |
| systems.conf vs installed cores | every `run-retroarch <core>` and every "other core" named | all installed by some enabled package |
| Turnip drirc option | `tu_autotune_flags` / `adapt` in patched Mesa 26.2.6 | exists |

No build-stopping problem was found. The findings are about A/B behaviour, supply-chain checks, and correctness
details that only show up later.

---

### BR-01: the device tree in `dtbs/qcom/` is per card, not per slot, and is never updated (ROCKNIX uses a flat `dtbs/`)
- Severity: medium
- Location: buildroot/board/thor/post-image.sh:24 (the `FILES=` line), buildroot/board/thor/banana.conf.in:2,
  system/rootfs/usr/libexec/banana/update:83-100 (`set_default`)
- Problem: post-image puts the device tree on the boot partition three times: `a/<dtb>` (slot a), and
  `dtbs/qcom/qcs8550-ayn-thor.dtb` "for OpenABL's device-model menu". `update apply` writes the new device tree
  only to `/boot/<slot>/` and rewrites `extlinux.conf` and `loader/entries/banana.conf`. It never touches `dtbs/`.
  If OpenABL loads the device tree the user picked in its device-model menu from `dtbs/` (the README tells users to
  pick it there), then after the first OTA update the new kernel keeps booting with the device tree from the
  first-flash image. A kernel and device tree from different releases fail in ways that are hard to trace (panels,
  sound, DSP firmware paths). A rollback ("Previous version") has the same problem in the other direction. Also,
  ROCKNIX's SM8550 image, the one OpenABL is tested with, puts device trees flat in `/dtbs/<name>.dtb`
  (`projects/ROCKNIX/packages/linux/package.mk` at 6cf94dba: `cp -v ${dtb} ${INSTALL}/usr/share/bootloader/dtbs`,
  then `mcopy -s dtbs ::`). The `dtbs/qcom/` path here does not match that layout, so the menu may not find the file
  at all. Separately, the BLS entry's `version @VERSION@` line is never rewritten, so after an update OpenABL shows
  the old version.
- Evidence:
  ```sh
  # post-image.sh
  FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n\t\tfile dtbs/qcom/$DTB.dtb { image = \"$DTB.dtb\" }\n"
  # update: set_default rewrites only these lines of banana.conf
  sed -e "s|^\(linux *\)/[ab]/|\1/$1/|" -e "s|^\(devicetree *\)/[ab]/|\1/$1/|" -e "s|root=PARTLABEL=banana-root-[ab]|...|"
  ```
  ROCKNIX's `devices/SM8550/bootloader/update.sh` copies `usr/share/bootloader/dtbs/*` to `/flash/dtbs` on every
  update, so ROCKNIX never ends up with a stale copy.
- Fix: decide on the Thor (M0 step 2 of docs/THOR-PORT.md) which file OpenABL actually loads, then do one of these:
  1. If OpenABL takes `FDT` / `devicetree` from the entry (expected: Banana Pocket boots that way), drop the spare
     copy and the version line:
     ```diff
     --- a/buildroot/board/thor/post-image.sh
     -FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n\t\tfile dtbs/qcom/$DTB.dtb { image = \"$DTB.dtb\" }\n"
     +FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n"
     --- a/buildroot/board/thor/banana.conf.in
      title      BananaOS
     -version    @VERSION@
     ```
     Also remove the `-e "s/@VERSION@/$VERSION/g"` from post-image.sh.
  2. If OpenABL needs `dtbs/`, use ROCKNIX's flat path (`file dtbs/$DTB.dtb { ... }`) and have `set_default` refresh
     it from the slot being made default, inside its `boot_rw` / `boot_ro` pair, after the BLS block:
     ```sh
     for f in /boot/$1/*.dtb; do
         [ -f "$f" ] || continue
         for d in /boot/dtbs /boot/dtbs/qcom; do
             [ -d $d ] || continue
             cp "$f" "$d/$(basename "$f").new" && mv -f "$d/$(basename "$f").new" "$d/$(basename "$f")" ||
                 fail "can't write $d/$(basename "$f")"
         done
     done
     ```
     Also add a `-e "s|^version .*|version $PV|"` to the BLS sed (`$PV` is set in `apply`; for `switch`, read
     `/etc/banana/version` of the target slot or drop the line as in option 1).
- Verify: `bash ui/tests/update-apply.sh` (add a case: after `apply` to slot b, `/boot/dtbs/...` equals
  `/boot/b/*.dtb`, or does not exist with option 1). On the Thor: flash, apply an update whose dtb differs (e.g. a
  changed `model` string), reboot, `cat /proc/device-tree/model`.
- Needs hardware: yes (to know which file OpenABL reads); the update-script part is testable on a PC.

### BR-02: about 60 enabled packages and the kernel tarball are downloaded with no hash check
- Severity: medium
- Location: buildroot/configs/banana_thor_defconfig:18 (`# BR2_DOWNLOAD_FORCE_CHECK_HASHES is not set`); every
  package listed below; Buildroot's linux/linux.mk:48-50 exempts a custom kernel tarball
- Problem: of the external packages enabled for the Thor, these have no `.hash`: armsx2, azahar, banana-ui/bananad
  (local, fine), bananads, bananafront, box64, dodakvarter, dolphin, extra-cmake-modules, flycast, all 43
  `libretro-*` except cheats-nds, plutosvg, plutovg, ppsspp, retroarch (and its joypad and 7 font extra downloads),
  retroarch-glsl-shaders, scummvm, sdl3, shaderc (and its 3 extra downloads), superdrastic, wvkbd. `make show-info`
  also prints `BR_NO_CHECK_HASH_FOR=linux-7.2.tar.xz ...`: the kernel is not checked either, although its sha256 is
  pinned in `board/thor/ROCKNIX` and used nowhere. Buildroot then only warns "no hash file" and builds whatever the
  server returned. GitHub's on-the-fly archives (`$(call github,...)`) have changed byte-for-byte before (2023). A
  mirror or proxy that serves a different file (or a compromised one) ends up in the Thor's root filesystem as root
  code (Box64, RetroArch, every core) with no error. This also undercuts reproducibility: two builds of the same
  commit can contain different sources.
- Evidence: `make -C output/thor show-info` + a check of each package's `.hash` (script in this report's run);
  `make printvars VARS=BR_NO_CHECK_HASH_FOR` → `linux-7.2.tar.xz vita3k-...-git4.tar.gz`.
- Fix:
  1. Kernel (works now, no other change needed): add `buildroot/patches/linux/linux.hash` (Buildroot reads
     `<BR2_GLOBAL_PATCH_DIR>/linux/linux.hash`):
     ```
     # From https://cdn.kernel.org/pub/linux/kernel/v7.x/sha256sums.asc (= board/thor/ROCKNIX linux_sha256)
     sha256  f9fef3d14c0df53819026f4be74459835c2a0b0dcbf5b5bbd9ea19f0829402b3  linux-7.2.tar.xz
     ```
     The RG DS's `v7.2.7.tar.gz` is not listed in this file and stays exempt (it is in `BR_NO_CHECK_HASH_FOR`), so the
     RG DS build is not affected. Ideally add its hash too.
  2. Packages: after one complete `make source-thor`, write the hashes from what was downloaded:
     ```sh
     make -s -C output/thor show-info | sed -n '/^{/p' > /tmp/info.json
     python3 - <<'EOF'
     import json, os, hashlib
     d = json.load(open('/tmp/info.json')); ext = 'buildroot/package'; dl = '.buildroot/dl'
     for p in sorted(os.listdir(ext)):
         if p not in d or os.path.exists(f'{ext}/{p}/{p}.hash') or d[p].get('version') == 'local': continue
         lines = ['# Locally computed after make source-thor']
         for s in d[p]['downloads']:
             f = f"{dl}/{d[p]['dl_dir']}/{s['source']}"
             lines.append(f"sha256  {hashlib.sha256(open(f,'rb').read()).hexdigest()}  {s['source']}")
         open(f'{ext}/{p}/{p}.hash', 'w').write('\n'.join(lines) + '\n')
     EOF
     ```
     (`-git4` archives that Buildroot makes are reproducible, so they can be hashed too: this is how
     `rocknix-extra-firmware.hash` already does it.)
  3. Once nothing warns "no hash file", set `BR2_DOWNLOAD_FORCE_CHECK_HASHES=y` in banana_thor_defconfig (it also
     ignores `BR_NO_CHECK_HASH_FOR`, so vita3k's git archive then needs its line too). CI's "keeps every option"
     check covers the new line.
- Verify: `make source-thor 2>&1 | grep -c "no hash file"` → 0; corrupt one file in `.buildroot/dl/<pkg>/` and
  `make <pkg>-source-thor` must stop with "ERROR: ... has wrong sha256 hash".
- Needs hardware: no

### BR-03: ROCKNIX's WCN7850 Wi-Fi firmware overwrites linux-firmware's, and only the build order makes it win
- Severity: low
- Location: buildroot/configs/banana_thor_defconfig:67 (`BR2_PACKAGE_LINUX_FIRMWARE_QUALCOMM_WCN7850=y`),
  buildroot/package/rocknix-extra-firmware/rocknix-extra-firmware.mk:31-35
- Problem: both packages install `ath12k/WCN7850/hw2.0/{amss.bin,board-2.bin,m3.bin}` (Buildroot 20251011 versions
  vs ROCKNIX's, which carry the Thor's board calibration and must win, per the `.mk` comment). Nothing orders the
  two packages. The ROCKNIX copy wins today only because Buildroot builds `$(PACKAGES)` in inclusion order
  (Buildroot's own packages before external ones) in a serial top-level build. With
  `BR2_PER_PACKAGE_DIRECTORIES` and a top-level `-j`, or a `make rocknix-extra-firmware-reinstall-thor` followed by
  `make linux-firmware-reinstall-thor`, linux-firmware's older `amss.bin` would replace ROCKNIX's without an error.
  That gives a firmware/board-file mismatch on the Wi-Fi.
- Evidence: `make printvars VARS=LINUX_FIRMWARE_FILES` → `ath12k/WCN7850/hw2.0/board-2.bin ... amss.bin ... m3.bin
  qca/hmtbtfw20.tlv qca/hmtnv20.*`; the extra-firmware tree at 55718b86 has `SM8550/ath12k/WCN7850/hw2.0/{amss.bin,
  board-2.bin,m3.bin,regdb.bin}`.
- Fix: make the order explicit in `rocknix-extra-firmware.mk`, inside the Thor `ifeq` (before `$(eval ...)`):
  ```make
  # ROCKNIX's WCN7850 files replace linux-firmware's (the Thor's board file): installed after them
  ifeq ($(BR2_PACKAGE_LINUX_FIRMWARE),y)
  ROCKNIX_EXTRA_FIRMWARE_DEPENDENCIES += linux-firmware
  endif
  ```
  Or drop `BR2_PACKAGE_LINUX_FIRMWARE_QUALCOMM_WCN7850=y` from the defconfig (the WCN7850 Bluetooth files still come
  through `external.mk`'s `LINUX_FIRMWARE_FILES`, which only needs `BR2_PACKAGE_LINUX_FIRMWARE`).
- Verify: `make rocknix-extra-firmware-show-depends-thor` lists linux-firmware; after a build,
  `sha256sum output/thor/target/lib/firmware/ath12k/WCN7850/hw2.0/amss.bin` equals the extra-firmware file.
- Needs hardware: no

### BR-04: licence metadata: `make legal-info-thor` fails, and OpenABL's GPL obligations aren't recorded
- Severity: low
- Location: buildroot/package/banana-ui/banana-ui.mk:11, buildroot/package/bananad/bananad.mk:10,
  buildroot/package/openabl/openabl.mk:13, buildroot/package/rocknix-extra-firmware/rocknix-extra-firmware.mk:22,
  buildroot/package/thor-gpu-firmware/thor-gpu-firmware.mk:17
- Problem:
  - `BANANA_UI_LICENSE_FILES = ../LICENSE`: for a `local` package Buildroot copies `ui/` to
    `output/thor/build/banana-ui-local/`, so `../LICENSE` is `output/thor/build/LICENSE`, which doesn't exist.
    legal-info's `cp` of that file fails. bananad has no licence file at all.
  - openabl ships the GPL-3.0-or-later OpenABL binary (with a linking exception, per the release's `LICENSES.md`)
    on every card, but declares `OPENABL_LICENSE = see https://...` with no licence files. legal-info would save
    the binary archive as its "source", which does not meet the GPL's source requirement.
  - rocknix-extra-firmware is `PROPRIETARY` with no licence file (the repository has none for SM8550) but is left
    redistributable by default. thor-gpu-firmware is the reverse: `REDISTRIBUTE = NO` although LICENSE.qcom allows
    redistribution.
- Evidence: `make show-info`: `"license_files": []` for bananad, openabl, rocknix-extra-firmware, drastic,
  libretro-cheats-nds, retroarch-glsl-shaders. OpenABL v1.2 archive: `LICENSE`, `LICENSES.md`, `LICENSES/*`.
- Fix:
  ```make
  # banana-ui.mk / bananad.mk: the repository's licence copied into the build copy
  BANANA_UI_LICENSE_FILES = LICENSE
  define BANANA_UI_COPY_LICENSE
  	cp $(BR2_EXTERNAL_BANANA_PATH)/../LICENSE $(@D)/LICENSE
  endef
  BANANA_UI_POST_RSYNC_HOOKS += BANANA_UI_COPY_LICENSE
  # (the same for BANANAD_)
  # openabl.mk
  OPENABL_LICENSE = GPL-3.0+ (with linking exception), BSD-2-Clause-Patent, BSD-2-Clause, Apache-2.0, MIT, OFL-1.1
  OPENABL_LICENSE_FILES = LICENSE LICENSES.md
  OPENABL_ACTUAL_SOURCE_SITE = https://github.com/OpenHandheldCollective/OpenABL/archive/refs/tags
  OPENABL_ACTUAL_SOURCE_TARBALL = v$(OPENABL_VERSION).tar.gz
  # rocknix-extra-firmware.mk: blobs from AYN's Android, no licence text
  ROCKNIX_EXTRA_FIRMWARE_REDISTRIBUTE = NO
  # thor-gpu-firmware.mk: LICENSE.qcom permits redistribution
  THOR_GPU_FIRMWARE_REDISTRIBUTE = YES   # (or delete the line)
  ```
  (OpenABL's build also fetches edk2 and BoringSSL; its `Scripts/fetch.sh` lists them. Note that in
  `THIRD_PARTY.md`.)
- Verify: `make legal-info-thor` finishes; `output/thor/legal-info/manifest.csv` has licence files for these rows.
- Needs hardware: no

### BR-05: CI never checks the Thor kernel (patches, config, device tree), only the Buildroot defconfig
- Severity: low
- Location: .github/workflows/ci.yml:65-74 ("Buildroot defconfigs keep every option")
- Problem: the rocknix-sync skill's three checks (every patch applies, every fragment line survives olddefconfig,
  the dtb compiles) only run by hand. A change to `linux-patches-banana/`, a fragment, or a ROCKNIX re-sync that
  breaks them is found an hour into a local `make thor`. All three pass today and take about 3 minutes in total
  (the kernel tarball is 160 MB).
- Evidence: this review ran them (see the table above); nothing in ci.yml does.
- Fix: add a step after the defconfig check (needs `flex bison bc clang lld` on the runner):
  ```yaml
      - name: The AYN Thor's kernel (ROCKNIX's patches and Banana's apply, the fragments hold, the device tree compiles)
        run: |
          v=$(sed -n 's/^linux=//p' buildroot/board/thor/ROCKNIX); s=$(sed -n 's/^linux_sha256=//p' buildroot/board/thor/ROCKNIX)
          curl -fsSLo /tmp/k.tar.xz https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-$v.tar.xz
          echo "$s  /tmp/k.tar.xz" | sha256sum -c
          mkdir /tmp/k && tar -xJf /tmp/k.tar.xz -C /tmp/k --strip-components=1 && cd /tmp/k
          for p in $(ls $GITHUB_WORKSPACE/buildroot/board/thor/linux-patches/*.patch | sort) \
                   $(ls $GITHUB_WORKSPACE/buildroot/board/thor/linux-patches-banana/*.patch | sort); do
            patch -p1 -N --no-backup-if-mismatch -s < $p > /dev/null || { echo "FAILED $p"; exit 1; }; done
          B=$GITHUB_WORKSPACE/buildroot/board
          cp $B/thor/linux-rocknix.config .config
          ARCH=arm64 scripts/kconfig/merge_config.sh -m .config $B/rgds/linux-banana.fragment $B/thor/linux-thor.fragment
          make ARCH=arm64 LLVM=1 olddefconfig
          grep -hE '^CONFIG_|^# CONFIG_.* is not set' $B/thor/linux-thor.fragment | while IFS= read -r l; do
            grep -qxF "$l" .config || { echo "not kept: $l"; exit 1; }; done
          cp $B/thor/dts/* arch/arm64/boot/dts/qcom/
          echo 'dtb-$(CONFIG_ARCH_QCOM) += qcs8550-ayn-thor.dtb' >> arch/arm64/boot/dts/qcom/Makefile
          make ARCH=arm64 LLVM=1 qcom/qcs8550-ayn-thor.dtb
  ```
  (Only the Thor fragment's lines are required to hold: the shared RG DS fragment has RK3566/Realtek symbols that
  legitimately don't exist here.)
- Verify: the job passes on the current tree; deleting a line from a patch's context makes it fail.
- Needs hardware: no

### BR-06: the image and update package are not reproducible (gzip name/time, tar owners/times)
- Severity: low
- Location: buildroot/board/thor/post-image.sh:29,36 (same in board/rgds/post-image.sh:32,40); defconfig has no
  `BR2_REPRODUCIBLE`
- Problem: `gzip -kf9` stores the file name and mtime, and `tar -cf` stores the build user's uid/gid, mtimes and
  directory order. Two builds of the same commit give different `banana-thor.img.gz` and `.update.tar` hashes. That
  rules out comparing a published update against a local rebuild. Also, the update tar unpacks on the handheld with
  the build machine's numeric uid.
- Evidence: post-image.sh: `gzip -kf9 "banana-$BOARD.img"`, `tar -cf "$U.tar" "$U"`.
- Fix:
  ```sh
  gzip -nkf9 "banana-$BOARD.img"
  T=${SOURCE_DATE_EPOCH:-$(git -C "$HERE" log -1 --format=%ct 2>/dev/null || echo 0)}
  tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@$T -cf "$U.tar" "$U"
  ```
  Also consider `BR2_REPRODUCIBLE=y` in the Thor defconfig (it sets SOURCE_DATE_EPOCH for mksquashfs and genimage's
  vfat timestamps). Try it on a build first: it can affect ccache hit rates and a few packages.
- Verify: run post-image twice on the same `images/` and compare `sha256sum banana-thor-*.update.tar` (and the `.gz`).
- Needs hardware: no

### BR-07: Bluetooth audio on the Thor gets only SBC/Opus, and the defconfig comment says otherwise
- Severity: low
- Location: buildroot/configs/banana_thor_defconfig:136-147; buildroot/external.mk (bluez-alsa block at the end)
- Problem: the comments promise "aptX and aptX HD (libopenaptx), LDAC (package/ldacbt) and FastStream" and bluez-alsa
  for headphones. The Thor builds none of these: no `BR2_PACKAGE_BLUEZ_ALSA`, no `BR2_PACKAGE_LDACBT`, no
  libopenaptx. Its headphones go through PipeWire, and Buildroot's `pipewire.mk` has no LDAC/aptX switches (meson
  `auto`), so PipeWire is built with SBC and Opus only. Settings > Bluetooth audio "Best quality" therefore means
  SBC-XQ at most on the Thor. If someone later enables `BR2_PACKAGE_LDACBT` to fix that, PipeWire's `auto` LDAC
  detection depends on whether ldacbt happened to be built first, which is the same ordering problem external.mk
  already solved for bluez-alsa.
- Evidence: defconfig lines 136-147 (line 143 already says "no bluez-alsa", lines 144-147 still promise aptX/LDAC/FastStream); `make show-info`: ldacbt "not enabled"; `grep ldac br/package/pipewire/pipewire.mk` → nothing.
- Fix: correct the comment (PipeWire with SBC and Opus). If better codecs are wanted, enable them deterministically:
  ```make
  # external.mk
  ifeq ($(BR2_PACKAGE_PIPEWIRE)$(BR2_PACKAGE_LDACBT),yy)
  PIPEWIRE_CONF_OPTS += -Dbluez5-codec-ldac=enabled
  $(PIPEWIRE_TARGET_CONFIGURE): | $(LDACBT_TARGET_INSTALL_STAGING)
  endif
  ```
  plus `BR2_PACKAGE_LDACBT=y` in the Thor defconfig (PipeWire's LDAC needs `ldacBT-abr` too, which ldacbt installs).
- Verify: `pw-cli ls Device` / `wpctl status` on the Thor with LDAC headphones shows the `ldac` codec;
  `meson configure output/thor/build/pipewire-*/build | grep ldac` → enabled.
- Needs hardware: yes (to confirm the codec in use)

### BR-08: build time and image waste (no functional effect)
- Severity: low
- Location: buildroot/board/thor/linux-rocknix.config (`CONFIG_DEBUG_INFO=y`), buildroot/board/rgds/linux-banana.fragment
  (QEMU section), buildroot/package/thor-gpu-firmware/thor-gpu-firmware.mk:13, buildroot/board/thor/genimage.cfg.in
- Problem, item by item:
  - `CONFIG_DEBUG_INFO=y` (reduced DWARF) comes from ROCKNIX's config. Buildroot strips modules
    (`INSTALL_MOD_STRIP=1`), so the image is not affected, but the kernel build and `output/thor/build/linux-*` are
    noticeably larger and slower. Add `CONFIG_DEBUG_INFO_NONE=y` to linux-thor.fragment if nobody needs the
    `vmlinux` symbols for crash decoding (keep it while bringing the Thor up, if crash dumps matter).
  - The shared fragment builds QEMU's drivers into the Thor's kernel (`DRM_VIRTIO_GPU=y`, `PCI_HOST_GENERIC`,
    `MMC_SDHCI_PCI`, `RTC_DRV_PL031`, `VIRTIO_*`). They are harmless (no devices), but they cost size in an Image
    that OpenABL reads uncompressed (~45 MB) at every boot. `# CONFIG_DRM_VIRTIO_GPU is not set` (and the others) in
    linux-thor.fragment would save a little.
  - thor-gpu-firmware downloads the whole `linux-firmware-20260622.tar.xz` (several hundred MB) for three files,
    beside Buildroot's own linux-firmware tarball. This only costs download time, once (`.buildroot/dl` is kept).
  - The raw image is 16 MB + 192 MB + 2 × 3072 MB = 6.2 GB. Writing the `.img.gz` (Etcher, `dd`) writes all of it,
    including root-b's 3 GB of zeros and the unused tail of root-a, which adds a few minutes per flash on a
    20-60 MB/s card. Publishing a `.bmap` (`bmaptool create banana-thor.img`) alongside lets `bmaptool copy` skip the
    zeros. The layout itself must stay (update and rcS depend on it).
- Fix: as listed; none is required.
- Verify: `ls -l output/thor/images/Image` before/after; `time make linux-rebuild-thor`.
- Needs hardware: no

---

## Notes for the local agent (not findings)

- `pending-patches/linux/0001-drm-rockchip-vop2-start-video-ports-in-step.patch` is not referenced by any build file:
  it is RG DS-only and not applied, which matches the directory's name. Nothing to do for the Thor.
- `external.mk`'s `GCC_TARGET_CPU := cortex-a710+nosve+nosve2` works because Buildroot defines
  `TOOLCHAIN_EXTERNAL_TOOLCHAIN_WRAPPER_ARGS` recursively. Keep that in mind on a Buildroot bump: if that variable
  ever becomes `:=`, the override silently stops and SVE code comes back (SIGILL on the Thor). A one-line CI check:
  `make -s -C /tmp/out-banana_thor_defconfig printvars VARS=TOOLCHAIN_EXTERNAL_TOOLCHAIN_WRAPPER_ARGS | grep -q nosve`.
- The toolchain wrapper only adds its `-mcpu` when a compile line has no `-march/-mcpu/-mtune` of its own. Box64's
  SD8G2 flags (`-march=armv9-a+...+nosve+nosve2`) and armsx2.mk are safe. For any new package whose makefile adds
  `-march=armv9*` or `-mcpu=cortex-a7xx/x3` itself, check that it also has `+nosve`.
- The kernel is plain 7.2 with no stable fixes, as ROCKNIX pins it for SM8550. That is deliberate (re-sync with
  ROCKNIX), and the RG DS is on 7.2.7.

## Summary

| ID | Severity | Title |
|---|---|---|
| BR-01 | medium | `dtbs/qcom/` device tree is per card, never updated by OTA, and not ROCKNIX's flat layout; BLS version stale |
| BR-02 | medium | ~60 enabled packages and the kernel tarball are downloaded with no hash check |
| BR-03 | low | ROCKNIX's WCN7850 firmware overwrites linux-firmware's only by build order |
| BR-04 | low | legal-info fails (banana-ui `../LICENSE`); OpenABL GPL source/licence not recorded; firmware redistribute flags inverted |
| BR-05 | low | CI doesn't check the Thor kernel patches, config fragments or dtb |
| BR-06 | low | image `.gz` and update `.tar` are not reproducible |
| BR-07 | low | Thor Bluetooth audio is SBC/Opus only; defconfig comment claims aptX/LDAC |
| BR-08 | low | build time / image waste: kernel DEBUG_INFO, QEMU drivers, full linux-firmware download, 6.2 GB raw image |

## Not checked

- A real `make thor` (Buildroot build of any package). Compile errors in never-built packages (Qt 6, WPE WebKit,
  PipeWire, Dolphin, ARMSX2, Azahar, PPSSPP, Vita3K, Flycast, ScummVM, SAME_CDI) can't be ruled out from the files.
- Full kernel compile with the merged config (only olddefconfig and the dtb were built). The config was evaluated
  with clang (`LLVM=1`), not Buildroot's GCC 14, so `CC_HAS_*`-dependent symbols may differ slightly.
- Patches inside the remaining package directories that weren't sampled: xemu (disabled for the Thor),
  mesa3d-panfrost (RG DS), and the `bananads`, `mame-gnw`, `superdrastic`, `rocknixds-store`, `sdl2_ttf` patches in
  `patches/` (shared with the RG DS, which builds them).
- What OpenABL v1.2 actually reads (extlinux vs BLS vs `dtbs/`): its SM8550 ELF is compressed and has no readable
  strings. BR-01 depends on this.
- Runtime files outside `buildroot/` (rcS, update, bluetooth, sound-server, hw.conf): read only where a build
  decision depends on them.
- `make legal-info-thor` was not run. BR-04 follows from how Buildroot resolves `LICENSE_FILES` for local packages.
