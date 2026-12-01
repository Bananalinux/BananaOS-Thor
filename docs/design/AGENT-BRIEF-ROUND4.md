# Round 4 brief: engine items into ui/src

The repository is BananaOS for the RG DS (640x480 + 640x480, 1024x768) and the AYN Thor (top 1920x1080, bottom touch 1240x1080, OLED).
The menu is `ui/` (C++, `make -C ui host`). You own `ui/src` for your item, with the owner's go-ahead (earlier rounds applied E1-E4, E9, E14, E15, E18/E18b, E19/E19b and E20).

- **Spec.** Read `docs/design/ENGINE-CHANGES.md`. Your item is named there. The design and tokens are in `docs/design/BANANA-UX-SYSTEM.md` and `tokens.json`, and the reference theme is `system/rootfs/usr/share/banana/themes/peel.json` with `peel/`.
- **Headless renderer.**
  - Command: `ui/banana-ui --headless <prefix> --size 1440x1080 --screens 1920x1080,1240x1080 --script "<ops>"`.
  - The ops (shot, wait, press, touch, section, frame, bench, sysnotice, ...) are parsed in `ui/src/main.cpp`.
  - `ui/tests/run.sh` and `ui/tests/setup-thor.sh` show the fixtures and checks.
- **Tests.**
  - Add checks for your item to `ui/tests/run.sh` or `setup-thor.sh`.
  - Run the suite in a private mount namespace with a tmpfs on `/run/banana`, with `OUT=` set to a scratch directory (`docs/review/12-tests.md` has the recipe).
  - Known environmental failures, which are not yours: the OTA "nodns" check (proxy), the recorder socket check, `systems.history` (shallow clone), box-art status leaking between setup cases, and the perf governor.
  - No new failures are allowed. Report the before and after counts.
- **Strings.** New on-screen strings go through `lang.cpp`: English in the code, plus a Spanish line in `ui/assets/lang/es.tsv`. Use whole sentences with placeholders, never assembled fragments.
- **Schema.** The theme schema is `docs/theme.schema.json`. `python3 -I tools/theme-studio/tests/schema.test.py` must still pass for all 24 themes.
- **Platforms.** Keep the RG DS (640x480 and 1024x768) working. Check it with a shot at those sizes.
- **Finishing.**
  - Commit in your worktree, as one or a few commits, on top of the HEAD you started from.
  - Update your item's section in ENGINE-CHANGES.md with a **Status** paragraph covering what was done, how it was tested and what is left.
  - Put the before and after renders in `docs/design/screens/` (PNG, named `*-v8.png`), at most 3 or 4 per item, kept small.
  - Do not push. Do not touch other items' code unless needed, and keep the diff focused: other agents are editing `ui/src` in parallel and I will merge.
- **Report.** In under 250 words: your worktree path and branch, the commit hashes, test before/after, and anything unfinished or risky.
