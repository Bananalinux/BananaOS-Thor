# Ready-to-apply fixes (no hardware, outside ui/src)

Each `.patch` is one commit made with `git format-patch`, with the corrected fix from the matching `verify-*.md` and the
regression test from `12-tests.md` (or, where 12-tests has none, a test written for it). The commit message says
what changed, which corrections were applied, what was tested and what is left. Apply them in order:

```sh
git am -3 docs/review/patches/00*.patch      # or one at a time; see "Applies" for the ones that need an earlier one
```

They were made on `claude/great-mayer-w4c0fz` at **2baa4b9** (rebased once from ec63ae8 while this branch moved; one
fix, EXT-07, had landed meanwhile and was dropped, and SYS-03/SYS-13 were reworked onto the new `run-pc`/`pc-games`).
All 26 apply in order with `git am` on 2baa4b9, and the result is the tree that was tested.

**Applies** below: `git apply --check --cached` from the main tree against HEAD 2baa4b9, each patch on its own.
"needs NNNN" means it applies once that earlier patch is in (checked: the whole series applies in order).
**Uncommitted work in the main tree:** someone is editing `tools/rocknix-sideload.sh` and `tools/rocknix-banana.sh`
(banana-wl on ROCKNIX). Against that working tree, 0003 fails on its own at the kit `cp` line, and the series as a
whole gives two small conflicts in `rocknix-sideload.sh` (the kit `cp` line and the uninstall `rm -f`/`rmdir` lines):
both sides only add files to those lists, so keep both. `git am -3` after that work is committed resolves the rest.

## The patches

