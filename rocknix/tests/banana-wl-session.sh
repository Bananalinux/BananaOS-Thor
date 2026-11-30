#!/bin/sh
# banana-wl as ROCKNIX's session compositor (rocknix/packages/wayland/banana-wl, docs/review/14-rocknix-compositor.md),
# on the host. First the package's pieces with no compositor: the chooser parses, the drop-ins say what sway.service and
# bananasway need, tools/rocknix-banana.sh puts the package into a made-up ROCKNIX checkout only with
# BANANA_COMPOSITOR=banana-wl (and takes it out again without it). Then, with a built banana-wl (BANANA_WL=<binary>, as
# system/tests/banana-wl-test.sh passes it; skipped otherwise), the session as sway.service would run it: the chooser
# (usr/libexec/banana/compositor) with the unit's environment (XDG_RUNTIME_DIR, WLR_CON, SDL_VIDEO_DISPLAY_PRIORITY from
# ROCKNIX's 095-sway) on two headless outputs the Thor's panels' size, a stand-in menu (banana-ui's two windows) and a
# stand-in game; ROCKNIX's scripts' swaymsg calls through the sway-IPC bridge (start_banana.sh, runemu.sh's scan-out
# scaling, fake suspend, the screenshot hotkey, mako, the touchscreen keyboard, Steam); Steam's stop (not a failure);
# and the fall-back to sway after banana-wl failed 3 times (a SIGKILL, a compositor that can't come up), and sway for
# the other cases (setting unset, EmulationStation, not a Thor).
#   rocknix/tests/banana-wl-session.sh        (BANANA_WL=<banana-wl> PROBE=<system/banana-wl/tests/probe, built>)
HERE=$(cd "$(dirname "$0")/.." && pwd)
PKG=$HERE/packages/wayland/banana-wl
CH=$PKG/sources/compositor
fail=0
bad() { echo "FAIL rocknix banana-wl: $*"; fail=1; }
T=$(mktemp -d); chmod 700 "$T"
PIDS=
trap 'for p in $PIDS; do kill "$p" 2>/dev/null; done; rm -rf "$T"' EXIT

# ---- the package's pieces ----
bash -n "$CH" || bad "the chooser doesn't parse"
grep -qx 'ExecStart=' "$PKG/system.d/sway.service.d/banana-wl.conf" &&
    grep -qx 'ExecStart=/usr/libexec/banana/compositor' "$PKG/system.d/sway.service.d/banana-wl.conf" &&
    grep -qx 'ExecStopPost=-/usr/libexec/banana/compositor stopped' "$PKG/system.d/sway.service.d/banana-wl.conf" ||
    bad "sway.service's drop-in"
grep -q '^ExecStartPre=' "$PKG/system.d/sway.service.d/banana-wl.conf" && bad "the drop-in replaces sway-config's ExecStartPre"
grep -qx 'ExecStartPre=-/usr/libexec/banana/compositor wait' "$PKG/system.d/bananasway.service.d/banana-wl.conf" ||
    bad "bananasway's drop-in"
grep -q 'PKG_TOOLCHAIN="meson"' "$PKG/package.mk" && grep -q 'PKG_DEPENDS_TARGET=".*wlroots' "$PKG/package.mk" || bad "package.mk"
bash -n "$HERE/../tools/rocknix-sideload.sh" || bad "rocknix-sideload.sh doesn't parse"
# the installer: banana-wl only with BANANA_COMPOSITOR=banana-wl
R=$T/rocknix
B=$R/projects/ROCKNIX
mkdir -p "$B/devices/SM8550" "$B/packages/virtual/emulators" "$B/packages/ui/emulationstation/config/common"
printf '  ADDITIONAL_PACKAGES="gamepadcalibration openabl inputplumber"\n' > "$B/devices/SM8550/options"
# (every system Banana's emulators join, as ROCKNIX has them: rocknix-register.py fails on one it can't find, EXT-09)
printf '  add_emu_core nds melonds melonds-sa true\n  add_es_system nds\n' > "$B/packages/virtual/emulators/package.mk"
for s in gba nes famicom snes sfc gameandwatch gb gbc megadrive genesis mastersystem gamegear psx; do
    printf '  add_emu_core %s retroarch x true\n  add_es_system %s\n' $s $s >> "$B/packages/virtual/emulators/package.mk"
