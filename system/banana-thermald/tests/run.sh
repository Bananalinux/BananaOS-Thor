#!/bin/sh
# banana-thermald against a made-up /sys (the AYN Thor's names: a pwmfan hwmon, the SM8550's thermal zones, eight
# rgb:<l|r><1-4> group LEDs, a battery, cpufreq policy0/3/7 and the Adreno's devfreq): the fan curve by the hottest
# zone, hysteresis and the one-step-down rate limit, fail-safe, the stick lights' modes, the clock profiles, sleep and
# resume, how often it wakes while idle, and handheld, the sleep hook and banana-perf using it (and falling back
# without it). Run: make -C system/banana-thermald check (or sh system/banana-thermald/tests/run.sh).
HERE=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
# (BANANA_THERMALD_BIN: a binary built elsewhere, e.g. with -fsanitize=address,undefined; else the one here, rebuilt
# when the source is newer)
B=${BANANA_THERMALD_BIN:-$HERE/banana-thermald}
[ -n "$BANANA_THERMALD_BIN" ] || make -s -C "$HERE" banana-thermald >/dev/null || { echo "FAIL: build"; exit 1; }
T=$(mktemp -d /tmp/btd.XXXXXX)
PIDS=
# ours <pid>: a process these tests started (its BANANA_RUN is under $T): the machine is shared, nothing else is killed
ours() { { tr '\0' '\n' < "/proc/$1/environ"; } 2>/dev/null | grep -q "^BANANA_RUN=$T/"; }
cleanup() {
    for p in $PIDS; do kill "$p" 2>/dev/null; done
    # (daemons started with -d, by the tests or by handheld: their supervisor and worker, from their lock files)
    for f in "$T"/*/run/thermald.lock; do
        [ -f "$f" ] || continue
        read -r a b < "$f"; for p in $a $b; do [ "$p" -gt 1 ] 2>/dev/null && ours "$p" && kill "$p" 2>/dev/null; done
    done
    sleep 0.1; grep -h -A5 -E 'Sanitizer|runtime error' "$T"/*/log 2>/dev/null && echo "FAIL banana-thermald: sanitizer report"
    for f in "$T"/*/run/*.pid; do [ -f "$f" ] && kill "$(cat "$f")" 2>/dev/null; done
    rm -rf "$T"
}
trap cleanup EXIT
fail=0
bad() { echo "FAIL banana-thermald: $*"; fail=1; }

# mk <dir>: a Thor's /sys under <dir>/sys, its run, data and hw.conf
mk() {
    D=$1; S=$D/sys
    mkdir -p "$S/class/hwmon/hwmon0" "$S/class/hwmon/hwmon3" "$D/run" "$D/data"
    echo pm8550_tz > "$S/class/hwmon/hwmon0/name"
    echo pwmfan > "$S/class/hwmon/hwmon3/name"; echo 70 > "$S/class/hwmon/hwmon3/pwm1"; echo 0 > "$S/class/hwmon/hwmon3/pwm1_enable"
    i=0
    for z in cpuss0:40000 cpu7-top:40000 cpu0:40000 gpuss-0:40000 gpuss-7:40000 aoss0:99000 battery:99000; do
        mkdir -p "$S/class/thermal/thermal_zone$i"; echo "${z%%:*}" > "$S/class/thermal/thermal_zone$i/type"; echo "${z#*:}" > "$S/class/thermal/thermal_zone$i/temp"
        i=$((i + 1))
    done
    for s in l r; do for n in 1 2 3 4; do
        L=$S/class/leds/rgb:$s$n; mkdir -p "$L"; echo 0 > "$L/brightness"; echo 255 > "$L/max_brightness"; echo "0 0 0" > "$L/multi_intensity"
    done; done
    mkdir -p "$S/class/power_supply/battery" "$S/class/power_supply/usb"
    echo Battery > "$S/class/power_supply/battery/type"; echo 80 > "$S/class/power_supply/battery/capacity"; echo Discharging > "$S/class/power_supply/battery/status"
    echo USB > "$S/class/power_supply/usb/type"
    for p in 0:307200:2016000 3:499200:2803200 7:595200:3187200; do
        P=$S/devices/system/cpu/cpufreq/policy${p%%:*}; mkdir -p "$P"; r=${p#*:}; lo=${r%%:*}; hi=${r#*:}
        echo $lo > "$P/cpuinfo_min_freq"; echo $hi > "$P/cpuinfo_max_freq"
        echo "$lo $((hi * 30 / 100)) $((hi * 50 / 100)) $((hi * 54 / 100)) $((hi * 70 / 100)) $((hi * 90 / 100)) $hi" > "$P/scaling_available_frequencies"
        echo $lo > "$P/scaling_min_freq"; echo $hi > "$P/scaling_max_freq"; echo performance > "$P/scaling_governor"
    done
    mkdir -p "$S/class/devfreq/3d00000.gpu"; echo simple_ondemand > "$S/class/devfreq/3d00000.gpu/governor"
}
# run <dir> [hw.conf lines...]: the daemon on <dir>'s tree, in the foreground (backgrounded here), its socket waited for
run() {
    D=$1; shift
    printf '%s\n' "$@" > "$D/hw.conf"
    BANANA_SYS="$D/sys" BANANA_RUN="$D/run" BANANA_DATA="$D/data" BANANA_HW_CONF="$D/hw.conf" "$B" 2>>"$D/log" &
    PIDS="$PIDS $!"; echo $! > "$D/daemon.pid"
    i=0; while [ ! -S "$D/run/thermald.sock" ] && [ $i -lt 50 ]; do sleep 0.05; i=$((i + 1)); done
    [ -S "$D/run/thermald.sock" ] || bad "no socket in $D"
}
c() { D=$1; shift; BANANA_RUN="$D/run" "$B" ctl "$@"; }
running() { BANANA_RUN="$1/run" "$B" running; }
# stopd <dir>: the -d daemon there stopped (SIGTERM to its supervisor), waited for (false: still holding its lock)
stopd() { read -r s_ w_ < "$1/run/thermald.lock"; kill "$s_"; i=0; while running "$1" && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done; ! running "$1"; }
st() { c "$1" status | sed -n "s/^$2=//p"; }
pwm() { cat "$1/sys/class/hwmon/hwmon3/pwm1"; }
temp() { echo "$3" > "$1/sys/class/thermal/thermal_zone$2/temp"; }
l1() { cat "$1/sys/class/leds/rgb:$2/$3"; }
FAST="HW_FAN_POLL_MIN_MS=100 HW_FAN_POLL_MAX_MS=400 HW_FAN_DOWN_MS=300 HW_FAN_RISE_C_PER_S=30 HW_LED_BREATHE_MS=100 HW_LED_BATTERY_POLL_MS=200 HW_SLEEP_GUARD_MS=200"

# ---- the fan: the hottest zone, the curve, hysteresis, one step down at a time, straight up ----
A=$T/a; mk "$A"; echo "fan = moderate" > "$A/data/settings.conf"
temp "$A" 0 50000; temp "$A" 1 72000; temp "$A" 3 60000	# (mean of the CPU/GPU zones ~54: the old loop's 0; hottest 72)
run "$A" $FAST
sleep 0.3
[ "$(pwm "$A")" = 119 ] || bad "moderate at 72 (hottest cpu7-top): $(pwm "$A"), want 119"
[ "$(cat "$A/sys/class/hwmon/hwmon3/pwm1_enable")" = 1 ] || bad "pwm1_enable not manual"
[ "$(st "$A" fan_hot_zone)" = cpu7-top ] || bad "hot zone: $(st "$A" fan_hot_zone)"
[ "$(st "$A" fan_zones)" = 5 ] || bad "zones matched: $(st "$A" fan_zones), want 5 (not aoss0, not battery)"
# (69: under 70, but within the 3 degrees of hysteresis: stays)
temp "$A" 1 69000; sleep 0.7
[ "$(pwm "$A")" = 119 ] || bad "hysteresis: 69 after 72 dropped the fan to $(pwm "$A")"
temp "$A" 1 66000; sleep 0.7
[ "$(pwm "$A")" = 102 ] || bad "66 after 72: $(pwm "$A"), want 102"
# down to 40: one step per HW_FAN_DOWN_MS, seen on the way
temp "$A" 1 40000; temp "$A" 0 40000; temp "$A" 3 40000
seq=; i=0; while [ $i -lt 40 ]; do v=$(pwm "$A"); case " $seq " in *" $v "*) ;; *) seq="$seq $v" ;; esac; sleep 0.05; i=$((i + 1)); done
case "$seq" in *" 77 51 0") ;; *) bad "rate-limited steps down: '$seq', want each step (77 51 0) on the way" ;; esac
temp "$A" 4 90000; sleep 0.5
[ "$(pwm "$A")" = 255 ] || bad "90 degrees on gpuss-7: $(pwm "$A"), want 255 at once"
temp "$A" 4 40000; sleep 2.5
[ "$(pwm "$A")" = 0 ] || bad "back down to 0: $(pwm "$A")"
# profiles
temp "$A" 1 72000; c "$A" fan quiet; sleep 0.3
[ "$(pwm "$A")" = 102 ] || bad "quiet at 72: $(pwm "$A"), want 102"
c "$A" fan aggressive; sleep 0.3
[ "$(pwm "$A")" = 153 ] || bad "aggressive at 72: $(pwm "$A"), want 153"
printf 'fan = custom\nfan_curve = 40:60,70:200\n' > "$A/data/settings.conf"
c "$A" fan custom; sleep 0.3
[ "$(pwm "$A")" = 200 ] || bad "custom 40:60,70:200 at 72: $(pwm "$A")"
c "$A" fan loud 2>/dev/null && bad "an unknown profile was taken"
c "$A" fan moderate
# ---- fail-safe: an unreadable zone floors it at the safe speed; no zone at all: the safe speed, never 0 ----
temp "$A" 1 40000; sleep 2
[ "$(pwm "$A")" = 0 ] || bad "cool before the fail-safe: $(pwm "$A")"
echo garbage > "$A/sys/class/thermal/thermal_zone1/temp"; sleep 0.6
[ "$(pwm "$A")" = 153 ] || bad "one zone unreadable: $(pwm "$A"), want the safe 153"
for z in 0 1 2 3 4; do echo 999999 > "$A/sys/class/thermal/thermal_zone$z/temp"; done; sleep 0.6
[ "$(pwm "$A")" = 153 ] && [ "$(st "$A" fan_failsafe)" = 1 ] || bad "all zones nonsense: $(pwm "$A") failsafe=$(st "$A" fan_failsafe)"
for z in 0 1 2 3 4; do temp "$A" $z 40000; done; sleep 1
[ "$(st "$A" fan_failsafe)" = 0 ] || bad "zones back: still in fail-safe"
F=$T/f; mk "$F"; rm -rf "$F/sys/class/thermal"
run "$F" $FAST; sleep 0.3
[ "$(pwm "$F")" = 153 ] || bad "no thermal zones at all: $(pwm "$F"), want 153"
# a zone appearing late (a thermal driver as a module): found on a later look
mkdir -p "$F/sys/class/thermal/thermal_zone0"; echo cpuss0 > "$F/sys/class/thermal/thermal_zone0/type"; echo 30000 > "$F/sys/class/thermal/thermal_zone0/temp"
sleep 1.5
[ "$(pwm "$F")" = 0 ] || bad "a late zone at 30: $(pwm "$F"), want 0"
kill "$(cat "$F/daemon.pid")"; sleep 0.2
[ "$(pwm "$F")" = 153 ] || bad "stopped: the fan left at $(pwm "$F"), want the safe 153"
[ -S "$F/run/thermald.sock" ] && bad "stopped: the socket left behind"

# ---- the stick lights ----
c "$A" leds rgb 0 0 255 255
[ "$(l1 "$A" l1 multi_intensity)" = "255 0 0" ] && [ "$(l1 "$A" r4 brightness)" = 255 ] || bad "leds blue: $(l1 "$A" l1 multi_intensity) $(l1 "$A" r4 brightness)"
w0=$(st "$A" leds_writes); c "$A" leds rgb 0 0 255 255; w1=$(st "$A" leds_writes)
[ "$w0" = "$w1" ] || bad "the same colour again wrote $((w1 - w0)) times"
c "$A" leds off
[ "$(l1 "$A" l1 brightness)" = 0 ] || bad "leds off"
echo 12 > "$A/sys/class/power_supply/battery/capacity"
c "$A" leds battery 64
[ "$(l1 "$A" l2 multi_intensity)" = "0 0 255" ] && [ "$(l1 "$A" l2 brightness)" = 64 ] || bad "battery at 12%: $(l1 "$A" l2 multi_intensity) $(l1 "$A" l2 brightness)"
w0=$(st "$A" leds_writes); sleep 0.7; w1=$(st "$A" leds_writes)
[ "$w0" = "$w1" ] || bad "battery mode, nothing changed: $((w1 - w0)) writes"
echo Charging > "$A/sys/class/power_supply/battery/status"; sleep 0.5
[ "$(l1 "$A" l2 multi_intensity)" = "0 140 255" ] || bad "charging: $(l1 "$A" l2 multi_intensity), want amber"
c "$A" leds rgb 255 0 0 200; c "$A" effect breathe
seen=; i=0; while [ $i -lt 16 ]; do v=$(l1 "$A" r1 brightness); case " $seen " in *" $v "*) ;; *) seen="$seen $v" ;; esac; sleep 0.05; i=$((i + 1)); done
[ "$(echo $seen | wc -w)" -ge 5 ] || bad "breathing: only '$seen'"
[ "$(st "$A" leds_effect)" = breathe ] || bad "effect not breathe"
c "$A" effect none; sleep 0.2
[ "$(l1 "$A" r1 brightness)" = 200 ] || bad "steady after breathing: $(l1 "$A" r1 brightness)"
c "$A" leds purple 1 2>/dev/null && bad "a bad leds command was taken"

# ---- clock profiles (SM8550: policy0 A510, policy3 A715/A710, policy7 X3) ----
P=$A/sys/devices/system/cpu/cpufreq
c "$A" perf steady
# (55% floor: the nearest available clock at or under 55% of each top clock, here the 54% entry)
[ "$(cat "$P/policy0/scaling_min_freq")" = $((2016000 * 54 / 100)) ] && [ "$(cat "$P/policy7/scaling_min_freq")" = $((3187200 * 54 / 100)) ] &&
    [ "$(cat "$P/policy3/scaling_governor")" = schedutil ] || bad "steady: $(cat "$P/policy0/scaling_min_freq") $(cat "$P/policy7/scaling_min_freq") $(cat "$P/policy3/scaling_governor")"
c "$A" perf powersave
[ "$(cat "$P/policy3/scaling_max_freq")" = $((2803200 * 70 / 100)) ] && [ "$(cat "$P/policy3/scaling_min_freq")" = 499200 ] || bad "powersave: $(cat "$P/policy3/scaling_max_freq")"
c "$A" perf performance
[ "$(cat "$P/policy0/scaling_governor")" = schedutil ] && [ "$(cat "$P/policy3/scaling_governor")" = performance ] &&
    [ "$(cat "$P/policy7/scaling_governor")" = performance ] && [ "$(cat "$P/policy7/scaling_max_freq")" = 3187200 ] ||
    bad "performance: $(cat "$P"/policy*/scaling_governor | tr '\n' ' ')"
