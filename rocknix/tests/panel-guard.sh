#!/bin/sh
# rocknix/sideload/panel-guard.py: when it may grab the Thor's top panel (only the menu shown on DSI-2, no game started:
# a grab of DSI-2 during a game came 0.2-0.4 s before both top-panel wedges of 2026-11-19), the Wayland socket found
# rather than assumed, and its log kept short. A made-up swaymsg on PATH answers with a sway tree from a file.
HERE=$(cd "$(dirname "$0")/.." && pwd)
exec python3 -I "$HERE/tests/panel_guard_test.py" "$HERE/sideload/panel-guard.py"
