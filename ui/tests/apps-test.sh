#!/bin/sh
# The background apps' tool (usr/libexec/banana/apps): the scope each one runs in, the list the quick menu's Running
# tile shows (0, 1 and 3 apps), and the sway and signal work behind its Show / Hide / Close, against stand-ins for
# swaymsg and systemd-run (BANANA_APPS_BIN) and a made-up cgroup tree (BANANA_CGROUP_ROOT). The programs are real
# processes (sleep), so the closing is real too. Run by run.sh; alone: sh ui/tests/apps-test.sh [out dir]
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-${OUT:-$HERE/tests/out}}
T=$OUT/apps-test
APPS=$HERE/../system/rootfs/usr/libexec/banana/apps
rm -rf "$T"; mkdir -p "$T/bin" "$T/cg/system.slice" "$T/run" "$T/data/logs"
fail=0
bad() { echo "FAIL apps: $*"; fail=1; }

# swaymsg: each command into sway.log; get_tree is tree.json (written by tree below)
cat > "$T/bin/swaymsg" <<EOF
#!/bin/sh
if [ "\$1" = -t ]; then
    [ "\$2" = get_tree ] && cat "$T/tree.json" 2>/dev/null
    [ "\$2" = get_outputs ] && echo '[{"name": "DSI-2", "current_workspace": "1"}, {"name": "DSI-1", "current_workspace": "2"}]'
    exit 0
