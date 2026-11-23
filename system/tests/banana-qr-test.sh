#!/bin/sh
# usr/libexec/banana/banana-qr: each code it makes is read back by a real decoder (zbarimg) as the same text, for
# texts that land in every version it makes (1 to 9), and the matrix is square with its light border. Skipped where
# zbarimg or ImageMagick isn't installed (said, not a pass).
cd "$(dirname "$0")/../.." || exit 1
X=$PWD/system/rootfs/usr/libexec/banana/banana-qr
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL banana-qr: $*"; fail=1; }
# the matrix: square, only 0 and 1, four light squares round it
o=$(python3 -I "$X" "https://s.team/q/1/1234567890123456789")
rows=$(echo "$o" | wc -l); cols=$(echo "$o" | head -n 1 | tr -d '\n' | wc -c)
[ "$rows" = "$cols" ] && [ "$rows" -ge 29 ] || bad "not square: $rows x $cols"
echo "$o" | grep -q '[^01]' && bad "something else than 0 and 1 in it"
[ "$(echo "$o" | head -n 4 | tr -d '0\n' | wc -c)" = 0 ] && ! echo "$o" | grep -qv '^0000.*0000$' || bad "no light border of four"
python3 -I "$X" "" 2>/dev/null; [ $? = 2 ] || bad "an empty text taken"
python3 -I "$X" "$(head -c 300 /dev/zero | tr '\0' 'a')" 2>/dev/null; [ $? = 1 ] || bad "a text too long for version 9 taken"
if command -v zbarimg >/dev/null 2>&1 && command -v convert >/dev/null 2>&1; then
    n=0
    for len in 1 10 17 18 32 45 53 54 78 100 106 107 134 150 154 192 200 230; do
        t=$(awk -v n=$len 'BEGIN { s = "https://s.team/q/1/"; while (length(s) < n) s = s (length(s) % 10); print substr(s, 1, n) }')
        python3 -I "$X" --pbm "$t" > "$T/q.pbm" || { bad "no code for $len bytes"; continue; }
        convert "$T/q.pbm" -scale 600% "$T/q.png" 2>/dev/null
        got=$(zbarimg -q --raw "$T/q.png" 2>/dev/null)
        [ "$got" = "$t" ] || bad "$len bytes read back as '$got'"
        n=$((n + 1))
    done
else
    echo "banana-qr: zbarimg or convert not installed: the codes were not read back"
fi
[ $fail = 0 ] && echo "banana-qr: all checks passed"
exit $fail
