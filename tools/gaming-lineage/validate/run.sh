#!/usr/bin/env bash
# The gaming LineageOS validator: the cheap, device-free checks every change under android/, tools/gaming-lineage/,
# docs/gaming-lineage/ and .github/ must pass. A full LineageOS build needs ~300 GB and 32 GB RAM; this runs in a
# few minutes on a laptop or a GitHub runner and checks what can be checked without one (README.md here).
#
#   tools/gaming-lineage/validate/run.sh [options]
#     --repo DIR       validate another checkout (e.g. a worktree) instead of the one this script is in
#     --cache DIR      where upstream clones and built tools live
#                      (default $GL_CACHE, else ${XDG_CACHE_HOME:-~/.cache}/gaming-lineage-validate; ~450 MB)
#     --offline        do not fetch; use the cache as it is
#     --only a,b       run only these checks: names scripts xml bp mk props overlays aapt2 initrc sepolicy tests
#     --skip a,b       skip these checks
#     --no-tests       same as --skip tests
#
# Exit status 0 = every check passed (warnings allowed), 1 = at least one check failed.
# Needs: git, go, a C compiler, make, flex, bison, m4, python3, curl, unzip (Ubuntu: see .github/workflows/gaming-lineage.yml).
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
cache=${GL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/gaming-lineage-validate}
offline=0
only=""
skip=""
while [ $# -gt 0 ]; do
    case "$1" in
        --repo) repo=$(cd "$2" && pwd); shift 2 ;;
        --cache) cache=$2; shift 2 ;;
        --offline) offline=1; shift ;;
        --only) only=",$2,"; shift 2 ;;
        --skip) skip="$skip,$2,"; shift 2 ;;
        --no-tests) skip="$skip,tests,"; shift ;;
        -h|--help) sed -n '2,17p' "$0"; exit 0 ;;
        *) echo "run.sh: unknown option $1" >&2; exit 2 ;;
    esac
done
mkdir -p "$cache"
cache=$(cd "$cache" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/gl-validate.XXXXXX")
trap 'rm -rf "$out"' EXIT
export GL_REPO=$repo GL_CACHE=$cache GL_OUT=$out
export PATH="$cache/bin:$PATH"
want() { case "$skip" in *",$1,"*) return 1 ;; esac; [ -z "$only" ] || case "$only" in *",$1,"*) return 0 ;; *) return 1 ;; esac; }

echo "== validating $repo"
echo "== cache $cache"
if [ $offline = 0 ]; then
    "$here/fetch.sh" "$cache" || { echo "run.sh: fetching the upstream trees failed (use --offline to try the cache)"; exit 1; }
fi
"$here/build-tools.sh" "$cache" || { echo "run.sh: building the host tools failed"; exit 1; }
for f in "$cache"/src/*.rev; do printf '   %-18s %s\n' "$(basename "$f" .rev)" "$(cut -c1-12,41- "$f")"; done

# the repository's files under the given paths (git's view; a plain walk for an exported tree)
list_files() {
    if git -C "$repo" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
        (cd "$repo" && git ls-files -co --exclude-standard -- "$@")
    else
        (cd "$repo" && find "$@" -type f -not -path '*/.git/*' 2>/dev/null)
    fi
}

results=()
run_check() {   # name, command...
    local name=$1; shift
    want "$name" || return 0
    echo
    echo "== $name"
    local t0=$SECONDS
    if "$@"; then
        results+=("PASS  $name ($((SECONDS - t0))s)")
    else
        results+=("FAIL  $name ($((SECONDS - t0))s)")
    fi
}

for c in names scripts xml bp mk props overlays initrc; do
    run_check "$c" python3 "$here/lint.py" "$c"
done
run_check sepolicy python3 "$here/sepolicy_check.py"

# aapt2: compile and link every overlay the way Soong does, with the SDK's aapt2 (tools/gaming-lineage/overlay-compile.sh)
aapt2_check() {
    local tool=$repo/tools/gaming-lineage/overlay-compile.sh
    [ -f "$tool" ] || tool=$here/../overlay-compile.sh
    if [ ! -f "$tool" ]; then
        echo "WARN  [aapt2] tools/gaming-lineage/overlay-compile.sh not in this checkout: skipped"
        return 0
    fi
    local dirs=() m
    while IFS= read -r m; do
        grep -q '<overlay' "$m" && dirs+=("$(dirname "$m")")
    done < <(list_files android | grep 'AndroidManifest.xml$' | sed "s|^|$repo/|")
    [ ${#dirs[@]} -gt 0 ] || { echo "no overlays"; return 0; }
    HYPNOS_SDK_DIR=${HYPNOS_SDK_DIR:-$cache/sdk} bash "$tool" "${dirs[@]}"
}
run_check aapt2 aapt2_check

# host tests: every repo test of the LineageOS route, found by name (README.md: "Host tests")
tests_check() {
    local rc=0 t list
    list=$(list_files android tools/gaming-lineage |
        grep -E '(^|/)tests?/(run\.sh|[^/]*-test\.sh|test-[^/]*\.sh|test_[^/]*\.py|[^/]*_test\.py)$' |
        grep -v '^tools/gaming-lineage/validate/tests/fixtures/' | sort)
    [ -n "$list" ] || { echo "no host tests found"; return 0; }
    for t in $list; do
        local log=$out/test.log t0=$SECONDS st
        case $t in
            *.py) (cd "$repo" && timeout 900 python3 "$t") > "$log" 2>&1 ;;
            *) if head -n1 "$repo/$t" | grep -q bash; then
                   (cd "$repo" && timeout 900 bash "$t") > "$log" 2>&1
               else
                   (cd "$repo" && timeout 900 sh "$t") > "$log" 2>&1
               fi ;;
        esac
        st=$?
        if [ $st = 0 ]; then
            echo "PASS  $t ($((SECONDS - t0))s)"
        else
            echo "FAIL  $t (exit $st); last lines:"
            tail -n 25 "$log" | sed 's/^/      /'
            rc=1
        fi
    done
    return $rc
}
run_check tests tests_check

echo
echo "== summary ($repo)"
fail=0
for r in "${results[@]}"; do
    echo "   $r"
    case $r in FAIL*) fail=1 ;; esac
done
exit $fail