fi
echo "\$*" >> "$T/sway.log"
echo "\$*" >> "$T/sway-all.log"
EOF
# systemd-run --scope ... --unit=<u> ... -- <command>: the command in the background, its pid in the made-up group;
# the arguments into run.log
cat > "$T/bin/systemd-run" <<EOF
#!/bin/sh
echo "\$* BANANA_APP=\$BANANA_APP" >> "$T/run.log"
unit=
while [ \$# -gt 0 ] && [ "\$1" != -- ]; do case \$1 in --unit=*) unit=\${1#--unit=} ;; esac; shift; done
shift
rm -rf "$T/cg/system.slice/\$unit.scope"; mkdir -p "$T/cg/system.slice/\$unit.scope"
"\$@" &
echo \$! >> "$T/cg/system.slice/\$unit.scope/cgroup.procs"
: > "$T/cg/system.slice/\$unit.scope/cgroup.kill"
wait
EOF
chmod +x "$T/bin/swaymsg" "$T/bin/systemd-run"
# tree "<con> <pid> <output> <workspace> <fullscreen>" ...: sway's tree with those views
tree() {
    python3 -I - "$@" > "$T/tree.json" <<'PY'
import json, sys
outs = {}
for v in sys.argv[1:]:
    con, pid, out, ws, fs = v.split()
    w = outs.setdefault(out, {}).setdefault(ws, [])
    w.append({"type": "con", "id": int(con), "pid": int(pid), "fullscreen_mode": int(fs), "nodes": [], "floating_nodes": [],
              "visible": ws not in ("__i3_scratch", "banana-hidden")})
nodes = [{"type": "output", "name": o, "nodes": [{"type": "workspace", "name": w, "nodes": vs if w != "__i3_scratch" else [],
          "floating_nodes": vs if w == "__i3_scratch" else []} for w, vs in ws.items()]} for o, ws in outs.items()]
print(json.dumps({"type": "root", "id": 1, "nodes": nodes}))
PY
}
apps() { env BANANA_APPS_BIN="$T/bin" BANANA_CGROUP_ROOT="$T/cg" BANANA_APPS_RUN="$T/run" BANANA_DATA="$T/data" \
    BANANA_TOP=DSI-2 BANANA_BOTTOM_OUTPUT=DSI-1 BANANA_APPS_GRACE=1 BANANA_APPS_WAIT=${WAIT:-0} sh "$APPS" "$@"; }
pid_of() { head -n 1 "$T/cg/system.slice/banana-app-$1.scope/cgroup.procs" 2>/dev/null; }
wait_for() { i=0; while [ ! -s "$1" ] && [ $i -lt 40 ]; do sleep 0.05; i=$((i + 1)); done; }

sh -n "$APPS" || bad "the tool isn't valid sh"
command -v busybox >/dev/null 2>&1 && { busybox sh -n "$APPS" || bad "the tool isn't valid busybox sh"; }

# nothing started: an empty list
tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1"
[ -z "$(apps list)" ] || bad "a list with nothing started: $(apps list)"

# start: a scope named for the app in system.slice (not games.slice, which the Thor button freezes), BANANA_APP given
apps start Discord Discord /icons/discord.png top "echo \$BANANA_APP > '$T/started'; exec sleep 300"
wait_for "$T/started"
grep -q -- "--scope .*--unit=banana-app-discord --slice=system.slice .*-- /bin/sh -c" "$T/run.log" || bad "systemd-run: $(cat "$T/run.log")"
grep -q "games.slice" "$T/run.log" && bad "an app in games.slice"
[ "$(cat "$T/started" 2>/dev/null)" = discord ] || bad "BANANA_APP not given: $(cat "$T/started" 2>/dev/null)"
D=$(pid_of discord)
[ -n "$D" ] && kill -0 "$D" 2>/dev/null || bad "discord isn't running"
# (the menu's top window was full screen there: kept to put back)
[ "$(cat "$T/run/discord/restore.DSI-2" 2>/dev/null)" = 7 ] || bad "the view to put back: $(cat "$T/run/discord/restore.DSI-2" 2>/dev/null)"
# 1 app: starting (no window), then on the top screen
apps list > "$T/list1a"
[ "$(cat "$T/list1a")" = "discord	Discord	/icons/discord.png	starting	1" ] || bad "the list as it starts: $(cat "$T/list1a")"
tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
[ "$(apps list)" = "discord	Discord	/icons/discord.png	top	1" ] || bad "1 app: $(apps list)"
# under another full screen window there (the menu's, back after a game): behind, not shown
tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 1" "20 $D DSI-2 1 0"
[ "$(apps list | cut -f4)" = behind ] || bad "under the menu's window: $(apps list)"
tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
# debug: the app's processes and its window as matched
apps debug | grep -q "^  window 20 $D DSI-2 1 1 1$" || bad "debug: $(apps debug | tr '\n' '|')"
# started again: not a second one, shown instead
: > "$T/sway.log"
apps start discord Discord "" bottom "exec sleep 300"
[ "$(grep -c banana-app-discord "$T/run.log")" = 1 ] || bad "started twice: $(cat "$T/run.log")"
grep -qx "\[con_id=20\] move window to output DSI-1" "$T/sway.log" || bad "started again: not shown ($(cat "$T/sway.log"))"

# 3 apps, each with its place
apps start radio "Radio app" "" top "exec sleep 300"
apps start notes Notes "" top "exec sleep 300"
wait_for "$T/cg/system.slice/banana-app-notes.scope/cgroup.procs"; wait_for "$T/cg/system.slice/banana-app-radio.scope/cgroup.procs"
R=$(pid_of radio); N=$(pid_of notes)
tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 0" "20 $D DSI-1 2 1" "21 $R DSI-2 banana-hidden 1"
apps list > "$T/list3"
[ "$(wc -l < "$T/list3")" = 3 ] || bad "3 apps: $(cat "$T/list3")"
grep -qx "discord	Discord		bottom	1" "$T/list3" || grep -qx "discord	Discord	/icons/discord.png	bottom	1" "$T/list3" || bad "3 apps, discord: $(cat "$T/list3")"
grep -qx "radio	Radio app		hidden	1" "$T/list3" || bad "3 apps, radio (on the hidden workspace): $(cat "$T/list3")"
grep -qx "notes	Notes		starting	1" "$T/list3" || bad "3 apps, notes (no window yet): $(cat "$T/list3")"

# show on the top screen from the bottom: what was full screen on the bottom (the menu's window, 8) put back, the
# top's (7) kept to put back, discord moved, full screen and focused
echo 8 > "$T/run/discord/restore.DSI-1"; rm -f "$T/run/discord/restore.DSI-2"
tree "7 100 DSI-2 1 1" "8 100 DSI-1 2 0" "20 $D DSI-1 2 1"
: > "$T/sway.log"
apps show discord top || bad "show failed"
cat > "$T/want" <<'EOF'
[con_id=8] fullscreen enable
[con_id=20] move window to output DSI-2
[con_id=20] fullscreen enable, focus
EOF
cmp -s "$T/sway.log" "$T/want" || bad "show top: $(tr '\n' '|' < "$T/sway.log")"
[ "$(cat "$T/run/discord/restore.DSI-2" 2>/dev/null)" = 7 ] && [ ! -f "$T/run/discord/restore.DSI-1" ] || bad "show top: what to put back"
[ "$(cat "$T/run/discord/screen")" = top ] || bad "show top: the screen kept: $(cat "$T/run/discord/screen")"
# hide: the menu's top window full screen and focused again FIRST, then the app onto the hidden workspace (the other
# order left the app's surface drawn over the menu on the Thor)
tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "20 $D DSI-2 1 1"
: > "$T/sway.log"
apps hide discord
printf '[con_id=7] fullscreen enable, focus\n[con_id=20] move container to workspace banana-hidden\n' > "$T/want"
cmp -s "$T/sway.log" "$T/want" || bad "hide: $(tr '\n' '|' < "$T/sway.log")"
# show from the hidden workspace on the bottom screen (a game on top: the menu's bottom window is the game's here,
# 30): to the workspace DSI-1 shows (2, sway's outputs say), full screen, focused; the hidden one's fullscreen (it is
# kept there) not taken for the game's to put back
tree "30 200 DSI-1 2 1" "31 200 DSI-2 1 1" "20 $D DSI-2 banana-hidden 1"
: > "$T/sway.log"
apps show discord bottom
cat > "$T/want" <<'EOF'
[con_id=20] move container to workspace "2"
[con_id=20] fullscreen enable, focus
EOF
cmp -s "$T/sway.log" "$T/want" || bad "show from hidden: $(tr '\n' '|' < "$T/sway.log")"
[ "$(cat "$T/run/discord/restore.DSI-1" 2>/dev/null)" = 30 ] || bad "show bottom: the game's view to put back: $(cat "$T/run/discord/restore.DSI-1" 2>/dev/null)"
# what is put back on an output is a view seen there: never a hidden app's (another app's fullscreen kept on banana-hidden,
# which sway makes on that output)
rm -f "$T/run/discord"/restore.*
tree "7 100 DSI-2 1 1" "5 $R DSI-2 banana-hidden 1" "20 $D DSI-1 2 1"
: > "$T/sway.log"
apps show discord top
[ "$(cat "$T/run/discord/restore.DSI-2" 2>/dev/null)" = 7 ] || bad "a hidden app's view taken to put back: $(cat "$T/run/discord/restore.DSI-2" 2>/dev/null)"
rm -f "$T/run/discord"/restore.*; echo 30 > "$T/run/discord/restore.DSI-1"; echo bottom > "$T/run/discord/screen"	# (as the show on the bottom left it)
# a show with no window: refused (the list says starting)
apps show notes top 2>/dev/null && bad "show without a window succeeded"

# close: off the screen, SIGTERM, gone from the list; the game's bottom view full screen again
tree "30 200 DSI-1 2 0" "31 200 DSI-2 1 1" "20 $D DSI-1 2 1"
: > "$T/sway.log"
apps close discord
kill -0 "$D" 2>/dev/null && bad "close: discord still runs"
grep -qx "\[con_id=30\] fullscreen enable, focus" "$T/sway.log" || bad "close: the game's view not put back: $(tr '\n' '|' < "$T/sway.log")"
[ -d "$T/run/discord" ] && bad "close: its entry kept"
apps list | grep -q "^discord" && bad "close: still listed"
# one that ignores SIGTERM: cgroup.kill after the grace (1 s here)
apps start stubborn Stubborn "" top "trap '' TERM; echo up > '$T/stub-up'; while :; do sleep 1; done"
wait_for "$T/stub-up"
S=$(pid_of stubborn)
apps close stubborn
[ "$(cat "$T/cg/system.slice/banana-app-stubborn.scope/cgroup.kill" 2>/dev/null)" = 1 ] || bad "a program that ignores SIGTERM wasn't killed through cgroup.kill"
kill -KILL "$S" 2>/dev/null
# the registry is the files and the groups, not a process's memory: another run of the tool (a menu started again)
# lists the same two apps
[ "$(apps list | cut -f1 | sort | tr '\n' ' ')" = "notes radio " ] || bad "after a restart: $(apps list)"
# its first window put where it was asked for once it comes (run-discord's own rule puts Legcord on the top output): the
# start's watch (BANANA_APPS_WAIT s) shows it on the bottom one
WAIT=3 apps start watched Watched "" bottom "exec sleep 300"
wait_for "$T/cg/system.slice/banana-app-watched.scope/cgroup.procs"
: > "$T/sway.log"
tree "7 100 DSI-2 1 0" "8 100 DSI-1 2 1" "22 $(pid_of watched) DSI-2 1 1"
i=0; while ! grep -q "con_id=22\] fullscreen enable, focus" "$T/sway.log" && [ $i -lt 40 ]; do sleep 0.1; i=$((i + 1)); done
grep -qx "\[con_id=22\] move window to output DSI-1" "$T/sway.log" && grep -qx "\[con_id=22\] fullscreen enable, focus" "$T/sway.log" ||
    bad "the first window wasn't put on the bottom screen: $(tr '\n' '|' < "$T/sway.log")"
apps close watched
# an app whose group emptied: dropped from the list (after its start's 15 s)
kill "$R" 2>/dev/null; sleep 0.1
echo 1 > "$T/run/radio/started"
[ "$(apps list | cut -f1 | tr '\n' ' ')" = "notes " ] || bad "an ended app still listed: $(apps list)"
[ -d "$T/run/radio" ] && bad "an ended app's entry kept"
apps running notes || bad "running: notes"
apps running radio && bad "running: radio"
kill "$N" 2>/dev/null

# nothing ever switches an output to the hidden workspace (it would show the hidden apps)
grep -q '^workspace' "$T/sway-all.log" && bad "an output switched to a workspace: $(grep '^workspace' "$T/sway-all.log" | head -3)"
[ $fail = 0 ] && echo "apps: ok"
exit $fail
