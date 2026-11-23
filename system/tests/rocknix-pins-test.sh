#!/bin/sh
# The two ROCKNIX pins (F11 in docs/THOR-VS-ANDROID.md): rocknix/ROCKNIX (the ROCKNIX route) and
# buildroot/board/thor/ROCKNIX (the Buildroot image's kernel) differ on purpose; each says so and names the other, the
# scripts still read their commit= line, and the kernel sync keeps the comment when it writes its pin again.
HERE=$(cd "$(dirname "$0")/../.." && pwd)
fail=0; bad() { echo "FAIL rocknix-pins: $*"; fail=1; }
for p in rocknix/ROCKNIX buildroot/board/thor/ROCKNIX; do
	c=$(sed -n 's/^commit=//p' "$HERE/$p")
	echo "$c" | grep -Eqx '[0-9a-f]{40}' || bad "$p: commit= isn't one commit: $c"
	grep -q '^#.*on purpose' "$HERE/$p" || bad "$p doesn't say why it differs"
done
grep -q '^#.*buildroot/board/thor/ROCKNIX' "$HERE/rocknix/ROCKNIX" || bad "rocknix/ROCKNIX doesn't name the other pin"
grep -q '^#.*rocknix/ROCKNIX' "$HERE/buildroot/board/thor/ROCKNIX" || bad "buildroot/board/thor/ROCKNIX doesn't name the other pin"
grep -q "grep '^#' \"\$PIN\"" "$HERE/tools/sync-rocknix-sm8550.sh" || bad "the kernel sync would drop the pin's comment"
[ $fail = 0 ] && echo "rocknix-pins: all checks passed"
exit $fail
