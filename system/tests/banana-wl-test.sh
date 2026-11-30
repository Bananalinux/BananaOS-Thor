#!/bin/sh
# banana-wl (system/banana-wl) under usr/libexec/banana/run-wayland, headless, on two outputs the AYN Thor's panels'
# size (HEADLESS-1 1080x1920 as the top, HEADLESS-2 1080x1240 as the bottom, both portrait as the panels are), with a
# test window (system/banana-wl/tests/probe.c) that says what it was given: a window is full screen on the top output,
# turned as hw.conf says (and native when nothing says); a window whose title names a second screen is full screen on
# the bottom one, also when it is renamed after it is shown; --keep-bottom keeps the bottom output off and every window
# on the top; the program's environment and exit status come through; SIGTERM reaches the program (also as the
# launcher's group gets it) and its status comes back after it saved; a Quit before the program is started ends the
# compositor and the program is never started; --keyboard puts the on-screen keyboard (wvkbd, or a stand-in) on the
# bottom output and its keys come as a virtual keyboard; --x11 gives the program Xwayland, X windows placed by the same
# rule; a full-screen buffer goes to the output as it is (direct scan-out) where it is turned as the output is; the
# compositor is gone after each run.
#   system/tests/banana-wl-test.sh
# Needs wlroots 0.19 to build banana-wl (pkg-config wlroots-0.19, meson, ninja), or BANANA_WL=<a built banana-wl>; and
# wayland-scanner, wayland-protocols and libwayland-client for the test window. Skipped otherwise. wlroots 0.19 built
# into a prefix: PKG_CONFIG_PATH=<prefix>/lib/<arch>/pkgconfig LD_LIBRARY_PATH=<prefix>/lib/<arch> (docs/review/09-compositor.md).
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=$HERE/rootfs/usr/libexec/banana/run-wayland
for t in cc wayland-scanner pkg-config python3; do command -v $t >/dev/null || { echo "banana-wl test skipped (no $t)"; exit 0; }; done
pkg-config --exists wayland-client wayland-protocols || { echo "banana-wl test skipped (no wayland-client, wayland-protocols)"; exit 0; }
T=$(mktemp -d); chmod 700 "$T"
trap 'rm -rf "$T"' EXIT
BWL=${BANANA_WL:-}
if [ -z "$BWL" ]; then
    { pkg-config --exists wlroots-0.19 && command -v meson >/dev/null && command -v ninja >/dev/null; } ||
        { echo "banana-wl test skipped (no wlroots 0.19, meson or ninja; or set BANANA_WL)"; exit 0; }
    meson setup "$T/build" "$HERE/banana-wl" > "$T/build.log" 2>&1 && ninja -C "$T/build" >> "$T/build.log" 2>&1 ||
        { cat "$T/build.log"; echo "FAIL banana-wl: it doesn't build"; exit 1; }
    BWL=$T/build/banana-wl
fi
# the test window
WP=$(pkg-config --variable=pkgdatadir wayland-protocols)
LS=$HERE/banana-wl/protocol/wlr-layer-shell-unstable-v1.xml
wayland-scanner client-header "$WP/stable/xdg-shell/xdg-shell.xml" "$T/xdg-shell-client-protocol.h" &&
    wayland-scanner private-code "$WP/stable/xdg-shell/xdg-shell.xml" "$T/xdg-shell-protocol.c" &&
    wayland-scanner client-header "$LS" "$T/wlr-layer-shell-unstable-v1-client-protocol.h" &&
    wayland-scanner private-code "$LS" "$T/wlr-layer-shell-protocol.c" &&
    cc -O2 -I"$T" -o "$T/probe" "$HERE/banana-wl/tests/probe.c" "$T/xdg-shell-protocol.c" "$T/wlr-layer-shell-protocol.c" \
        $(pkg-config --cflags --libs wayland-client) ||
    { echo "FAIL banana-wl: the test window doesn't build"; exit 1; }