done
printf '<?xml version="1.0"?>\n<features>\n  <emulator name="retroarch" features="netplay">\n    <cores>\n    </cores>\n  </emulator>\n</features>\n' > "$B/packages/ui/emulationstation/config/common/es_features.cfg"
sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 > "$T/inst.out" 2>&1 || bad "the installer failed: $(tail -n 3 "$T/inst.out")"
[ -e "$B/packages/wayland/banana-wl" ] && bad "the installer put banana-wl in without BANANA_COMPOSITOR=banana-wl"
grep -q 'banana-wl' "$B/devices/SM8550/options" && bad "banana-wl listed without BANANA_COMPOSITOR=banana-wl"
BANANA_COMPOSITOR=banana-wl sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 > "$T/inst.out" 2>&1 || bad "the installer failed with banana-wl"
W=$B/packages/wayland/banana-wl
for f in package.mk sources/compositor sources/banana-wl/meson.build sources/banana-wl/banana-wl.c sources/banana-wl/pacing.c \
         system.d/sway.service.d/banana-wl.conf system.d/bananasway.service.d/banana-wl.conf; do
    [ -f "$W/$f" ] || bad "the installer didn't put $f in the package"
done
[ "$(grep -o 'banana-wl' "$B/devices/SM8550/options" | wc -l)" = 1 ] || bad "banana-wl not once in ADDITIONAL_PACKAGES: $(cat "$B/devices/SM8550/options")"
BANANA_COMPOSITOR=banana-wl sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 >/dev/null 2>&1
[ "$(grep -o 'banana-wl' "$B/devices/SM8550/options" | wc -l)" = 1 ] || bad "banana-wl twice in ADDITIONAL_PACKAGES after a second run"
sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 >/dev/null 2>&1
[ -e "$W" ] && bad "the package stayed after a run without BANANA_COMPOSITOR=banana-wl"
grep -q 'banana-wl' "$B/devices/SM8550/options" && bad "banana-wl stayed in ADDITIONAL_PACKAGES: $(cat "$B/devices/SM8550/options")"
grep -q 'banana-frontend' "$B/devices/SM8550/options" || bad "banana-frontend went from ADDITIONAL_PACKAGES"

# ---- the session (a built banana-wl, and its test window) ----
BWL=${BANANA_WL:-}
PR=${PROBE:-}
if [ -z "$BWL" ] || [ ! -x "$BWL" ] || [ -z "$PR" ] || [ ! -x "$PR" ] || ! command -v swaymsg >/dev/null || ! command -v jq >/dev/null; then
    echo "rocknix banana-wl: the session not tested (BANANA_WL, PROBE, swaymsg and jq: system/tests/banana-wl-test.sh runs it)"
    [ $fail = 0 ] && echo "rocknix banana-wl: all passed"
    exit $fail
