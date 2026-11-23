#!/bin/sh
# The sideload kit's optional parts for the owner's apps (rocknix/sideload/README.md, "PokeDaisy and Artemis"), on a
# made-up /storage: pokedaisy-install.sh puts PokeDaisy's packaged build into /storage/pokedaisy and its Ports script
# (the Apps tab's tile) into roms/ports, keeping the player's games, saves, states and settings, the replaced host as
# pokedaisy-linux.prev; artemis-install.sh puts the Artemis bundle into /storage/artemis as a whole (its libraries
# match its binary), keeping its logs and anything else of the user's there, and its Ports script; the pairing keys
# and settings (/storage/.config/Artemis Desktop Project) aren't touched. banana-kit-apply runs both when the kit has
# them, and a kit without them leaves what is installed alone.
HERE=$(cd "$(dirname "$0")/.." && pwd)
K=$HERE/sideload
PI=$K/pokedaisy/pokedaisy-install.sh
AI=$K/artemis/artemis-install.sh
fail=0
f() { echo "FAIL sideload-apps: $*"; fail=1; }
for s in "$PI" "$AI" "$K/pokedaisy/PokeDaisy.sh" "$K/pokedaisy/pokedaisy-rom.sh" "$K/artemis/Artemis.sh"; do
    [ -f "$s" ] || { f "missing $s"; continue; }
    case $s in *install.sh) bash --posix -n "$s" || f "$(basename "$s") isn't POSIX sh" ;; *) bash -n "$s" || f "$(basename "$s") doesn't parse" ;; esac
done
T=$(mktemp -d)
trap '[ -n "$KEEP" ] || rm -rf "$T"' EXIT
[ -n "$KEEP" ] && echo "$T"

# ---- PokeDaisy ----
# pdkit <dir> <tag>: what stage puts in kit/pokedaisy (the package build.sh makes, the launchers, the installer)
pdkit() {
    mkdir -p "$1/pkg/licenses"
    printf '#!/bin/sh\necho %s\n' "$2" > "$1/pkg/pokedaisy-linux"; chmod 755 "$1/pkg/pokedaisy-linux"
    for c in gba gbc ds; do echo "$2" > "$1/pkg/pokedaisy_${c}_libretro.so"; done
    echo "$2" > "$1/pkg/README.md"; echo lic > "$1/pkg/licenses/zlib.txt"; echo '{}' > "$1/pkg/config.json"
    cp "$K/pokedaisy/PokeDaisy.sh" "$K/pokedaisy/pokedaisy-rom.sh" "$PI" "$1/" 2>/dev/null
}
S=$T/storage; D=$S/pokedaisy; P=$S/roms/ports
pdkit "$T/pd1" v1
sh "$PI" "$T/pd1" "$D" "$P" >"$T/out" 2>&1 || f "pokedaisy: first install failed: $(cat "$T/out")"
[ "$("$D/pokedaisy-linux")" = v1 ] && [ -f "$D/pokedaisy_ds_libretro.so" ] && [ -f "$D/licenses/zlib.txt" ] || f "pokedaisy: the package isn't in $D"
[ -x "$D/pokedaisy-rom.sh" ] && [ -x "$P/PokeDaisy.sh" ] || f "pokedaisy: the launchers aren't in place (Ports script: the Apps tile)"
[ -d "$D/roms" ] && [ -d "$D/saves" ] && [ -d "$D/states" ] || f "pokedaisy: no roms/saves/states folders"
[ -e "$D/pokedaisy-linux.prev" ] && f "pokedaisy: a .prev with nothing replaced"
# the player's: games, saves, states, the host's settings, the launcher's, the unpacked/patched ROMs and list cache
echo rom > "$D/roms/a.gba"; echo sav > "$D/saves/a.gba.sav"; echo st > "$D/states/a.st"; echo 'scale_fit=1' > "$D/host.ini"
echo 'SHARED_SAVES=yes' > "$D/launcher.conf"; mkdir -p "$D/DATA/patched"; echo p > "$D/DATA/patched/x.gba"; echo c > "$D/DATA/gamelist.cache"
pdkit "$T/pd2" v2
sh "$PI" "$T/pd2" "$D" "$P" >/dev/null 2>&1 || f "pokedaisy: second install failed"
[ "$("$D/pokedaisy-linux")" = v2 ] && [ "$(cat "$D/pokedaisy_gba_libretro.so")" = v2 ] || f "pokedaisy: not updated to v2"
[ "$("$D/pokedaisy-linux.prev")" = v1 ] || f "pokedaisy: the replaced host isn't kept as pokedaisy-linux.prev"
for x in roms/a.gba saves/a.gba.sav states/a.st DATA/patched/x.gba DATA/gamelist.cache; do [ -f "$D/$x" ] || f "pokedaisy: $x lost"; done
[ "$(cat "$D/host.ini")" = scale_fit=1 ] && [ "$(cat "$D/launcher.conf")" = SHARED_SAVES=yes ] || f "pokedaisy: host.ini or launcher.conf replaced"
ls "$D" "$P" | grep -q '\.new$' && f "pokedaisy: .new files left"
rm "$T/pd2/pkg/pokedaisy-linux"
sh "$PI" "$T/pd2" "$D" "$P" >/dev/null 2>&1 && f "pokedaisy: a kit without pokedaisy-linux was installed"
[ "$("$D/pokedaisy-linux")" = v2 ] || f "pokedaisy: a refused kit changed the install"

