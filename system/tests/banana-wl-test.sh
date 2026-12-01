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
# compositor is gone after each run. Then the review's WL-06..10 (a killed run-wayland, a compositor that can't come up
# and the fall-back to sway, the program's leftover helpers, the keyboard's exclusive zone, no keyboard
# device and one coming and going) and session mode
# (--session: readiness, several clients, the title rule for "banana-ui bottom" and SDL's requested output, stacking
# and focus hand-off with the menu, a game, the quick menu's sheet and the Thor button's menu, the control socket's
# requests, output power, idle wakeups, clients ending, quit and SIGTERM).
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
# the frame-pacing client (wp_fifo_v1, wp_commit_timing_v1: wayland-protocols 1.38+, as banana-wl's own build needs)
PP=
if [ -f "$WP/staging/fifo/fifo-v1.xml" ] && [ -f "$WP/staging/commit-timing/commit-timing-v1.xml" ]; then
    for x in staging/fifo/fifo-v1 staging/commit-timing/commit-timing-v1; do
        wayland-scanner client-header "$WP/$x.xml" "$T/${x##*/}-client-protocol.h" &&
            wayland-scanner private-code "$WP/$x.xml" "$T/${x##*/}-protocol.c" || break
    done
    cc -O2 -I"$T" -o "$T/pacing-probe" "$HERE/banana-wl/tests/pacing-probe.c" "$T/xdg-shell-protocol.c" "$T/fifo-v1-protocol.c" \
        "$T/commit-timing-v1-protocol.c" $(pkg-config --cflags --libs wayland-client) && PP=$T/pacing-probe ||
        { echo "FAIL banana-wl: the frame-pacing client doesn't build"; exit 1; }
fi
# an SDL2 window (SDL 2.30 crashes on a wl_keyboard enter or modifiers before a keymap: WL-10), where SDL2 is installed
SP=
if pkg-config --exists sdl2; then
    cc -O2 -o "$T/sdl-probe" "$HERE/banana-wl/tests/sdl-probe.c" $(pkg-config --cflags --libs sdl2) && SP=$T/sdl-probe ||
        { echo "FAIL banana-wl: the SDL2 test window doesn't build"; exit 1; }
else
    echo "banana-wl: no SDL2 (pkg-config sdl2), WL-10 checked with the test window only"
fi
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

# WL-10: no keyboard device (none headless; on the ROCKNIX Thor, --ignore-input taking InputPlumber's with no other
# left): the seat still has a keyboard (its own, the default keymap) and a client gets its keymap before any wl_keyboard
# enter or modifiers (the test window ends with status 3 on one, here and in every other case of this test; SDL 2.30
# crashes on one), and the keyboard focus. Then a keyboard coming and going (the on-screen keyboard's virtual one, where
# wvkbd is installed): its keymap sent when it comes, the seat's own again when it goes, the capability kept throughout
{
    printf '#!/bin/sh\nPROBE_SEAT=1 PROBE_STAY=1 "%s" nokbd; echo "probe status $?"\n' "$PR"
    [ -n "$SP" ] && printf '"%s" nokbd-sdl; echo "sdl status $?"\n' "$SP"
} > "$T/prog10"; chmod +x "$T/prog10"
run -- "$T/prog10" > "$T/out" 2>&1
got=$(grep -e '^seat keyboard' -e '^keymap' -e '^keyboard:' "$LOG" | tr '\n' '|')
[ "$got" = "seat keyboard=1|keymap xkb|" ] || bad "no keyboard device: wanted 'seat keyboard=1|keymap xkb|', got '$got'"
has "window nokbd 1080x1920 fullscreen=1 output=HEADLESS-1" "a window with no keyboard device"
has "probe status 0" "a window with no keyboard device (3: an enter or modifiers before a keymap)"
if [ -n "$SP" ]; then
    has "sdl nokbd-sdl ok keyboard-focus=1" "an SDL2 window with no keyboard device"
    has "sdl status 0" "an SDL2 window with no keyboard device (it crashed?)"
fi
if command -v wvkbd-mobintl >/dev/null; then
    {
        echo '#!/bin/sh'
        echo "PROBE_SEAT=1 PROBE_STAY=5 '$PR' --multi kbd & P=\$!"
        echo "sleep 1; wvkbd-mobintl -L 300 & K=\$!; sleep 1.5"
        [ -n "$SP" ] && echo "'$SP' kbd-sdl 800; echo \"sdl status \$?\""
        echo 'kill $K; wait $K; wait $P; echo "probe status $?"'
    } > "$T/prog10"
    run -- "$T/prog10" > "$T/out" 2>&1
    got=$(grep -e '^seat keyboard' -e '^keymap' -e '^keyboard:' "$LOG" | tr '\n' '|')
    [ "$got" = "seat keyboard=1|keymap xkb|keymap xkb|keymap xkb|" ] ||
        bad "a keyboard coming and going: wanted 'seat keyboard=1|keymap xkb|keymap xkb|keymap xkb|', got '$got'"
    grep -q 'a virtual keyboard' "$LOG" || bad "a keyboard coming and going: wvkbd made no virtual keyboard"
    has "focus kbd" "a keyboard coming and going: the window's focus"
    has "probe status 0" "a keyboard coming and going (3: an enter or modifiers before a keymap)"
    [ -n "$SP" ] && has "sdl status 0" "an SDL2 window with the on-screen keyboard's keyboard (it crashed?)"