fi
RT=$T/rt; RUN=$T/run
mkdir -p "$RT" "$RUN"; chmod 700 "$RT"
echo thor > "$RUN/board"
: > "$RUN/hw.conf"
# ROCKNIX's settings (system.cfg) and its get_setting, as 001-functions has them
cat > "$T/functions" <<EOF
get_setting() { sed -n "s/^\${1}=//p" "$T/settings" | tail -n 1; }
EOF
: > "$T/settings"
setting() { grep -v "^$1=" "$T/settings" > "$T/settings.new"; [ -n "$2" ] && echo "$1=$2" >> "$T/settings.new"; mv "$T/settings.new" "$T/settings"; }
# sway.sh's stand-in: says it ran (the real one starts sway with ROCKNIX's config)
printf '#!/bin/sh\necho "sway.sh $$" >> "%s/sway-started"\nexec sleep 300\n' "$T" > "$T/sway.sh"; chmod +x "$T/sway.sh"
SW=$RT/sway-ipc.0.sock
# the unit's start: its environment (sway.service's, ROCKNIX's 095-sway's) and the host's headless outputs, the Thor's
# panels' size (DSI-2 1920x1080 on top, DSI-1 a 1080x1240 portrait panel turned 90)
start_unit() {
    env XDG_RUNTIME_DIR="$RT" HOME="$T" WLR_CON=HEADLESS-1 WLR_CON_TRANSFORM=0 SDL_VIDEO_DISPLAY_PRIORITY=HEADLESS-1,HEADLESS-2 \
        WLR_BACKENDS="${1:-headless}" WLR_HEADLESS_OUTPUTS=2 WLR_RENDERER=pixman LIBSEAT_BACKEND=noop \
        BANANA_RUN="$RUN" BANANA_FUNCTIONS="$T/functions" BANANA_WL_BIN="$BWL" BANANA_SWAY_START="$T/sway.sh" \
        BANANA_WL_LOG="$T/banana-wl.log" BANANA_WL_ARGS="--mode HEADLESS-1=1920x1080 --mode HEADLESS-2=1080x1240" \
        bash "$CH" > "$T/unit.out" 2>&1 &
    UP=$!
    PIDS="$PIDS $UP"
}
# the unit's ExecStopPost, with what systemd says of how it ended
stopped() { env SERVICE_RESULT="$1" EXIT_CODE="$2" EXIT_STATUS="$3" BANANA_RUN="$RUN" BANANA_FUNCTIONS="$T/functions" bash "$CH" stopped 2>> "$T/stopped.log"; }
wait_up() { env XDG_RUNTIME_DIR="$RT" WAYLAND_DISPLAY=wayland-1 BANANA_RUN="$RUN" BANANA_WL_BIN="$BWL" bash "$CH" wait; }
ctl() { XDG_RUNTIME_DIR=$RT "$BWL" ctl "$@"; }
sm() { SWAYSOCK=$SW swaymsg "$@"; }
waitline() { i=0; while ! grep -qxF "$2" "$1" 2>/dev/null; do [ $i -ge 50 ] && return 1; sleep 0.1; i=$((i + 1)); done; }
# (a stand-in client: client <output file> [app_id=<id>] <title>[@<output>]...)
client() {
    out=$1; shift; app=
    case $1 in app_id=*) app=${1#app_id=}; shift ;; esac
    env WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR="$RT" ${app:+PROBE_APP_ID=$app} "$PR" --multi "$@" > "$T/$out" 2>&1 &
    CP=$!; PIDS="$PIDS $CP"
}