# ---- Artemis ----
# arkit <dir> <tag>: the bundle (bin/, lib/, qml/, plugins/, artemis.sh), the Ports script, the installer
arkit() {
    mkdir -p "$1/bundle/bin" "$1/bundle/lib" "$1/bundle/qml" "$1/bundle/plugins"
    printf '#!/bin/sh\necho %s\n' "$2" > "$1/bundle/bin/artemis"; chmod 755 "$1/bundle/bin/artemis"
    echo "$2" > "$1/bundle/lib/libQt6Core.so.6"; printf '#!/bin/bash\n' > "$1/bundle/artemis.sh"; chmod 755 "$1/bundle/artemis.sh"
    cp "$K/artemis/Artemis.sh" "$AI" "$1/" 2>/dev/null
}
A=$S/artemis; CONF="$S/.config/Artemis Desktop Project"
mkdir -p "$CONF"; echo 'paired-key' > "$CONF/Artemis.conf"
arkit "$T/ar1" v1
sh "$AI" "$T/ar1" "$A" "$P" "$S/tab" >"$T/out" 2>&1 || f "artemis: first install failed: $(cat "$T/out")"
grep -qx 'open = yes' "$S/tab/Artemis.artemis" 2>/dev/null || f "artemis: the tab's first tile (the app) wasn't made"
[ "$("$A/bin/artemis")" = v1 ] && [ -x "$A/artemis.sh" ] && [ -x "$P/Artemis.sh" ] || f "artemis: the bundle or its Ports script isn't in place"
mkdir -p "$A/logs"; echo log > "$A/logs/artemis.log"; echo mine > "$A/notes.txt"
echo old > "$A/lib/libgone.so.1"     # (a library the old bundle had and the new one doesn't: goes with it)
arkit "$T/ar2" v2
rm "$S/tab/Artemis.artemis"; echo 'app = Desktop' > "$S/tab/Desktop.artemis"
sh "$AI" "$T/ar2" "$A" "$P" "$S/tab" >/dev/null 2>&1 || f "artemis: second install failed"
[ -e "$S/tab/Artemis.artemis" ] && f "artemis: a tab with tiles got the first tile again"
[ "$("$A/bin/artemis")" = v2 ] && [ "$(cat "$A/lib/libQt6Core.so.6")" = v2 ] || f "artemis: not updated to v2"
[ -e "$A/lib/libgone.so.1" ] && f "artemis: the old bundle's library stayed (a mixed bundle)"
[ -f "$A/logs/artemis.log" ] && [ -f "$A/notes.txt" ] || f "artemis: the logs or the user's file lost"
[ "$(cat "$CONF/Artemis.conf")" = paired-key ] || f "artemis: the pairing settings changed"
ls -d "$S"/artemis.* 2>/dev/null | grep -q . && f "artemis: a work folder left: $(ls -d "$S"/artemis.*)"
rm "$T/ar2/bundle/bin/artemis"
sh "$AI" "$T/ar2" "$A" "$P" >/dev/null 2>&1 && f "artemis: a kit without bin/artemis was installed"
[ "$("$A/bin/artemis")" = v2 ] || f "artemis: a refused kit changed the install"

# ---- banana-kit-apply: both when the kit has them; a kit without them leaves the installed ones alone ----
KK=$T/kit; mkdir -p "$KK"
for x in banana-ns banana-libcheck banana-swap banana-kit-apply banana-root.service bananasway.service essway-banana.conf 099-banana steam-thorbtn.py; do
    cp "$K/$x" "$KK/"