[ "$(cat "$A/sys/class/devfreq/3d00000.gpu/governor")" = performance ] || bad "performance: GPU governor"
[ "$(cat "$A/run/perf")" = "performance performance" ] || bad "run/perf: $(cat "$A/run/perf")"
c "$A" perf ui
[ "$(cat "$A/sys/class/devfreq/3d00000.gpu/governor")" = powersave ] && [ "$(cat "$P/policy0/scaling_max_freq")" = 2016000 ] || bad "ui"
c "$A" perf turbo 2>/dev/null && bad "an unknown clock profile was taken"
# a profile from hw.conf
printf '%s\n' $FAST 'HW_PERF_PERFORMANCE="*=performance gpu=performance"' > "$A/hw.conf"; kill -HUP "$(cat "$A/daemon.pid")"; sleep 0.2
c "$A" perf performance
[ "$(cat "$P/policy0/scaling_governor")" = performance ] || bad "HW_PERF_PERFORMANCE from hw.conf not used"

# ---- sleep and resume ----
c "$A" fan moderate; c "$A" leds rgb 0 255 0 140; temp "$A" 1 58000; sleep 0.4
c "$A" sleep
[ "$(pwm "$A")" = 0 ] && [ "$(l1 "$A" l3 brightness)" = 0 ] || bad "sleep: fan $(pwm "$A"), led $(l1 "$A" l3 brightness)"
sleep 0.6
[ "$(pwm "$A")" = 0 ] || bad "asleep at 58 (under the guard's 60): $(pwm "$A")"
c "$A" resume; temp "$A" 1 66000; sleep 0.6
[ "$(pwm "$A")" = 102 ] && [ "$(l1 "$A" l3 brightness)" = 140 ] && [ "$(l1 "$A" l3 multi_intensity)" = "0 255 0" ] ||
    bad "resume: fan $(pwm "$A"), led $(l1 "$A" l3 brightness) $(l1 "$A" l3 multi_intensity)"
