# bench: quick start (stock, then ours)

Needs: a PC with adb and Python 3, one Thor, the same SD card and emulator APKs on both firmwares, battery above
50 %, charger out. On Android 14+ (ours) also `trace_processor_shell` from perfetto on PATH (or `TRACE_PROCESSOR`).
Background and targets: [release-criteria.md](../../../docs/gaming-lineage/release-criteria.md).

```sh
cd tools/gaming-lineage/bench
./bench test                                   # host tests, no device (a few seconds)

# 1. stock firmware, USB debugging on
./bench discover --profile configs/stock.ini   # fill configs/stock.ini's blanks (menu, actions) from this
./bench doctor   --profile configs/stock.ini   # every line "ok" (or "info")
./bench all      --profile configs/stock.ini   # RAM x5 boots, timings x10, frames x5, parity: several hours
./bench boot     --profile configs/stock.ini   # optional

# 2. flash ours (lite edition), same setup (SD card, emulators, settings, Wi-Fi), let the Thor cool
./bench doctor   --profile configs/ours.ini
./bench all      --profile configs/ours.ini
./bench boot     --profile configs/ours.ini    # optional

# 3. the report: exit 0 PASS, 1 FAIL, 2 INCOMPLETE
./bench report --stock results/stock-* --ours results/ours-* -o release-report.md --html release-report.html
```

- `all` asks about `manual` parity rows as it goes; `--non-interactive` leaves them pending (verdict INCOMPLETE).
- `--quick` on `all`, `ram`, `timing` or `frames` runs 3 of everything: a first look, never a release verdict.
- Parts: `ram`, `timing --only home,resume`, `frames --only scroll,menu`, `parity --only 'menu.*'`. Several
  results directories per side can go to `report`; they are pooled (a later directory's parity row replaces
  the same row of an earlier one).
- Results land in `results/<label>-<time>/`: `metrics.jsonl`, `meta.json`, `raw/` (every dump), parity results.
- If `doctor` fails on getevent, timings fall back to the wall clock (`t0_source: wall` in the report).
- `doctor` also fails on a profile setting nothing reads (a misspelt key or section: its default would be used),
  and on a value that does not read as what it is: a number, yes/no, one of a list (`frame_source`, `edition`) or
  an action recipe (`ram_runs = five`, `radios_on = yse`, `home = keyevnt:...`). The measuring commands warn
  about the first and stop on the second, before the device is touched.