done
pdkit "$KK/pokedaisy" v3; arkit "$KK/artemis" v3
run() { BANANA_DIR=$S/.banana BANANA_CONFIG=$S/.config BANANA_PORTS=$P POKEDAISY_DIR=$D ARTEMIS_DIR=$A ARTEMIS_TAB=$S/tab sh "$K/banana-kit-apply" "$1"; }
run "$KK" >"$T/out" 2>&1 || f "kit-apply with the apps failed: $(cat "$T/out")"
[ "$("$D/pokedaisy-linux")" = v3 ] && [ "$("$A/bin/artemis")" = v3 ] || f "kit-apply didn't install PokeDaisy and Artemis"
rm -rf "$KK/pokedaisy" "$KK/artemis"
run "$KK" >/dev/null 2>&1 || f "kit-apply without the apps failed"
[ "$("$D/pokedaisy-linux")" = v3 ] && [ "$("$A/bin/artemis")" = v3 ] && [ -x "$P/PokeDaisy.sh" ] && [ -x "$P/Artemis.sh" ] ||
    f "a kit without the apps removed or changed them"

# the Ports scripts kept for the boot too (/storage/.banana/ports): at banana-swap's time ROCKNIX's automount may not
# have put the games card on /storage/roms yet, so 099-banana (autostart, after automount) puts them in roms/ports
# when missing or different, under EmulationStation as well
[ -f "$S/.banana/ports/PokeDaisy.sh" ] && [ -f "$S/.banana/ports/Artemis.sh" ] || f "kit-apply didn't keep the Ports scripts in .banana/ports"
rm -f "$P/PokeDaisy.sh"; echo old > "$P/Artemis.sh"
mkdir -p "$T/bin"; : > "$T/mounts"; : > "$T/001-functions"
printf '#!/bin/sh\nexit 0\n' > "$T/bin/systemd-run"; chmod +x "$T/bin/systemd-run"
sed "s|/storage/.config|$S/.config|g; s|/storage/.banana|$S/.banana|g; s|/storage/roms/ports|$P|g; s|/proc/mounts|$T/mounts|g; s|/etc/profile.d/001-functions|$T/001-functions|" \
    "$K/099-banana" > "$T/099-banana"
PATH=$T/bin:$PATH sh "$T/099-banana" >/dev/null 2>&1
cmp -s "$S/.banana/ports/PokeDaisy.sh" "$P/PokeDaisy.sh" && cmp -s "$S/.banana/ports/Artemis.sh" "$P/Artemis.sh" && [ -x "$P/PokeDaisy.sh" ] ||
    f "099-banana didn't put the Ports scripts in roms/ports"

# ---- stage: kit/pokedaisy and kit/artemis from the builds on this PC when they are there (POKEDAISY_PKG,
# ARTEMIS_BUNDLE), left out when not ----
grep -q 'POKEDAISY_PKG=' "$HERE/../tools/rocknix-sideload.sh" && grep -q 'ARTEMIS_BUNDLE=' "$HERE/../tools/rocknix-sideload.sh" ||
    f "the installer has no POKEDAISY_PKG / ARTEMIS_BUNDLE"
# ---- every launcher the Thor's systems name (run = /usr/libexec/banana/<tool>) is in the staged root: the Artemis tab
# named run-artemis, which no list staged, and its A did nothing (sh: run-artemis: No such file: 2026-11-23) ----
# (staged from this PC's aarch64 build: skipped when there is none)
if [ -x "$HERE/../ui/banana-ui" ] && file "$HERE/../ui/banana-ui" | grep -q 'ARM aarch64'; then
    G=$T/staged; BANANADS_BIN= POKEDAISY_PKG= ARTEMIS_BUNDLE= ARTEMIS_FORK_BUNDLE= sh "$HERE/../tools/rocknix-sideload.sh" stage "$G" >/dev/null 2>&1
    if [ -d "$G/root/usr/libexec/banana" ]; then
        # (the sideload's own list: ROCKNIX's systems converted as start_banana.sh does, the test's es_systems.cfg)
        python3 "$HERE/packages/ui/banana-frontend/sources/es-systems-to-banana.py" "$HERE/tests/es_systems.cfg" "$T/systems.conf" 2>/dev/null ||
            f "es-systems-to-banana failed on the test's es_systems.cfg"
        for t in $(sed -n 's|^run *= */usr/libexec/banana/\([^ ]*\).*|\1|p' "$T/systems.conf" | sort -u); do
            [ -x "$G/root/usr/libexec/banana/$t" ] || f "the Thor's systems run $t, which the stage leaves out"
        done
    else f "stage made no root/usr/libexec/banana"; fi
else echo "sideload-apps: the staged launchers' check skipped (no aarch64 banana-ui: tools/rocknix-sideload.sh build)"; fi
[ $fail = 0 ] && echo "sideload-apps: all passed"
exit $fail
