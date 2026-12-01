#!/bin/sh
# The ROCKNIX frontend layer's checks, no ROCKNIX needed: es-systems-to-banana.py on a sample es_systems.cfg in the
# shape ROCKNIX writes it (each system's default emulator and core into runemu.sh, the extensions, the folder, a
# system with its own command, the menu's own pages after), and the start script and installer parse.
HERE=$(cd "$(dirname "$0")/.." && pwd)
C=$HERE/packages/ui/banana-frontend/sources/es-systems-to-banana.py
fail=0
out=$(python3 -I "$C" "$HERE/tests/es_systems.cfg") || { echo "FAIL rocknix: the converter failed"; exit 1; }
want() { printf '%s\n' "$out" | grep -qxF -- "$1" || { echo "FAIL rocknix: no line '$1'"; fail=1; }; }
want '[nds]'
want 'perf = steady'
want 'run = /usr/libexec/banana/run-rocknix nds %ROM% --core=melonds-sa --emulator=melonds --controllers=""'
want 'ext = nds zip 7z'
want 'folder = /storage/roms/nds'
want 'run = /usr/libexec/banana/run-rocknix gba %ROM% --core=mgba --emulator=retroarch --controllers=""'
want 'run = %ROM%'
want 'run = banana:files'
# ROCKNIX's "pc" (DOS) as the menu's [dos], still started as ROCKNIX's pc; the menu's [pc] is the PC games hub, in
# roms/windows
want '[dos]'
want 'run = /usr/libexec/banana/run-rocknix pc %ROM% --core=dosbox_pure --emulator=retroarch --controllers=""'
want 'run = /usr/libexec/banana/run-pc %ROM%'
want 'folder = /storage/roms/windows'
[ "$(printf '%s\n' "$out" | grep -c '^\[pc\]$')" = 1 ] || { echo "FAIL rocknix: [pc] isn't the PC games hub alone"; fail=1; }
# AUX-06: the user's es_systems.cfg cut short: the image's list instead, not a menu with no systems
T=$(mktemp -d); printf '<systemList><system>' > "$T/es_systems.cfg"
o6=$(BANANA_ES_FALLBACK="$HERE/tests/es_systems.cfg" python3 -I "$C" "$T/es_systems.cfg" 2>"$T/err") || { echo "FAIL rocknix: AUX-06: the converter died on a broken list: $(tail -n 1 "$T/err")"; fail=1; }
printf '%s\n' "$o6" | grep -qxF '[nds]' || { echo "FAIL rocknix: AUX-06: no systems from the image's list"; fail=1; }
grep -q "the image's list instead" "$T/err" || { echo "FAIL rocknix: AUX-06: the fallback wasn't logged"; fail=1; }
rm -rf "$T"
# es_systems_custom.cfg beside the list: its systems join (PokeDaisy's), one of the same name replaces the image's
T=$(mktemp -d)
cp "$HERE/tests/es_systems.cfg" "$T/es_systems.cfg"
cat > "$T/es_systems_custom.cfg" <<'XML'
<?xml version="1.0"?>
<systemList>
  <system><name>pokedaisy-gba</name><fullname>Game Boy Advance (PokeDaisy)</fullname><path>/storage/roms/gba</path>
    <extension>.gba .zip .bps</extension><command>/storage/pokedaisy/pokedaisy-rom.sh %ROM%</command></system>
  <system><name>nds</name><fullname>Nintendo DS (mine)</fullname><path>/storage/roms/nds</path>
    <extension>.nds</extension><command>/x/mine.sh %ROM%</command></system>
