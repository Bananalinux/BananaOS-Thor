# Plan: Thor ScreenScraper page (approach B) + About + DS import

Design: `docs/superpowers/specs/2026-11-30-scraper-design.md` (approved 2026-11-30). Branch thor/scraper.

1. **About on the game page** (owner-approved mockup 6-about). `readGameAbout` (library.cpp), PG_ABOUT row first,
   paged description in the dim colour. Test: `ui/tests/thor-scraper.sh` (about). DONE 08f3c684.
2. **The pilot** `usr/libexec/banana/rocknix-scrape-pilot` (python3, ROCKNIX's): pick + stage games, private config in
   a mount namespace, offscreen EmulationStation, virtual uinput pad, log-driven progress, /quit, harvest + merge into
   the real folders; `merge` for the one-time import; `account`, `account-set`, `systems`, `count`, `known`, `probe`.
   Test: `system/tests/rocknix-scrape-test.sh` with `system/tests/fake-es-scraper.py` (run from rocknix/tests/run.sh).
3. **rocknix-scrape** `run`/`stop`/`count`/`account*`/`systems` (a unit in ROCKNIX's view); `start` (hand-over) kept.
4. **The page** (settings.cpp): Box art > ScreenScraper and its rows, the Systems and Not found pages, the account
   through the keyboard to the tool's stdin, progress/result/errors. Test: `ui/tests/thor-scraper.sh` (page).
5. **Device spike** (under /run/thor-panels.lock, headless sway only): record the press sequence for EmulationStation
   md5 564de939fd1bfd6e603a0afa355353e7 into `usr/share/banana/es-scrape-keys.conf`; check offscreen + the pad.
6. **DS import** on the Thor: backup, `merge recovery/bananads -> /storage/roms/nds`, verify counts.
7. **Live test**: 1 synthetic homebrew-named game via the real page path (offscreen), ACs 1-4; screenshots of both panels
   (DSI-1 always; DSI-2 only with no game running), DSI count 0 before/after.
8. Sideload: ship the pilot + keys file (extra-tools.list, rocknix-sideload.sh), cross-build, install, verify About on
   an imported DS game (screenshots). Quality gate final.
