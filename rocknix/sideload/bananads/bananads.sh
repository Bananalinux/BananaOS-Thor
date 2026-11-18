#!/bin/sh
# BananaDS for ROCKNIX on the AYN Thor: bananads.sh [--wait] <rom>. The game runs in a unit of its own (bananads-game),
# so it outlives the frontend that started it. Without --wait this returns at once; with --wait (the BananaOS menu's
# DS tab, runemu.sh: the script's exit is "game over") it returns when the game has ended, with the game's status.
WAIT=0
[ "$1" = --wait ] && { WAIT=1; shift; }
[ -f "$1" ] || { echo "usage: $0 [--wait] <rom.nds>" >&2; exit 1; }
# (the game runs in a unit whose working directory is /: a relative path made absolute here)
ROM=$(realpath "$1") || exit 1
# (running: systemd's own per-unit file, a symlink to the invocation id whose target never exists: -L, not -e; not `systemctl is-active`, which in the BananaOS menu's namespace sees a chroot,
# ignores the question and answers "active", so the menu could never start a game)
U=/run/systemd/units/invocation:bananads-game.service
[ -L $U ] && { echo "BananaDS is already running" >&2; exit 1; }
# the BananaOS menu's DS Pokémon companion: its pages (the overlay) and the game's memory link, which the menu names
# for the game it starts. A systemd-run unit starts with systemd's environment, not this one's: passed on by name
# (both live in /run/banana, which the menu's namespace and the unit share)
PASS=
for v in BANANA_COMPANION_OVERLAY BANANA_COMPANION; do
    eval "x=\${$v:-}"
    [ -n "$x" ] && PASS="$PASS -E $v=$x"
done
# shellcheck disable=SC2086 # (PASS: the -E words, no spaces in them)
[ $WAIT = 0 ] && exec systemd-run --unit=bananads-game --collect --no-block $PASS /storage/bananads/bananads-session.sh "$ROM"
L=/storage/bananads/logs/session.log
# shellcheck disable=SC2086
systemd-run --unit=bananads-game --collect --no-block $PASS /storage/bananads/bananads-session.sh "$ROM" || exit 1
# the unit's file appears when it starts (up to ~10 s for the job to run) and goes when it ends
n=0
while [ ! -L $U ]; do
    n=$((n + 1)); [ $n -gt 100 ] && { echo "bananads-game didn't start" >&2; exit 1; }
    sleep 0.1
done
while [ -L $U ]; do sleep 0.5; done
# the game's status: bananads-session.sh logs "exit N" (none: the session refused or failed before the game ran)
rc=$(sed -n 's/^exit \([0-9]*\)$/\1/p' $L 2>/dev/null | tail -1)
[ -n "$rc" ] || { grep -E "refusing|can't switch" $L >&2 2>/dev/null; exit 1; }
# 124: BANANADS_TIMEOUT ended it (a test), a normal end
[ "$rc" = 124 ] && rc=0
exit "$rc"
