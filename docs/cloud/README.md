# Cloud agent work: index and common rules

Jobs that need no handheld, written up for cloud agents (2026-12-01). One agent per guide; pick yours, read it and
this page, then work on a branch of your own.

| Guide | Job | Base / where |
|---|---|---|
| [00](00-wow-wine-copied-syscall.md) | WoW Forever: an aarch64 Wine 11 with the copied-syscall fix (also on branch `wowforguideforcloudagents`) | Wine build, this repo `tools/wow-wine/` |
| [01](01-ds-forever-companion-linux.md) | DS-Forever's bottom-screen companion running on Linux, **exactly** as on Android | new repo (see guide) |
| [02](02-wow-encrypted-signin.md) | The saved WoW sign-in, encrypted on the device | this repo |
| [03](03-rsinput-serdev-reassembly.md) | Upstream fix: the Thor pad driver drops split serial frames | patch for ROCKNIX |
| [04](04-wine-wayland-rotated-output.md) | Upstream fix: Wine's Wayland driver reports a rotated output unrotated | patch for Wine |
| [05](05-run-wow-launcher.md) | `run-wow` + an arm64 mode in `pc-games`: WoW from the menu | this repo |
| [06](06-icon-followups.md) | System icon cards: one table of years, the small variant | branch `thor/icons-snesmini-style` |
| [07](07-touch-mapping-tests.md) | Bottom-screen touch misalignment on the Thor: find it with tests | this repo |

## The device, in one paragraph

AYN Thor: Snapdragon 8 Gen 2 (aarch64), 8 GB RAM, Adreno 740 (Mesa Turnip 26.2.4). OS: ROCKNIX nightly with
BananaOS's menu sideloaded (`rocknix/sideload/`, `tools/rocknix-sideload.sh`; the menu is `ui/`, a C++ program,
`banana-ui`, under sway 1.11 with Xwayland on demand). Two panels: top DSI-2 1920x1080 (a portrait 1080x1920 panel
turned 90°), bottom DSI-1 1240x1080 (a 1080x1240 panel turned 90°) with a touchscreen. The pad is a serial MCU
(`rsinput` driver) presented by InputPlumber as a virtual DualSense.

## Common rules (every guide)

- **Base:** branch `thor/integ-pr3` (the build installed on the owner's Thor) unless your guide says otherwise.
  Work on your own branch (`cloud/<guide-number>-<topic>`), push it, open a **draft PR** against `thor/integ-pr3`
  (or as your guide says). Don't merge, don't push to `main` or `thor/integ-pr3`.
- **House rules:** `docs/` style, shell on the device is busybox `sh` (POSIX, `sh -n`), commit identity
  `JorreFog <JorreFog@users.noreply.github.com>`, the attribution lines the repo's commits already use.
- **Tests:** red before / green after for every fix (show both runs in the PR), the repo's own suites must pass
  (`make test` in `ui/`, `system/tests/*.sh`, `rocknix/tests/*.sh`); note what only the device can confirm.
- **Hand-back:** the PR description says what was done, how it was tested, what the owner's local session must check
  on the Thor, and anything left open. The owner's local session does every device test.
- **Never:** Blizzard files (client binaries, game data, real `Config.wtf`, logs with account data), credentials of
  any kind, personal data (names, e-mail addresses, home paths, home-network addresses), or binaries committed to git
  (artifacts/releases only, with SHA-256). DS-Forever's withheld-source binaries and its Wine package are never
  reused. Licences: keep every notice; Wine is LGPL (source + patches with any binary), DS-Forever is GPL-3.0.
- **This repo is public.** Write for that.
