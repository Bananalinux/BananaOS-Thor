# Every game start turns the screensaver off before the menu lets go (sourced by run.sh: $HERE and $fail are its). A
# launch file or a launch from Settings with the saver up left it drawn over the game's bottom screen on the Thor, and
# sway throttled the covered game to a frame a second (AzaharPlus at 1 fps, 2026-11-30). runGame is main.cpp's live
# path, which the headless script doesn't run, so this reads it: the saver taken off between runGame's start and the
# game's command. (On the device: "screensaver: off (a game starts)" before "game start: the menu let go".)
ss_body=$(awk '/auto runGame = \[&\]/{on=1} on{print} on&&/logf\("starting %s: %s"/{exit}' "$HERE/src/main.cpp")
printf '%s\n' "$ss_body" | grep -q 'auto runGame = ' || { echo "FAIL saver-start: runGame not found in main.cpp"; fail=1; }
printf '%s\n' "$ss_body" | grep -q 'saverOff("a game starts")' || { echo "FAIL saver-start: a game starts with the screensaver left up (runGame never calls saverOff)"; fail=1; }
