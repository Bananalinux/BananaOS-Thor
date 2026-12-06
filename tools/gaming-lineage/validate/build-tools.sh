#!/usr/bin/env bash
# Builds the validator's host tools into $cache/bin from the upstream sources fetch.sh put in $cache/src:
#   bpcheck     Blueprint's own parser (build/blueprint/parser, android-17.0.0_r1) + bpcheck/main.go
#   bpfmt       Blueprint's formatter, the same parser
#   checkpolicy, secilc   from LineageOS's external/selinux (lineage-24.0, SELinux 3.7+): distributions' older
#               checkpolicy rejects Android 17's policy (e.g. "policycap functionfs_seclabel")
# Needs go (1.22+), a C compiler, make, flex and bison. Rebuilt only when the sources change.
#   build-tools.sh [cache dir]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cache=${1:-${GL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/gaming-lineage-validate}}
bin=$cache/bin
mkdir -p "$bin" "$cache/build"

stamp_of() { cat "$@" 2>/dev/null | sha256sum | cut -c1-16; }

# --- bpcheck and bpfmt (no network: the parser package is copied in, so no go.sum or module download) ---
bp_stamp=$(stamp_of "$cache/src/blueprint.rev" "$here/bpcheck/main.go")
if [ ! -x "$bin/bpcheck" ] || [ ! -x "$bin/bpfmt" ] || [ "$(cat "$bin/.bp.stamp" 2>/dev/null)" != "$bp_stamp" ]; then
    command -v go >/dev/null || { echo "build-tools.sh: go is not installed" >&2; exit 1; }
    b=$cache/build/bp
    rm -rf "$b"
    mkdir -p "$b/parser" "$b/cmd/bpcheck" "$b/cmd/bpfmt"
    for f in "$cache/src/blueprint/parser/"*.go; do
        case $f in *_test.go) continue ;; esac
        cp "$f" "$b/parser/"
    done
    cp "$here/bpcheck/main.go" "$b/cmd/bpcheck/main.go"
    sed 's|"github.com/google/blueprint/parser"|"glvalidate/parser"|' "$cache/src/blueprint/bpfmt/bpfmt.go" \
        > "$b/cmd/bpfmt/main.go"
    printf 'module glvalidate\n\ngo 1.22\n' > "$b/go.mod"
    (cd "$b" && GOFLAGS=-mod=mod GOTOOLCHAIN=local CGO_ENABLED=0 go build -o "$bin/bpcheck" ./cmd/bpcheck &&
        GOFLAGS=-mod=mod GOTOOLCHAIN=local CGO_ENABLED=0 go build -o "$bin/bpfmt" ./cmd/bpfmt)
    echo "$bp_stamp" > "$bin/.bp.stamp"
    echo "built bpcheck, bpfmt"
fi

# --- checkpolicy and secilc ---
se_stamp=$(stamp_of "$cache/src/selinux.rev")
if [ ! -x "$bin/checkpolicy" ] || [ ! -x "$bin/secilc" ] || [ "$(cat "$bin/.se.stamp" 2>/dev/null)" != "$se_stamp" ]; then
    for t in make flex bison; do
        command -v $t >/dev/null || { echo "build-tools.sh: $t is not installed" >&2; exit 1; }
    done
    b=$cache/build/selinux
    rm -rf "$b"
    cp -r "$cache/src/selinux" "$b"
    rm -rf "$b/.git"
    j=$(nproc 2>/dev/null || echo 4)
    make -s -C "$b/libsepol/src" -j"$j" libsepol.a CFLAGS="-O2 -w" >/dev/null
    # libsepol's own headers, never a distribution's older libsepol-dev: sepol/*.h from libsepol/include, and
    # sepol/cil/cil.h, which the source tree keeps at libsepol/cil/include/cil/ (libsepol's "make install" puts it
    # under sepol/cil/; without this, secilc.c finds no header on a clean machine, or the system's 3.5 one)
    mkdir -p "$b/inc/sepol"
    cp -r "$b/libsepol/cil/include/cil" "$b/inc/sepol/cil"
    inc="-I$b/libsepol/include -I$b/inc"
    make -s -C "$b/checkpolicy" -j"$j" checkpolicy CFLAGS="-O2 -w $inc" LIBSEPOLA="$b/libsepol/src/libsepol.a" >/dev/null
    # secilc's Makefile links with -lsepol: -L makes that the libsepol.a built above, not a distribution's
    make -s -C "$b/secilc" -j"$j" secilc CFLAGS="-O2 -w $inc" LDFLAGS="-L$b/libsepol/src" LIBSEPOLA="$b/libsepol/src/libsepol.a" >/dev/null
    cp "$b/checkpolicy/checkpolicy" "$b/secilc/secilc" "$bin/"
    rm -rf "$b"
    echo "$se_stamp" > "$bin/.se.stamp"
    echo "built checkpolicy $(cat "$cache/src/selinux/checkpolicy/VERSION"), secilc"
fi