else
    echo "banana-wl: a keyboard coming and going not tested (no wvkbd-mobintl)"
fi
gone "no keyboard (WL-10)"

# ---- session mode (--session: the compositor of the whole session on the ROCKNIX image, docs/review/14) ----
# Two outputs the size the Thor's panels are turned to (1920x1080 top, 1240x1080 bottom). Clients: a stand-in menu
# with two windows ("banana-ui top" and "banana-ui bottom", both asking SDL-style for the top output), a stand-in game,
# the quick menu's sheet and the Thor button's menu over the game; the control socket (banana-wl ctl) watches them.
RT=$T/rt; mkdir -p "$RT"; chmod 700 "$RT"
SLOG=$T/session.log
ctl() { XDG_RUNTIME_DIR=$RT "$BWL" ctl "$@"; }
client() { out=$1; shift; WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=$RT "$PR" --multi "$@" > "$T/$out" 2>&1 & }
# (wait up to 5 s for a line in a file)
waitline() { i=0; while ! grep -qxF "$2" "$1" 2>/dev/null; do [ $i -ge 50 ] && return 1; sleep 0.1; i=$((i + 1)); done; }
# the window <title>'s line from "ctl windows", and one of its fields
win() { ctl windows | grep " title=$1\$"; }
field() { win "$1" | tr ' ' '\n' | grep "^$2=" | cut -d= -f2; }
# the colour in the middle of an output (grim through screencopy), and a client's window's own colour
pix() {
    WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=$RT grim -t ppm -o "$1" - 2>/dev/null | python3 -I -c 'import sys
d = sys.stdin.buffer.read(); t = d.split(maxsplit=4)
w, h = int(t[1]), int(t[2]); i = ((h // 2) * w + w // 2) * 3; print(t[4][i:i + 3].hex())' 2>/dev/null
}
color() { grep "^color $2 " "$T/$1" | awk '{ print $NF }'; }
frames() { cat "$T/frames" 2>/dev/null || echo 0; }

# readiness: READY=1 on $NOTIFY_SOCKET (systemd's Type=notify), the socket's name on --ready-fd
python3 -I -c 'import socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); s.bind(sys.argv[1]); s.settimeout(15)
try: print(s.recv(4096).decode().replace("\n", "|"), flush=True)
except Exception as e: print("none", e, flush=True)' "$RT/notify" > "$T/notify" 2>&1 &
NP=$!
i=0; while [ ! -S "$RT/notify" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
XDG_RUNTIME_DIR=$RT NOTIFY_SOCKET=$RT/notify WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 \
    WLR_RENDERER=pixman LIBSEAT_BACKEND=noop "$BWL" --session --socket wayland-1 --top HEADLESS-1 --bottom HEADLESS-2 \
    --mode HEADLESS-1=1920x1080 --mode HEADLESS-2=1240x1080 --ready-fd 3 3> "$T/ready" > "$SLOG" 2>&1 &
SP=$!
wait $NP
case $(cat "$T/notify") in READY=1*) ;; *) bad "session: no READY=1 on NOTIFY_SOCKET: $(cat "$T/notify")" ;; esac
[ "$(cat "$T/ready")" = wayland-1 ] || bad "session: --ready-fd said '$(cat "$T/ready")' (want wayland-1)"
[ -S "$RT/wayland-1" ] || bad "session: no socket wayland-1"
ctl ping >/dev/null || bad "session: ctl ping didn't answer ok"
# the layout: the bottom output centred under the top one
ctl outputs | grep -q '^output HEADLESS-2 role=bottom x=340 y=1080 w=1240 h=1080 .* power=on' ||
    bad "session: the bottom output isn't centred under the top one: $(ctl outputs | tr '\n' '|')"

# the menu: "banana-ui bottom" goes to the bottom output by its title, although SDL asked for the top one for both
client menu "banana-ui top@HEADLESS-1" "banana-ui bottom@HEADLESS-1"; MP=$!
waitline "$T/menu" "window banana-ui bottom 1240x1080 fullscreen=1 output=HEADLESS-2" ||
    bad "session: the menu's bottom window: $(grep window "$T/menu" | tr '\n' '|')"
waitline "$T/menu" "window banana-ui top 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "session: the menu's top window"
waitline "$T/menu" "focus banana-ui top" || bad "session: the menu's top window isn't focused"
[ "$(field 'banana-ui top' focused)" = 1 ] || bad "session: ctl windows: the menu's top window isn't focused: $(win 'banana-ui top')"
# a window that asks for an output (SDL's display, BananaFront) and has no rule: it goes there
client front "BananaFront@HEADLESS-2"; FP=$!
waitline "$T/front" "window BananaFront 1240x1080 fullscreen=1 output=HEADLESS-2" ||
    bad "session: a window asking for the bottom output: $(grep window "$T/front")"
kill $FP; wait $FP 2>/dev/null
# a watcher of the control socket's events
XDG_RUNTIME_DIR=$RT "$BWL" ctl watch > "$T/watch" 2>&1 & WP=$!
sleep 0.2

# the game (on the top output): on top of the menu's top window, focused; the menu's bottom window stays
PROBE_ANIMATE=$T/frames client game "RetroArch"; GP=$!
waitline "$T/game" "window RetroArch 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "session: the game's window: $(cat "$T/game")"
waitline "$T/game" "focus RetroArch" || bad "session: the game isn't focused"
waitline "$T/menu" "unfocus banana-ui top" || bad "session: the menu's top window kept the focus"
GID=$(field RetroArch id 2>/dev/null); GID=$(win RetroArch | cut -d' ' -f2)
[ "$(field RetroArch visible)" = 1 ] && [ "$(field 'banana-ui top' visible)" = 0 ] ||
    bad "session: the game isn't over the menu: $(ctl windows | tr '\n' '|')"
if command -v grim >/dev/null; then
    [ "$(pix HEADLESS-1)" = "$(color game RetroArch)" ] || bad "session: the top output doesn't show the game: $(pix HEADLESS-1)"
    [ "$(pix HEADLESS-2)" = "$(color menu 'banana-ui bottom')" ] || bad "session: the bottom output doesn't show the menu's panel"
fi
# the quick menu's sheet: a new bottom window over the game panel; the game keeps the focus
client sheet "banana-ui bottom"; SH=$!
waitline "$T/sheet" "window banana-ui bottom 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "session: the sheet: $(cat "$T/sheet")"
sleep 0.2
[ "$(field RetroArch focused)" = 1 ] || bad "session: the sheet took the focus from the game"
grep -q '^focus' "$T/sheet" && bad "session: the sheet was given the keyboard"
command -v grim >/dev/null && [ "$(pix HEADLESS-2)" != "$(color sheet 'banana-ui bottom')" ] && bad "session: the sheet isn't on top on the bottom output"
kill $SH; wait $SH 2>/dev/null
sleep 0.3
command -v grim >/dev/null && [ "$(pix HEADLESS-2)" != "$(color menu 'banana-ui bottom')" ] && bad "session: the menu's panel isn't back after the sheet"
# the Thor button: the menu over the game (a new top window, focused); closed again: the game has the focus back
client borrow "banana-ui top"; BP=$!
waitline "$T/borrow" "focus banana-ui top" || bad "session: the menu over the game isn't focused"
waitline "$T/game" "unfocus RetroArch" || bad "session: the game kept the focus under the menu"
kill $BP; wait $BP 2>/dev/null
i=0; while [ "$(grep -c '^focus RetroArch' "$T/game")" -lt 2 ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(grep -c '^focus RetroArch' "$T/game")" = 2 ] || bad "session: the game didn't get the focus back: $(tr '\n' '|' < "$T/game")"
[ "$(field RetroArch focused)" = 1 ] || bad "session: ctl windows: the game isn't focused after the menu closed"
# focus by the control socket, and back
MID=$(win 'banana-ui top' | cut -d' ' -f2)
ctl focus "$MID" >/dev/null && waitline "$T/menu" "focus banana-ui top" || bad "session: ctl focus $MID"
[ "$(field 'banana-ui top' visible)" = 1 ] || bad "session: ctl focus didn't raise the window"
ctl focus "$GID" >/dev/null || bad "session: ctl focus $GID"
[ "$(field RetroArch focused)" = 1 ] || bad "session: ctl focus back to the game"

# output power: off keeps the output's place and its windows, and its windows get no frames; on again, they do
ctl power HEADLESS-1 off >/dev/null || bad "session: ctl power HEADLESS-1 off"
ctl outputs | grep -q '^output HEADLESS-1 role=top x=0 y=0 w=1920 h=1080 .* power=off' || bad "session: power off: $(ctl outputs | grep HEADLESS-1)"
sleep 0.3; a=$(frames); sleep 1; b=$(frames)
[ "$a" = "$b" ] || bad "session: the game got frames with its output's power off ($a, then $b)"
[ "$(field RetroArch output)" = HEADLESS-1 ] || bad "session: the game moved when its output's power went off"
ctl power top on >/dev/null || bad "session: ctl power top on"
sleep 0.5; c=$(frames)
[ "$c" -gt "$b" ] 2>/dev/null || bad "session: no frames after power on ($b, then $c)"
ctl power '*' off >/dev/null && ctl power '*' on >/dev/null || bad "session: ctl power * off/on"
# scale and mode: the bottom output re-centred, the menu's window there configured to the new size
ctl scale bottom 2 >/dev/null || bad "session: ctl scale bottom 2"
ctl outputs | grep -q '^output HEADLESS-2 role=bottom x=650 y=1080 w=620 h=540 .* scale=2 ' || bad "session: scale 2: $(ctl outputs | grep HEADLESS-2)"
waitline "$T/menu" "window banana-ui bottom 620x540 fullscreen=1 output=HEADLESS-2" || bad "session: the menu's panel after scale 2"
ctl scale bottom 1 >/dev/null || bad "session: ctl scale bottom 1"
ctl mode HEADLESS-2 1280x720 >/dev/null || bad "session: ctl mode HEADLESS-2 1280x720"
ctl outputs | grep -q '^output HEADLESS-2 role=bottom x=320 y=1080 w=1280 h=720 ' || bad "session: mode 1280x720: $(ctl outputs | grep HEADLESS-2)"
ctl mode HEADLESS-2 1240x1080 >/dev/null || bad "session: ctl mode back"
ctl mode nowhere 1x1 2>/dev/null; [ $? = 1 ] || bad "session: ctl mode on no output isn't an error"
# a rule (mame-gnw's "Screen 1"): a later window with that title goes to the bottom output; deleted, it doesn't
RID=$(ctl rule add title '\[GAME\].*Screen 1' bottom) || bad "session: ctl rule add"
client gnw "[GAME] Mario Screen 1"; NP=$!
waitline "$T/gnw" "window [GAME] Mario Screen 1 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "session: the rule's window: $(cat "$T/gnw")"
ctl rules | grep -q "^rule $RID title bottom " || bad "session: ctl rules: $(ctl rules)"
ctl rule del "$RID" >/dev/null || bad "session: ctl rule del $RID"
waitline "$T/gnw" "window [GAME] Mario Screen 1 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "session: the window after its rule went"
kill $NP; wait $NP 2>/dev/null
# errors: an unknown request, a touchscreen that isn't there (status 1)
ctl frobnicate 2>/dev/null; [ $? = 1 ] || bad "session: an unknown request isn't an error"
ctl touch 0:0:nothing off 2>/dev/null; [ $? = 1 ] || bad "session: ctl touch on no device isn't an error"
# what the watcher saw
grep -q "^event window-mapped $GID HEADLESS-1\$" "$T/watch" || bad "session: watch: no window-mapped for the game: $(tr '\n' '|' < "$T/watch")"
grep -q "^event focus $GID\$" "$T/watch" || bad "session: watch: no focus event"
grep -q "^event output-changed HEADLESS-1\$" "$T/watch" || bad "session: watch: no output-changed"
kill $WP; wait $WP 2>/dev/null

# idle: the menu's two windows and a game mapped and still: the compositor sleeps (no wakeups in 3 s)
kill $GP; wait $GP 2>/dev/null
client game2 "Game"; G2=$!
waitline "$T/game2" "window Game 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "session: the idle game's window"
sleep 2
w0=$(awk '{ s += $3 } END { print s }' /proc/$SP/task/*/schedstat 2>/dev/null)
sleep 3
w1=$(awk '{ s += $3 } END { print s }' /proc/$SP/task/*/schedstat 2>/dev/null)
[ -n "$w0" ] && [ $((w1 - w0)) -gt 2 ] && bad "session: the compositor woke $((w1 - w0)) times in 3 s with nothing changing"
# a client ending doesn't end the compositor; the focus goes back to the menu
kill $G2; wait $G2 2>/dev/null
waitline "$T/menu" "focus banana-ui top" || true
i=0; while [ "$(field 'banana-ui top' focused)" != 1 ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(field 'banana-ui top' focused)" = 1 ] || bad "session: the menu didn't get the focus back after the game ended"
kill $MP; wait $MP 2>/dev/null
sleep 0.3
kill -0 $SP 2>/dev/null && ctl ping >/dev/null || bad "session: the compositor didn't survive its clients ending"
[ -z "$(ctl windows)" ] || bad "session: windows left after every client ended: $(ctl windows)"
# frame pacing (wp_fifo_v1, wp_commit_timing_v1; docs/review/19-gpu-stack.md P7): 30 FIFO updates sent at once go in one
# per refresh (headless: 60 Hz, so ~30 frames in ~500 ms), unpaced ones all at once; an update timed 300 ms ahead is
# drawn a refresh before that, one timed in the past at once; the protocols' errors are raised
if [ -n "$PP" ]; then
    WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=$RT "$PP" 30 > "$T/pacing" 2>&1
    grep -qx 'globals fifo=1 commit-timing=1' "$T/pacing" || bad "pacing: the globals aren't offered: $(tr '\n' '|' < "$T/pacing")"
    set -- $(grep '^fifo ' "$T/pacing")
    [ "$2" = 30 ] && [ "$4" -ge 350 ] 2>/dev/null && [ "$6" -ge 26 ] 2>/dev/null ||
        bad "pacing: FIFO updates not one per refresh: $(grep '^fifo ' "$T/pacing")"
    set -- $(grep '^unpaced ' "$T/pacing")
    [ "$2" = 30 ] && [ "$6" -le 3 ] 2>/dev/null || bad "pacing: unpaced updates held back: $(grep '^unpaced ' "$T/pacing")"
    set -- $(grep '^timed 300 ms' "$T/pacing")
    [ "$6" -ge 250 ] 2>/dev/null && [ "$6" -le 450 ] || bad "pacing: an update timed 300 ms ahead: $(grep '^timed 300' "$T/pacing")"
    set -- $(grep '^timed past' "$T/pacing")
    [ "$5" -ge 0 ] 2>/dev/null && [ "$5" -le 120 ] || bad "pacing: an update timed in the past: $(grep '^timed past' "$T/pacing")"
    WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=$RT "$PP" --errors > "$T/pacing-err" 2>/dev/null
    [ "$(grep '^error' "$T/pacing-err" | tr '\n' '|')" = "error wp_fifo_manager_v1 0|error wp_commit_timer_v1 1|error wp_commit_timer_v1 0|" ] ||
        bad "pacing: the protocol errors: $(tr '\n' '|' < "$T/pacing-err")"
    ctl ping >/dev/null || bad "pacing: the compositor didn't survive the pacing clients"
    [ -z "$(ctl windows)" ] || bad "pacing: the pacing window was left: $(ctl windows)"
else
    echo "banana-wl: frame pacing not tested (wayland-protocols without fifo-v1 and commit-timing-v1)"
fi
# quit: status 0, both sockets gone; then ctl finds no compositor (status 2)
ctl quit >/dev/null || bad "session: ctl quit"
wait $SP; rc=$?
[ $rc = 0 ] || bad "session: status $rc after quit (want 0)"
[ -e "$RT/wayland-1" ] || [ -e "$RT/banana-wl.sock" ] && bad "session: sockets left after quit: $(ls "$RT")"
ctl ping 2>/dev/null; [ $? = 2 ] || bad "session: ctl with no compositor isn't status 2"

# a program that ends doesn't end the session; SIGTERM does, with status 0, and the program's group is told
printf '#!/bin/sh\nsleep 60 &\necho $! > "%s/sleft.pid"\nexit 3\n' "$T" > "$T/sprog"; chmod +x "$T/sprog"
XDG_RUNTIME_DIR=$RT WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
    "$BWL" --session --socket wayland-1 -- "$T/sprog" > "$SLOG" 2>&1 &
SP=$!
i=0; while ! grep -q 'ended (3); the session goes on' "$SLOG" && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
grep -q 'ended (3); the session goes on' "$SLOG" || bad "session: the program's end isn't logged: $(tr '\n' '|' < "$SLOG")"
ctl ping >/dev/null || bad "session: the compositor ended with its program"
kill -TERM $SP; wait $SP; rc=$?
[ $rc = 0 ] || bad "session: status $rc after SIGTERM (want 0)"
LP=$(cat "$T/sleft.pid" 2>/dev/null); sleep 0.2
[ -n "$LP" ] && alive "$LP" && { bad "session: the program's helper outlived the session"; kill "$LP"; }
# the socket's name taken (another compositor): 125
: > "$RT/wayland-1.lock"; XDG_RUNTIME_DIR=$RT python3 -I -c 'import fcntl, os, sys, time
f = os.open(sys.argv[1], os.O_RDWR); fcntl.flock(f, fcntl.LOCK_EX); time.sleep(5)' "$RT/wayland-1.lock" & LK=$!
sleep 0.3
XDG_RUNTIME_DIR=$RT WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
    "$BWL" --session --socket wayland-1 > "$SLOG" 2>&1; rc=$?
[ $rc = 125 ] || bad "session: a socket name in use gave status $rc (want 125)"
kill $LK 2>/dev/null; wait $LK 2>/dev/null
gone "session mode"

# ---- the sway-IPC bridge (--sway-ipc: ROCKNIX's scripts that call swaymsg, docs/review/14 3e), with the real swaymsg ----
if command -v swaymsg >/dev/null && command -v jq >/dev/null; then
    SW=$RT/sway-ipc.0.sock
    sm() { SWAYSOCK=$SW swaymsg "$@"; }
    rm -f "$T/ready"
    XDG_RUNTIME_DIR=$RT WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
        "$BWL" --session --socket wayland-1 --top HEADLESS-1 --bottom HEADLESS-2 --mode HEADLESS-1=1920x1080 \
        --mode HEADLESS-2=1240x1080 --sway-ipc "$SW" --ready-fd 3 3> "$T/ready" > "$SLOG" 2>&1 &
    SP=$!
    i=0; while [ ! -s "$T/ready" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    [ -S "$SW" ] || bad "bridge: no socket at $SW"
    [ "$(sm -t get_version -r | jq -r .variant)" = banana-wl ] || bad "bridge: get_version: $(sm -t get_version -r)"
    client menu "banana-ui top@HEADLESS-1" "banana-ui bottom@HEADLESS-1"; MP=$!
    waitline "$T/menu" "window banana-ui top 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "bridge: the menu's top window"
    waitline "$T/menu" "window banana-ui bottom 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "bridge: the menu's bottom window"
    # start_banana.sh: its rules (one with PCRE's "(?i)"), the second output's transform and power, its touchscreen
    sm 'for_window [title="^(BananaDS|BananaFront|Activity|Store|Döda Kvarter)( Bottom)?$"] fullscreen enable' >/dev/null ||
        bad "bridge: start_banana.sh's fullscreen rule"
    sm 'for_window [app_id="(?i)retroarch"] move window to output HEADLESS-1' >/dev/null || bad "bridge: start_banana.sh's RetroArch rule"
    sm 'for_window [app_id="(?i)(.*\.exe|foot)$"] move window to output HEADLESS-1, fullscreen enable' >/dev/null ||
        bad "bridge: start_banana.sh's PC games' rule"
    ctl rules | grep -q 'app_id HEADLESS-1 (?i)retroarch$' || bad "bridge: the RetroArch rule isn't a rule: $(ctl rules | tr '\n' '|')"
    [ "$(sm -t get_outputs -r | jq -r '.[] | select(.name == "HEADLESS-2") | "\(.transform) \(.power)"')" = "normal true" ] ||
        bad "bridge: get_outputs (start_banana.sh's transform and power)"
    sm 'input "0:0:bottom_touchscreen" events enabled' >/dev/null || bad "bridge: input ... events enabled"
    # a game (RetroArch's app_id, asking for the bottom output: the rule wins) and its pid, as sway_fullscreen and
    # banana-ui's sdlRaise/sdlRestore send them
    PROBE_APP_ID=retroarch client game "RetroArch@HEADLESS-2"; GP=$!
    waitline "$T/game" "window RetroArch 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "bridge: the rule didn't put RetroArch on top: $(cat "$T/game")"
    waitline "$T/game" "focus RetroArch" || bad "bridge: the game isn't focused"
    sm '[app_id="retroarch"] fullscreen enable' >/dev/null || bad "bridge: [app_id=...] fullscreen enable (sway_fullscreen)"
    MPID=$(sm -t get_tree -r | jq -r '.. | select(.type? == "con" and .name == "banana-ui top") | .pid')
    sm "[pid=$MPID title=\"^banana-ui top\$\"] fullscreen enable, focus" >/dev/null || bad "bridge: banana-ui's sdlRaise"
    waitline "$T/menu" "focus banana-ui top" || bad "bridge: [pid= title=] focus didn't focus the menu"
    [ "$(field 'banana-ui top' visible)" = 1 ] || bad "bridge: focus didn't raise the menu"
    GCON=$(sm -t get_tree -r | jq -r '.. | select(.type? == "con" and .name == "RetroArch") | .id')
    sm "[con_id=$GCON] fullscreen enable" >/dev/null && sm "[con_id=$GCON] focus" >/dev/null || bad "bridge: banana-ui's sdlRestore"
    [ "$(field RetroArch focused)" = 1 ] && [ "$(field RetroArch visible)" = 1 ] || bad "bridge: [con_id=] focus: $(win RetroArch)"
    # runemu.sh's scan-out scaling (and 001-functions' scanout_output_size, start_steam.sh's geometry): the focused output
    eval "$(sm -t get_outputs | jq -r '
        (.[] | select(.focused == true) |
        "OUTPUT_W=\(.current_mode.width) OUTPUT_H=\(.current_mode.height) OUTPUT_TRANSFORM=\(.transform) OUTPUT_NAME=\(.name)"),
        (first(.[] | select(.focused != true and .active == true)) | "OUTPUT2_NAME=\(.name)")')"
    [ "$OUTPUT_W $OUTPUT_H $OUTPUT_TRANSFORM $OUTPUT_NAME $OUTPUT2_NAME" = "1920 1080 normal HEADLESS-1 HEADLESS-2" ] ||
        bad "bridge: runemu.sh's get_outputs: $OUTPUT_W $OUTPUT_H $OUTPUT_TRANSFORM $OUTPUT_NAME $OUTPUT2_NAME"
    [ "$(sm -t get_outputs | jq -r --arg o HEADLESS-1 '.[] | select(.name == $o and .current_mode != null) |
        "\(.current_mode.width) \(.current_mode.height)"')" = "1920 1080" ] || bad "bridge: scanout_output_size's get_outputs"
    sm output HEADLESS-1 scale 1.5 >/dev/null || bad "bridge: output X scale 1.5 (scanout_set_render)"
    ctl outputs | grep -q '^output HEADLESS-1 role=top x=0 y=0 w=1280 h=720 .* scale=1.5 ' || bad "bridge: scale 1.5: $(ctl outputs | grep HEADLESS-1)"
    # (the output its old size overlapped for a moment, the bottom one re-centred under the smaller top, may be the last
    # the probe entered: ctl windows says where it is)
    i=0; while ! grep -q '^window RetroArch 1280x720 fullscreen=1 ' "$T/game" && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    grep -q '^window RetroArch 1280x720 fullscreen=1 ' "$T/game" && [ "$(field RetroArch output)" = HEADLESS-1 ] ||
        bad "bridge: the game not configured to the scaled output: $(tail -1 "$T/game")"
    sm output HEADLESS-1 scale 1 >/dev/null || bad "bridge: output X scale 1 (scanout_reset)"
    ctl outputs | grep -q '^output HEADLESS-1 role=top x=0 y=0 w=1920 h=1080 .* scale=1 ' || bad "bridge: scale back to 1"
    # rocknix-fake-suspend (system.suspend.dpms): every output off, then on
    sm "output * power off" >/dev/null || bad "bridge: output * power off"
    [ "$(sm -t get_outputs -r | jq -c '[.[].power]')" = '[false,false]' ] || bad "bridge: power off: $(sm -t get_outputs -r | jq -c '[.[].power]')"
    sm "output * power on" >/dev/null || bad "bridge: output * power on"
    [ "$(ctl outputs | grep -c 'power=on')" = 2 ] || bad "bridge: power on: $(ctl outputs | tr '\n' '|')"
    # the screenshot hotkey (rocknix-screenshot): the focused window's rect, grim -g
    GEOMETRY=$(sm -t get_tree | jq -r '.. | select(.type? == "con" and .focused == true) | "\(.rect.x),\(.rect.y) \(.rect.width)x\(.rect.height)"')
    [ "$GEOMETRY" = "0,0 1920x1080" ] || bad "bridge: rocknix-screenshot's geometry: '$GEOMETRY'"
    if command -v grim >/dev/null; then
        WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=$RT grim -g "$GEOMETRY" "$T/shot.png" 2>/dev/null &&
            [ "$(python3 -I -c 'import struct, sys; d = open(sys.argv[1], "rb").read(24); print(*struct.unpack(">II", d[16:24]))' "$T/shot.png")" = "1920 1080" ] ||
            bad "bridge: grim -g the focused window"
    fi
    # mako-notify: the focused window's app_id
    [ "$(sm -t get_tree | jq -r '.. | select(.focused?) | .app_id')" = retroarch ] || bad "bridge: mako-notify's focused app_id"
    # vertical-check (AYN Thor): the outputs' places (where they are already: accepted), the window chain (span: not
    # supported, the move is), the bottom touchscreen
    r=$(sm -r '[title="RetroArch.*"] output HEADLESS-1 pos 0 0, output HEADLESS-2 power on pos 340 1080' | jq -c '[.[].success]')
    [ "$r" = '[true,true]' ] || bad "bridge: vertical-check's output line: $r"
    r=$(sm -r '[title="RetroArch.*"] floating enable, fullscreen disable, resize set 1240 2160, move to output HEADLESS-1, move absolute position 340 0' | jq -c '[.[].success]')
    [ "$r" = '[false,true,false,true,false]' ] || bad "bridge: vertical-check's window line: $r"
    sm 'input "0:0:bottom_touchscreen" events enabled' >/dev/null || bad "bridge: vertical-check's input line"
    # Steam (start_steam.sh): seat1's fallback; the touchscreen keyboard (rocknix-touchscreen-keyboard): the other output on
    sm 'seat seat1 fallback true' >/dev/null && sm 'seat seat1 fallback false' >/dev/null && sm 'seat * hide_cursor 1000' >/dev/null ||
        bad "bridge: seat commands (Steam, runemu.sh)"
    secondary_output=$(sm -t get_outputs -r | jq -r '.[] | select(.focused == false) | .name')
    [ "$secondary_output" = HEADLESS-2 ] || bad "bridge: rocknix-touchscreen-keyboard's secondary output: $secondary_output"
    sm output "$secondary_output" power on >/dev/null || bad "bridge: output ... power on"
    # sway-touch.sh: get_inputs, input map_to_output (a touchscreen not there: kept, as sway does)
    sm -t get_inputs -r | jq -e 'type == "array"' >/dev/null || bad "bridge: get_inputs"
    sm input 0:0:top_touchscreen map_to_output HEADLESS-1 >/dev/null || bad "bridge: input ... map_to_output"
    sm -t get_workspaces -r | jq -e '[.[] | "\(.name):\(.output):\(.visible)"] == ["1:HEADLESS-1:true", "2:HEADLESS-2:true"]' >/dev/null ||
        bad "bridge: get_workspaces: $(sm -t get_workspaces -r | jq -c '[.[] | [.name, .output]]')"
    # [app_id=..] move: the game to the bottom output and back (lowerdeck's, banana-ui's handleSdl's workspace form)
    sm '[app_id="retroarch"] move container to output HEADLESS-2, fullscreen enable' >/dev/null || bad "bridge: [app_id=] move ... output"
    waitline "$T/game" "window RetroArch 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "bridge: the move didn't move the game"
    sm "[con_id=$GCON] move container to workspace \"1\", fullscreen enable" >/dev/null || bad "bridge: move ... workspace"
    waitline "$T/game" "window RetroArch 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "bridge: move to workspace 1"
    # a for_window rule made before its window (mame-gnw's)
    sm 'for_window [title=".*\[GAME\].*Screen 1"] move window to output HEADLESS-2, fullscreen enable' >/dev/null || bad "bridge: mame-gnw's rule"
    client gnw "[GAME] Mario Screen 1"; NP=$!
    waitline "$T/gnw" "window [GAME] Mario Screen 1 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "bridge: the for_window rule: $(cat "$T/gnw")"
    # subscribe: output events (output_monitor), window events, an unknown event type refused
    ( timeout 5 sh -c "SWAYSOCK=$SW swaymsg -t subscribe '[\"output\"]'" > "$T/sub-out" 2>&1 ) & SB=$!
    sleep 0.3; ctl power HEADLESS-2 off >/dev/null; ctl power HEADLESS-2 on >/dev/null
    wait $SB; grep -q '"change"' "$T/sub-out" || bad "bridge: no output event: $(tr '\n' ' ' < "$T/sub-out")"
    ( timeout 5 sh -c "SWAYSOCK=$SW swaymsg -t subscribe '[\"window\"]'" > "$T/sub-win" 2>&1 ) & SB=$!
    sleep 0.3; kill $NP; wait $NP 2>/dev/null
    wait $SB; jq -e '.change == "close" and .container.name == "[GAME] Mario Screen 1"' "$T/sub-win" >/dev/null 2>&1 ||
        bad "bridge: the window event: $(tr '\n' ' ' < "$T/sub-win")"
    sm -t subscribe '["binding"]' >/dev/null 2>&1 && bad "bridge: subscribing to an unknown event type succeeded"
    # exec; unknown commands: success false, logged once
    sm exec "echo ran > '$T/exec-ran'" >/dev/null || bad "bridge: exec"
    i=0; while [ ! -s "$T/exec-ran" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
    [ "$(cat "$T/exec-ran" 2>/dev/null)" = ran ] || bad "bridge: exec didn't run"
    sm reload >/dev/null 2>&1 && bad "bridge: reload answered success"
    sm reload >/dev/null 2>&1
    [ "$(grep -c 'sway IPC: not supported: reload$' "$SLOG")" = 1 ] || bad "bridge: an unknown command not logged once: $(grep -c 'not supported: reload' "$SLOG")"
    # exit: the session ends, status 0, the sockets gone
    kill $GP $MP; wait $GP $MP 2>/dev/null
    sm exit >/dev/null 2>&1
    wait $SP; rc=$?
    [ $rc = 0 ] || bad "bridge: status $rc after exit (want 0)"
    [ -e "$SW" ] && bad "bridge: the sway socket was left"
else
    echo "banana-wl: the sway-IPC bridge not tested (no swaymsg or jq)"
fi

# ---- the session as ROCKNIX runs it: the chooser in sway.service, ROCKNIX's scripts through the bridge, the fall-back to
# sway (rocknix/tests/banana-wl-session.sh, with this banana-wl and test window) ----
BANANA_WL=$BWL PROBE=$PR sh "$HERE/../rocknix/tests/banana-wl-session.sh" || fail=1

# no compositor at all: said, status 127
BANANA_WL=/nonexistent BANANA_SWAY=/nonexistent BANANA_RUN="$T/run" BANANA_DATA="$T/data" sh "$W" -- true 2>/dev/null; rc=$?
[ $rc = 127 ] || bad "with no compositor the status was $rc (want 127)"
[ $fail = 0 ] && echo "banana-wl: all passed"
exit $fail
