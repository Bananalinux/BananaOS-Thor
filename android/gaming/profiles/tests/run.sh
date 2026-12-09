#!/bin/sh
# Builds the per-game profiles with the host's compiler (warnings as errors, AddressSanitizer and UBSan where the
# compiler has them) and runs both tests: the logic (gameprof-test.c) and the glue to hypnos-hwd against stand-ins
# for hypnos-hwd's hardware functions (gameprof-hwd-test.c). No Thor, no Android tree needed.
#   sh android/gaming/profiles/tests/run.sh (the validator runs it as a host test)
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/..
HWD=$SRC/../../system/hwd
CC=${CC:-cc}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

FLAGS="-std=gnu11 -Wall -Wextra -Werror -Wno-format-truncation -g"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
if ! echo 'int main(void){return 0;}' | $CC $SAN -x c -o "$WORK/probe" - 2>/dev/null; then
    SAN=""
fi

$CC $FLAGS $SAN -o "$WORK/gameprof-test" "$SRC/gameprof.c" "$SRC/topapp.c" "$HERE/gameprof-test.c"
mkdir -p "$WORK/t1"
GP_TMP=$WORK/t1 "$WORK/gameprof-test"

$CC $FLAGS $SAN -I"$HWD" -I"$SRC" -o "$WORK/gameprof-hwd-test" \
    "$SRC/gameprof.c" "$SRC/topapp.c" "$SRC/gameprof_hwd.c" "$HERE/gameprof-hwd-test.c"
mkdir -p "$WORK/t2"
GP_TMP=$WORK/t2 "$WORK/gameprof-hwd-test"

# the shipped list must parse without a skipped line
$CC $FLAGS -I"$SRC" -o "$WORK/check-conf" "$SRC/gameprof.c" "$SRC/topapp.c" -x c - <<'EOF'
#include "gameprof.h"
#include <stdio.h>
int main(int argc, char **argv)
{
    static struct gameprof g;
    (void)argc;
    gp_init(&g, argv[1], "");
    int bad = gp_load(&g);
    printf("game-profiles.conf: %d profiles, %d bad lines, poll_ms=%d restore_delay_ms=%d\n", g.n, bad,
           g.poll_ms, g.restore_delay_ms);
    return bad != 0 || g.n == 0 || g.poll_ms != 0;
}
EOF
"$WORK/check-conf" "$SRC/game-profiles.conf"
echo "all passed"
