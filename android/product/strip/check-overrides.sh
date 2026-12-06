#!/bin/sh
# BananaOS: list the names in strip/Android.mk's LOCAL_OVERRIDES_PACKAGES that no makefile in a synced LineageOS
# tree defines. An override of an undefined name is silently ignored by the build (build/make/core/main.mk filters
# by name), so a module renamed upstream would quietly come back into the image. Run after every sync:
#
#     android/product/strip/check-overrides.sh ~/lineage           # the tree root (has build/, packages/, ...)
#     android/product/strip/check-overrides.sh ROOT1 ROOT2 ...     # several partial checkouts
#
# Output: one line per name, "ok <name> <file>" or "MISSING <name>". Exit status 1 if any name is missing.
# Names that are expected to be missing in some configurations are marked "(optional)" and do not fail the run.

set -u

here=$(cd "$(dirname "$0")" && pwd)
mk="$here/Android.mk"

[ $# -ge 1 ] || { echo "usage: $0 TREE_ROOT [MORE_ROOTS...]" >&2; exit 2; }
for r in "$@"; do
    [ -d "$r" ] || { echo "$0: $r is not a directory" >&2; exit 2; }
done

# Defined only by some configurations or by optional repositories (vendor/gapps for the full edition; *Hsum,
# *Go and AudioFX need product switches the Thor does not set). Missing them is not an error.
optional=" TelephonyProviderHsum Launcher3Go Launcher3QuickStepGo AudioFX Velvet VelvetTitan AndroidAutoStub "

# Every name listed after LOCAL_OVERRIDES_PACKAGES := up to the end of the continued lines.
names=$(awk '
    /^LOCAL_OVERRIDES_PACKAGES[ \t]*:=/ { on = 1; sub(/^[^=]*=/, ""); }
    on {
        cont = ($0 ~ /\\[ \t]*$/);
        gsub(/\\/, " ");
        n = split($0, w, /[ \t]+/);
        for (i = 1; i <= n; i++) if (w[i] != "") print w[i];
        if (!cont) on = 0;
    }' "$mk" | sort -u)

status=0
for n in $names; do
    hit=$(grep -rlE --include=Android.bp --include=Android.mk \
            -e "^[[:space:]]*name:[[:space:]]*\"$n\"" \
            -e "^[[:space:]]*LOCAL_(MODULE|PACKAGE_NAME)[[:space:]]*:?=[[:space:]]*$n[[:space:]]*\$" \
            "$@" 2>/dev/null | grep -v "^$mk\$" | head -n 1)
    if [ -n "$hit" ]; then
        echo "ok $n $hit"
    else
        case "$optional" in
            *" $n "*) echo "MISSING $n (optional)" ;;
            *) echo "MISSING $n"; status=1 ;;
        esac
    fi
done
exit $status