PR=$T/probe
fail=0
bad() { echo "FAIL banana-wl: $*"; fail=1; }
LOG=$T/data/logs/run-wayland.log
MODES="HEADLESS-1=1080x1920 HEADLESS-2=1080x1240"
run() {
    rm -f "$LOG"
    env BANANA_WL="$BWL" BANANA_SWAY=/nonexistent BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_HW_CONF="${HWCONF:-/nonexistent}" \
        BANANA_WL_OUTPUTS="HEADLESS-1 HEADLESS-2" BANANA_WL_MODES="${MODES_OVERRIDE-$MODES}" BANANA_FBCON_ROTATE="$T/fbcon-rotate" \
        WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
        sh "$W" "$@"
}
gone() { pgrep -f "$BWL" >/dev/null && bad "banana-wl is still running after: $1"; }
# (a process that is there and not a zombie: an orphan's zombie can stay where nothing reaps, a container's pid 1)
alive() { st=$(ps -o stat= -p "$1" 2>/dev/null); [ -n "$st" ] && [ "${st#Z}" = "$st" ]; }
# (what the program prints goes to the log with the compositor's own lines)
has() { grep -qxF "$1" "$LOG" || bad "$2: wanted '$1', got: $(grep -e '^window' -e '^env' "$LOG" | tr '\n' '|')"; }

# the Thor as hw.conf has it (both panels a quarter turn): the windows landscape, each on its output by its title,
# one renamed after it was shown moved; the environment; the exit status
echo 'HW_WL_ROTATE=90' > "$T/hw.conf"
cat > "$T/prog" <<EOF
#!/bin/sh
echo "env \$WAYLAND_DISPLAY|\$SDL_VIDEODRIVER|\$QT_QPA_PLATFORM|\$BANANA_WL_TOP|\$BANANA_WL_BOTTOM|\${DISPLAY-none}|\$1"
"$PR" main
"$PR" "Azahar - Secondary"
"$PR" late "Screen 2"
exit 7
EOF
chmod +x "$T/prog"
HWCONF=$T/hw.conf run --two-screens -- "$T/prog" "an argument with 'quotes'" > "$T/out" 2>&1; rc=$?
[ $rc = 7 ] || bad "the program's exit status came back as $rc"
has "env wayland-0|wayland|wayland|HEADLESS-1|HEADLESS-2|none|an argument with 'quotes'" "the program's environment"
has "window main 1920x1080 fullscreen=1 output=HEADLESS-1" "a window on the turned top panel"
has "window Azahar - Secondary 1240x1080 fullscreen=1 output=HEADLESS-2" "a second-screen window"
has "window late 1920x1080 fullscreen=1 output=HEADLESS-1" "a window before its new title"
has "window Screen 2 1240x1080 fullscreen=1 output=HEADLESS-2" "a window renamed to a second screen's title"
grep -q 'output HEADLESS-1: top, 1080x1920@.* turned 90 (asked)' "$LOG" || bad "the top output's turn: $(grep 'output HEADLESS-1' "$LOG")"
gone "a run"
# the menu's lease shim, preloaded into the compositor, doesn't reach the program; another preload does
printf '#!/bin/sh\necho "[$LD_PRELOAD]" > "%s/preload"\n' "$T" > "$T/prog2"; chmod +x "$T/prog2"
LD_PRELOAD=/nonexistent/banana-leaseshim.so run -- "$T/prog2" >/dev/null 2>&1
[ "$(cat "$T/preload" 2>/dev/null)" = "[]" ] || bad "the lease shim reached the program: $(cat "$T/preload" 2>/dev/null)"
LD_PRELOAD=/nonexistent/other.so run -- "$T/prog2" >/dev/null 2>&1
[ "$(cat "$T/preload" 2>/dev/null)" = "[/nonexistent/other.so]" ] || bad "a launcher's own preload was dropped: $(cat "$T/preload" 2>/dev/null)"

# a turn for each panel (hw.conf's "top,bottom"); the bottom one upside down stays portrait
echo 'HW_WL_ROTATE=270,180' > "$T/hw.conf"
printf '#!/bin/sh\n"%s" main\n"%s" Bottom\n' "$PR" "$PR" > "$T/prog3"; chmod +x "$T/prog3"
HWCONF=$T/hw.conf run -- "$T/prog3" > "$T/out" 2>&1
has "window main 1920x1080 fullscreen=1 output=HEADLESS-1" "the top panel turned 270"
has "window Bottom 1080x1240 fullscreen=1 output=HEADLESS-2" "the bottom panel turned 180"
grep -q 'output HEADLESS-2: bottom, .* turned 180 (asked)' "$LOG" || bad "the bottom output's turn: $(grep 'output HEADLESS-2' "$LOG")"
# nothing known (no hw.conf, no fbcon): no turn asked for, the panels as they are (a DRM output: its orientation)
run -- "$T/prog3" > "$T/out" 2>&1
has "window main 1080x1920 fullscreen=1 output=HEADLESS-1" "the top panel with no turn known"
grep -q 'rotate' "$LOG" && bad "a turn asked for with nothing known: $(grep -m1 rotate "$LOG")"
# the kernel's word (fbcon's quarter turns)
echo 1 > "$T/fbcon-rotate"
run -- "$T/prog3" > "$T/out" 2>&1
has "window Bottom 1240x1080 fullscreen=1 output=HEADLESS-2" "the kernel's quarter turn"
rm -f "$T/fbcon-rotate"

