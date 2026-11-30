# Thor Android tab + Aurora Store: implementation plan

Design: `docs/superpowers/specs/2026-11-30-thor-aurora-store-design.md`, approved 2026-11-30 with these answers:
Aurora anonymous, no Google services, official GitLab build, Aurora as device owner, an Android tab of its own, no VPN,
app data backed up while Android is stopped, APK files installable from Files, test list = all four kinds.

The runtime (Waydroid + binder module) is the `android-compat` agent's. Everything here talks to it only through
`banana-android` (contract posted in `~/Projects/thor-rocknix/agents-1130/android-compat.md`), stubbed in the tests
until it exists. No runtime is built here.

## Acceptance criteria (each with its automated check, `rocknix/tests/android-apps.sh` unless said)

| # | Given | Then |
|---|---|---|
| A1 | no `banana-android` | `android-apps sync` removes the tiles it made (no Android tab), leaves others; exit 0 |
| A2 | runtime installed, stopped | sync keeps the existing tiles and makes the Aurora Store tile; nothing else changes |
| A3 | runtime running, `list` gives 3 apps | one `<Label>.android` per app (`package = ...`, marker), icon copied to `media/box/<Label>.png`; a removed app's tile and icon go; a second sync changes nothing ("0 change(s)"); a label with `/` or two apps with the same label still give distinct, safe file names |
| A4 | `run-android <tile>` | starts Android if stopped, `launch <pkg>`, waits while `running <pkg>`, then syncs and stops Android; writes and removes `$BANANA_RUN/game.pid`-style state the hooks expect (the run-* convention: its own pid) |
| A5 | TERM to run-android (menu's Quit) | `shell am force-stop <pkg>`, sync, stop; exit 143 |
| A6 | Aurora tile, Aurora not installed | setup: kit APK checked against the pinned SHA-256 (a wrong file refused, nothing installed), `install`, `shell dpm set-device-owner com.aurora.store/.data.receiver.DeviceOwnerReceiver`, then launch |
| A7 | `android-apps install a.apk` / `b.apks` / `c.xapk` | `install` called with the APK, or with every split of a bundle in one call; sync after; a bad file -> exit 1 and a notice |
| A8 | `android-apps backup <dir>` while running | refused (exit 3), nothing written |
| A9 | backup while stopped | `android-<date>.tar` with `data/<pkg>` (no cache/, code_cache/), the app's APK folder, `media/0/Android/data/<pkg>`, a `packages.tsv`; system apps not in it |
| A10 | restore while stopped | files back; a package whose uid changed (packages.list) gets its data re-owned to the new uid; an archive with `..`, links, or paths outside those prefixes refused |
| A11 | `backup make` (system/tests/backup-test.sh) | also makes the Android archive when the runtime is installed and stopped; skipped with a note when running; untouched behaviour otherwise |
| A12 | converter (`rocknix/tests/run.sh`) | `[android]` section: folder `/data/android`, ext `android`, flat, `run = /usr/libexec/banana/run-android %ROM%`, `changed = /usr/libexec/banana/android-apps sync`, covers own |
| A13 | Files (ui headless test) | an `.apk` file's actions include "Install on Android" when the tool exists, not otherwise; A runs `android-apps install <path>` in the background |
| A14 | sideload kit (`rocknix/tests/sideload-kit.sh`) | Aurora APK staged into the kit when `AURORA_APK` is there and its SHA-256 matches the pin; a mismatch fails the stage |
| A15 | RG DS unchanged | no Android tab or Files action without the tool (A1, A13) |

Deferred (stated in the report): quick-menu Back / Keyboard tiles for Android apps (needs the runtime's input path),
uninstall from the game panel, a restore page in Settings (CLI only for now), the on-device run (needs the runtime).

## Steps
1. `android-apps` (busybox sh) + `run-android` + test with a fake `banana-android` (A1-A10).
2. Converter `[android]` (A12), backup hook (A11).
3. Files action (A13), lang strings through `lang::tr`.
4. Kit: `AURORA_APK` + pin (A14).
5. `make test`, `rocknix/tests/run.sh`, final gate; commit per step.
