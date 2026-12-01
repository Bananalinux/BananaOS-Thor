#!/bin/sh
# Check DS-Forever out at the commit pinned in UPSTREAM into ./upstream. Upstream files are never edited: every Linux
# difference lives in shim/, host/ or the build files. Re-run after changing the pin.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
url=$(sed -n 's/^url=//p' "$here/UPSTREAM")
commit=$(sed -n 's/^commit=//p' "$here/UPSTREAM")
dir="$here/upstream"
if [ ! -d "$dir/.git" ]; then
    git clone --filter=blob:none --no-checkout "$url" "$dir"
fi
cd "$dir"
if ! git cat-file -e "$commit^{commit}" 2>/dev/null; then git fetch origin "$commit" || git fetch origin; fi
git -c advice.detachedHead=false checkout --force "$commit"
# the merge check (acceptance 4): the checkout must be exactly the pinned tree
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then echo "upstream tree differs from $commit" >&2; exit 1; fi
echo "upstream at $(git rev-parse HEAD)"