# told it sleeps but heating (the sleep failed): the guard gives the fan back, the lights stay dark
temp "$A" 1 60000; sleep 0.3; c "$A" sleep; temp "$A" 1 80000; sleep 0.6
[ "$(pwm "$A")" -gt 0 ] && [ "$(l1 "$A" l3 brightness)" = 0 ] || bad "sleep guard: fan $(pwm "$A"), led $(l1 "$A" l3 brightness)"
# (TH-15: the guard's default is 60 degrees now, not 70: 62 while "asleep" gives the fan back)
c "$A" resume; temp "$A" 1 50000; sleep 0.3; c "$A" sleep; temp "$A" 1 62000; sleep 0.6
[ "$(pwm "$A")" -gt 0 ] || bad "sleep guard at 62 (TH-15: the default guard is 60): fan $(pwm "$A")"
c "$A" resume; temp "$A" 1 40000

# ---- wake-ups while idle (the Thor's real intervals: no fast test settings) ----
W=$T/w; mk "$W"
run "$W"
c "$W" leds rgb 255 190 0 140
[ "$(st "$W" fan_guard_c)" = 60 ] && [ "$(st "$W" fan_guard_ms)" = 10000 ] || bad "TH-15: the sleep guard's defaults: $(st "$W" fan_guard_c) C every $(st "$W" fan_guard_ms) ms, want 60 and 10000"
sleep 0.3; a=$(st "$W" wakeups); sleep 3; b=$(st "$W" wakeups)
# (1 of them is the status call itself; the fan at 40, 15 degrees under its first step: one look in 5 s at most)
[ $((b - a)) -le 2 ] || bad "idle (fan settled, lights steady): $((b - a)) wake-ups in 3 s"
echo "wake-ups in 3 s, settled fan and steady lights: $((b - a - 1))"
c "$W" effect breathe; sleep 0.3; a=$(st "$W" wakeups); sleep 2; b=$(st "$W" wakeups); c "$W" effect none
echo "wake-ups in 2 s while breathing (250 ms steps): $((b - a - 1))"
[ $((b - a)) -le 10 ] || bad "breathing: $((b - a)) wake-ups in 2 s, want about 8"
c "$W" sleep; sleep 0.2; a=$(st "$W" wakeups); sleep 2; b=$(st "$W" wakeups); c "$W" resume
[ $((b - a)) -le 1 ] || bad "asleep: $((b - a)) wake-ups in 2 s"
N=$T/n; mk "$N"; rm -rf "$N/sys/class/hwmon"
run "$N"; c "$N" leds rgb 0 0 255 64
sleep 0.2; a=$(st "$N" wakeups); sleep 2; b=$(st "$N" wakeups)
[ $((b - a)) -le 1 ] || bad "no fan, steady lights: $((b - a)) wake-ups in 2 s, want none"
c "$N" fan quiet 2>/dev/null && bad "a fan profile taken with no fan"