# --keep-bottom: the bottom output off, a second-screen window on the top one
HWCONF=$T/hw.conf run --keep-bottom -- "$T/prog3" > "$T/out" 2>&1
has "window Bottom 1920x1080 fullscreen=1 output=HEADLESS-1" "a second-screen window with the bottom panel kept off"
grep -q 'output HEADLESS-2: bottom, kept off' "$LOG" || bad "--keep-bottom left the bottom output on"
gone "--keep-bottom"

# Quit: SIGTERM to run-wayland ends the program (its own trap sees it); its status comes back
printf '#!/bin/sh\ntrap "echo term > %s/term; exit 3" TERM\nsleep 30 &\nwait\n' "$T" > "$T/slow"; chmod +x "$T/slow"
run -- "$T/slow" >/dev/null 2>&1 & P=$!
sleep 2
kill -TERM "$(pgrep -f "run-wayland -- $T/slow" | head -n 1)"; wait $P; rc=$?
[ -f "$T/term" ] || bad "SIGTERM didn't reach the program"
[ $rc = 3 ] || bad "after SIGTERM the status was $rc"
gone "SIGTERM"
# the menu's Quit: SIGTERM to the launcher's whole process group; banana-wl isn't in it, the program saves first and
# its status comes back
printf '#!/bin/sh\ntrap "trap \\"\\" TERM; sleep 2; echo saved > %s/saved; exit 3" TERM\nsleep 30 &\nwait\n' "$T" > "$T/saves"; chmod +x "$T/saves"
{
    echo "echo \$\$ > '$T/lpid'"
    echo "sh '$W' -- '$T/saves' &"
    echo 'PID=$!'
    echo "trap 'kill -TERM \$PID 2>/dev/null' TERM INT HUP"
    echo 'wait $PID; RC=$?'
    echo 'while kill -0 $PID 2>/dev/null; do wait $PID; RC=$?; done'
    echo "echo \"\$RC \$(cat '$T/saved' 2>/dev/null)\" > '$T/lrc'"
} > "$T/launcher"
( export BANANA_WL="$BWL" BANANA_SWAY=/nonexistent BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_HW_CONF=/nonexistent \
      BANANA_WL_OUTPUTS="HEADLESS-1 HEADLESS-2" WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 \
      WLR_RENDERER=pixman LIBSEAT_BACKEND=noop
  setsid sh "$T/launcher" ) &
