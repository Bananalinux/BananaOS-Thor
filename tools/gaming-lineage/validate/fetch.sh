#!/usr/bin/env bash
# Fetch (or refresh) the upstream trees listed in upstream.lock into the validator's cache.
#   fetch.sh [cache dir]      default: $GL_CACHE, else ${XDG_CACHE_HOME:-$HOME/.cache}/gaming-lineage-validate
# A tree is re-cloned only when its line in upstream.lock changes (the line is stored next to the clone).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cache=${1:-${GL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/gaming-lineage-validate}}
mkdir -p "$cache/src"

fetch_one() {
    local name=$1 url=$2 ref=$3
    shift 3
    local dir="$cache/src/$name" stamp="$cache/src/$name.lock"
    local want="$name $url $ref $*"
    if [ -d "$dir/.git" ] && [ -f "$stamp" ] && [ "$(cat "$stamp")" = "$want" ]; then
        return 0
    fi
    rm -rf "$dir" "$stamp" "$dir.rev"
    local try
    for try in 1 2 3; do
        if [ $# -gt 0 ]; then
            git -c advice.detachedHead=false clone -q --depth 1 --filter=blob:none --no-checkout -b "$ref" "$url" "$dir" &&
                git -C "$dir" sparse-checkout set --no-cone "$@" &&
                git -c advice.detachedHead=false -C "$dir" checkout -q && break
        else
            git -c advice.detachedHead=false clone -q --depth 1 -b "$ref" "$url" "$dir" && break
        fi
        rm -rf "$dir"
        [ "$try" = 3 ] || sleep $((try * 5))
    done
    [ -d "$dir/.git" ] || { echo "fetch.sh: could not fetch $name ($url $ref)" >&2; return 1; }
    git -C "$dir" log -1 --format="%H %cs" > "$dir.rev"
    printf '%s' "$want" > "$stamp"
    echo "fetched $name @ $(cut -c1-12 "$dir.rev")"
}

pids=()
while read -r name url ref rest; do
    case "$name" in ''|'#'*) continue ;; esac
    # shellcheck disable=SC2086  # the sparse paths are meant to split
    fetch_one "$name" "$url" "$ref" $rest &
    pids+=($!)
done < "$here/upstream.lock"
rc=0
for p in "${pids[@]}"; do wait "$p" || rc=1; done
exit $rc
