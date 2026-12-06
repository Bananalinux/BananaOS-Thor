#!/bin/sh
# check-product.sh: check BananaOS's LineageOS product (lineage_banana_thor) against shallow clones of the
# LineageOS repositories it builds on: a cheap stand-in for "lunch" on a machine without a 300 GB tree.
#
#   tools/gaming-lineage/fetch-clones.sh /path/to/top        # once: the pinned trees, ~150 MB
#   tools/gaming-lineage/check-product.sh /path/to/top [options]
#
# TOP is laid out like a LineageOS checkout (device/ayn/odin2thor, vendor/lineage, build/make, ...); any subset
# works, and a real checkout works too. This repository is linked in as TOP/vendor/banana. Defaults: the product
# lineage_banana_thor, the manifest android/manifest/banana.xml, exactly one HOME app (BananaLauncher when
# BANANA_LAUNCHER=banana, the default; Cocoon when BANANA_LAUNCHER=cocoon), and the stock launchers (Launcher3,
# Launcher3QuickStep, Trebuchet...) forbidden: LineageOS still adds Launcher3QuickStep, so an installed module must
# override it (strip.mk's BananaStrip does). BANANA_* switches are taken from the environment or -D NAME=VALUE.
#
# Options are passed to check_product.py: -D BANANA_EDITION=full, --expect-external A,B, --require, --forbid, -v.
# Exit status: 0 no errors, 1 errors, 2 usage.
set -eu
[ $# -ge 1 ] || { sed -n '2,14p' "$0"; exit 2; }
TOP=$1
shift
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
exec python3 -I "$HERE/check_product.py" --top "$TOP" --banana "$REPO" \
    --manifest "$REPO/android/manifest/banana.xml" \
    --forbid Launcher3,Launcher3QuickStep,Launcher3QuickStepGo,Trebuchet,TrebuchetQuickStep "$@"
