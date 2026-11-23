# sleep-test.sh scenario: on a monitor (stream A's External display keeps /run/banana/docked while one is in use) the
# idle sleep waits; unplugged, it comes. (sourced by sleep-test.sh: its helpers start, stop, asleep, wake, ok and bad)
echo "docked 1. no idle sleep while docked; once undocked, the idle sleep"
rm -f /run/banana/game.pid
: > /run/banana/docked
start "autosleep_minutes = 0.03" "dim_minutes = 0"     # 1.8 s
sleep 2.5
asleep 2>/dev/null && { bad "it slept while docked"; wake; } || ok "no idle sleep while docked"
rm -f /run/banana/docked
sleep 3     # (bananad looks again within 5 s)
asleep && ok "asleep once undocked" || bad "no idle sleep after undocking"
wake
stop
