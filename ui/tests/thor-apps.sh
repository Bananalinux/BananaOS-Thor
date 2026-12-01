# The quick menu's Running tile on the AYN Thor (sourced by run.sh after setup-thor.sh: ts_run, ts_check, ts_not and $TS
# are its): the programs in the background (Discord while a game is played) listed in a dropdown from the tile with 0, 1
# and 3 running, its actions handed to the apps tool (the real one, usr/libexec/banana/apps, with stand-ins for swaymsg
# and systemd-run: tests/apps-test.sh's), the list the same after the menu starts again, and a background system's
# entry started through the tool instead of as a game. The PNGs are $OUT/thor-st-apps*-bot.png
TA=$TS/apps
rm -rf "$TA"; mkdir -p "$TA/bin" "$TA/cg/system.slice" "$TA/run" "$TA/data/logs" "$TA/roms/discord"
cat > "$TA/bin/swaymsg" <<EOF
#!/bin/sh
if [ "\$1" = -t ]; then
    [ "\$2" = get_tree ] && cat "$TA/tree.json" 2>/dev/null
    [ "\$2" = get_outputs ] && echo '[{"name": "DSI-2", "current_workspace": "1"}, {"name": "DSI-1", "current_workspace": "2"}]'
    exit 0
fi
echo "\$*" >> "$TA/sway.log"
EOF
cat > "$TA/bin/systemd-run" <<EOF
#!/bin/sh
echo "\$* BANANA_APP=\$BANANA_APP" >> "$TA/run.log"
unit=
while [ \$# -gt 0 ] && [ "\$1" != -- ]; do case \$1 in --unit=*) unit=\${1#--unit=} ;; esac; shift; done
shift
rm -rf "$TA/cg/system.slice/\$unit.scope"; mkdir -p "$TA/cg/system.slice/\$unit.scope"
"\$@" &
echo \$! >> "$TA/cg/system.slice/\$unit.scope/cgroup.procs"
wait
EOF
# BANANA_APPS: the real tool in the stand-ins' world
cat > "$TA/apps" <<EOF
#!/bin/sh
export BANANA_APPS_BIN="$TA/bin" BANANA_CGROUP_ROOT="$TA/cg" BANANA_APPS_RUN="$TA/run" BANANA_DATA="$TA/data" BANANA_TOP=DSI-2 BANANA_BOTTOM_OUTPUT=DSI-1 BANANA_APPS_GRACE=1 BANANA_APPS_WAIT=0
exec sh "$HERE/../system/rootfs/usr/libexec/banana/apps" "\$@"
EOF
chmod +x "$TA/bin/swaymsg" "$TA/bin/systemd-run" "$TA/apps"
# tree "<con> <pid> <output> <workspace> <fullscreen>" ...: sway's tree with those views (all visible but those on
# banana-hidden, the apps tool's hidden workspace, and in the scratchpad)
ta_tree() {
    python3 -I - "$@" > "$TA/tree.json" <<'PY'
import json, sys
outs = {}
for v in sys.argv[1:]:
    con, pid, out, ws, fs = v.split()
    outs.setdefault(out, {}).setdefault(ws, []).append({"type": "con", "id": int(con), "pid": int(pid), "fullscreen_mode": int(fs),
        "visible": ws not in ("__i3_scratch", "banana-hidden"), "nodes": [], "floating_nodes": []})
print(json.dumps({"type": "root", "nodes": [{"type": "output", "name": o, "nodes": [{"type": "workspace", "name": w,
    "nodes": vs if w != "__i3_scratch" else [], "floating_nodes": vs if w == "__i3_scratch" else []} for w, vs in ws.items()]} for o, ws in outs.items()]}))
PY
}
# (a live one: the stand-in makes the group anew at each start, a dead one's file may still be there a moment)
ta_pid() { p=$(head -n 1 "$TA/cg/system.slice/banana-app-$1.scope/cgroup.procs" 2>/dev/null); [ -n "$p" ] && kill -0 "$p" 2>/dev/null && echo "$p"; }
ta_wait() { i=0; while [ -z "$(ta_pid "$1")" ] && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done; }
ta_run() { n=$1; s=$2; shift 2; ts_run "$n" "$s" BANANA_SYSSTAT="$TS/sysstat" BANANA_APPS="$TA/apps" "$@"; }
# the quick menu in the menu: the sliders (3), then Game mode and Running (4); down from the last slider is Game mode,
# right of it Running, and A drops its list
TA_OPEN="home 0; quick; press down; press down; press down; press right; quickstate; press a; sleep 0; wait 600"

# 0 running: the tile says Nothing, the dropdown says so too; B takes it back up and the quick menu stays
ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1"
ta_run apps0 "$TA_OPEN; quickstate; running; shot apps0; press b; quickstate; wait 400; running; quickstate"
ts_check apps0 "quickstate: sel=4 .* perf= running=0 "
ts_check apps0 "quickstate: sel=4 .* running=0 .* drop=0:0$"
ts_check apps0 "running: open sel=0 act=0$"
ts_check apps0 "running: closed "
ts_check apps0 "quickstate: sel=4 .* running=0 .*power$"
# (no Running tile without the tool's world: a Thor not under sway)
ts_run apps-off "home 0; quick; quickstate" BANANA_SYSSTAT="$TS/sysstat"
ts_not apps-off "running="

# 1 running, on the top screen: listed with its place; opened on it, the action the other screen; A there hides the quick
# menu (APP_SWITCH) and the tool moves it to the bottom output, full screen and focused; the screen is kept for its
# next start
"$TA/apps" start discord Discord "" top "exec sleep 300"
ta_wait discord; D=$(ta_pid discord)
ta_tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
: > "$TA/sway.log"
ta_run apps1 "$TA_OPEN; running; shot apps1; quickstate; press a; quickstate"
ts_check apps1 "quickstate: sel=4 .* running=1 "
ts_check apps1 "running: open sel=0 act=1 | discord:Discord:top$"
ts_check apps1 "press a: settings closed"
ts_check apps1 "app command: .* show 'discord' 'bottom'"
ts_check apps1 "quickstate: closed"
grep -qx "\[con_id=20\] move window to output DSI-1" "$TA/sway.log" && grep -qx "\[con_id=20\] fullscreen enable, focus" "$TA/sway.log" ||
    { echo "FAIL thor apps: Bottom didn't move discord: $(tr '\n' '|' < "$TA/sway.log")"; fail=1; }
grep -q '^app_screen.discord = bottom$' "$TS/data/settings.conf" || { echo "FAIL thor apps: the screen picked wasn't kept"; fail=1; }

# 3 running: discord on the bottom, radio hidden, notes with no window yet; Hide on discord (left, left: act 2 is Hide)
"$TA/apps" start radio "Radio app" "" top "exec sleep 300"
"$TA/apps" start notes Notes "" top "trap 'sleep 1; exit 0' TERM; sleep 300 & wait"
ta_wait radio; ta_wait notes; R=$(ta_pid radio); N=$(ta_pid notes)
ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 0" "20 $D DSI-1 2 1" "21 $R DSI-2 banana-hidden 1"
: > "$TA/sway.log"
ta_run apps3 "appmask; $TA_OPEN; running; shot apps3; press right; press right; quickstate; press a; quickstate"
ts_check apps3 "quickstate: sel=4 .* running=3 "
# (Discord shown on the bottom: covered there; an app not hidden: both screens left to the apps, the menu's windows
# not made full screen over them - the device's "Legcord behind the menu's top window, No window" of 2026-11-19)
ts_check apps3 "appmask: shown 2 active 3$"
ts_check apps3 "running: open sel=0 act=0 | discord:Discord:bottom | notes:Notes:starting | radio:Radio app:hidden$"
ts_check apps3 "drop=0:2$"
ts_check apps3 "app command: .* hide 'discord'"
grep -qx "\[con_id=20\] move container to workspace banana-hidden" "$TA/sway.log" || { echo "FAIL thor apps: Hide: $(tr '\n' '|' < "$TA/sway.log")"; fail=1; }
# the list read again by a menu started again: the same three (the registry is the tool's, not the menu's)
ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1" "20 $D DSI-2 banana-hidden 1" "21 $R DSI-2 banana-hidden 1"
ta_run apps-restart "home 0; running; appmask"
ts_check apps-restart "running: closed sel=0 act=0 | discord:Discord:hidden | notes:Notes:starting | radio:Radio app:hidden$"
ts_check apps-restart "appmask: shown 0 active 3$"
# Close on notes: down twice to it, right to Close (act 3: the first press arms it, the second closes; the list keeps
# it as Closing until the tool has ended it); a touch outside the dropdown takes it back up
ta_run apps-close "$TA_OPEN; press down; press right; press right; press right; quickstate; press a; quickstate; shot apps-armed; press a; running; sleep 3000; running; touch 1 320 470; wait 400; quickstate"
ts_check apps-close "drop=1:3$"
ts_check apps-close "drop=1:3:armed$"
ts_check apps-close "quick menu: close notes"
ts_check apps-close "running: open sel=1 act=3 | discord:Discord:hidden | notes:Notes:closing | radio:Radio app:hidden$"
ts_check apps-close "running: open sel=1 act=3 | discord:Discord:hidden | radio:Radio app:hidden$"
kill -0 "$N" 2>/dev/null && { echo "FAIL thor apps: Close left notes running"; fail=1; }

# a background system's entry (systems.conf background = yes): through the tool, the menu staying up; picked again it is
# shown, not started twice
printf '#!/bin/sh\necho "$BANANA_APP $BANANA_SYSTEM $*" >> "%s/launched"\nexec sleep 300\n' "$TA" > "$TA/fake-discord"; chmod +x "$TA/fake-discord"
: > "$TA/roms/discord/Discord.app"
printf '[discord]\nname = Discord\nfolder = %s/roms/discord\next = app\nrun = %s/fake-discord %%ROM%%\nbackground = yes\nalways = yes\n' "$TA" "$TA" > "$TA/systems.conf"
"$TA/apps" close discord
ta_bg() {
    env BANANA_BOARD=thor BANANA_APPS="$TA/apps" BANANA_RUN="$TS/run" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 "$HERE/banana-ui" --headless "$OUT/thor-apps-bg-" \
        --size 640x480 --assets "$HERE/assets/rnds" --systems "$TA/systems.conf" --roms "$TA/roms" --data "$TA/data" --script "$1" 2> "$OUT/thor-apps-bg-$2.log" ||
        { echo "FAIL thor apps: banana-ui exited $? (background launch $2)"; fail=1; }
}
echo "setup 2" > "$TA/data/setup-done"
: > "$TA/run.log"
ta_bg "lib 0 0; press a; press a; sleep 300; running" 1
grep -q "launch 0: background app: .* start 'discord' 'Discord' .* 'top' " "$OUT/thor-apps-bg-1.log" || { echo "FAIL thor apps: not started in the background: $(grep -m2 'launch' "$OUT/thor-apps-bg-1.log")"; fail=1; }
grep -q "BANANA_APP=discord" "$TA/run.log" && grep -q -- "--unit=banana-app-discord --slice=system.slice" "$TA/run.log" || { echo "FAIL thor apps: the scope: $(tail -n 2 "$TA/run.log")"; fail=1; }
ta_wait discord; i=0; while [ ! -s "$TA/launched" ] && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done
grep -q "^discord discord $TA/roms/discord/Discord.app$" "$TA/launched" 2>/dev/null || { echo "FAIL thor apps: the app's start: $(cat "$TA/launched" 2>/dev/null)"; fail=1; }
D=$(ta_pid discord)
ta_tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
: > "$TA/sway.log"
echo "app_screen.discord = bottom" >> "$TA/data/settings.conf"
ta_bg "lib 0 0; press a; press a; wait 300; running" 2
[ "$(grep -c 'banana-app-discord' "$TA/run.log")" = 1 ] || { echo "FAIL thor apps: started twice: $(cat "$TA/run.log")"; fail=1; }
grep -qx "\[con_id=20\] fullscreen enable, focus" "$TA/sway.log" || { echo "FAIL thor apps: picked again, not shown: $(tr '\n' '|' < "$TA/sway.log")"; fail=1; }
# (the screen kept from the Running list: bottom, as picked above)
grep -q "launch 0: background app: .* 'bottom' " "$OUT/thor-apps-bg-2.log" || { echo "FAIL thor apps: the screen kept for the start: $(grep -m1 'background app' "$OUT/thor-apps-bg-2.log")"; fail=1; }
for a in discord radio; do "$TA/apps" close "$a"; done
# the dropdown's way down and back up (the quick menu's sheet curves, sheet.h): part way out of the tile at 40 ms, past
# its place at 160 ms (the spring), all there at 600; B: on its way back (closing), then gone and the board as it was
# (sleep 0: an update at the press's time, as the device's loop makes one before it draws: the way's start)
ta_run apps-anim "home 0; quick; press down; press down; press down; press right; shot anim0; press a; sleep 0; wait 40; shot anim1; wait 120; shot anim2; wait 440; shot anim3; \
    press b; sleep 0; wait 100; quickstate; shot anim4; wait 300; quickstate; shot anim5"
ts_check apps-anim "drop=closing$"
ts_check apps-anim "quickstate: sel=4 .* running=0 .*power$"
if command -v compare >/dev/null 2>&1; then
    # (each frame of the way different from the next; the board after the way back the board before it)
    for f in "anim0 anim1" "anim1 anim2" "anim2 anim3" "anim3 anim4"; do
        set -- $f
        cmp -s "$OUT/thor-st-$1-bot.png" "$OUT/thor-st-$2-bot.png" && { echo "FAIL thor apps: the dropdown didn't move between $1 and $2"; fail=1; }
    done
    [ "$(compare -metric AE "$OUT/thor-st-anim0-bot.png" "$OUT/thor-st-anim5-bot.png" null: 2>&1 | cut -d' ' -f1)" = 0 ] ||
        { echo "FAIL thor apps: the board after the dropdown went back up isn't the board before it"; fail=1; }
fi

# the menu under an app (the owner: "the screensaver is running behind the keyboard"): Discord shown on the top screen
# covers the menu, which goes quiet (cover: on: no video, no screensaver) and whose idle timers don't count (no dim, no
# sleep however long); the quick menu uncovers it while it is up and it is covered again after; hidden, the timers count
"$TA/apps" start discord Discord "" top "exec sleep 300"
ta_wait discord; D=$(ta_pid discord)
sed -i '/^idle_\(dim\|sleep\)_minutes *=/d' "$TS/data/settings.conf"; printf 'idle_dim_minutes = 1\nidle_sleep_minutes = 5\n' >> "$TS/data/settings.conf"
ta_tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
ta_run cover "home 0; idleconf; idle 1000; idle 400000; quick; quickstate; press b; idle 1000; idle 400000" BANANA_ROCKNIX=1 BANANA_BACKLIGHT_TOOL=/bin/true
ts_check cover "cover: on (quiet)"
[ "$(grep -c 'cover: ' "$OUT/thor-st-cover.log")" = 3 ] && [ "$(grep 'cover: ' "$OUT/thor-st-cover.log" | sed 's/.*cover: //' | tr '\n' ' ')" = "on (quiet) off on (quiet) " ] ||
    { echo "FAIL thor apps: covered, the quick menu over it, covered again: $(grep 'cover: ' "$OUT/thor-st-cover.log" | tr '\n' ' ')"; fail=1; }
ts_not cover "idle: "
ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1" "20 $D DSI-2 banana-hidden 1"
ta_run uncover "home 0; appmask; idleconf; idle 1000; idle 400000" BANANA_ROCKNIX=1 BANANA_BACKLIGHT_TOOL=/bin/true
ts_not uncover "cover: "
ts_check uncover "appmask: shown 0 active 0$"
# behind the menu's window (a game's end brought it back full screen over Discord): not covering it, but left alone
ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1" "20 $D DSI-2 1 0"
ta_run behind "home 0; appmask"
ts_check behind "appmask: shown 0 active 3$"
ts_not behind "cover: "
ts_check uncover "idle: sleep"
# awake again (Discord hidden while the menu is covered: the list changes under it): the next frame is drawn whole and
# handed over whole on both screens - a window's surface made again under the app held Discord's pixels on the device
ta_tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
( sleep 1; ta_tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1" "20 $D DSI-2 banana-hidden 1" ) &
ta_run wake "home 0; wait 1000; shot w0; damage; damage; sleep 1800; running; damage; shot w1"
wait
ts_check wake "cover: on (quiet)"
ts_check wake "cover: off"
# (taken once while covered, nothing is left: the second look is empty; the look after the wake is all of both)
[ "$(grep 'damage: ' "$OUT/thor-st-wake.log" | sed 's/.*damage: //' | sed -n 2p)" = "top 0 0 0 0 bottom 0 0 0 0" ] &&
[ "$(grep 'damage: ' "$OUT/thor-st-wake.log" | sed 's/.*damage: //' | sed -n 3p)" = "top 0 0 1920 1080 bottom 0 0 1240 1080" ] ||
    { echo "FAIL thor apps: the first frame after the wake isn't whole: $(grep 'damage: ' "$OUT/thor-st-wake.log" | tr '\n' ' ')"; fail=1; }
if command -v compare >/dev/null 2>&1; then
    # (and what it draws is the menu: the frame after the wake the same as a menu never covered - below the status bar,
    # whose clock may have turned a minute between the two runs)
    ta_run never "home 0; wait 1000; shot n1" BANANA_APPS=
    for sc in top bot; do
        for f in w1 n1; do convert "$OUT/thor-st-$f-$sc.png" -crop +0+120 +repage "$OUT/thor-st-$f-$sc-body.png" 2>/dev/null; done
        [ "$(compare -metric AE "$OUT/thor-st-w1-$sc-body.png" "$OUT/thor-st-n1-$sc-body.png" null: 2>&1 | cut -d' ' -f1)" = 0 ] ||
            { echo "FAIL thor apps: the $sc screen after the wake isn't the menu's own picture"; fail=1; }
    done
fi
sed -i '/^idle_\(dim\|sleep\)_minutes *=/d' "$TS/data/settings.conf"
"$TA/apps" close discord

# no game launch animation for a background app (Thor OLED, the launch animation on by default): through the tool at
# once, no "launchfx:" (neither the animation nor the fade a theme without the case gets)
TA2=$TA/fx; rm -rf "$TA2"; mkdir -p "$TA2"; cp -r "$TA/data" "$TA2/data"; sed -i '/^theme *=\|^launch_animation *=/d' "$TA2/data/settings.conf"
echo "theme = user:thor-oled" >> "$TA2/data/settings.conf"
env BANANA_BOARD=thor BANANA_APPS="$TA/apps" BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_RUN="$TS/run" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
    "$HERE/banana-ui" --headless "$OUT/thor-apps-fx-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --splash "$HERE/assets/splash" \
    --banana "$HERE/assets/banana" --systems "$TA/systems.conf" --roms "$TA/roms" --data "$TA2/data" \
    --script "lib discord 0; wait 1200; press a; wait 300; press a; wait 1500; running" 2> "$OUT/thor-apps-fx.log" || { echo "FAIL thor apps: banana-ui exited $? (launch animation)"; fail=1; }
grep -q "launch 0: background app: " "$OUT/thor-apps-fx.log" || { echo "FAIL thor apps: Thor OLED: not started in the background: $(grep -m3 'launch' "$OUT/thor-apps-fx.log" | tr '\n' ' ')"; fail=1; }
grep -q "launchfx:" "$OUT/thor-apps-fx.log" && { echo "FAIL thor apps: the game launch animation (or its fade) for a background app: $(grep -m1 launchfx: "$OUT/thor-apps-fx.log")"; fail=1; }
"$TA/apps" close discord