sleep 2
kill -TERM -"$(cat "$T/lpid")"
i=0; while [ ! -f "$T/lrc" ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
[ "$(cat "$T/lrc" 2>/dev/null)" = "3 saved" ] || bad "after SIGTERM to the launcher's group: '$(cat "$T/lrc" 2>/dev/null)' (want the program's status, after it saved)"
gone "the group's SIGTERM"
# a Quit that is there before the program is started (sent while banana-wl came up: pending when it would start it)
printf '#!/bin/sh\necho started > "%s/early"\n' "$T" > "$T/never"; chmod +x "$T/never"
XDG_RUNTIME_DIR=$T/run/wl WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
    python3 -I -c 'import os, signal, sys
signal.pthread_sigmask(signal.SIG_BLOCK, [signal.SIGTERM]); os.kill(os.getpid(), signal.SIGTERM); os.execv(sys.argv[1], sys.argv[1:])' \
    "$BWL" -- "$T/never" > "$T/out" 2>&1; rc=$?
[ $rc = 1 ] || bad "a Quit before the program was started: status $rc (want 1)"
[ -e "$T/early" ] && bad "a Quit before the program was started, and the program was started"
gone "an early Quit"

# --keyboard: the on-screen keyboard on the bottom output (a layer surface naming none), its keys a virtual keyboard;
# gone with the program. wvkbd itself where it is installed, else a stand-in that says how it was started
mkdir -p "$T/bin"
if ! command -v wvkbd-mobintl >/dev/null; then
    printf '#!/bin/sh\necho "$* $WAYLAND_DISPLAY" > "%s/kbd.args"\nsleep 30\n' "$T" > "$T/bin/wvkbd-mobintl"; chmod +x "$T/bin/wvkbd-mobintl"
fi
printf '#!/bin/sh\nsleep 1\n"%s" page\n' "$PR" > "$T/prog4"; chmod +x "$T/prog4"
PATH=$T/bin:$PATH run --keyboard -- "$T/prog4" > "$T/out" 2>&1
has "window page 1080x1920 fullscreen=1 output=HEADLESS-1" "the page beside the keyboard"
grep -q 'keyboard: wvkbd-mobintl -L 300' "$LOG" || bad "the keyboard wasn't started: $(grep -m1 keyboard "$LOG")"
if [ -x "$T/bin/wvkbd-mobintl" ]; then
    [ "$(cat "$T/kbd.args" 2>/dev/null)" = "-L 300 wayland-0" ] || bad "the keyboard's start: '$(cat "$T/kbd.args" 2>/dev/null)'"
else
    grep -q 'layer surface ".*" on HEADLESS-2 (bottom)' "$LOG" || bad "the keyboard isn't on the bottom output: $(grep -m1 'layer surface' "$LOG")"
    grep -q 'a virtual keyboard' "$LOG" || bad "the keyboard's keys aren't a virtual keyboard"
fi
sleep 0.5
pgrep -f "wvkbd-mobintl -L 300" >/dev/null && bad "the keyboard is still running"

# direct scan-out: a full-screen buffer turned as its output is goes to the output as it is (nothing else on it: no
# cursor, no background); one that isn't turned with a turned panel is composed
MODES_OVERRIDE="HEADLESS-1=1920x1080 HEADLESS-2=1240x1080" run -- "$PR" flat > "$T/out" 2>&1
grep -q 'output HEADLESS-1: direct scan-out on' "$LOG" || bad "no direct scan-out of a full-screen window on an unturned output"
echo 'HW_WL_ROTATE=90' > "$T/hw.conf"
HWCONF=$T/hw.conf run -- "$PR" turned > "$T/out" 2>&1
grep -q 'output HEADLESS-1: direct scan-out on' "$LOG" && bad "direct scan-out of a buffer not turned as its output"
PROBE_BUFFER_TRANSFORM=90 HWCONF=$T/hw.conf run -- "$PR" turned > "$T/out" 2>&1
has "window turned 1920x1080 fullscreen=1 output=HEADLESS-1" "a window drawn turned"
grep -q 'output HEADLESS-1: direct scan-out on' "$LOG" || bad "no direct scan-out of a buffer turned as its output"

# --x11: Xwayland for the program (where banana-wl has it and Xwayland is installed), X windows by the same rule
if command -v Xwayland >/dev/null && command -v xmessage >/dev/null && command -v xwininfo >/dev/null; then
    printf '#!/bin/sh\necho "display $DISPLAY"\nxmessage -title main main & sleep 1.5\nxmessage -title "Screen 2" two & sleep 1.5\nxwininfo -root -tree | grep xmessage\n' > "$T/prog5"
    chmod +x "$T/prog5"
    HWCONF=$T/hw.conf run --x11 -- "$T/prog5" > "$T/out" 2>&1
    if grep -q 'no Xwayland' "$LOG"; then
        echo "banana-wl: --x11 not tested (this wlroots has no Xwayland)"
    else
        grep -q '^display :[0-9]' "$LOG" || bad "--x11: no DISPLAY for the program"
        grep -q '"main": .* 1920x1080+0+0 ' "$LOG" || bad "--x11: the X window isn't full screen on the top output: $(grep '"main"' "$LOG")"
        grep -q '"Screen 2": .* 1240x1080+1920+0 ' "$LOG" || bad "--x11: the second-screen X window: $(grep '"Screen 2"' "$LOG")"
    fi
    gone "--x11"
else
    echo "banana-wl: --x11 not tested (no Xwayland, xmessage or xwininfo)"
fi

# WL-06: run-wayland killed outright (SIGKILL, the OOM killer): banana-wl takes it as a Quit, the program is told to
# end and the compositor follows it; neither is left holding the panels
printf '#!/bin/sh\necho $$ > "%s/orphan.pid"\nexec sleep 60\n' "$T" > "$T/orphan"; chmod +x "$T/orphan"
rm -f "$T/orphan.pid"
run -- "$T/orphan" >/dev/null 2>&1 & P=$!
i=0; while [ ! -s "$T/orphan.pid" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
kill -KILL "$(pgrep -f "run-wayland -- $T/orphan" | head -n 1)"; wait $P 2>/dev/null
sleep 1.5
OP=$(cat "$T/orphan.pid" 2>/dev/null)
[ -n "$OP" ] || bad "the program for the killed run-wayland didn't start"
[ -n "$OP" ] && alive "$OP" && { bad "the program outlived a killed run-wayland"; kill "$OP"; }
grep -q 'passed on to the program' "$LOG" || bad "banana-wl wasn't told run-wayland was killed: $(tail -n 3 "$LOG" | tr '\n' '|')"
gone "a killed run-wayland"
for p in $(pgrep -f "$BWL"); do kill "$p"; done

# WL-07: a banana-wl that can't come up says so with status 125 (the program never started), and run-wayland tries
# sway where the image has it (a stand-in here, which says it ran and gives the program's status)
printf '#!/bin/sh\necho "sway $*" > "%s/sway.ran"\necho 5 > "%s/run/wl/status"\n' "$T" "$T" > "$T/sway"; chmod +x "$T/sway"
nostart() {
    rm -f "$LOG" "$T/early"
    env BANANA_WL="$BWL" BANANA_SWAY="$1" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_HW_CONF=/nonexistent \
        BANANA_WL_OUTPUTS="HEADLESS-1 HEADLESS-2" WLR_BACKENDS=bogus LIBSEAT_BACKEND=noop sh "$W" -- "$T/never" > "$T/out" 2>&1
}
nostart "$T/sway"; rc=$?
[ $rc = 5 ] || bad "banana-wl not coming up, with sway there: status $rc (want sway's run, 5)"
[ -f "$T/sway.ran" ] || bad "banana-wl not coming up: sway wasn't tried"
grep -q "banana-wl didn't come up (125): sway" "$LOG" || bad "the fallback to sway isn't logged: $(grep run-wayland "$LOG" | tr '\n' '|')"
grep -q "the compositor didn't come up" "$LOG" || bad "banana-wl didn't say why it didn't come up"
nostart /nonexistent; rc=$?
[ $rc = 125 ] || bad "banana-wl not coming up, no sway: status $rc (want 125)"
[ -e "$T/early" ] && bad "the program was started by a banana-wl that didn't come up"

# WL-08: what the program leaves running in its process group (a launcher script's background helper) is sent
# SIGTERM when it ends, not left running without a display
printf '#!/bin/sh\nsleep 60 &\necho $! > "%s/left.pid"\nexec "%s" leftover\n' "$T" "$PR" > "$T/leaves"; chmod +x "$T/leaves"
run -- "$T/leaves" > "$T/out" 2>&1
has "window leftover 1080x1920 fullscreen=1 output=HEADLESS-1" "the program that leaves a helper"
sleep 0.3
LP=$(cat "$T/left.pid" 2>/dev/null)
[ -n "$LP" ] && alive "$LP" && { bad "the program's background helper outlived it"; kill "$LP"; }
grep -q 'what the program left running was sent SIGTERM' "$LOG" || bad "the leftover helper isn't logged"
gone "a program's leftover helper"

# WL-09: one panel (--keep-bottom) with the on-screen keyboard on it: the window ends above the keyboard's exclusive
# zone (a stand-in keyboard: a layer surface 300 high, as wvkbd -L 300); with both panels the keyboard is on the bottom
# one and the window has all of the top one
mkdir -p "$T/kbin"
printf '#!/bin/sh\nexec "%s" --layer 300\n' "$PR" > "$T/kbin/wvkbd-mobintl"; chmod +x "$T/kbin/wvkbd-mobintl"
echo 'HW_WL_ROTATE=90' > "$T/hw.conf"
PATH=$T/kbin:$PATH HWCONF=$T/hw.conf run --keyboard --keep-bottom -- "$T/prog4" > "$T/out" 2>&1
has "layer 1920x300 output=HEADLESS-1" "the keyboard on the one panel"
has "window page 1920x780 fullscreen=1 output=HEADLESS-1" "the page above the keyboard on one panel"
PATH=$T/kbin:$PATH HWCONF=$T/hw.conf run --keyboard -- "$T/prog4" > "$T/out" 2>&1
has "layer 1240x300 output=HEADLESS-2" "the keyboard on the bottom panel"
has "window page 1920x1080 fullscreen=1 output=HEADLESS-1" "the page with the keyboard on the other panel"
gone "the keyboard's exclusive zone"

# no compositor at all: said, status 127
BANANA_WL=/nonexistent BANANA_SWAY=/nonexistent BANANA_RUN="$T/run" BANANA_DATA="$T/data" sh "$W" -- true 2>/dev/null; rc=$?
[ $rc = 127 ] || bad "with no compositor the status was $rc (want 127)"
[ $fail = 0 ] && echo "banana-wl: all passed"
exit $fail