# ---- docs/review/22: the review's fixes ----
R=$T/r; mk "$R"
# a curve whose speed falls as it gets hotter is refused (moderate's instead): "40:255 80:0" stopped the fan at 85
printf 'fan = custom\nfan_curve = 40:255,80:0\n' > "$R/data/settings.conf"
temp "$R" 1 85000
run "$R" $FAST; sleep 0.3
[ "$(pwm "$R")" = 204 ] || bad "custom curve falling with the heat (40:255,80:0) at 85: $(pwm "$R"), want moderate's 204"
# an unreadable zone is counted in status
echo garbage > "$R/sys/class/thermal/thermal_zone2/temp"; sleep 0.6
[ "$(st "$R" fan_zone_errors)" = 1 ] || bad "fan_zone_errors: $(st "$R" fan_zone_errors), want 1"
temp "$R" 2 40000
# battery mode asleep: no uevent socket (no wake-ups on every charger event while dark)
c "$R" leds battery 64; c "$R" sleep
[ "$(st "$R" battery_events)" = 0 ] || bad "asleep in battery mode: the uevent socket still open"
c "$R" resume
[ "$(st "$R" battery_events)" = 1 ] || bad "resumed in battery mode: no uevent socket"
# a cluster whose ceiling can't be written is a failure (not "ok" with the last profile's cap left in force)
c "$R" perf powersave
PM=$R/sys/devices/system/cpu/cpufreq/policy7/scaling_max_freq; rm "$PM"; mkdir "$PM"
c "$R" perf balanced 2>/dev/null; rc=$?
[ $rc = 1 ] || bad "perf with policy7's scaling_max_freq unwritable: exit $rc, want 1"
rmdir "$PM"; echo 3187200 > "$PM"
# a crash leaves the fan at the safe speed, not where it was
temp "$R" 1 40000; c "$R" fan moderate; sleep 0.3
[ "$(pwm "$R")" = 0 ] || bad "cool before the crash: $(pwm "$R")"
kill -SEGV "$(cat "$R/daemon.pid")"; sleep 0.3
[ "$(pwm "$R")" = 153 ] || bad "crashed (SIGSEGV): the fan left at $(pwm "$R"), want the safe 153"
# a fan that appears after the daemon started (a late probe) is taken by the next "fan"
LF=$T/l; mk "$LF"; mv "$LF/sys/class/hwmon/hwmon3" "$LF/hwmon3"
run "$LF" $FAST
mv "$LF/hwmon3" "$LF/sys/class/hwmon/hwmon3"
c "$LF" fan quiet || bad "a fan that appeared late: \"fan quiet\" refused"
sleep 0.3; [ "$(pwm "$LF")" = 0 ] || bad "a fan that appeared late, at 40: $(pwm "$LF"), want 0"
# a daemon alive but stuck, its backlog full: ctl gives up ("busy", 4: not "no daemon", TH-06) instead of hanging
# handheld and the sleep hook
kill -STOP "$(cat "$LF/daemon.pid")"; : > "$LF/ctl-rc"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do ( c "$LF" status >/dev/null 2>&1; echo $? >> "$LF/ctl-rc" ) & done
i=0; while [ "$(wc -l < "$LF/ctl-rc")" -lt 12 ] && [ $i -lt 80 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(grep -c '^4$' "$LF/ctl-rc")" = 12 ] || bad "ctl against a stuck daemon: $(grep -c "^4$" "$LF/ctl-rc") of 12 answered 4 (busy) within 8 s"
kill -CONT "$(cat "$LF/daemon.pid")"; kill "$(cat "$LF/daemon.pid")"

# ---- docs/review/22, the rest: supervision (TH-02), one fan writer (TH-06), one profile table (TH-05), the lock
# (TH-13), the start in rcS and -d's bounded wait (TH-14), the sleep guard (TH-15, above), the fan lookup (TH-16) ----
# dd <dir> <args...>: the binary on <dir>'s tree, its log in <dir>/log (a -d daemon's too)
dd() { D=$1; shift; env BANANA_SYS="$D/sys" BANANA_RUN="$D/run" BANANA_DATA="$D/data" BANANA_HW_CONF="$D/hw.conf" BANANA_THERMALD_LOG="$D/log" "$B" "$@"; }
ms() { echo $(($(date +%s%N) / 1000000)); }
# alive <pid>: running (not gone, not a zombie)
alive() { [ -d "/proc/$1" ] && [ "$(sed -n 's/^State:[[:space:]]*\([A-Z]\).*/\1/p' "/proc/$1/status" 2>/dev/null)" != Z ]; }

# TH-02: -d is a supervisor (OOM -1000) and a worker (-900); a worker killed (SIGKILL: the OOM killer) has the fan put at
# the safe speed at once and is restarted with its state, the socket never down
SV=$T/sv; mk "$SV"; printf '%s\n' $FAST > "$SV/hw.conf"
dd "$SV" -d || bad "-d: exit $?"
sup=$(st "$SV" supervisor); wk=$(st "$SV" pid)
[ "${sup:-0}" -gt 1 ] && [ "${wk:-0}" -gt 1 ] && [ "$sup" != "$wk" ] || bad "-d: supervisor=$sup worker=$wk"
# (only where this may lower it: CAP_SYS_RESOURCE; not in every container)
if sh -c 'echo -1 > /proc/self/oom_score_adj' 2>/dev/null; then
    [ "$(cat "/proc/$sup/oom_score_adj" 2>/dev/null)" = -1000 ] || bad "the supervisor's oom_score_adj: $(cat "/proc/$sup/oom_score_adj" 2>/dev/null), want -1000"
    [ "$(cat "/proc/$wk/oom_score_adj" 2>/dev/null)" = -900 ] || bad "the worker's oom_score_adj: $(cat "/proc/$wk/oom_score_adj" 2>/dev/null), want -900"
else echo "(oom_score_adj can't be lowered here: not checked)"; fi
[ "$(cat "$SV/run/thermald.lock")" = "$sup $wk" ] || bad "the lock file: '$(cat "$SV/run/thermald.lock")', want '$sup $wk'"
c "$SV" fan moderate; c "$SV" leds rgb 0 255 0 100; c "$SV" effect breathe; sleep 0.4
[ "$(pwm "$SV")" = 0 ] || bad "supervised, cool: $(pwm "$SV")"
: > "$SV/rc"
kill -9 "$wk"; sleep 0.1
[ "$(pwm "$SV")" = 153 ] || bad "worker SIGKILLed: the fan at $(pwm "$SV"), want the supervisor's safe 153 at once"
# (clients in between: answered by the next worker, never "not running", 3)
for i in 1 2 3 4 5; do ( c "$SV" status >/dev/null 2>&1; echo $? >> "$SV/rc" ) & done
i=0; while [ "$(wc -l < "$SV/rc")" -lt 5 ] && [ $i -lt 80 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(sort -u "$SV/rc" | tr '\n' ' ')" = "0 " ] || bad "clients during a worker's restart: exits $(sort "$SV/rc" | tr '\n' ' '), want all 0"
wk2=$(st "$SV" pid)
[ -n "$wk2" ] && [ "$wk2" != "$wk" ] && [ "$(st "$SV" restarts)" = 1 ] && [ "$(st "$SV" supervisor)" = "$sup" ] ||
    bad "restart: worker $wk2 (was $wk), restarts $(st "$SV" restarts), supervisor $(st "$SV" supervisor)"
[ "$(st "$SV" leds_mode)" = rgb ] && [ "$(st "$SV" leds_effect)" = breathe ] && [ "$(st "$SV" fan_profile)" = moderate ] ||
    bad "restart: state not put back ($(st "$SV" leds_mode) $(st "$SV" leds_effect) $(st "$SV" fan_profile))"
sleep 0.4; [ "$(pwm "$SV")" = 0 ] || bad "restarted worker: the fan back on its curve: $(pwm "$SV")"
[ "$(cat "$SV/run/thermald.lock")" = "$sup $wk2" ] || bad "the lock file after a restart: '$(cat "$SV/run/thermald.lock")'"
# a crash, a clean exit: the same (backoff 500 ms, then 1 s)
kill -SEGV "$wk2"; sleep 0.1; [ "$(pwm "$SV")" = 153 ] || bad "worker crashed: $(pwm "$SV")"
c "$SV" status >/dev/null || bad "after a crash: no answer from the next worker"
wk3=$(st "$SV" pid); kill "$wk3"; sleep 0.1; [ "$(pwm "$SV")" = 153 ] || bad "worker stopped alone: $(pwm "$SV")"
c "$SV" status >/dev/null || bad "after a worker's SIGTERM: no answer"
[ "$(st "$SV" restarts)" = 3 ] || bad "restarts: $(st "$SV" restarts), want 3"
# a second -d: refused, the same supervisor and worker
dd "$SV" -d 2>/dev/null && bad "a second -d started"
[ "$(st "$SV" supervisor)" = "$sup" ] || bad "a second -d replaced the supervisor"
# the supervisor stopped (SIGTERM): the worker with it, the fan safe, the socket gone, the lock free
wk4=$(st "$SV" pid); c "$SV" fan moderate; sleep 0.3
stopd "$SV" || bad "supervisor SIGTERM: still running"
alive "$wk4" && bad "supervisor SIGTERM: the worker outlived it"
[ "$(pwm "$SV")" = 153 ] && [ ! -S "$SV/run/thermald.sock" ] || bad "supervisor SIGTERM: fan $(pwm "$SV"), socket left: $([ -S "$SV/run/thermald.sock" ] && echo yes)"
# the supervisor SIGKILLed: the worker carries on alone (the lock still held), and stops cleanly
dd "$SV" -d; sup=$(st "$SV" supervisor); wk=$(st "$SV" pid)
kill -9 "$sup"; sleep 0.2
c "$SV" status >/dev/null && running "$SV" && [ "$(st "$SV" supervisor)" = 0 ] || bad "supervisor SIGKILLed: the worker didn't carry on"
kill "$wk"; sleep 0.3
running "$SV" && bad "orphaned worker stopped: the lock still held"
[ -S "$SV/run/thermald.sock" ] && bad "orphaned worker stopped: the socket left behind"

# TH-14: -d's wait is bounded: a worker stuck in its start (settings.conf a FIFO nobody writes) still lets it return in
# about HW_THERMALD_READY_MS (1 s), the socket bound; a client then gets "busy" (4), never "not running" (3)
SL=$T/sl; mk "$SL"; printf '%s\n' $FAST > "$SL/hw.conf"; mkfifo "$SL/data/settings.conf"
t0=$(ms); dd "$SL" -d; rc=$?; t1=$(ms)
[ $rc = 0 ] && [ $((t1 - t0)) -lt 1800 ] && [ -S "$SL/run/thermald.sock" ] || bad "-d with a stuck worker: exit $rc after $((t1 - t0)) ms, socket $([ -S "$SL/run/thermald.sock" ] && echo up || echo missing)"
echo "-d with a worker stuck in its start returned after $((t1 - t0)) ms"
c "$SL" status >/dev/null 2>&1; rc=$?
[ $rc = 4 ] || bad "a worker stuck in its start: ctl exit $rc, want 4 (busy)"
# (handheld: a busy daemon is the daemon's; no loop beside it)
for s in l r; do for n in 1 2 3 4; do mkdir -p "$SL/sys/devices/platform/multi-led$s$n"; done; done
env BANANA_SYS="$SL/sys" BANANA_DATA="$SL/data2" BANANA_RUN="$SL/run" BANANA_THERMALD="$B" BANANA_HW_CONF="$SL/hw.conf" \
    BANANA_LIBEXEC="$(dirname "$ROOT/system/rootfs/usr/libexec/banana/handheld")" ROCKNIX_SETTINGS= sh "$ROOT/system/rootfs/usr/libexec/banana/handheld" fan quiet
[ -f "$SL/run/fan.pid" ] && bad "handheld started its fan loop beside a busy daemon"
printf 'fan = aggressive\n' > "$SL/data/settings.conf"	# (unstuck)
sleep 0.3; [ "$(st "$SL" fan_profile)" = quiet ] || bad "unstuck: the command sent while busy wasn't done ($(st "$SL" fan_profile), want quiet)"
rm -f "$SL/data/settings.conf"; stopd "$SL" || bad "stuck worker: the supervisor didn't stop"
# rcS: started once, after /sys, /run and syslogd, before udev and the card; not in the background block any more
RC=$ROOT/system/rootfs/etc/init.d/rcS
lno() { grep -n -m1 -- "$1" "$RC" | cut -d: -f1; }
[ "$(grep -c 'banana-thermald -d' "$RC")" = 1 ] || bad "rcS: $(grep -c 'banana-thermald -d' "$RC") banana-thermald starts"
td_=$(lno 'banana-thermald -d')
[ "$td_" -gt "$(lno 'mount -t sysfs')" ] && [ "$td_" -gt "$(lno 'tmpfs /run$')" ] && [ "$td_" -gt "$(lno '^syslogd')" ] &&
    [ "$td_" -lt "$(lno 'udevd --daemon')" ] && [ "$td_" -lt "$(lno 'mount -t exfat')" ] && [ "$td_" -lt "$(lno '^($')" ] || bad "rcS: banana-thermald -d at line $td_"

# TH-13: two started at once: exactly one runs (the lock), the other says so
L2=$T/l2; mk "$L2"; printf '%s\n' $FAST > "$L2/hw.conf"
dd "$L2" 2>>"$L2/log" & p1=$!; dd "$L2" 2>>"$L2/log" & p2=$!; PIDS="$PIDS $p1 $p2"
sleep 0.5; n=0; alive $p1 && n=$((n + 1)); alive $p2 && n=$((n + 1))
[ $n = 1 ] && grep -q 'already running' "$L2/log" || bad "two daemons started at once: $n running"
c "$L2" status >/dev/null || bad "two at once: the survivor doesn't answer"
kill $p1 $p2 2>/dev/null; sleep 0.2

# TH-06: a daemon alive but stopped: handheld's commands are queued for it (4), no loop; it does them once it runs
H6=$T/h6; mk "$H6"; run "$H6" $FAST
for s in l r; do for n in 1 2 3 4; do mkdir -p "$H6/sys/devices/platform/multi-led$s$n"; ln -s "../../../class/leds/rgb:$s$n" "$H6/sys/devices/platform/multi-led$s$n/leds" 2>/dev/null; done; done
h6() { env BANANA_SYS="$H6/sys" BANANA_DATA="$H6/data" BANANA_RUN="$H6/run" BANANA_THERMALD="${TD6-$B}" BANANA_HW_CONF="$H6/hw.conf" \
    BANANA_THERMALD_LOG="$H6/log" BANANA_LIBEXEC="$(dirname "$H6x")" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$H6x" "$@"; }
H6x=$ROOT/system/rootfs/usr/libexec/banana/handheld
kill -STOP "$(cat "$H6/daemon.pid")"
h6 fan quiet
[ -f "$H6/run/fan.pid" ] && bad "a stopped daemon: handheld started its fan loop beside it"
kill -CONT "$(cat "$H6/daemon.pid")"; sleep 0.3
[ "$(st "$H6" fan_profile)" = quiet ] || bad "a stopped daemon, continued: 'fan quiet' not done ($(st "$H6" fan_profile))"
# its socket gone (unreachable) but its lock held: no loop, whether handheld thinks it is installed or not
mv "$H6/run/thermald.sock" "$H6/run/sock.away"
h6 fan moderate; TD6=/nonexistent h6 fan moderate; TD6=/nonexistent h6 leds-effect breathe; TD6=/nonexistent h6 leds battery
for l in fan leds-effect leds-battery; do [ -f "$H6/run/$l.pid" ] && bad "a loop ($l) started while the daemon holds its lock"; done
mv "$H6/run/sock.away" "$H6/run/thermald.sock"
# a loop that got in anyway is stopped on the daemon's next look, and the fan written again
printf 'while :; do sleep 1; done\n' > "$T/handheld-loop"; sh "$T/handheld-loop" & lp=$!; PIDS="$PIDS $lp"
echo $lp > "$H6/run/fan.pid"; echo 99 > "$H6/sys/class/hwmon/hwmon3/pwm1"; sleep 0.6
alive $lp && bad "a stray handheld loop survived the daemon's looks"
[ "$(pwm "$H6")" = 0 ] || bad "a stray loop's fan value left: $(pwm "$H6"), want 0 written again"
# a loop with no daemon (none installed) stops by itself once a daemon holds the lock
N6=$T/n6; mk "$N6"; mkdir -p "$N6/run"
env BANANA_SYS="$N6/sys" BANANA_DATA="$N6/data" BANANA_RUN="$N6/run" BANANA_THERMALD=/nonexistent BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$H6x" fan moderate
nl_=$(cat "$N6/run/fan.pid" 2>/dev/null); [ -n "$nl_" ] && PIDS="$PIDS $nl_" || bad "no daemon installed: no fan loop"
echo "$(cat "$H6/daemon.pid") 0" > "$N6/run/thermald.lock"; sleep 0.6
[ -n "$nl_" ] && alive "$nl_" && bad "the fan loop didn't stop with a banana-thermald holding the lock"
kill "$(cat "$H6/daemon.pid")"

# TH-05: banana-perf: one table. The daemon refusing (a cluster not set): reported, exit 1, nothing of banana-perf's own
P5=$T/p5; mk "$P5"; run "$P5" $FAST
bp() { env BANANA_RUN="$P5/run" BANANA_THERMALD="$B" BANANA_HW_CONF="$P5/hw.conf" BANANA_SYS="$P5/sys" BANANA_CPUFREQ="$P5/sys/devices/system/cpu/cpufreq" \
    BANANA_DEVFREQ="$P5/sys/class/devfreq" sh "$ROOT/system/rootfs/usr/bin/banana-perf" "$1"; }
CF=$P5/sys/devices/system/cpu/cpufreq
c "$P5" perf ui
rm "$CF/policy7/scaling_max_freq"; mkdir "$CF/policy7/scaling_max_freq"
bp performance 2>"$P5/bp-err"; rc=$?
[ $rc = 1 ] && [ "$(cat "$CF/policy0/scaling_governor")" = schedutil ] || bad "banana-perf, the daemon failing a cluster: exit $rc, policy0 $(cat "$CF/policy0/scaling_governor") (want 1, schedutil)"
grep -q "clocks left as they are" "$P5/bp-err" || bad "banana-perf didn't report the daemon's error"
rmdir "$CF/policy7/scaling_max_freq"; echo 3187200 > "$CF/policy7/scaling_max_freq"
bp nonsense 2>/dev/null && bad "banana-perf: an unknown profile taken"
# no daemon (stopped): the same table by the binary, hw.conf's HW_PERF_<NAME> included
kill "$(cat "$P5/daemon.pid")"; sleep 0.2
bp performance || bad "banana-perf, no daemon: exit $?"
[ "$(cat "$CF/policy0/scaling_governor")" = schedutil ] && [ "$(cat "$CF/policy3/scaling_governor")" = performance ] || bad "banana-perf, no daemon: not the daemon's table"
echo 'HW_PERF_PERFORMANCE="*=performance gpu=performance"' >> "$P5/hw.conf"
bp performance; [ "$(cat "$CF/policy0/scaling_governor")" = performance ] || bad "banana-perf, no daemon: hw.conf's HW_PERF_PERFORMANCE not used"

# TH-16: the fan only where the device tree or hw.conf says: never "any hwmon with a pwm1", numbered properly
F6=$T/f6; mk "$F6"; rm -rf "$F6/sys/class/hwmon/hwmon3"
mkdir -p "$F6/sys/class/hwmon/hwmon10"; echo pmi8550_charger > "$F6/sys/class/hwmon/hwmon10/name"; echo 70 > "$F6/sys/class/hwmon/hwmon10/pwm1"
run "$F6" $FAST; sleep 0.3
[ -z "$(st "$F6" fan)" ] && [ "$(cat "$F6/sys/class/hwmon/hwmon10/pwm1")" = 70 ] || bad "no fan: a charger's pwm1 taken ($(st "$F6" fan), $(cat "$F6/sys/class/hwmon/hwmon10/pwm1"))"
for h in 2 10; do mkdir -p "$F6/sys/class/hwmon/hwmon$h"; echo pwmfan > "$F6/sys/class/hwmon/hwmon$h/name"; echo 70 > "$F6/sys/class/hwmon/hwmon$h/pwm1"; done
c "$F6" fan quiet >/dev/null
case $(st "$F6" fan) in */hwmon2/pwm1) ;; *) bad "two pwmfans (hwmon2, hwmon10): took $(st "$F6" fan), want hwmon2 (by number, not by string)" ;; esac
kill "$(cat "$F6/daemon.pid")"; sleep 0.2
F7=$T/f7; mk "$F7"; rm -rf "$F7/sys/class/hwmon/hwmon3"; mkdir -p "$F7/sys/class/hwmon/hwmon5/device/of_node"
echo fan > "$F7/sys/class/hwmon/hwmon5/name"; echo 70 > "$F7/sys/class/hwmon/hwmon5/pwm1"; printf 'ayn,thor-fan\0pwm-fan\0' > "$F7/sys/class/hwmon/hwmon5/device/of_node/compatible"
run "$F7" $FAST; sleep 0.2
case $(st "$F7" fan) in */hwmon5/pwm1) ;; *) bad "the device tree's pwm-fan node (compatible) not found: '$(st "$F7" fan)'" ;; esac
kill "$(cat "$F7/daemon.pid")"; sleep 0.2
F8=$T/f8; mk "$F8"; mkdir -p "$F8/sys/class/hwmon/hwmon4"; echo 70 > "$F8/sys/class/hwmon/hwmon4/pwm1"
run "$F8" $FAST HW_FAN_PWM="class/hwmon/hwmon*/pwm1"; sleep 0.2
[ -z "$(st "$F8" fan)" ] || bad "HW_FAN_PWM matching two files: took $(st "$F8" fan)"
kill "$(cat "$F8/daemon.pid")"

