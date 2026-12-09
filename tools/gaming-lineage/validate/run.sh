#!/usr/bin/env bash
# The gaming LineageOS validator: the cheap, device-free checks every change under android/, tools/gaming-lineage/,
# docs/gaming-lineage/ and .github/ must pass. A full LineageOS build needs ~300 GB and 32 GB RAM; this runs in a
# few minutes on a laptop or a GitHub runner and checks what can be checked without one (docs/gaming-lineage/BUILD.md,
# "What CI checks, and what it cannot").
#
#   tools/gaming-lineage/validate/run.sh [options]
#     --repo DIR       validate another checkout (e.g. a worktree) instead of the one this script is in
#     --cache DIR      where upstream clones and built tools live
#                      (default $GL_CACHE, else ${XDG_CACHE_HOME:-~/.cache}/gaming-lineage-validate; ~450 MB)
#     --offline        do not fetch; use the cache as it is
#     --only a,b       run only these checks: names scripts xml bp mk props overlays aapt2 initrc sepolicy tests
#     --skip a,b       skip these checks
#     --no-tests       same as --skip tests
#     --jobs N         run the host tests N at a time (default: the number of CPUs)
#
# Exit status 0 = every check passed (warnings allowed), 1 = at least one check failed, 2 = bad options.
# Needs: git, go, a C compiler, make, flex, bison, m4, python3, curl, unzip (Ubuntu: see .github/workflows/gaming-lineage.yml).
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
cache=${GL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/gaming-lineage-validate}
offline=0
jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
only=""
skip=""
while [ $# -gt 0 ]; do
    case "$1" in
        --repo|--cache|--only|--skip|--jobs)
            [ $# -ge 2 ] || { echo "run.sh: $1 needs a value" >&2; exit 2; } ;;
    esac
    case "$1" in
        # a --repo that is not a directory must stop the run: validating nothing would pass
        --repo) repo=$(cd "$2" 2>/dev/null && pwd) || { echo "run.sh: --repo $2: no such directory" >&2; exit 2; }
                shift 2 ;;
        --cache) cache=$2; shift 2 ;;
        --offline) offline=1; shift ;;
        --only) only="$only,$2,"; shift 2 ;;   # given twice: both lists
        --skip) skip="$skip,$2,"; shift 2 ;;
        --no-tests) skip="$skip,tests,"; shift ;;
        --jobs) case "${2:-}" in ''|*[!0-9]*|0) echo "run.sh: --jobs takes a positive number" >&2; exit 2 ;; esac
                jobs=$2; shift 2 ;;
        -h|--help) sed -n '2,/^set -uo/p' "$0" | sed '$d'; exit 0 ;;
        *) echo "run.sh: unknown option $1" >&2; exit 2 ;;
    esac
done
[ -d "$repo/android" ] || { echo "run.sh: $repo has no android/ folder: not a checkout to validate" >&2; exit 2; }
# a misspelt check name must stop the run: --only sepolcy would otherwise run nothing and pass
checks=" names scripts xml bp mk props overlays aapt2 initrc sepolicy tests "
for c in $(printf '%s' "$only,$skip" | tr ',' ' '); do
    case "$checks" in *" $c "*) ;; *) echo "run.sh: no check called '$c' (the checks:$checks)" >&2; exit 2 ;; esac
done
want() { case "$skip" in *",$1,"*) return 1 ;; esac; [ -z "$only" ] || case "$only" in *",$1,"*) return 0 ;; *) return 1 ;; esac; }
left=""
for c in $checks; do want "$c" && left="$left $c"; done
[ -n "$left" ] || { echo "run.sh: --only / --skip leave no check to run" >&2; exit 2; }   # nothing run: no pass
mkdir -p "$cache"
cache=$(cd "$cache" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/gl-validate.XXXXXX")
trap 'rm -rf "$out"' EXIT
export GL_REPO=$repo GL_CACHE=$cache GL_OUT=$out
export PATH="$cache/bin:$PATH"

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
    local t0=${CHECK_T0:-$SECONDS}
    if "$@"; then
        results+=("PASS  $name ($((SECONDS - t0))s)")
    else
        results+=("FAIL  $name ($((SECONDS - t0))s)")
    fi
}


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

