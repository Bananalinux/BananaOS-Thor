#!/bin/sh
# The fonts Android draws the companion with (Roboto, Noto Serif, Droid Sans Mono...), from the same files Robolectric's native
# runtime uses for upstream's reference renders: org.robolectric:nativeruntime-dist-compat (Apache-2.0 / OFL fonts), pinned by
# SHA-256. Unpacked into ./fonts (git-ignored). Only the fonts are taken; the jar's native library is not used.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
v=1.0.16
sha=2f4e879b00eed634d0e43353ecff80db4d5ce24b3b213d1e6053cb21b0ced10f
path=org/robolectric/nativeruntime-dist-compat/$v/nativeruntime-dist-compat-$v.jar
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Maven Central, or Google's mirror of it when Central rate-limits
curl -fsSL -o "$tmp/r.jar" "https://repo1.maven.org/maven2/$path" || curl -fsSL -o "$tmp/r.jar" "https://maven-central.storage-download.googleapis.com/maven2/$path"
echo "$sha  $tmp/r.jar" | sha256sum -c - >/dev/null
mkdir -p "$here/fonts"
cd "$tmp" && unzip -q -o r.jar 'fonts/*'
cp fonts/* "$here/fonts/"
echo "fonts in $here/fonts ($(ls "$here/fonts" | wc -l) files)"
