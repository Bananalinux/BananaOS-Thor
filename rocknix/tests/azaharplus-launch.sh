#!/bin/sh
# start_azaharplus.sh's "prepare shaders before start" (es_features-extra.cfg): BANANA_PREPARE_SHADERS=1 reaches the
# program only when the game's (or system's) row says on - AzaharPlus then waits at load until the game's cached
# shaders and pipelines are all built (patch 0009). The launcher's own line, run with a fake get_setting.
HERE=$(cd "$(dirname "$0")/.." && pwd); S=$HERE/sideload/start_azaharplus.sh; fail=0
bad() { echo "FAIL azaharplus-launch: $*"; fail=1; }
L=$(grep -n 'BANANA_PREPARE_SHADERS' "$S" | head -1 | cut -d: -f2-)
[ -n "$L" ] || { echo "FAIL azaharplus-launch: start_azaharplus.sh never sets BANANA_PREPARE_SHADERS"; exit 1; }
for v in on off "" junk; do
    got=$(PLATFORM=3ds GAME=g.3ds V=$v bash -c 'get_setting() { [ "$1" = prepare_shaders_before_start ] && echo "$V"; }; unset BANANA_PREPARE_SHADERS; '"$L"'; echo "${BANANA_PREPARE_SHADERS-unset}"')
    want=unset; [ "$v" = on ] && want=1
    [ "$got" = "$want" ] || bad "setting '$v' gives BANANA_PREPARE_SHADERS=$got, want $want"
done
# the row exists, off by default (an option: a longer start for those who want it)
# the option's row: shader-prep's, for AzaharPlus (rocknix-options shows it), the key the line above reads, off by default
[ "$(sh "$HERE/../system/rootfs/usr/libexec/banana/shader-prep" caps 3ds azaharplus azaharplus-sa | head -n 1)" = \
    "before key=prepare_shaders_before_start on=on off=off default=off" ] ||
    bad "shader-prep has no 'Compile shaders before start' for AzaharPlus, key prepare_shaders_before_start, off by default"
[ $fail = 0 ] && echo "ok azaharplus-launch"
exit $fail
