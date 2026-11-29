#!/bin/sh
# banana-pad (system/pad): the sticks' calibration from what the menu measured, without a pad: one axis's range and
# dead zone (calc), controls.conf read into what apply would set (plan), and apply with no matching device. Writing it
# onto a real pad (EVIOCSABS) needs /dev/input: not provable here.
#   sh system/tests/banana-pad-test.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
${CC:-cc} -O2 -Wall -Wextra -o "$T/banana-pad" system/pad/banana-pad.c || { echo "banana-pad didn't build"; exit 1; }
P=$T/banana-pad

echo "one axis: centred on its rest, as far out as its shorter side, the rest's wobble and a twentieth as dead zone"
check "$("$P" calc -30 40 -1800 1750)" "-1740 1750 122" "rest -30..40, reach -1800..1750"
check "$("$P" calc 0 0 -1800 1800)" "-1800 1800 90" "a perfect stick: its own range"
check "$("$P" calc 500 520 -1000 1900)" "-880 1900 79" "off centre: the range moves with it, its shorter side kept"
"$P" calc 0 0 0 100 2>/dev/null; check $? 1 "rolled one way only: refused"
"$P" calc 10 0 -100 100 2>/dev/null; check $? 1 "rest the wrong way round: refused"
"$P" calc -5 5 -1 1 2>/dev/null; check $? 1 "a reach inside the rest: refused"

echo "controls.conf into what apply would set"
cat > "$T/controls.conf" <<'C'
# the sticks' calibration
device = AYN Odin2 Gamepad
lx = -30 40 -1800 1750
ly = 0 0 -1800 1800
rx = 0 0 0 100
ry = 5 5 -900 900
C
check "$("$P" plan "$T/controls.conf" 2>/dev/null | tr '\n' '|')" "device AYN Odin2 Gamepad|0 -1740 1750 122|1 -1800 1800 90|4 -890 900 44|" \
    "lx, ly and ry by their codes; rx (not rolled both ways) left out"
check "$(BANANA_PAD_CONF="$T/controls.conf" "$P" plan 2>/dev/null | head -n 1)" "device AYN Odin2 Gamepad" "BANANA_PAD_CONF names it"

echo "apply"
mkdir "$T/dev"; : > "$T/dev/event0"
BANANA_PAD_DEV=$T/dev "$P" apply "$T/controls.conf" >/dev/null 2>&1; check $? 1 "no device of that name: fails (the menu says so)"
"$P" apply "$T/none.conf"; check $? 0 "no calibration: nothing to do"
printf 'lx = 0 0 -10 10\n' > "$T/nodev.conf"
"$P" apply "$T/nodev.conf" 2>/dev/null; check $? 1 "no device line: fails"

echo "a game's start applies it (game.d/40-pad), never on ROCKNIX, never on the other moments"
H=system/rootfs/usr/libexec/banana/game.d/40-pad
mkdir "$T/lx"; printf '#!/bin/sh\necho "$@" >> "%s/calls"\n' "$T" > "$T/lx/banana-pad"; chmod +x "$T/lx/banana-pad"
BANANA_LIBEXEC=$T/lx sh "$H" start gba /roms/gba/a.gba
BANANA_LIBEXEC=$T/lx sh "$H" end gba /roms/gba/a.gba
BANANA_LIBEXEC=$T/lx BANANA_ROCKNIX=1 sh "$H" start gba /roms/gba/a.gba
check "$(cat "$T/calls" 2>/dev/null | tr '\n' '|')" "apply|" "one apply, at the start"
BANANA_LIBEXEC=$T/none sh "$H" start gba x; check $? 0 "no banana-pad: the start goes on"

echo "the udev rule: each input device that comes gets the calibration, the haptics device the vibration's strength"
R=system/rootfs/etc/udev/rules.d/61-banana-pad.rules
check "$(grep -c '^ACTION=="add", SUBSYSTEM=="input", KERNEL=="event\[0-9\]\*", RUN+="/usr/libexec/banana/banana-pad apply"$' "$R")" 1 "banana-pad apply on every event device's add"
check "$(grep -c 'ATTRS{name}=="qcom-hv-haptics", RUN+="/usr/libexec/banana/vibration boot"$' "$R")" 1 "vibration boot on the haptics device's add"
check "$(grep -c 'install .*/usr/libexec/banana/banana-pad' system/pad/Makefile)" 1 "the tool is installed where the rule and the hook look"
[ -x system/rootfs/usr/libexec/banana/vibration ]; check $? 0 "vibration is in the image"