# the setting unset: sway (ROCKNIX as it ships)
start_unit
i=0; while [ ! -s "$T/sway-started" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$T/sway-started" ] && [ "$(cat "$RUN/compositor")" = sway ] || bad "the setting unset didn't start sway"
kill $UP; wait $UP 2>/dev/null; rm -f "$T/sway-started"

# banana.compositor = banana-wl: banana-wl, the outputs as on the Thor
setting banana.compositor banana-wl
start_unit
wait_up
[ "$(cat "$RUN/compositor")" = banana-wl ] || bad "the chooser didn't choose banana-wl: $(cat "$T/unit.out")"
ctl ping >/dev/null || bad "banana-wl doesn't answer: $(cat "$T/unit.out" "$T/banana-wl.log" 2>/dev/null | tail -5)"
ctl outputs | grep -q '^output HEADLESS-2 role=bottom x=340 y=1080 w=1240 h=1080 transform=90 .* power=on' ||
    bad "the bottom panel: $(ctl outputs | tr '\n' '|')"
[ -S "$SW" ] || bad "no sway-IPC socket at \$SWAYSOCK"
grep -q "banana-wl 0.2: wlroots" "$T/banana-wl.log" || bad "the log has no version line"
grep -q -- '--ignore-input 4660:22136:InputPlumber_Keyboard' "$T/unit.out" ||
    bad "the chooser didn't leave InputPlumber's keyboard out: $(cat "$T/unit.out")"
# start_banana.sh's swaymsg lines (through the bridge), then the menu's two windows
sm 'for_window [title="^(BananaDS|BananaFront|Activity|Store|Döda Kvarter)( Bottom)?$"] fullscreen enable' >/dev/null &&
    sm 'for_window [app_id="(?i)retroarch"] move window to output HEADLESS-1' >/dev/null &&
    sm 'for_window [app_id="(?i)(.*\.exe|foot)$"] move window to output HEADLESS-1, fullscreen enable' >/dev/null ||
    bad "start_banana.sh's rules"
SECOND=HEADLESS-2
[ "$(sm -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"$SECOND\") | .transform")" = 90 ] || bad "start_banana.sh's transform check"
sm "output $SECOND power on" >/dev/null || bad "start_banana.sh's power on"
[ "$(sm -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"$SECOND\") | .power")" = true ] || bad "start_banana.sh's power check"
sm 'input "0:0:bottom_touchscreen" events enabled' >/dev/null || bad "start_banana.sh's touchscreen line"
client menu "banana-ui top@HEADLESS-1" "banana-ui bottom@HEADLESS-1"
waitline "$T/menu" "window banana-ui top 1920x1080 fullscreen=1 output=HEADLESS-1" || bad "the menu's top window: $(cat "$T/menu")"
waitline "$T/menu" "window banana-ui bottom 1240x1080 fullscreen=1 output=HEADLESS-2" || bad "the menu's bottom window: $(cat "$T/menu")"
# a game started by runemu.sh: its scan-out scaling first (the focused output's mode and turn, scale), the game on top
eval "$(sm -t get_outputs | jq -r '
    (.[] | select(.focused == true) |
    "OUTPUT_W=\(.current_mode.width) OUTPUT_H=\(.current_mode.height) OUTPUT_TRANSFORM=\(.transform) OUTPUT_NAME=\(.name)"),
    (first(.[] | select(.focused != true and .active == true)) | "OUTPUT2_NAME=\(.name)")')"
[ "$OUTPUT_NAME $OUTPUT_W $OUTPUT_H $OUTPUT2_NAME" = "HEADLESS-1 1920 1080 HEADLESS-2" ] ||
    bad "runemu.sh's outputs: $OUTPUT_NAME $OUTPUT_W $OUTPUT_H $OUTPUT2_NAME"
sm output "$OUTPUT_NAME" scale 1.5 >/dev/null || bad "runemu.sh's scale"
client game app_id=retroarch "RetroArch@HEADLESS-2"
i=0; while ! grep -q '^window RetroArch 1280x720 fullscreen=1 ' "$T/game" && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
grep -q '^window RetroArch 1280x720 fullscreen=1 output=HEADLESS-1' "$T/game" || bad "the game under scan-out scaling: $(cat "$T/game")"
waitline "$T/game" "focus RetroArch" || bad "the game isn't focused"
# the screenshot hotkey, mako's focused app_id, the touchscreen keyboard's other output, Steam's seat lines
[ "$(sm -t get_tree | jq -r '.. | select(.type? == "con" and .focused == true) | "\(.rect.x),\(.rect.y) \(.rect.width)x\(.rect.height)"')" = "0,0 1280x720" ] ||
    bad "rocknix-screenshot's geometry"
[ "$(sm -t get_tree | jq -r '.. | select(.focused?) | .app_id')" = retroarch ] || bad "mako-notify's app_id"
[ "$(sm -t get_outputs -r | jq -r '.[] | select(.focused == false) | .name')" = HEADLESS-2 ] || bad "the touchscreen keyboard's output"
sm 'seat seat1 fallback true' >/dev/null && sm 'seat seat1 fallback false' >/dev/null || bad "Steam's seat lines"
# fake suspend (system.suspend.dpms), then the game's end (scanout_reset)
sm "output * power off" >/dev/null && [ "$(ctl outputs | grep -c 'power=off')" = 2 ] || bad "fake suspend's power off"
sm "output * power on" >/dev/null && [ "$(ctl outputs | grep -c 'power=on')" = 2 ] || bad "fake suspend's power on"
kill $CP; wait $CP 2>/dev/null
sm output "$OUTPUT_NAME" scale 1 >/dev/null || bad "scanout_reset's scale 1"
ctl outputs | grep -q '^output HEADLESS-1 role=top x=0 y=0 w=1920 h=1080 ' || bad "the top output after the game: $(ctl outputs | grep HEADLESS-1)"
# Steam: systemctl stop sway (SIGTERM; a stop, not a failure), then essway's start brings it back
kill -TERM $UP; wait $UP; rc=$?
[ $rc = 0 ] || bad "banana-wl's status after SIGTERM: $rc"
stopped success exited 0
[ -e "$RUN/compositor-fails" ] && bad "Steam's stop was counted as a failure"
start_unit
wait_up
[ "$(cat "$RUN/compositor")" = banana-wl ] && ctl ping >/dev/null || bad "banana-wl didn't come back after Steam"
# the fall-back: killed (kill -9), and unable to come up (status 125): the third failure gives sway
kill -KILL $UP; wait $UP 2>/dev/null
stopped signal killed KILL
[ "$(cat "$RUN/compositor-fails" 2>/dev/null)" = 1 ] || bad "a SIGKILL not counted"
start_unit
wait_up
ctl ping >/dev/null || bad "banana-wl didn't come up after the first failure"
kill -KILL $UP; wait $UP 2>/dev/null
stopped signal killed KILL
start_unit bogus
wait $UP; rc=$?
[ $rc = 125 ] || bad "a compositor that can't come up: status $rc (want 125)"
stopped exit-code exited 125
[ "$(cat "$RUN/compositor-fails" 2>/dev/null)" = 3 ] || bad "three failures counted as $(cat "$RUN/compositor-fails" 2>/dev/null)"
rm -f "$T/sway-started"
start_unit
i=0; while [ ! -s "$T/sway-started" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$T/sway-started" ] && [ "$(cat "$RUN/compositor")" = sway ] || bad "no sway after 3 failures: $(cat "$RUN/compositor")"
grep -q 'failed 3 times' "$T/unit.out" || bad "the fall-back isn't said: $(cat "$T/unit.out")"
kill $UP; wait $UP 2>/dev/null
stopped signal killed TERM
[ "$(cat "$RUN/compositor-fails")" = 3 ] || bad "sway's end counted as banana-wl's"
# sway too for EmulationStation, and on another handheld
rm -f "$RUN/compositor-fails" "$T/sway-started"
setting banana.frontend 0
start_unit
i=0; while [ ! -s "$T/sway-started" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(cat "$RUN/compositor")" = sway ] || bad "EmulationStation didn't get sway"
kill $UP; wait $UP 2>/dev/null
setting banana.frontend ""
echo rgds > "$RUN/board"
rm -f "$T/sway-started"
start_unit
i=0; while [ ! -s "$T/sway-started" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
[ "$(cat "$RUN/compositor")" = sway ] || bad "another handheld didn't get sway"
kill $UP; wait $UP 2>/dev/null
pgrep -f "$BWL --session" >/dev/null && bad "a banana-wl was left running"
[ $fail = 0 ] && echo "rocknix banana-wl: all passed"
exit $fail