</systemList>
XML
custom=$(python3 -I "$C" "$T/es_systems.cfg") || { echo "FAIL rocknix: the converter failed with a custom list"; fail=1; }
rm -rf "$T"
has() { printf '%s\n' "$custom" | grep -qxF -- "$1" || { echo "FAIL rocknix (custom): no line '$1'"; fail=1; }; }
has '[pokedaisy-gba]'
has 'run = /storage/pokedaisy/pokedaisy-rom.sh %ROM%'
has 'ext = gba zip bps'
has 'run = /x/mine.sh %ROM%'
[ "$(printf '%s\n' "$custom" | grep -c '^\[nds\]$')" = 1 ] || { echo "FAIL rocknix (custom): [nds] twice"; fail=1; }
bash -n "$HERE/packages/ui/banana-frontend/sources/start_banana.sh" || { echo "FAIL rocknix: start_banana.sh"; fail=1; }
sh -n "$HERE/../tools/rocknix-banana.sh" || { echo "FAIL rocknix: rocknix-banana.sh"; fail=1; }
sh "$HERE/tests/services.sh" || fail=1
sh "$HERE/tests/backlight.sh" || fail=1
sh "$HERE/tests/panel-guard.sh" || fail=1
sh "$HERE/tests/perf.sh" || fail=1
sh "$HERE/tests/handheld.sh" || fail=1
sh "$HERE/tests/osd.sh" || fail=1
sh "$HERE/tests/options.sh" || fail=1
sh "$HERE/tests/azaharplus-config.sh" || fail=1
sh "$HERE/tests/azaharplus-install.sh" || fail=1
sh "$HERE/tests/azaharplus-launch.sh" || fail=1
sh "$HERE/tests/shader-options.sh" || fail=1
bash -n "$HERE/sideload/start_azaharplus.sh" || { echo "FAIL rocknix: start_azaharplus.sh"; fail=1; }
sh "$HERE/tests/register.sh" || fail=1
sh "$HERE/tests/thor.sh" || fail=1
sh "$HERE/tests/sideload-kit.sh" || fail=1
sh "$HERE/tests/libcheck.sh" || fail=1
sh "$HERE/tests/sideload-update.sh" || fail=1
sh "$HERE/tests/sideload-apps.sh" || fail=1
sh "$HERE/tests/banana-wl-session.sh" || fail=1
sh "$HERE/tests/steam-thorbtn.sh" || fail=1
# EXT-08: a Banana package's PKG_SHA256 is a whole sha256, and the same as the Buildroot package's hash for the same
# archive (one pin, two builds). (bananagba-lr, banananes-lr, bananasnes-lr, bananads-sa and bananafront-sa have none
# yet: their archives couldn't be fetched to hash; when they get one, make every PKG_URL package need it:
# grep -q '^PKG_SHA256="[0-9a-f]\{64\}"' for each package.mk with a PKG_URL)
for mk in "$HERE"/packages/*/*/package.mk "$HERE"/packages/*/*/*/package.mk; do
    h=$(sed -n 's/^PKG_SHA256="\(.*\)"$/\1/p' "$mk"); [ -n "$h" ] || continue
    echo "$h" | grep -qx '[0-9a-f]\{64\}' || { echo "FAIL rocknix: EXT-08: a bad PKG_SHA256 in ${mk#$HERE/}"; fail=1; }
    v=$(sed -n 's/^PKG_VERSION="\(.*\)"$/\1/p' "$mk")
    br=$(grep -l "$v" "$HERE"/../buildroot/package/*/*.hash 2>/dev/null | head -n 1)
    [ -z "$br" ] || grep -q "$h" "$br" || { echo "FAIL rocknix: EXT-08: ${mk#$HERE/}'s PKG_SHA256 isn't ${br##*/}'s"; fail=1; }
done
for p in apps/banana-apps emulators/standalone/mame-gnw; do
    grep -q '^PKG_SHA256="[0-9a-f]\{64\}"' "$HERE/packages/$p/package.mk" || { echo "FAIL rocknix: EXT-08: no PKG_SHA256 in $p"; fail=1; }
done
for f in "$HERE"/packages/emulators/standalone/*/scripts/*.sh; do bash -n "$f" || { echo "FAIL rocknix: $f"; fail=1; }; done
sh "$HERE/tests/bananads-sway.sh" || fail=1
sh "$HERE/tests/gamepanel-sway.sh" || fail=1
bash -n "$HERE/packages/ui/banana-frontend/sources/099-banana-frontend" || { echo "FAIL rocknix: 099-banana-frontend"; fail=1; }
# ROCKNIX's real image, when one is given (ROCKNIX_ROOTFS: an extracted SM8550 root fs; ROCKNIX_BUILD: an aarch64
# build of banana-ui and its helpers): tests/real-image.sh
if [ -n "$ROCKNIX_ROOTFS" ]; then sh "$HERE/tests/real-image.sh" "$ROCKNIX_ROOTFS" $ROCKNIX_BUILD || fail=1; fi
grep -q "^commit=[0-9a-f]\{40\}$" "$HERE/ROCKNIX" || { echo "FAIL rocknix: no ROCKNIX commit in rocknix/ROCKNIX"; fail=1; }
[ $fail = 0 ] && echo "rocknix: all passed"
exit $fail
