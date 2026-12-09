#!/bin/sh
# check-product.sh: check HypnOS's LineageOS product (lineage_hypnos_thor) against shallow clones of the
# LineageOS repositories it builds on: a cheap stand-in for "lunch" on a machine without a 300 GB tree.
#
#   tools/gaming-lineage/fetch-clones.sh /path/to/top        # once: the pinned trees, ~150 MB
#   tools/gaming-lineage/check-product.sh /path/to/top [options]
#
# TOP is laid out like a LineageOS checkout (device/ayn/odin2thor, vendor/lineage, build/make, ...); any subset
# works, and a real checkout works too. This repository is linked in as TOP/vendor/hypnos. Defaults: the product
# lineage_hypnos_thor, the manifest android/manifest/hypnos.xml, exactly one HOME app (HypnosLauncher when
# HYPNOS_LAUNCHER=hypnos, the default; Cocoon when HYPNOS_LAUNCHER=cocoon), and the stock launchers (Launcher3,
# Launcher3QuickStep, Trebuchet...) forbidden: LineageOS still adds Launcher3QuickStep, so an installed module must
# override it (strip.mk's HypnosStrip does). HYPNOS_* switches are taken from the environment or -D NAME=VALUE.
#
# Options are passed to check_product.py: -D HYPNOS_EDITION=full, --expect-external A,B, --require, --forbid, -v
# (--forbid adds to the stock launchers above; each list option may be given more than once).
# A --forbid name that no module defines tests nothing: an error in a full checkout (frameworks/base,
# packages/apps, build/soong present) or when it is named like ours (Hypnos*, Cocoon*, ThorMenu*); in the shallow
# clones a warning when it is close to a defined name (misspelt), else INFO (its repository may not be cloned).
# Exit status: 0 no errors, 1 errors, 2 usage.
set -eu
usage() { sed -n '2,/^set -eu/p' "$0" | sed '$d'; }
[ $# -ge 1 ] || { usage; exit 2; }
case "$1" in -h|--help) usage; exit 0 ;; esac
TOP=$1
shift
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
exec python3 -I "$HERE/check_product.py" --top "$TOP" --hypnos "$REPO" \
    --manifest "$REPO/android/manifest/hypnos.xml" \
    --forbid Launcher3,Launcher3QuickStep,Launcher3QuickStepGo,Trebuchet,TrebuchetQuickStep "$@"
