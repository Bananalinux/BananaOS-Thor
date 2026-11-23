#!/bin/sh
# home-shortcut (Home + a button in a game): both screens a tenth brighter or dimmer through a stand-in backlight,
# never dark and never over the top; a screenshot isn't its (the menu takes it itself).
#   sh system/tests/home-shortcut-test.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
H=$PWD/system/rootfs/usr/libexec/banana/home-shortcut
# (the stand-in backlight: each screen's level in $T/level<screen>)
cat > "$T/backlight" <<B
#!/bin/sh
case "\$1" in get) cat "$T/level\$2" ;; set) echo "\$3" > "$T/level\$2" ;; esac
B
chmod +x "$T/backlight"
levels() { echo "$(cat "$T/level0") $(cat "$T/level1")"; }
run() { BANANA_LIBEXEC=$T BANANA_RUN=$T/run sh "$H" "$@"; }
mkdir -p "$T/run"

echo 500 > "$T/level0"; echo 300 > "$T/level1"
run brighter; check "$(levels)" "600 400" "brighter: both screens a tenth up"
run dimmer; run dimmer; check "$(levels)" "400 200" "dimmer twice: a tenth down each"
echo 950 > "$T/level0"; echo 40 > "$T/level1"
run brighter; check "$(cat "$T/level0")" "1000" "never over the top"
echo 40 > "$T/level1"; run dimmer; check "$(cat "$T/level1")" "10" "never dark"
echo x > "$T/level1"; echo 500 > "$T/level0"
run brighter; check "$(levels)" "600 x" "a screen whose level isn't a number is left"
# (review finding: a screen a game darkened isn't lit, nor its level kept as the owner's)
echo 500 > "$T/level0"; echo 0 > "$T/level1"
run brighter; check "$(levels)" "600 0" "a screen at 0 (dark for the game) left dark"
echo 400 > "$T/level1"; : > "$T/run/backlight-off-1"
run dimmer; check "$(levels)" "500 400" "a screen backlight marks dark left as it is"
rm -f "$T/run/backlight-off-1"
run screenshot 2>/dev/null; check $? 2 "a screenshot is the menu's own (main.cpp), not this tool's"
run nonsense 2>/dev/null; check $? 2 "anything else: usage"

echo "home-shortcut test: $passed passed, $failed failed"
[ $failed = 0 ]
