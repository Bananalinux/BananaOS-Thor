# The AYN Thor against Android: a smoke test across the four streams (docs/THOR-VS-ANDROID.md). Sourced by run.sh
# ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh smoke. At the Thor's screens with BANANA_BOARD=thor
# and its theme, on a fixture of its own ($Tsm); the PNGs and logs are $OUT/thor-smoke-*.
#  - every page and sub-page the streams added (the PAGE rows of their markers' rows in Settings::build() that open a
#    page or a sub-page: change() opens one for them, or subpages() names them), opened from its row with A: no crash,
#    something drawn that differs from the list it came from and from the page before; left as the page says (B; the
#    controller test B three times, the lock Select): back on the row it was opened from, then B to Settings' grid
#  - every CHOICE row under the four markers in build() (found by reading settings.cpp, by its key): one step right
#    changes its value, one step left brings it back
Tsm=$OUT/thor-smoke-fx
rm -rf "$Tsm"; "$HERE/tests/fixture.sh" "$Tsm" >/dev/null
mkdir -p "$Tsm/run" "$Tsm/ds" "$Tsm/libexec"
[ ! -f "$Tsm/data/settings.conf" ] || sed -i '/^theme *=/d' "$Tsm/data/settings.conf"
touch "$Tsm/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Tsm/handheld"; chmod +x "$Tsm/handheld"
# (the tools the rows ask whether their hardware is there say yes; anything else a row starts does nothing)
printf '#!/bin/sh\n[ "$1" = caps ] && echo yes\nexit 0\n' > "$Tsm/libexec/vibration"; chmod +x "$Tsm/libexec/vibration"
# (a battery that reports and takes a limit, as stream B's tool; a WireGuard file for D's VPN row)
printf '#!/bin/sh\ncase $1 in\ninfo) printf "percent=72\\nstate=Discharging\\nhealth=95\\n" ;;\nlimit-caps) echo limit ;;\nesac\nexit 0\n' > "$Tsm/libexec/battery"
chmod +x "$Tsm/libexec/battery"
printf '[Interface]\n' > "$Tsm/data/wireguard.conf"
# (a picture of one's own for stream A's wallpaper rows: with none they have only None to choose)
mkdir -p "$Tsm/data/wallpapers"; convert -size 64x64 xc:'#336699' "$Tsm/data/wallpapers/sky.png" 2>/dev/null
# tsm_run <name> <script> [VAR=value ...]: the log in $OUT/thor-smoke-<name>.log
tsm_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Tsm/data/wifi.conf" BANANA_RUN="$Tsm/run" BANANA_DS_ROOT="$Tsm/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Tsm/handheld" BANANA_LIBEXEC="$Tsm/libexec" BANANA_NOW=1767225600 BANANA_PADS="AYN Odin2 Gamepad" "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-smoke-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Tsm/roms" --data "$Tsm/data" --script "$scr" 2> "$OUT/thor-smoke-$n.log" || { echo "FAIL thor-smoke: banana-ui ($n) exited $?"; fail=1; }
}
tsm_check() { grep -q -- "$2" "$OUT/thor-smoke-$1.log" || { echo "FAIL thor-smoke ($1): no '$2'"; fail=1; }; }
# tsm_same <a> <b>: the two shots (both screens) the same picture
tsm_same() { cmp -s "$OUT/thor-smoke-$1-top.png" "$OUT/thor-smoke-$2-top.png" && cmp -s "$OUT/thor-smoke-$1-bot.png" "$OUT/thor-smoke-$2-bot.png"; }

