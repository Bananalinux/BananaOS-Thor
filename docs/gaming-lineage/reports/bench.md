# Report: release-criteria measurement harness (agent 7)

## What was made

| Path | What |
|---|---|
| `tools/gaming-lineage/bench/bench` | POSIX sh entry point (`bench <command>`; `bench test` runs the host tests) |
| `tools/gaming-lineage/bench/bench.py` | commands: `doctor`, `discover`, `ram`, `boot`, `timing`, `frames`, `parity`, `all`, `report` (`--html`), `check-parity` |
| `benchlib/parse.py` | parsers: /proc/meminfo, dumpsys meminfo (PSS/RSS by process, OOM bucket, category; Used/Lost/Free RAM, ZRAM), gfxinfo summary + framestats (header-driven columns), SurfaceFlinger `--latency`/`--list` (lineage-24.0 and Android 13 forms), `am start -W`, logcat Displayed/START, getevent `-t`/`-p`, the wall/monotonic clock offset |
| `benchlib/actions.py` | one-line action recipes compiled to device shell scripts (sendevent key/hat/touch, keyevent, am, sh, sleep, manual); the t0 anchor found in getevent's CLOCK_MONOTONIC stamps |
| `benchlib/measure.py` | the protocol: RAM (boot, settle, `am kill-all`, snapshots, in-play overhead, game-killed check), timings (cold/warm launch, tap to game, Home, resume, switch by intent and by the Thor menu, menu open), frame pacing per panel (hwui + SurfaceFlinger, optional perfetto), boot via `android/homeboot/tools/boot-markers.sh` |
| `benchlib/stats.py` | median, spread, exact Mann-Whitney U |
| `benchlib/parity.py` | `parity.tsv` format, runner (adb checks, interactive or pending manual rows), stock/ours comparison and regressions |
| `benchlib/report.py`, `benchlib/htmlreport.py` | Markdown report with targets and verdict; HTML report with inline-SVG charts |
| `configs/common.ini`, `stock.ini`, `ours.ini` | shared protocol and game; per-firmware launcher (auto: HOME and SECONDARY_HOME), menu package, input devices, actions |
| `configs/targets.ini` | proposed targets (RAM ones from `docs/gaming-lineage/ram-budget.md`'s model, as goal/limit pairs with edition and RAM-variant conditions) |
| `configs/perfetto-frametimeline.pbtxt`, `configs/frametimeline.sql` | frame-timeline trace and its query |
| `parity.tsv` | seed checklist, 57 rows (parity / addition / info) |
| `tests/` | 66 tests, fixtures and their generator, `fake-adb`, `make_sample.py` |
| `docs/gaming-lineage/release-criteria.md` | the proposed targets, the protocol, how time is measured, the manual |
| `android/product/gaming/bench.mk` | intentionally empty: the harness adds nothing to the image |

## Verified, and how

- The output formats of every dump the parsers read, in lineage-24.0's sources (frameworks/base, frameworks/native,
  system/core; shallow sparse clones, deleted): see release-criteria.md "What was checked".
- 66 host tests pass (`bench test`, Python 3.13): parsers on fixtures, statistics, actions, parity, targets, the
  report, the protocol against a scripted device (including one full ram + timing + frames run), the command line
  through the sh entry point with a fake adb, and the HTML sample. Generated device scripts and the sh files pass
  `dash -n`.
- `boot-markers.sh` (from the lead branch) run on sample logs and its table parsed.
- The sample HTML rendered in headless Chrome and looked at; its two-colour palette passed the colour-vision
  validator in light and dark.

## Not verified

Nothing ran on a Thor. The fixtures are synthesized, not recorded. The Android 13 variants of the formats are
from memory. It is open whether the shell user may use getevent/sendevent on each firmware, and whether AYN's
menu reacts to an injected key. Real layer names on both firmwares are unknown. It is also unknown whether
SurfaceFlinger `--latency <layer>` returns records on lineage-24.0's new front end, and how perfetto
`--background` and the SQL behave on a real trace. The targets are proposals: the RAM ones come from an
estimate, the timing ones from judgement.

## Open risks

- If `--latency` per layer is empty on lineage-24.0, the SurfaceFlinger half of the timings goes empty. Ours
  would then rely on the perfetto frame timeline while stock has SurfaceFlinger data. Check this first, with
  `bench doctor` and one `timing --only home`.
- The parity seed is written without a stock Thor. Every "confirm" row and every missing AYN menu control must be
  settled on the stock Thor before the first release run; agent 5's parity.md should cite the row ids.
- With 3 RAM runs per side, no difference can reach p < 0.05. The report flags that; raise `ram_runs` to 5 when a
  figure sits near a limit.

## Needs the owner's PC and Thor

adb and Python 3 on the PC, then:

1. On stock: `bench discover`, then fill `stock.ini` (the menu package, the input device names, a home-screen
   shortcut for the game).
2. `bench doctor`, then `bench all` on stock.
3. Flash ours (lite), and repeat steps 1 and 2 with `ours.ini`.
4. `bench report ... --html`.
5. Optionally, the full edition (`label = ours-full`, `edition = full`) and `bench boot` on both firmwares.