echo "the stick as a mouse: the pad's events from a file, the pointer's to one (no /dev/input or /dev/uinput here)"
# ev <file> <code=value>...: EV_ABS events as the pad sends them, then a SYN_REPORT
ev() { f=$1; shift; python3 -I -c '
import struct, sys
with open(sys.argv[1], "wb") as f:
    for a in sys.argv[2:]:
        c, v = a.split("=")
        t = 1 if c.startswith("k") else 3
        f.write(struct.pack("llHHi", 0, 0, t, int(c.lstrip("k")), int(v)))
    f.write(struct.pack("llHHi", 0, 0, 0, 0, 0))
' "$f" "$@"; }
# sum <file>: "x y wheel left right" - the moves added up, the clicks as last sent (- for none)
sum() { python3 -I -c '
import struct, sys
d = open(sys.argv[1], "rb").read(); x = y = w = 0; l = r = "-"
for i in range(0, len(d), 24):
    _, _, t, c, v = struct.unpack("llHHi", d[i:i + 24])
    if t == 2: x, y, w = x + v * (c == 0), y + v * (c == 1), w + v * (c == 8)
    if t == 1 and c == 0x110: l = v
    if t == 1 and c == 0x111: r = v
print(x, y, w, l, r)
' "$1"; }
mouse() { BANANA_PAD_IN=$T/in BANANA_PAD_OUT=$T/out BANANA_PAD_TICKS=$1 "$P" mouse; }
ev "$T/in" 3=1800 5=1023; mouse 3
check "$(sum "$T/out")" "45 0 0 1 -" "right stick full right: 15 px a tick; R2 pulled: a left click held"
ev "$T/in" 3=-1800 4=900 2=1023; mouse 4
check "$(sum "$T/out")" "-60 9 0 - 1" "left and half way down (slower: squared); L2: a right click"
ev "$T/in" 3=250 4=-250; mouse 20
check "$(sum "$T/out")" "0 0 0 - -" "inside the dead zone: still"
ev "$T/in" 1=-1800; mouse 25
check "$(sum "$T/out")" "0 0 2 - -" "the left stick up: the wheel up, 10 steps a second"
# keys <file>: the key events, "code=value" in order
keys() { python3 -I -c '
import struct, sys
d = open(sys.argv[1], "rb").read()
print(" ".join("%d=%d" % (c, v) for _, _, t, c, v in (struct.unpack("llHHi", d[i:i + 24]) for i in range(0, len(d), 24)) if t == 1))
' "$1"; }
ev "$T/in" k304=1 0=-1800 k304=0; BANANA_PAD_IN=$T/in BANANA_PAD_OUT=$T/out BANANA_PAD_TICKS=2 "$P" mouse wasd
check "$(keys "$T/out")" "57=1 57=0 30=1" "wasd: A (South) is Space, pressed and let go; the left stick left holds A, no wheel"
ev "$T/in" k545=1 1=1800; BANANA_PAD_IN=$T/in BANANA_PAD_OUT=$T/out BANANA_PAD_TICKS=2 "$P" mouse arrows
check "$(keys "$T/out")" "108=1 108=1" "arrows: the d-pad's down and the stick's down are Down"
"$P" mouse qwerty 2>/dev/null; check $? 2 "an unknown template: refused"
check "$(BANANA_PAD_DEV=$T/dev "$P" mouse 2>&1; echo $?)" "banana-pad: no pad with a right stick
1" "no pad: says so and ends"

echo "game.d/42-mouse: started for the browser and PC games while stick_mouse is on, stopped at the end and under the menu"
M=system/rootfs/usr/libexec/banana/game.d/42-mouse
mkdir -p "$T/mx" "$T/md" "$T/mr"
printf '#!/bin/sh
echo "$@" >> "%s/mouse.calls"
exec sleep 30
' "$T" > "$T/mx/banana-pad"; chmod +x "$T/mx/banana-pad"
hook() { BANANA_LIBEXEC=$T/mx BANANA_DATA=$T/md BANANA_RUN=$T/mr sh "$M" "$@"; sleep 0.2; }	# (the stand-in started in the background writes its line)
alive() { [ -n "$1" ] && [ -r "/proc/$1/stat" ] && [ "$(cut -d" " -f3 "/proc/$1/stat")" != Z ] && echo alive || echo gone; }
running() { [ -f "$T/mr/pad-mouse.pid" ] && kill -0 "$(cat "$T/mr/pad-mouse.pid")" 2>/dev/null && echo yes || echo no; }
echo "stick_mouse = off" > "$T/md/settings.conf"
hook start pc /roms/pc/a.pc; check "$(running)" no "off: not started"
echo "stick_mouse = on" > "$T/md/settings.conf"
hook start gba /roms/gba/a.gba; check "$(running)" no "on, a GBA game: not started"
hook start pc /roms/pc/a.pc; check "$(running)" yes "on, a PC game: started"
p1=$(cat "$T/mr/pad-mouse.pid")
hook held pc /roms/pc/a.pc; sleep 0.2; check "$(running) $(alive "$p1")" "no gone" "held under the menu: stopped"
hook resumed browser x; check "$(running)" yes "resumed: again"
p2=$(cat "$T/mr/pad-mouse.pid")
hook end browser x; sleep 0.2; check "$(running) $(alive "$p2")" "no gone" "the end: stopped, its pid file gone"
BANANA_ROCKNIX=1 hook start pc x; check "$(running)" no "never on ROCKNIX"
check "$(sort -u "$T/mouse.calls")" "mouse" "run as banana-pad mouse"
echo "stick_mouse = off" > "$T/md/settings.conf"
printf 'exe = Game/game.exe\nkeys = wasd\n' > "$T/game.pc"
hook start pc "$T/game.pc"; check "$(running) $(tail -n 1 "$T/mouse.calls")" "yes mouse wasd" "a PC game with keys = wasd: its template, the setting off or not"
hook end pc "$T/game.pc"
printf 'keys = bogus\n' > "$T/game.pc"
hook start pc "$T/game.pc"; check "$(running)" no "an unknown template, the setting off: not started"

echo "the remapper: any button to any other (the pad's events from a file, the changed ones to a file)"
ev "$T/in" k304=1 k304=0 0=-1800 k305=1 k316=1
BANANA_PAD_IN=$T/in BANANA_PAD_OUT=$T/out "$P" remap "304=305 305=304"
check "$(keys "$T/out")" "305=1 305=0 304=1 316=1" "South and East swapped, Home as it was"
check "$(python3 -I -c '
import struct, sys
d = open(sys.argv[1], "rb").read()
print(sum(1 for i in range(0, len(d), 24) if struct.unpack("llHHi", d[i:i + 24])[2] == 3))' "$T/out")" "1" "the stick's event passed on as it is"
"$P" remap "304=" 2>/dev/null; check $? 2 "a broken mapping: refused"
"$P" remap "x" 2>/dev/null; check $? 2 "not a mapping: refused"
check "$(BANANA_PAD_DEV=$T/dev "$P" remap "304=305" 2>&1; echo $?)" "banana-pad: no pad
1" "no pad: says so and ends"

echo "the remapper's rumble: a game's plays and stops on the uinput pad as the real pad's effect numbers"
# (EV_FF events as a game writes them: effect 0 played, effect 1 never uploaded, the gain, effect 0 stopped)
python3 -I -c '
import struct, sys
with open(sys.argv[1], "wb") as f:
    for c, v in ((0, 1), (1, 1), (0x60, 0x7000), (0x61, 0), (0, 0)):
        f.write(struct.pack("llHHi", 0, 0, 0x15, c, v))
' "$T/ffin"
BANANA_PAD_FFIN=$T/ffin BANANA_PAD_FFOUT=$T/ffout BANANA_PAD_FFMAP="0=3 2=5" "$P" remap "304=305"
check "$(python3 -I -c '
import struct, sys
d = open(sys.argv[1], "rb").read()
print(" ".join("%d:%d=%d" % (t, c, v) for _, _, t, c, v in (struct.unpack("llHHi", d[i:i + 24]) for i in range(0, len(d), 24))))' "$T/ffout")" \
    "21:3=1 21:96=28672 21:97=0 21:3=0" "effect 0 is the pad's 3, played and stopped; one never uploaded dropped; gain and autocentre as they are"

echo "game.d/41-remap: only for a mapping that changes something, let go under the menu and taken again, never on ROCKNIX"
H=system/rootfs/usr/libexec/banana/game.d/41-remap
mkdir -p "$T/rx" "$T/rd" "$T/rr"
cat > "$T/rx/banana-pad" <<B
#!/bin/sh
echo "\$1 \$2" >> "$T/remap.calls"
trap 'echo usr1 >> "$T/remap.calls"' USR1
trap 'echo usr2 >> "$T/remap.calls"' USR2
trap 'echo term >> "$T/remap.calls"; exit 0' TERM
while :; do sleep 0.05; done
B
chmod +x "$T/rx/banana-pad"
# (umount a stand-in that says what it was asked; /proc/mounts a file: the pad's node bound over, and other mounts)
mkdir -p "$T/rbin"; printf '#!/bin/sh\necho "$*" >> "%s/umount.calls"\n' "$T" > "$T/rbin/umount"; chmod +x "$T/rbin/umount"
printf '/dev/mmcblk0p2 /data exfat rw 0 0\ndevtmpfs /dev/input/event3 devtmpfs rw 0 0\ndevtmpfs /dev devtmpfs rw 0 0\n' > "$T/mounts"
rhook() { PATH=$T/rbin:$PATH BANANA_MOUNTS=$T/mounts BANANA_LIBEXEC=$T/rx BANANA_DATA=$T/rd BANANA_RUN=$T/rr sh "$H" "$@"; sleep 0.3; }
rcalls() { tr '\n' '|' 2>/dev/null < "$T/remap.calls"; rm -f "$T/remap.calls"; }
# (the old one's TERM and the new one's start come in either order: compared sorted)
rsorted() { sort 2>/dev/null < "$T/remap.calls" | tr '\n' '|'; rm -f "$T/remap.calls"; }
printf 'snes 304=305 305=304\nsnes/Mario.sfc 307=308\ngba 304=304\n' > "$T/rd/remap.conf"
rhook start gba /roms/gba/x.gba; check "[$(rcalls)] $([ -f "$T/rr/pad-remap.pid" ] && echo pid)" "[] " "the identity: no remapper"
rhook start nes /roms/nes/x.nes; check "[$(rcalls)]" "[]" "no line for the system: no remapper"
rhook start snes /roms/snes/Zelda.sfc; check "$(rcalls)" "remap 304=305 305=304|" "the system's line"
rhook held snes /roms/snes/Zelda.sfc; rhook resumed snes /roms/snes/Zelda.sfc; rhook end snes /roms/snes/Zelda.sfc
check "$(rcalls) $([ -f "$T/rr/pad-remap.pid" ] && echo pid)" "usr1|usr2|term| " "held: let go; resumed: taken again; the end: stopped"
rhook start snes /roms/snes/Mario.sfc; check "$(rcalls)" "remap 307=308|" "a game's own line wins"
rhook start snes /roms/snes/Zelda.sfc; check "$(rsorted)" "remap 304=305 305=304|term|" "a start stops one left running"
rhook held snes /roms/snes/Zelda.sfc; printf 'snes 304=307\n' > "$T/rd/remap.conf"; rhook resumed snes /roms/snes/Zelda.sfc
check "$(rsorted)" "remap 304=307|term|usr1|" "changed while held (Remap buttons over the game): the new mapping as it goes on"
printf 'snes 304=304\n' > "$T/rd/remap.conf"; rhook held snes /roms/snes/Zelda.sfc; rhook resumed snes /roms/snes/Zelda.sfc
check "$(rcalls) $([ -f "$T/rr/pad-remap.pid" ] && echo pid)" "usr1|term| " "back to the identity while held: no remapper after"
rhook end snes x; rcalls >/dev/null
BANANA_ROCKNIX=1 rhook start snes /roms/snes/Zelda.sfc; check "[$(rcalls)]" "[]" "never on ROCKNIX"
printf 'snes/Super Mario World (USA).sfc\t310=311\nsnes\t304=305\n' > "$T/rd/remap.conf"
rhook start snes "/roms/snes/Super Mario World (USA).sfc"; check "$(rcalls)" "remap 310=311|" "a game whose name has spaces: its own line (a tab after the name)"
rhook start snes /roms/snes/Zelda.sfc; check "$(rsorted)" "remap 304=305|term|" "and another game of the system: the system's"
rhook end snes x; rcalls >/dev/null
# (stream D's finding: a banana-pad killed outright leaves /dev/null bound over the pad's node; the hook undoes it)
printf 'snes 304=305\n' > "$T/rd/remap.conf"; rm -f "$T/umount.calls"
rhook start snes /roms/snes/Zelda.sfc; rcalls >/dev/null
check "$(cat "$T/umount.calls" 2>/dev/null)" "-l /dev/input/event3" "a start undoes a bind left over the pad's node (only that one)"
rm -f "$T/umount.calls"; kill -9 "$(cat "$T/rr/pad-remap.pid")"; sleep 0.2
rhook end snes /roms/snes/Zelda.sfc
check "$(cat "$T/umount.calls" 2>/dev/null) $([ -f "$T/rr/pad-remap.pid" ] && echo pid)" "-l /dev/input/event3 " "banana-pad killed with -9: the end still undoes the bind"
grep -q 'remap_unbind_stale(dir);' system/pad/banana-pad.c; check $? 0 "banana-pad remap undoes a left-over bind before it looks for the pad"

echo "the stick-as-a-mouse beside a remap (review finding): the remapper first, its clone the mouse's pad"
check "$(ls system/rootfs/usr/libexec/banana/game.d | grep -E 'remap|mouse' | tr '\n' ' ')" "41-remap 42-mouse " "the remapper's hook runs before the mouse's (game-hook: by name)"
check "$("$P" pick "s sb sc")" "2" "the remapper's clone wins over the real pad"
check "$("$P" pick "sb s")" "1" "a pad another holds (the remapper's grab) is passed over"
check "$("$P" pick "b sb")" "-1" "only held ones: none"
check "$("$P" pick "s s")" "0" "no remap: the first with a right stick, as before"
grep -q 'UI_SET_PHYS, REMAP_PHYS' system/pad/banana-pad.c; check $? 0 "the clone says it is one (its phys)"

echo "the menu gone mid-game (a crash): banana-ui-session ends a remap it left (its hook's end: the node put back)"
S=$T/sess; mkdir -p "$S/data" "$S/run" "$S/lib/game.d"; : > "$S/hw-env"; : > "$S/cmdline"
printf '#!/bin/sh\n:\n' > "$S/lib/systems-merge"; printf '#!/bin/sh\nexit 1\n' > "$S/ui"
printf '#!/bin/sh\necho "$*" >> "%s/remap-end.calls"\n' "$S" > "$S/lib/game.d/41-remap"; chmod +x "$S/lib/systems-merge" "$S/ui" "$S/lib/game.d/41-remap"
sess() { env BANANA_HW_ENV="$S/hw-env" BANANA_DATA="$S/data" BANANA_RUN="$S/run" BANANA_LIBEXEC="$S/lib" BANANA_UI="$S/ui" \
    BANANA_CMDLINE="$S/cmdline" sh system/rootfs/usr/bin/banana-ui-session 2>/dev/null; }
sess; check "[$(cat "$S/remap-end.calls" 2>/dev/null)]" "[]" "no remap running: nothing"
echo 99999 > "$S/run/pad-remap.pid"; sess
check "$(cat "$S/remap-end.calls" 2>/dev/null)" "end - -" "a remap's pid file left: its hook's end"
grep -q 'oom_score_adj' system/pad/banana-pad.c; check $? 0 "banana-pad remap asks to be the last killed when memory runs out"

echo "banana-pad test: $passed passed, $failed failed"
[ $failed = 0 ]
