#!/bin/sh
# rsinput's receive path before and after the reassembly patch, on the PC: ROCKNIX's SM8550 driver (base/rsinput.c)
# and the same file with the patch applied, each built into test/rsinput-test.c against test/kshim.h and fed frame
# streams cut the ways a UART cuts them. The old driver must lose frames (red), the patched one none (green).
#   test/run.sh          both runs; exit 0 when the old one fails and the patched one passes
#   test/run.sh old|new  one run, its own exit status
HERE=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-cc}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT INT TERM

mkdir -p "$T/old/drivers/input/joystick" "$T/new/drivers/input/joystick"
cp "$HERE/base/rsinput.c" "$T/old/drivers/input/joystick/rsinput.c"
cp "$HERE/base/rsinput.c" "$T/new/drivers/input/joystick/rsinput.c"
for p in "$HERE"/[0-9]*.patch; do
	patch -s -p1 -d "$T/new" < "$p" || { echo "FAIL rsinput: $(basename "$p") doesn't apply to base/rsinput.c"; exit 1; }
done

# The driver's #include <linux/...> lines as empty files: kshim.h has what they would bring
# (errno.h stays the system's, which libc's <errno.h> includes)
for h in $(sed -n 's/^#include <\(.*\)>$/\1/p' "$T"/old/drivers/input/joystick/rsinput.c "$T"/new/drivers/input/joystick/rsinput.c); do
	[ "$h" = linux/errno.h ] && continue
	mkdir -p "$T/inc/$(dirname "$h")" && : > "$T/inc/$h"
done

SAN=-fsanitize=address,undefined
echo 'int main(void){return 0;}' > "$T/san.c"
"$CC" $SAN "$T/san.c" -o "$T/san" 2>/dev/null && "$T/san" || SAN=
build() {
	"$CC" -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable $SAN \
		-I"$T/inc" -I"$HERE/test" -include "$HERE/test/kshim.h" \
		-DRSINPUT_C="\"$T/$1/drivers/input/joystick/rsinput.c\"" \
		"$HERE/test/rsinput-test.c" -o "$T/test-$1" || { echo "FAIL rsinput: the $1 driver doesn't build"; exit 1; }
}
run() { echo "== $1: $2"; "$T/test-$1"; }

case "$1" in
old|new)
	build "$1"; run "$1" "$( [ "$1" = old ] && echo "ROCKNIX's driver" || echo "with the patch")"; exit $? ;;
"") ;;
*) echo "usage: $0 [old|new]" >&2; exit 2 ;;
esac

build old; build new
run old "ROCKNIX's driver (must fail)"; old=$?
run new "with the patch (must pass)"; new=$?
fail=0
[ "$old" = 1 ] || { echo "FAIL rsinput: the old driver didn't fail (exit $old): the test doesn't show the bug"; fail=1; }
[ "$new" = 0 ] || { echo "FAIL rsinput: the patched driver failed (exit $new)"; fail=1; }
[ "$fail" = 0 ] && echo "rsinput: red before, green after"
exit $fail
