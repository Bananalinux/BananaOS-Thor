#!/bin/sh
# sideload/azaharplus/azaharplus-install.sh: the kit's bundle replaces /storage/azaharplus whole (no file of an older
# bundle left beside the new libraries), a kit without the program changes nothing, and it reports what it put there.
HERE=$(cd "$(dirname "$0")/.." && pwd)
S=$HERE/sideload/azaharplus/azaharplus-install.sh
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL azaharplus-install: $*"; fail=1; }
mkdir -p "$T/kit/bundle/bin" "$T/kit/bundle/lib" "$T/dest/lib"
echo new > "$T/kit/bundle/bin/azahar"; echo lib2 > "$T/kit/bundle/lib/libQt6Core.so.6"
echo old > "$T/dest/lib/libgone.so.1"
sh "$S" "$T/kit" "$T/dest" > "$T/out" 2>&1 || bad "exit $?: $(cat "$T/out")"
[ "$(cat "$T/dest/bin/azahar")" = new ] && [ -x "$T/dest/bin/azahar" ] || bad "the program isn't the kit's"
[ -e "$T/dest/lib/libgone.so.1" ] && bad "an old bundle's library stayed"
[ -e "$T/dest.new" ] || [ -e "$T/dest.old" ] && bad "a .new or .old folder left"
grep -q "in $T/dest" "$T/out" || bad "no report"
rm -rf "$T/kit2"; mkdir -p "$T/kit2/bundle"
sh "$S" "$T/kit2" "$T/dest" 2>/dev/null && bad "a kit without bin/azahar was taken"
[ "$(cat "$T/dest/bin/azahar")" = new ] || bad "a bad kit changed the installed one"
[ $fail = 0 ] && echo "azaharplus-install: all passed"
exit $fail
