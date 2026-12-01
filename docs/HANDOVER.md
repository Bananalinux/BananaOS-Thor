# Handover to the local agent (the one with the AYN Thor)

Written 2026-12-01 at the end of the cloud review and rebuild session. Branch: `claude/great-mayer-w4c0fz`. Draft
PR: https://github.com/JorreFog/BananaOS-Thor/pull/3. **Nothing in this branch has run on a Thor.** Everything was built and
tested on an x86 PC (headless menu renders at the Thor's panel sizes, made-up `/sys` and `/proc`, stand-in tools). The
hardware checks are your job, and every new system has a checklist for them.

Read this file first, then `docs/review/README.md` (the prioritised task list), then the doc for whatever you work on.

## 1. Get the tree

```sh
git fetch origin claude/great-mayer-w4c0fz && git checkout claude/great-mayer-w4c0fz
```

## 2. What is in the branch

| Area | What | Where | State |
|---|---|---|---|
| Code review | 13 reports, ~140 findings, each adversarially verified (about a third of the original fixes were corrected) | `docs/review/01..13`, `verify-*.md` | done; the fixes are the task list |
| Fix patches | 24 tested `git am` patches (NET, SYS, AUX, EXT, BR); 2 more (AUX-04/05) already in the tree | `docs/review/patches/`, `INDEX.md` | **not applied: step 3** |
| banana-wl | Wayland compositor that replaces sway (session mode, control socket, sway-IPC bridge, frame pacing) | `system/banana-wl`, `09`, `14`, `18` | in the Thor defconfig, sway fallback; off by default on ROCKNIX |
| banana-thermald | fan, stick LEDs and clock profiles in one supervised daemon | `system/banana-thermald`, `15`, `22` | in the Thor defconfig |
| banana-slot | A/B update with trial boot and automatic rollback | `usr/libexec/banana/slot`, `16`, `23` | used by `update` on both boards |
| banana-netd | event-driven Wi-Fi (late ath12k, bounded calls) | `system/banana-netd`, `17`, `24` | Thor defconfig only |
| GPU stack | Mesa 26.2.8, shader-cache cap, overlay layer, Thor drirc | `buildroot/buildroot-patches/0004,0005`, `19` | in the Thor defconfig |
| PC game memory | VRAM cap, game-length zram, service pausing, PSI guard | `usr/libexec/banana/pc-memory`, `20`, `25` | in the Thor defconfig |
| Banana UX System ("Peel") | the new look and interaction model; Peel is the Thor's default theme | `docs/ux/UX-MAP.md`, `docs/design/` | E1-E20 mostly in `ui/src` (section 6) |
| CI | thor-saver parse fix, shell-parse step, pc-memory step, `concurrency` (a push cancels older runs) | `.github/workflows/ci.yml` | green on the branch |

The doc numbers (`09`, `15`, ...) are files in `docs/review/`.

## 3. First: apply the fix patches (no hardware needed)

```sh
git am -3 docs/review/patches/00*.patch
```

These are the P0 security and data-loss fixes. Highlights:
- **0002 NET-01:** USB-debug root SSH was reachable from Wi-Fi.
- **0005 NET-02:** ROCKNIX's Samba allowed guest-as-root writes.
- **0003 NET-03:** SSH used the default password over Wi-Fi.
- **0001 NET-04:** RetroArch's command port was open on all interfaces.
- **0004 NET-06:** every handheld had the same share password.

All 24 apply in order on the branch's head (checked after the last merge). Each commit message says what it changes, what was tested and what is left. Partial ones:
- **0004:** the UI half is not done.
- **0020 EXT-08:** 5 packages are still unpinned.
- **0021 BR-02:** the 68 `.hash` files are not generated.
- **0023 BR-04:** no `OPENABL_ACTUAL_SOURCE`.

Then run the suites (section 7). Then work down `docs/review/README.md`'s task list. Where a `verify-*.md` gives a corrected fix, use it instead of the report's.

## 4. Then: the hardware (needs the Thor)

Use the `thor-bringup` skill (`.claude/skills/thor-bringup`) and `docs/THOR-PORT.md` milestones **M0** (it boots) to **M5** (release). Fix `system/rootfs/etc/banana/hw/thor.conf` from what the device reports: every value marked `(check)` there is a guess.

Each new system has a Thor checklist at the end of its doc. Do them in this order, which is the order things fail in on a first boot:

1. `16-banana-slot.md`. Rollback is your safety net while you flash test builds. It spares a new update's first menu boot once, so the worst case is a rollback on the 4th power-on. The Thor keeps its spare `dtbs/qcom` copy until the M0 check shows OpenABL loads each entry's own devicetree.
2. `15-banana-thermald.md`: the fan. A dead worker sets the fan to its safe speed.
3. `17-banana-netd.md`: Wi-Fi (ath12k arrives late).
4. `09-compositor.md` and `18-banana-wl-review.md`: banana-wl on the two panels, with frame pacing. `14-rocknix-compositor.md` covers the ROCKNIX route (the `banana.compositor` setting).
5. `19-gpu-stack.md`: Turnip and the drirc; check the overlay layer and the shader cache cap.
6. `20-pc-memory.md`: PC games on 8 GB. Measure with a real heavy game.
7. `docs/review/patches/ui/CORE-01-sdl-idle.patch` (not applied): idle menu wakeups under a compositor drop from 746 to 2 per 10 s. Its recovery paths need the device. It is compatible with E10's idle wake (`docs/design/ENGINE-CHANGES.md` E10).
8. AUX-02 (headphones reconnecting after sleep) and the other HW rows of the task list.

## 5. Decisions for the owner (not yours to make)

- **EXT-03:** the Store's trust model (pin release hashes in the catalog, or sign it).
- **`authorized_keys` over the share:** the patches leave SSH keys writable over SMB because the bring-up docs rely on it. Add the veto line for a release.
- **banana-slot's grace boot:** described above.
- **Which Thor route is primary:** the Buildroot image or ROCKNIX. The skill says ROCKNIX; some docs still disagree.

## 6. The menu (ui/src): what round 4 left

Spec and per-item status: `docs/design/ENGINE-CHANGES.md` (each item has a **Status** paragraph with file and function pointers). Design: `docs/design/BANANA-UX-SYSTEM.md`, `tokens.json`. Reference theme: `system/rootfs/usr/share/banana/themes/peel.json`.

Round 4 (2026-12-01) ran seven agents in parallel, then merged them on this branch. Every item builds. They were cut short for this handover, so:

| Item | State | What is left |
|---|---|---|
| E5 Steam/PC download progress, failure states, `game.dlProgress` | in code | a `setup-thor.sh` check for the failure path (the script is in its Status); Peel's tile and cover bars not seen in a render; bytes total is approximate with several depots |
| E6 Home tab, `item.kind` (Thor OLED's tabs home only) | in code | Peel and Thor OLED should hide game stats when `game.kind == 'app'`; checks in `setup-thor.sh` |
| E7 choice lists (A on a choice row opens a list) | in code, tested | A on a multi-choice row no longer steps the value (left/right still do): a script that pressed A to step a choice now opens the list |
| E8 `row-` / `row+` input, Peel's video snap | in code | **rebuild Theme Studio's engine** with emsdk (`source ~/emsdk/emsdk_env.sh && sh tools/theme-studio/wasm/build.sh`; it failed in the cloud sandbox on a toolchain mismatch). Until then `engine.test.js` says the engine is stale and differs on Peel's library |
| E9 toast, masked Wi-Fi password | in code | the other password fields (RetroAchievements, ScreenScraper, share, Steam, beta) are still in clear; the Wi-Fi keyboard has no render/test |
| E10 idle hook, exact 20 s dim, saver at 10 fps | in code, suite run | Thor OLED doesn't set `idleDim`; Theme Studio's hook list lacks `idle` |
| E11 Motion Reduced / Text size Large | in code | Peel at Large not checked by eye; Spanish "Full" shows as the battery's "Llena" (the lookup takes the first line with that English); `ux.sh` checks |
| E12 4:3 pages (Speaker EQ, Screen colours) on the Thor | **plan only** | the exact `settings.cpp` changes are in its Status |
| E13 `colors.focus/warn/info`, 6 dp ring with 8 dp gap | in code | the ring on a list's first row may be clipped a few px |
| E16 `game.desc`, `game.logo`, `game.logoAspect` hooks | engine half | Peel's hero layout (planned in its Status), Theme Studio hook list, the bench |
| E18 the library's frame time | **findings only** | main lever: the saved background copy is never used after a move, so each move redraws the full backdrop. Also: nine-patch shadows, cached hero words. Targets: worst under 33 ms, p95 under 10 ms. Profile patch: `docs/design/patches/E18c-compose-profile.patch` |
| E2b, E4 previews, E17 | specs | in ENGINE-CHANGES.md |

Merge notes, which are the places most likely to hide a bug:
- `layout.cpp` `nextWake()` combines E10 (idle wake, saver fps), E11 (Reduced motion's saver step) and E5 (download bar).
- Under Reduced motion the idle dim and the toast are cuts, not fades. I added this when merging; it is in the E10 and E11 commits.
- `peel.json`'s `behavior` carries E10's idle keys.
- Its tile has E11's `tp` text scale and E5's download bar.
- `es.tsv` got every side's lines.

Renders of round 4 are `docs/design/screens/*-v8.png`. The earlier walkthrough video is `docs/design/video/banana-ux-thor-walkthrough.mp4` (before round 4).

## 7. Testing

**Never run the menu's test suite on the handheld or as root on a real system.** Headless banana-ui writes `/run/banana`, which is the live one on a Thor. As root on a PC, use a private mount namespace:

```sh
cd ui && unshare -m sh -c 'mkdir -p /run/banana && mount -t tmpfs tmpfs /run/banana && OUT=/tmp/ui-out exec sh tests/run.sh'
```

- **Menu:** `make test` at the top builds and runs it. `ui/tests/setup-thor.sh` holds the Thor-size checks.
- **System:** `system/tests/*-test.sh` (`slot-test.sh` 97 checks, `pc-memory-test.sh` 68).
- **ROCKNIX:** `rocknix/tests/run.sh`.
- **Themes:** `python3 -I tools/theme-studio/tests/schema.test.py` (24 themes).
- **Compositor:** `system/tests/banana-wl-test.sh` needs wlroots 0.19.2 and skips without it.

Known failures in a sandbox, which pass in CI:
- `systems.history` (shallow clone; CI fetches full history);
- the OTA "nodns" case (behind an HTTPS proxy: unset the proxy variables);
- the recorder socket case (two lines; it is skipped in CI);
- the box-art status leaking between setup cases when run as root without the namespace.

Results on the merged head at handover are in section 8.

## 8. Test results at handover

On the merged head (`318b1ed`, x86 sandbox, as root in a private mount namespace, proxy variables unset):
- **`ui/tests/run.sh`: 3 FAIL lines, all known sandbox ones:** `systems.history` (shallow clone) and the recorder socket case twice. Everything else passes. That includes every round 4 block in `setup-thor.sh` (choice, toast, rows, pcmem, pc, idle) and both panel sizes of `ux.sh`.
  - The first run on the merged head had 6 more. They came from tests written before round 4's behaviour changes, and the tests were updated in `318b1ed`:
    - Wi-Fi capitals are typed with the Shift key now that X shows the password;
    - Display & sound has 14 rows;
    - the DS tab is `home 2` behind the new Home and Favourites tabs.
- **`system/tests/*-test.sh`:** all pass (launchers, tune, pc-memory, pc-games, steam, data-link, usb-debug, ra-standalone, post-build, sysstat, slot).
- **`schema.test.py`:** passes for all 24 themes.
- **Not run here:**
  - Theme Studio's engine test: `banana-engine.js` needs a rebuild with emsdk. This sandbox's Debian Emscripten links a mismatched FreeType port (`ft_sdf_renderer_class` undefined), so use emsdk as `tools/theme-studio/README.md` says.
  - `banana-wl-test.sh` (needs wlroots 0.19.2).
  - Anything on hardware.

## 9. Where things are

- Task list: `docs/review/README.md`.
- Every finding: `docs/review/NN-*.md` plus its `verify-*.md`.
- Regression tests for findings: `docs/review/12-tests.md`.
- Thor plan and milestones: `docs/THOR-PORT.md`, `docs/THOR-ROCKNIX.md`, `docs/BUILD-THOR-IMAGE.md`, `docs/THOR-TUNING.md`.
- Skills: `.claude/skills/thor-bringup`, `banana-board-port`, `rocknix-sync`.
- UX: `docs/ux/UX-MAP.md` (every screen and flow, 126 renders), `docs/design/` (system, tokens, ENGINE-CHANGES, renders, video). Design system page: https://claude.ai/artifact/KZGVQo8Q5SLp1TuFSnyJpc
- The round 4 agents' brief: `docs/design/AGENT-BRIEF-ROUND4.md`, the format for handing a UI item to a sub-agent.
