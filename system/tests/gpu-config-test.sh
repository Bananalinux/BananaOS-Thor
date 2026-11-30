#!/bin/sh
# The AYN Thor's GPU driver settings (docs/review/19-gpu-stack.md): the drirc file Buildroot installs as
# /usr/share/drirc.d/01-banana-turnip.conf is well-formed and names only options Mesa 26.2.8's Turnip and freedreno
# declare (the list below was taken from Mesa's sources; with MESA_SRC=<a Mesa 26.2.x tree with buildroot/patches/mesa3d
# applied> it is checked against them and against Mesa's driconf.dtd too), and the Thor's profile gives every program
# Mesa's database shader cache through hw-env.
#   sh system/tests/gpu-config-test.sh
cd "$(dirname "$0")/../.." || exit 1
DRIRC=buildroot/board/thor/turnip-drirc.conf
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
PY=$(command -v python3 || command -v python)

# <driver> <option> pairs in the file
opts=$("$PY" -c '
import sys, xml.etree.ElementTree as ET
for d in ET.parse(sys.argv[1]).getroot().iter("device"):
    for o in d.iter("option"):
        print(d.get("driver"), o.get("name"))' "$DRIRC" 2>&1)
check $? 0 "the drirc file is well-formed XML"
# Mesa 26.2.6/26.2.8: tu_drirc_gen.py (tu_autotune_flags from buildroot/patches/mesa3d 0004) and, for msm,
# driinfo_freedreno.h with driinfo_gallium.h
known="turnip:tu_autotune_flags turnip:tu_autotune_algorithm turnip:tu_allow_concurrent_binning
turnip:tu_override_uncached_as_cache_coherent turnip:heap_memory_percent msm:disable_explicit_sync_heuristic
msm:disable_throttling msm:heap_memory_percent msm:mesa_glthread_driver"
unknown=
for p in $(echo "$opts" | tr ' ' ':'); do
    case " $(echo $known) " in *" $p "*) ;; *) unknown="$unknown $p" ;; esac
done
check "${unknown:-none}" none "every option is one Mesa declares for its driver"
check "$(echo "$opts" | grep -c .)" 3 "three settings: adapt, and the two compositors' sync"
if [ -n "$MESA_SRC" ]; then
    xmllint --noout --dtdvalid "$MESA_SRC/src/util/driconf.dtd" "$DRIRC" 2>/dev/null
    check $? 0 "valid against $MESA_SRC's driconf.dtd"
fi

# hw-env with the Thor's profile: the shader cache as Mesa's database (and a launcher's own value still wins)
v=$(env -i PATH="$PATH" BANANA_HW_CONF=system/rootfs/etc/banana/hw/thor.conf \
    sh -c '. system/rootfs/usr/libexec/banana/hw-env; echo "$MESA_DISK_CACHE_DATABASE"')
check "$v" 1 "hw-env: MESA_DISK_CACHE_DATABASE=1 from thor.conf"
v=$(env -i PATH="$PATH" BANANA_HW_CONF=system/rootfs/etc/banana/hw/thor.conf MESA_DISK_CACHE_DATABASE=0 \
    sh -c '. system/rootfs/usr/libexec/banana/hw-env; echo "$MESA_DISK_CACHE_DATABASE"')
check "$v" 0 "hw-env: a value already set wins"

echo "gpu-config: $passed passed, $failed failed"
[ "$failed" = 0 ]
