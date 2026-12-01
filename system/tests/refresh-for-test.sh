#!/bin/sh
# usr/libexec/banana/refresh-for: the top screen's rate for a game (the game's own in per-game-refresh.conf, else
# refresh.<system> in settings.conf, else nothing), the output's mode at that rate from a made-up /sys, and under a
# stand-in swaymsg (ROCKNIX's sway) the output set to it with the mode it had printed, and put back.
#   sh system/tests/refresh-for-test.sh
cd "$(dirname "$0")/../.." || exit 1
RF=$PWD/system/rootfs/usr/libexec/banana/refresh-for
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
SH=sh; command -v busybox >/dev/null && SH="busybox ash"
mkdir -p "$T/data" "$T/sys/class/drm/card0-DSI-2" "$T/bin"
printf '1080x1920\n1080x1920\n' > "$T/sys/class/drm/card0-DSI-2/modes"
rf() { env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_SYS="$T/sys" $SH "$RF" "$@"; }

check "$(rf gba /roms/gba/a.gba)" 60 "nothing chosen: 60 Hz, the games' own (2026-12-01: 120 Hz made them judder)"
check "$(rf nds /roms/nds/a.nds)" "" "nothing chosen, the DS: BananaDS's own mode"
check "$(rf windows /roms/windows/a.pc)" "" "nothing chosen, a PC game: left as it is"
printf 'theme = x\nrefresh.gba = 120\nrefresh.nes = 75\n' > "$T/data/settings.conf"
check "$(rf gba /roms/gba/a.gba)" 120 "the system's"
check "$(rf nes /roms/nes/a.nes)" "" "a rate the panel hasn't: nothing"
printf 'b.gba = 120\na.gba = 60\n' > "$T/data/per-game-refresh.conf"
check "$(rf gba /roms/gba/a.gba)" 60 "the game's own over the system's"
check "$(rf gba "/roms/gba/b.gba")" 120 "another game's own"
check "$(rf mode DSI-2 120)" "1080x1920@120Hz" "the output's mode at that rate"
check "$(rf mode DSI-9 120)" "" "an output with no modes: nothing"
# ROCKNIX's sway (a stand-in swaymsg that logs its orders and says the top output runs at the rate it was last set
# to, 60 Hz at first)
echo 60.000 > "$T/hz"
cat > "$T/bin/swaymsg" <<EOF2
#!/bin/sh
if [ "\$1" = -t ]; then printf "Output DSI-1 x\\n  Current mode: 1080x1240 @ 60.000 Hz\\nOutput DSI-2 x\\n  Current mode: 1080x1920 @ %s Hz\\n" "\$(cat "$T/hz")"
else echo "\$*" >> "$T/sway.log"; echo "\$*" | sed -n 's/.*@\\([0-9.]*\\)Hz\$/\\1/p' | awk '{ printf "%.3f\\n", \$1 }' > "$T/hz.new" && [ -s "$T/hz.new" ] && mv "$T/hz.new" "$T/hz"; fi
EOF2
chmod +x "$T/bin/swaymsg"
was=$(rf sway gba /roms/gba/b.gba DSI-2)
check "$was" "1080x1920@60.000Hz" "sway: the mode it had, for after"
check "$(cat "$T/sway.log" 2>/dev/null)" "output DSI-2 mode 1080x1920@120Hz" "sway: the output set to the game's 120"
rm -f "$T/sway.log"
rf sway-back DSI-2 "$was"
check "$(cat "$T/sway.log" 2>/dev/null)" "output DSI-2 mode 1080x1920@60.000Hz" "sway-back: put back"
rm -f "$T/sway.log"
check "$(rf sway gba /roms/gba/a.gba DSI-2)" "" "sway: at the rate already, nothing done"
check "$(cat "$T/sway.log" 2>/dev/null)" "" "...and no order sent"
# a rate sway reports a little off (119.998 for the panel's 120): the same rate, no modeset (each one is a risk on the
# Thor's command-mode top panel)
printf '#!/bin/sh\nif [ "$1" = -t ]; then printf "Output DSI-2 x\\n  Current mode: 1080x1920 @ 119.998 Hz\\n"; else echo "$*" >> "%s/sway.log"; fi\n' "$T" > "$T/bin/swaymsg"
check "$(rf sway gba /roms/gba/b.gba DSI-2)" "" "sway: 119.998 Hz is the game's 120, nothing done"
check "$(cat "$T/sway.log" 2>/dev/null)" "" "...and no order sent"
# sway-back with the output at that rate already (runemu.sh put it back): no order
rf sway-back DSI-2 "1080x1920@120.000Hz"
check "$(cat "$T/sway.log" 2>/dev/null)" "" "sway-back: at the rate already, no order"
# the kernel has logged a display fault (the Thor's top-panel wedge: frame done timeout, tx failed): no modeset at
# all, the panel left as it is
printf '#!/bin/sh\nif [ "$1" = -t ]; then printf "Output DSI-2 x\\n  Current mode: 1080x1920 @ 60.000 Hz\\n"; else echo "$*" >> "%s/sway.log"; fi\n' "$T" > "$T/bin/swaymsg"
printf '#!/bin/sh\necho "[  12.3] [drm:dpu_encoder_frame_done_timeout:2529] [dpu error]enc38 frame done timeout"\n' > "$T/bin/fake-dmesg"; chmod +x "$T/bin/fake-dmesg"
check "$(env BANANA_DMESG="$T/bin/fake-dmesg" PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_SYS="$T/sys" $SH "$RF" sway gba /roms/gba/b.gba DSI-2 2>/dev/null)" "" "sway: a display fault logged, nothing done"
check "$(cat "$T/sway.log" 2>/dev/null)" "" "...and no order sent"
printf '#!/bin/sh\necho "[  1.0] all fine"\n' > "$T/bin/fake-dmesg"
check "$(env BANANA_DMESG="$T/bin/fake-dmesg" PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_SYS="$T/sys" $SH "$RF" sway gba /roms/gba/b.gba DSI-2)" "1080x1920@60.000Hz" "sway: a clean kernel log, the modeset made"
rm -f "$T/sway.log"
# run-wayland (BananaOS's own image): sway's configuration sets the top output's mode at the game's rate (a stand-in
# compositor that ends at once: only the file it was given is looked at)
mkdir -p "$T/lx" "$T/run"; cp "$RF" "$T/lx/refresh-for"
printf '#!/bin/sh
exit 0
' > "$T/bin/fake-sway"; chmod +x "$T/bin/fake-sway"
env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_SYS="$T/sys" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lx" BANANA_SWAY="$T/bin/fake-sway" \
    BANANA_WL_OUTPUTS="DSI-2 DSI-1" BANANA_HW_CONF=/nonexistent BANANA_SYSTEM=gba BANANA_ROM=/roms/gba/b.gba \
    timeout 20 sh system/rootfs/usr/libexec/banana/run-wayland -- /bin/true >/dev/null 2>&1
check "$(grep '^output DSI-2 mode' "$T/run/wl/sway.conf" 2>/dev/null)" "output DSI-2 mode 1080x1920@120Hz" "run-wayland: the top output at the game's rate"
env PATH="$T/bin:$PATH" BANANA_DATA="$T/data" BANANA_SYS="$T/sys" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lx" BANANA_SWAY="$T/bin/fake-sway" \
    BANANA_WL_OUTPUTS="DSI-2 DSI-1" BANANA_HW_CONF=/nonexistent BANANA_SYSTEM=snes BANANA_ROM=/roms/snes/c.sfc \
    timeout 20 sh system/rootfs/usr/libexec/banana/run-wayland -- /bin/true >/dev/null 2>&1
check "$(grep '^output DSI-2 mode' "$T/run/wl/sway.conf" 2>/dev/null)" "output DSI-2 mode 1080x1920@60Hz" "run-wayland: no rate chosen: 60 Hz (the games' own)"
echo "refresh-for-test: $passed passed, $failed failed"
[ $failed = 0 ]
