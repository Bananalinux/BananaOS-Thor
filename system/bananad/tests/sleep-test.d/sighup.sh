# sleep-test.sh scenario: a SIGHUP while bananad waits in its suspend (banana-ui sends one after any settings change)
# is no failed suspend: the write goes on, no fallback to s2idle, no early power-off. (It turned this test's Power off
# after sleeping scenarios into hangs under load, the host's other tests' menus signalling every bananad there.)
# (sourced by sleep-test.sh: its helpers start, stop, ev, asleep, wake, ok and bad)
echo "sighup 1. a SIGHUP during the suspend: still asleep, the wake as usual, nothing logged as failed"
rm -f /run/banana/game.pid
start "poweroff_after_sleep_minutes = 0.02"
touch /data/banana/logs/sleep.log; n=$(wc -l < /data/banana/logs/sleep.log)
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
kill -HUP $BD; sleep 0.3
asleep && ok "still asleep after the SIGHUP" || bad "the SIGHUP ended the suspend"
tail -n +$((n + 1)) /data/banana/logs/sleep.log | grep -q 'suspend failed' && bad "a SIGHUP taken as a failed suspend" || ok "no failed suspend logged"
echo 0 > /run/test/lid; wake
stop