# host tests: every repo test of the LineageOS route, found by name (docs/gaming-lineage/BUILD.md, "What CI checks").
# They run side by side (--jobs, default the CPU count; one at a time on bash before 4.3, which has no wait -n);
# the results are printed in name order once all are done, with the last lines of the log of any that failed.
run_one_test() {   # run_one_test TEST LOG: run TEST from the repository root; "status seconds" in LOG.st
    local t=$1 log=$2 t0=$SECONDS st
    case $t in
        *.py) (cd "$repo" && timeout 900 python3 "$t") > "$log" 2>&1 ;;
        *) if head -n1 "$repo/$t" | grep -q bash; then
               (cd "$repo" && timeout 900 bash "$t") > "$log" 2>&1
           else
               (cd "$repo" && timeout 900 sh "$t") > "$log" 2>&1
           fi ;;
    esac
    st=$?
    # a unittest file that runs no test (no unittest.main(), or every test skipped by a typo) exits 0 in silence
    if [ "$st" = 0 ] && [ "${t%.py}" != "$t" ] && grep -qE '^(import|from) unittest' "$repo/$t" &&
        ! grep -qE '^Ran [1-9][0-9]* tests? in ' "$log"; then
        echo "FAIL: $t ran no unittest test (no unittest.main()?)" >> "$log"
        st=1
    fi
    echo "$st $((SECONDS - t0))" > "$log.st"
}
tests_check() {
    local rc=0 t list i=0 st secs n=$jobs
    list=$(list_files android tools/gaming-lineage |
        grep -E '(^|/)tests?/(run\.sh|run-tests\.sh|[^/]*[-_]test\.sh|test-[^/]*\.sh|test_[^/]*\.py|[^/]*_test\.py)$' |
        grep -v '^tools/gaming-lineage/validate/tests/fixtures/' | sort)
    # none at all means the search broke (the repository has many): fail rather than pass with nothing run
    [ -n "$list" ] || { echo "no host tests found"; return 1; }
    if [ "${BASH_VERSINFO[0]}" -lt 4 ] || { [ "${BASH_VERSINFO[0]}" = 4 ] && [ "${BASH_VERSINFO[1]}" -lt 3 ]; }; then
        n=1
    fi
    mkdir -p "$out/tests"
    # longest first, by the last run's times (kept in the cache; a test not timed yet counts as long): the slowest
    # test then starts at once instead of last, which is most of the wall time
    local order
    order=$(for t in $list; do i=$((i + 1)); echo "$i $t"; done |
        awk -v f="$cache/test-seconds" 'BEGIN { while ((getline l < f) > 0) { split(l, a, " "); s[a[2]] = a[1] } }
                                        { print (($2 in s) ? s[$2] : 9999), $1, $2 }' | sort -k1,1nr -k2,2n)
    while read -r _ i t; do
        if [ "$n" -gt 1 ]; then
            while [ "$(jobs -rp | wc -l)" -ge "$n" ]; do wait -n 2>/dev/null || true; done
            run_one_test "$t" "$out/tests/$i.log" &
        else
            run_one_test "$t" "$out/tests/$i.log"
        fi
    done <<< "$order"
    wait
    i=0
    for t in $list; do
        i=$((i + 1))
        read -r st secs < "$out/tests/$i.log.st" && echo "$secs $t"
    done > "$out/test-seconds" && mv "$out/test-seconds" "$cache/test-seconds"
    i=0
    for t in $list; do
        i=$((i + 1))
        read -r st secs < "$out/tests/$i.log.st" || { st=1; secs=0; }
        local note=""
        if [ "$st" != 0 ] && [ "$n" -gt 1 ]; then
            # failed alongside the others: run it again alone, as before the tests ran side by side. A test that
            # only fails under load is timing-sensitive; it is reported, but it does not fail the check.
            mv "$out/tests/$i.log" "$out/tests/$i.parallel.log"
            run_one_test "$t" "$out/tests/$i.log"
            read -r st secs < "$out/tests/$i.log.st" || { st=1; secs=0; }
            [ "$st" = 0 ] && note=" (failed when run alongside the other tests, passed alone: timing-sensitive)"
        fi
        if [ "$st" = 0 ]; then
            echo "PASS  $t (${secs}s)$note"
        else
            echo "FAIL  $t (exit $st); its FAIL lines and last lines:"
            { grep -E -m 10 '(^|[^A-Za-z])FAIL' "$out/tests/$i.log" | sed 's/^/      /'; echo "      ..."
              tail -n 25 "$out/tests/$i.log" | sed 's/^/      /'; }
            rc=1
        fi
    done
    return $rc
}
# The host tests run in the background while the other checks run (most of them wait on a single process); their
# output is printed in its place at the end.
tests_pid=""
if want tests; then
    tests_t0=$SECONDS
    { tests_check > "$out/tests.out" 2>&1; echo $? > "$out/tests.rc"; } &
    tests_pid=$!
fi
for c in names scripts xml bp mk props overlays initrc; do
    run_check "$c" python3 "$here/lint.py" "$c"
done
run_check sepolicy python3 "$here/sepolicy_check.py"
run_check aapt2 aapt2_check
tests_result() {
    wait "$tests_pid"
    cat "$out/tests.out"
    return "$(cat "$out/tests.rc" 2> /dev/null || echo 1)"
}
[ -z "$tests_pid" ] || CHECK_T0=$tests_t0 run_check tests tests_result

echo
echo "== summary ($repo)"
fail=0
for r in "${results[@]}"; do
    echo "   $r"
    case $r in FAIL*) fail=1 ;; esac
done
exit $fail