| File | ID | What it changes | Tests (fail before, pass after unless said) | Applies |
|---|---|---|---|---|
| 0001-NET-04-ra-cmd-port-loopback.patch | NET-04 | `run-rocknix` sets `network_cmd_bind_address = "127.0.0.1"` in RetroArch's main config before each game (UDP 55355 was open on every interface). `BANANA_RA_CONF` for tests | `rocknix/tests/options.sh`: pass | yes |
| 0002-NET-01-usb-debug-ssh-gate.patch | NET-01 | verify-13's corrected gate: busybox `CONFIG_TCPSVD=y` + `CONFIG_UDHCPD=y`; `usb-debug up` makes the ed25519 host key with `dropbearkey` (the host-key fix, same commit) and runs `tcpsvd 10.55.0.1 22 usb-debug ssh-session`; `ssh-session` execs `dropbear -i -B` only when `TCPREMOTEADDR` is in 10.55.0.0/24 | `system/tests/usb-debug-test.sh` (new cases: cable at .2 and .50 accepted, Wi-Fi/other/empty refused, no listening dropbear, both busybox options): pass; `rocknix/tests/thor.sh` pass | yes |
| 0003-NET-03-rocknix-sshd-keys-only.patch | NET-03 | verify-13's corrected fix: `banana-frontend/sources/sshd_config` (passwords off before `Include /etc/ssh/sshd_config`, `Match LocalAddress 169.254.170.2 Address 169.254.170.0/24` turns them on for the USB network), `sshd@.service.d/banana.conf` drop-in; the sideload installs both under `/storage/.config` and removes them on uninstall; `ssh` and `usb-debug` (systemd branch) touch `/storage/.cache/services/sshd.conf` so sshd starts at once | `rocknix/tests/services.sh`, `rocknix/tests/thor.sh` (with `SSHD=` an OpenSSH 9.6p1 sshd: `sshd -T` gives password yes on the cable only, no from Wi-Fi either way, ROCKNIX's PermitRootLogin still read): pass | yes (fails against the uncommitted sideload WIP, see above) |
| 0004-NET-06-share-per-card-password.patch | NET-06 | `share`: a `password()` helper makes a 10-character password once and keeps it in `accounts.conf` (newline guard), used instead of `linux`; README.txt says so. No SMB3 line (verify-13). **UI half not done** (settings.cpp placeholder and entry pre-fill) | new `system/tests/share-test.sh` (added to CI): pass | yes |
| 0005-NET-02-rocknix-samba-config.patch | NET-02 | `share` (systemd branch) writes ROCKNIX's `smb.conf` itself: only `[banana]` and `[roms]`, `map to guest = Never` unless Guest, map file and passdb on `/storage/.cache/samba`, the card's password via `smbpasswd`; ROCKNIX's kept as `smb.conf.rocknix` (restored on sideload uninstall); both 099 boot scripts run `share restart` when `samba.enabled` is 1. Leaves out `*authorized_keys` (see judgment calls) | `system/tests/share-test.sh` ROCKNIX part; `rocknix/tests/services.sh`, `thor.sh`: pass. No testparm here | needs 0003, 0004 |
| 0006-SYS-09-AUX-03-share-veto-line.patch | SYS-09, AUX-03 | the merged ksmbd veto line: `.beta`, `account.config`, `*pc?steam?home*`, `*pc?steam?DepotDownloader*` added, comment updated. Leaves out `*authorized_keys` | `system/tests/share-test.sh`: pass | needs 0004 |
| 0007-SYS-03-run-pc-term-trap.patch | SYS-03 | (the branch already traps TERM in `mem_on` and runs `pc-games umount` in rcK) `run-pc` `wl()` runs run-wayland in the background with a TERM trap and waits, so the umount runs even without pc-memory; `pc-games umount` retries, then `umount -l`; rcK unmounts what is left under `/data/`, deepest first | `system/tests/pc-games-test.sh` SYS-03 case (fails on 2baa4b9's run-pc): pass. rcK half needs real mounts (Thor) | yes |
| 0008-SYS-13-pc-games-env-words.patch | SYS-13 | `pc-games run` exports a `.pc` env line word by word with globbing off; skips non-`NAME=value` words and bad names; only PATH and LD_PRELOAD refused (verify-03-05's correction); the `DXVK_CONFIG_FILE` scan also unglobbed | `system/tests/pc-games-test.sh` SYS-13 case: pass | yes |
| 0009-AUX-01-rocknix-bt-key-store.patch | AUX-01 | `bluetooth`: `KEYS` = `/var/lib/bluetooth` in services mode (`BANANA_BT_KEYS`), adapter passed to `bt-pair-bredr`, 2 s wait for the key file; `bt-pair-bredr` shipped by `rocknix-banana.sh` and `rocknix-sideload.sh` | `rocknix/tests/services.sh` (controller and headphones pair): pass; `thor.sh` pass | yes (the sideload hunk merges with the WIP) |
| 0010-AUX-03-steam-pin-downloader.patch | AUX-03 | `steam need()` checks DepotDownloader's own sha256 (`DD_BIN_SUM`, recomputed here from the 3.4.0 release: matches verify-11) before each use, fetches it again when it differs | `system/tests/steam-test.sh` (stand-in sha256sum per verify-11; a planted downloader not run): pass | yes |
| 0011-AUX-04-steam-install-failed-state.patch | AUX-04 | `steam install`: numeric id check, progress written first, `<id> 0 failed <why>` on every early exit, Stop during the fetch kept. **UI half not done** (settings_pc.cpp must show the reason, verify-11's diff) | `system/tests/steam-test.sh` AUX-04 cases: pass | yes |
| 0012-AUX-05-steam-one-download.patch | AUX-05 | `steam install` takes `steam-install.lock` with `flock -n` before writing progress; downloader started `7>&-`. **UI half not done** (pcSheet "Another game is downloading" row) | `system/tests/steam-test.sh` AUX-05 case: pass | needs 0011 |
| 0013-AUX-06-es-systems-fallback.patch | AUX-06 | `es-systems-to-banana.py` falls back to the image's list (`BANANA_ES_FALLBACK`) when the user's doesn't parse; `import os` at the top | `rocknix/tests/run.sh` (truncated list): pass | yes |
| 0014-AUX-07-steam-thorbtn-idle.patch | AUX-07 | `steam-thorbtn.py`: gamescope's pid looked up once, `/proc/<pid>` checked once a second, select 1 s idle / 0.05 s while held | new `rocknix/tests/steam-thorbtn.sh` (in `rocknix/tests/run.sh`): 38 pidof runs in 5 s before, 1 after. Button timings need a Thor | yes |
| 0015-EXT-02-store-layout-confined.patch | EXT-02 | new `buildroot/patches/rocknixds-store/0004-store-layout-paths-confined.patch` with verify-02-07's corrected `layout()` (normpath, dest one folder under `rocknixds/` or `roms/ports/`, plain entry) | `store/test-banana.py` EXT-02 cases (incl. dest=/storage/roms), run on the pinned ed9e3b5 file + 0001-0004: 12 failures before, "banana store: OK" after | yes |
| 0016-EXT-04-ci-store-theme-studio.patch | EXT-04 | CI: the Store step as proposed; Theme Studio step: expr, optimize and (now that the branch's schema passes) `schema.test.py` with `python3-jsonschema` from apt | both steps' run blocks run here: store OK, 350/350, 90/90, schema ok (24 themes) | yes |
| 0017-EXT-05-ci-rocknix-dist.patch | EXT-05 | CI's Thor image job uses `rocknix-dist` everywhere; a guard step in `checks` | guard fails on the old workflow, passes on the new; YAML parses | needs 0016 |
| 0018-EXT-06-ship-steam-thorbtn.patch | EXT-06 | `rocknix-banana.sh` copies `steam-thorbtn.py`, package.mk installs it, Steam.sh falls back to the image's copy | `rocknix/tests/thor.sh`: pass | needs 0003 |
| 0019-EXT-09-register-fails-loudly.patch | EXT-09 | `rocknix-register.py` collects emulators it couldn't register and exits non-zero naming them; `thor.sh`'s made-up ROCKNIX gets every system it registers | `rocknix/tests/register.sh` EXT-09 case; `rocknix/tests/run.sh`: pass | yes |
| 0020-EXT-08-rocknix-pkg-sha256.patch | EXT-08 (partial) | `PKG_SHA256` for banana-apps and mame-gnw (Buildroot's hashes for the same archives); a test that every PKG_SHA256 is whole and matches Buildroot's | `rocknix/tests/run.sh`: pass. **5 packages still unpinned** (below) | needs 0014 |
| 0021-BR-02-kernel-hash-and-hash-script.patch | BR-02 (partial) | `buildroot/patches/linux/linux.hash` (checked against kernel.org's sha256sums.asc); `sync-rocknix-sm8550.sh` keeps it in step; `tools/br-hashes.sh` = verify-06's corrected script. **The 68 .hash files are not generated** (below) | new `tools/tests/br-hashes.sh`: pass | yes |
| 0022-BR-03-thor-wifi-firmware-one-source.patch | BR-03 | drop `BR2_PACKAGE_LINUX_FIRMWARE_QUALCOMM_WCN7850` (verify-06's choice); comment updated | Buildroot 2026.02.3 `banana_thor_defconfig`: `LINUX_FIRMWARE_FILES` has no ath12k (3 before), every defconfig line kept | yes |
| 0023-BR-04-legal-info-licences.patch | BR-04 (partial) | banana-ui/bananad/banana-wl copy the repo's LICENSE in a POST_RSYNC hook; openabl's licence and LICENSE_FILES (+ their hashes in openabl.hash); rocknix-extra-firmware REDISTRIBUTE = NO; THIRD_PARTY.md row. **No OPENABL_ACTUAL_SOURCE** (below) | `banana-ui-legal-info` fails before; banana-ui, bananad, banana-wl, openabl `-legal-info` pass after (Buildroot 2026.02.3) | yes |
| 0024-BR-05-ci-thor-kernel.patch | BR-05 | CI step (verify-06's version: GCC, `LC_ALL=C sort`, dts-patches loop) | run here on the real 7.2 tarball: rc 0 in 22 s, dtb 144500 bytes; the "not kept" loop fails on a bad fragment line | yes |
| 0025-BR-06-reproducible-update-tar.patch | BR-06 | both post-image.sh: `gzip -n`; tar `--sort=name --owner=0 --group=0 --numeric-owner --mtime=@T` (T = SOURCE_DATE_EPOCH or the commit's time) | new `system/tests/post-image-test.sh` (stand-in genimage; two runs give the same files; 0/0 owners), added to CI: pass | needs 0016, 0024 |
| 0026-BR-07-thor-bt-codec-comment.patch | BR-07 | the Thor defconfig's Bluetooth comments say PipeWire SBC/Opus, no LDAC by default, no aptX (libfreeaptx) | defconfig keeps every line | yes |

Suites run on the final tree (2baa4b9 + all 26): every `system/tests/*-test.sh` except `banana-wl-test.sh` (needs
wlroots 0.19) passes, as do `rocknix/tests/run.sh`, `tools/tests/br-hashes.sh`, `tools/theme-studio/tests/serve.test.py`
(with a host `ui/banana-ui`) and `schema.test.py`. `run-wayland-test.sh` failed once under load ("the keyboard is still
running") and passed on rerun; no patch touches it. Failures that are the base's, not the patches': at c05a511
`system/tests/slot-test.sh` (20 failed) and `ui/tests/update-apply.sh` (the trial and Thor `dtbs/` cases) fail the same
without any patch; no patch touches `slot` or `update` (the main tree has uncommitted changes to `slot-test.sh`).
Not run: `ui/tests/bshare-test.sh` (no patch touches Bshare; `banana-bshare` wasn't built), `ui/tests/run.sh` (no
ui/src change), the browser tests of Theme Studio.

## Judgment calls

- **No `*authorized_keys` veto** (0005, 0006). verify-11's merged line has it, but verify-03-05 (SYS-09's own
  verification) rejects it: share write access is already root-equivalent (`roms/ports`, `.pc` files), and THOR-PORT
  M0 / thor-bringup tell users to add their key over the share. Add `/*authorized_keys` to both lines if the owner
  prefers.
- **SYS-03** keeps the branch's own `mem_on` trap and rcK `pc-games umount`, and adds the `wl()` wait (verify-03-05's
  pattern) so the clean-up doesn't depend on pc-memory being there.
- **EXT-04** adds `schema.test.py` to CI, which verify-02-07 held back only because the schema failed then; it passes
  on this branch.

## Skipped, and why

| ID | Why |
|---|---|
| BR-01 (SYS-04) | **Conflict with banana-slot, not patched.** verify-06's merged fix drops the `dtbs/qcom/` copy and the BLS `version` line on OpenABL v1.2's README ("a boot entry's own devicetree takes precedence"). `16-banana-slot.md` treats that as unknown on the device and has `slot` refresh every `dtbs/<dtb>` and `dtbs/*/<dtb>` copy and the version line on each slot change (`slot:101-116`), with M0 checklist step 2 (a marker property in the `dtbs/qcom` copy) to settle it; post-image now also writes `a/VERSION` for that line. So the stale-version half of BR-01 is already fixed by banana-slot, and the dead-copy half should wait for M0 step 2. Once it confirms the entry's devicetree wins: remove `file dtbs/qcom/$DTB.dtb { ... }` from `FILES` in `buildroot/board/thor/post-image.sh` and its comment, and change openabl-README.txt's "If OpenABL asks for the device model" line. `slot` needs no change (it refreshes only copies that exist), and `ui/tests/update-apply.sh` case 8 builds its own card, so it keeps passing. Dropping the `version` line is optional (slot keeps it current) |
| EXT-07 | Already on the branch (ad0cca8, with its serve.test.py cases): the patch made here was identical and was dropped in the rebase |
| EXT-01 | Already fixed on the branch (CI's parse step picks the shell from each script's first line) |
| EXT-03 | The owner's decision (README #38) |
| SYS-07 | banana-thermald replaces it (as asked) |
| SYS-10, SYS-11 | In banana-slot (as asked) |
| AUX-02 | README marks it HW = yes; verify-11 says whether WirePlumber/BlueZ reconnect after the modules reload must be checked on the Thor, and the change is on the sleep path |
| LIB-03, LIB-07, LIB-08, LIB-12 | All in ui/src (fetch/archive.cpp, runner.cpp, secret.cpp, zipdir.cpp, transfer.cpp, main.cpp) |
| BR-08 | Not in the candidate list; optional, and it conflicts with THOR-PORT's QEMU-CI plan (verify-06) |
| NET-05 | Not in the candidate list (medium, subsumed by NET-06); verify-13's corrected `allowed()` would need `ui/tests/ota.sh` cases |
| SYS-02 | Not in the candidate list; verify-03-05 keeps USB debugging on during bring-up, and 0002 is what makes that safe on Wi-Fi |

## Left for the local agent

- **UI halves** (ui/src is being redesigned): NET-06 `settings.cpp` (`sharePassword()` fallback "(made when sharing
  starts)"; `ENTRY_SMB_PASS` pre-filled with `account("smb_password")`), AUX-04 `settings_pc.cpp` (show "The download
  failed: <why>."), AUX-05 `pcSheet` (a "busy" row while another game downloads). Each patch's message has the diff
  from the verify file.
- **EXT-08**: PKG_SHA256 for bananagba-lr, banananes-lr, bananasnes-lr, bananads-sa and bananafront-sa
  (`curl -fsSL <PKG_URL> | sha256sum`; put the same value in each Buildroot `.hash`), then tighten the test to
  12-tests' "every PKG_URL package" loop. GitHub's archive URLs were refused (403) by this session's proxy.
- **BR-02**: run `tools/br-hashes.sh thor` where the sources can be downloaded (needs one complete `make source-thor`;
  GitHub archives were refused here), review and commit the `.hash` files, then set
  `BR2_DOWNLOAD_FORCE_CHECK_HASHES=y`.
- **BR-04**: `OPENABL_ACTUAL_SOURCE_SITE = https://github.com/OpenHandheldCollective/OpenABL/archive/refs/tags` and
  `OPENABL_ACTUAL_SOURCE_TARBALL = v$(OPENABL_VERSION).tar.gz`, with a `sha256 <hash>  v1.2.tar.gz` line in
  openabl.hash computed from that download (refused here); without the line legal-info stops.
- **NET-03**: if `usbgadget address` on the Thor isn't 169.254.170.2, change the `Match` line in `sshd_config`.
- **Thor checks** each commit message names (NET-01's Wi-Fi route test, NET-02's smbclient checks, NET-03's
  password refusal, SYS-03's power-off, AUX-07's button timings, EXT-06's `systemctl status steam-thorbtn`).

The commits are also on the local branch `review-patches` (based on 2baa4b9; not pushed).
