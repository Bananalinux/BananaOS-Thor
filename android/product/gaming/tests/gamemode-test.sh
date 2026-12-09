#!/bin/sh
# Evaluates gamemode.mk with GNU make outside the Android tree (soong_config_set_bool and TARGET_COPY_OUT_PRODUCT
# stood in) for each switch, and checks the packages, the soong config bools and the warnings it produces.
#   sh android/product/gaming/tests/gamemode-test.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
MK=$HERE/../gamemode.mk
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
fails=0

# a made-up tree: vendor/hypnos/.../apks with RetroArch and Dolphin fetched
mkdir -p "$WORK/vendor/hypnos/android/system/emulators/apks"
touch "$WORK/vendor/hypnos/android/system/emulators/apks/RetroArch_aarch64.apk" \
      "$WORK/vendor/hypnos/android/system/emulators/apks/dolphin-2609b.apk"
cat >"$WORK/harness.mk" <<EOF
TARGET_COPY_OUT_PRODUCT := product
SOONG :=
soong_config_set_bool = \$(eval SOONG += \$(1).\$(2)=\$(3))
include $MK
\$(info PACKAGES=\$(sort \$(PRODUCT_PACKAGES)))
\$(info SOONG=\$(sort \$(SOONG)))
\$(info COPY=\$(PRODUCT_COPY_FILES))
all: ;
EOF

run() {   # run <name> <expect-regex-in-output> [VAR=value ...]
    name=$1 want=$2
    shift 2
    out=$(cd "$WORK" && env "$@" make -s -f harness.mk 2>&1) || true
    if printf '%s\n' "$out" | grep -E -q -- "$want"; then
        echo "ok   $name"
    else
        echo "FAIL $name: wanted /$want/ in:"
        printf '%s\n' "$out"
        fails=$((fails + 1))
    fi
}

run "default is core"            'PACKAGES=.*hypnos_emulators_core'
run "core: installer"            'PACKAGES=.*HypnosGameSetup'
run "exfat tools always"         'PACKAGES=.*fsck.exfat.*mkfs.exfat'
run "fetched apks enabled"       'SOONG=hypnos_apks.dolphin=true hypnos_apks.retroarch=true$'
run "missing wanted apk warns"   'gamemode.mk.*vita3k-4539-android.apk not fetched' HYPNOS_EMULATORS=all
run "all: phonies"               'PACKAGES=.*hypnos_emulators .*hypnos_emulators_extra' HYPNOS_EMULATORS=all
run "none: no installer"         'PACKAGES=fsck.exfat hypnos-emulator-settings hypnos-game-profiles.conf hypnos-retroarch.cfg hypnos-seed-retroarch.sh mkfs.exfat$' HYPNOS_EMULATORS=none
run "none: no warning"           '^PACKAGES' HYPNOS_EMULATORS=none
run "bad value fails"            'want core, all or none' HYPNOS_EMULATORS=everything
run "aurora on request"          'PACKAGES=.*hypnos_aurora_store' HYPNOS_AURORA_STORE=true
run "aurora missing warns"       'com.aurora.store_76.apk not fetched' HYPNOS_AURORA_STORE=true
run "aurora alone: installer"    'PACKAGES=.*HypnosGameSetup' HYPNOS_EMULATORS=none HYPNOS_AURORA_STORE=true
run "vulkan off by default"      '^COPY=$'
run "vulkan 1.3 on request"      'COPY=frameworks/native/data/etc/android.hardware.vulkan.version-1_3.xml:product/etc/permissions/' HYPNOS_VULKAN_1_3=true

# "none" must not warn about anything
if (cd "$WORK" && HYPNOS_EMULATORS=none make -s -f harness.mk 2>&1) | grep -q "not fetched"; then
    echo "FAIL none warned"; fails=$((fails + 1))
else
    echo "ok   none is quiet"
fi
[ $fails -eq 0 ] && echo "gamemode.mk: all passed" || { echo "gamemode.mk: $fails failed"; exit 1; }