# ---- the streams' rows, read from settings.cpp: "<kind> <section>|<key>" for each add() between the markers ----
tsm_rows=$(python3 -I - "$HERE/src/settings.cpp" <<'PY'
import re, sys
src = open(sys.argv[1]).read()
# the section variables of build() ("const char* S = "System";")
names = dict(re.findall(r'const char\* (\w+) = "([^"]*)";', src))
a = src.index("// (stream A: its rows;")
b = src.index("static const std::vector<std::pair<std::string, std::vector<std::string>>> ORDER")
seen = set()
for m in re.finditer(r'\badd\(\s*("[^"]*"|\w+)\s*,\s*"[^"]*"\s*,\s*("[^"]*"|[^,]*),\s*"[^"]*"\s*,\s*[^,]*,\s*"([a-z0-9_.]+)"\s*,(.*?)\);', src[a:b], re.S):
    sec, key, rest = m.group(1), m.group(3), m.group(4)
    sec = sec.strip('"') if sec.startswith('"') else names.get(sec)
    if not sec or key in seen:
        continue
    seen.add(key)
    # (a PAGE row is a page when change() opens one for it or subpages() names it; else it does something: report)
    opens = re.search(r'it\.key == "%s"\) \{ open' % re.escape(key), src) or re.search(r'\{ "%s", "' % re.escape(key), src)
    kind = ("page" if opens else "action") if "Item::PAGE" in rest else "info" if "Item::INFO" in rest else "action" if "Item::ACTION" in rest else "choice"
    print("%s %s|%s" % (kind, sec, key))
PY
)
[ -n "$tsm_rows" ] || { echo "FAIL thor-smoke: no rows read from settings.cpp"; fail=1; }

# ---- each page row: opened, drawn, B back to the same list, B to the grid ----
tsm_prev=
echo "$tsm_rows" | grep '^page ' | sed 's/^page //' > "$Tsm/pages"
while IFS='|' read -r sec key; do
    [ -n "$key" ] || continue
    case $key in controls_page) out="press b; press b; press b" ;; lock) out="press select" ;; *) out="press b" ;; esac
    tsm_run "page-$key" "home 0; section $sec; rowkey $key; settle; rowstate; shot list-$key; press a; settle; shot page-$key; $out; settle; rowstate; press b; rowstate; press b; rowstate; press b; rowstate"
    if grep -q "rowkey $key: no such row" "$OUT/thor-smoke-page-$key.log"; then continue; fi
    tsm_check "page-$key" "rowkey $key: selected"
    tsm_check "page-$key" "rowstate: grid sel="
    r=$(grep '^banana-ui: rowstate: ' "$OUT/thor-smoke-page-$key.log" | head -n 2)
    [ "$(echo "$r" | sed -n 1p)" = "$(echo "$r" | sed -n 2p)" ] || { echo "FAIL thor-smoke (page-$key): not back on its row: $(echo "$r" | tr '\n' ' ' | cut -c1-200)"; fail=1; }
    tsm_same "list-$key" "page-$key" && { echo "FAIL thor-smoke (page-$key): A drew the same list (no page opened)"; fail=1; }
    [ -n "$tsm_prev" ] && tsm_same "$tsm_prev" "page-$key" && { echo "FAIL thor-smoke (page-$key): the same picture as $tsm_prev"; fail=1; }
    tsm_prev=page-$key
done < "$Tsm/pages"

# ---- each CHOICE row: right changes its value, left brings it back (one run: each row's three rowstate lines) ----
tsm_scr="home 0"
echo "$tsm_rows" | grep '^choice ' | sed 's/^choice //' > "$Tsm/choices"
while IFS='|' read -r sec key; do
    tsm_scr="$tsm_scr; section $sec; rowkey $key; rowstate; press right; rowstate; press left; rowstate"
done < "$Tsm/choices"
tsm_run choices "$tsm_scr"
tsm_n=0
while IFS='|' read -r sec key; do
    grep -q "rowkey $key: no such row" "$OUT/thor-smoke-choices.log" && continue
    tsm_n=$((tsm_n + 1))
    v=$(grep "^banana-ui: rowstate: row sel=[0-9]* [^|]*|[^|]*|$key|" "$OUT/thor-smoke-choices.log" | awk -F'|' '{ print $5 }' | head -n 3 | tr '\n' '|')
    a=${v%%|*}; r=${v#*|}; b=${r%%|*}; c=${r#*|}; c=${c%|}
    if [ -z "$v" ]; then echo "FAIL thor-smoke (choice $key): not selected in $sec"; fail=1
    elif [ "$a" = "$b" ]; then echo "FAIL thor-smoke (choice $key): right didn't change it ($a)"; fail=1
    elif [ "$a" != "$c" ]; then echo "FAIL thor-smoke (choice $key): left didn't bring it back ($a, $b, $c)"; fail=1; fi
done < "$Tsm/choices"
[ "$tsm_n" -gt 0 ] || { echo "FAIL thor-smoke: no CHOICE row stepped"; fail=1; }