# ---- the scripts: handheld, the sleep hook, banana-perf with the daemon, and without ----
H=$ROOT/system/rootfs/usr/libexec/banana/handheld
mkdir -p "$W/tools"
hh() { env BANANA_SYS="$W/sys" BANANA_TOOLS="$W/tools" BANANA_DATA="$W/data" BANANA_RUN="$W/run" BANANA_THERMALD="$B" \
    BANANA_HW_CONF="$W/hw.conf" BANANA_THERMALD_LOG="$W/log" BANANA_LIBEXEC="$(dirname "$H")" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$H" "$@"; }
# (handheld's has_leds looks for the platform devices' folders)
for s in l r; do for n in 1 2 3 4; do mkdir -p "$W/sys/devices/platform/multi-led$s$n"; ln -s "../../../class/leds/rgb:$s$n" "$W/sys/devices/platform/multi-led$s$n/leds" 2>/dev/null; done; done
hh fan aggressive
[ "$(st "$W" fan_profile)" = aggressive ] || bad "handheld fan: the daemon's profile is $(st "$W" fan_profile)"
[ -f "$W/run/fan.pid" ] && bad "handheld fan started its own loop beside the daemon"
printf 'leds = blue\nleds_level = high\nleds_effect = breathe\n' > "$W/data/settings.conf"
hh leds blue high
[ "$(st "$W" leds_mode)" = rgb ] && [ "$(st "$W" leds_effect)" = breathe ] || bad "handheld leds: $(st "$W" leds_mode) $(st "$W" leds_effect)"
[ -f "$W/run/leds-effect.pid" ] && bad "handheld started its own breathing loop beside the daemon"
hh leds-effect none; [ "$(st "$W" leds_effect)" = none ] || bad "handheld leds-effect none"
hh leds battery; [ "$(st "$W" leds_mode)" = battery ] && [ ! -f "$W/run/leds-battery.pid" ] || bad "handheld leds battery"
hh leds off; [ "$(st "$W" leds_mode)" = off ] || bad "handheld leds off"
hh sleep; [ "$(st "$W" asleep)" = 1 ] || bad "handheld sleep"
printf 'leds = blue\nleds_level = high\nleds_effect = none\n' > "$W/data/settings.conf"
hh boot; [ "$(st "$W" asleep)" = 0 ] && [ "$(st "$W" leds_mode)" = rgb ] || bad "handheld boot after sleep: asleep=$(st "$W" asleep) $(st "$W" leds_mode)"
# the sleep hook straight to the daemon
HK=$ROOT/system/rootfs/etc/banana/sleep.d/30-handheld
echo HW_HANDHELD=yes > "$W/hook.conf"
hook() { env BANANA_HW_CONF="$W/hook.conf" BANANA_SYS="$W/sys" BANANA_RUN="$W/run" BANANA_THERMALD="$B" BANANA_LIBEXEC="$(dirname "$H")" sh "$HK" "$1"; }
hook pre; [ "$(st "$W" asleep)" = 1 ] && [ "$(l1 "$W" l1 brightness)" = 0 ] || bad "sleep hook pre"
hook post; [ "$(st "$W" asleep)" = 0 ] && [ "$(l1 "$W" l1 brightness)" = 255 ] || bad "sleep hook post: $(l1 "$W" l1 brightness)"
# banana-perf
BP=$ROOT/system/rootfs/usr/bin/banana-perf
env BANANA_RUN="$W/run" BANANA_THERMALD="$B" BANANA_CPUFREQ="$W/sys/devices/system/cpu/cpufreq" BANANA_DEVFREQ="$W/sys/class/devfreq" sh "$BP" steady
[ "$(st "$W" perf)" = steady ] || bad "banana-perf steady: the daemon's profile is '$(st "$W" perf)'"
# installed but not running (killed): handheld starts it (supervised) rather than its own loop (TH-06)
kill "$(cat "$W/daemon.pid")"; sleep 0.2
echo 40000 > "$W/sys/class/thermal/thermal_zone1/temp"
hh fan moderate; sleep 0.4
[ -f "$W/run/fan.pid" ] && bad "installed, not running: handheld started its own fan loop instead of the daemon"
[ "$(st "$W" fan_profile)" = moderate ] && [ "$(st "$W" supervisor)" -gt 0 ] || bad "installed, not running: handheld didn't start the daemon ($(st "$W" fan_profile), supervisor $(st "$W" supervisor))"
stopd "$W" || bad "the supervisor didn't stop on SIGTERM"
# installed, not running, banana-perf: the daemon's table all the same (policy0 schedutil in performance), by the binary
env BANANA_RUN="$W/run" BANANA_THERMALD="$B" BANANA_HW_CONF="$W/hw.conf" BANANA_SYS="$W/sys" BANANA_CPUFREQ="$W/sys/devices/system/cpu/cpufreq" BANANA_DEVFREQ="$W/sys/class/devfreq" sh "$BP" performance
[ "$(cat "$W/sys/devices/system/cpu/cpufreq/policy0/scaling_governor")" = schedutil ] && [ "$(cat "$W/sys/devices/system/cpu/cpufreq/policy7/scaling_governor")" = performance ] ||
    bad "no daemon, banana-perf performance: not the daemon's table ($(cat "$W"/sys/devices/system/cpu/cpufreq/policy*/scaling_governor | tr '\n' ' '))"
# turned off (HW_THERMALD=no): handheld's own loops, banana-perf's own writes
echo HW_THERMALD=no >> "$W/hw.conf"
hh fan moderate; sleep 0.4
[ -f "$W/run/fan.pid" ] || bad "HW_THERMALD=no: handheld's fan loop didn't start"
BANANA_RUN="$W/run" "$B" running && bad "HW_THERMALD=no: handheld started the daemon"
echo HW_PERF_PERFORMANCE='"*=performance gpu=performance"' >> "$W/hw.conf"
env BANANA_RUN="$W/run" BANANA_THERMALD="$B" BANANA_HW_CONF="$W/hw.conf" BANANA_CPUFREQ="$W/sys/devices/system/cpu/cpufreq" BANANA_DEVFREQ="$W/sys/class/devfreq" sh "$BP" performance
[ "$(cat "$W/sys/devices/system/cpu/cpufreq/policy0/scaling_governor")" = schedutil ] && [ "$(cat "$W/sys/devices/system/cpu/cpufreq/policy3/scaling_governor")" = performance ] ||
    bad "HW_THERMALD=no: banana-perf's own writes ($(cat "$W"/sys/devices/system/cpu/cpufreq/policy*/scaling_governor | tr '\n' ' '))"
# a daemon started while handheld's loop runs: the loop is stopped
lp=$(cat "$W/run/fan.pid")
run "$W"; sleep 0.2
# (gone, or a zombie nobody reaps in a test container)
[ -d "/proc/$lp" ] && [ "$(sed -n 's/^State:[[:space:]]*\([A-Z]\).*/\1/p' "/proc/$lp/status")" != Z ] && bad "handheld's fan loop outlived the daemon's start"
[ -f "$W/run/fan.pid" ] && bad "fan.pid left after the daemon's start"

[ $fail = 0 ] && echo "banana-thermald: all tests passed"
exit $fail
