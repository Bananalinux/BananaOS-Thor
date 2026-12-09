#!/bin/sh
# seed-emulators.sh against a made-up shared storage: fresh writes, --merge keeping the owner's values and filling
# empty ones, the pad's name from a stand-in dumpsys, Azahar's folder found by its config.ini.
#   sh android/gaming/emulators/tests/seed-test.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
EMU=$(cd "$HERE/.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0 checks=0
check() { checks=$((checks + 1)); if ! eval "$1"; then fails=$((fails + 1)); echo "FAIL: $1" >&2; fi; }

# the script's environment: a storage root, a dumpsys that lists the Thor pad, no am
mkdir -p "$T/bin" "$T/sd/Android/data" "$T/tmp"
cat >"$T/bin/dumpsys" <<'EOF'
#!/bin/sh
cat <<'X'
Event Hub State:
  Devices:
    -1: Virtual
      Identifier: bus=0x0000, vendor=0x0000, product=0x0000, version=0x0000
    5: Moorechip Gamepad
      Classes: KEYBOARD | GAMEPAD | JOYSTICK
      Identifier: bus=0x0018, vendor=0x045e, product=0x028e, version=0x1234
    6: fts_ts
      Identifier: bus=0x0018, vendor=0x0000, product=0x0000, version=0x0000
X
EOF
chmod +x "$T/bin/dumpsys"
run() { PATH="$T/bin:$PATH" HYPNOS_STORAGE="$T/sd" TMPDIR="$T/tmp" HYPNOS_RA_DIR="$T/sd/Android/data/com.retroarch.aarch64/files" ${SEED_SHELL:-sh} "$EMU/seed-emulators.sh" "$@"; }

# Azahar: a user folder the owner picked
mkdir -p "$T/sd/Azahar/config" "$T/sd/Azahar/sdmc"
printf '[Layout]\nlayout_option = 2\n' >"$T/sd/Azahar/config/config.ini"

run >"$T/out1" 2>&1
check '[ $? -eq 0 ] || grep -q . "$T/out1"'
P=$T/sd/Android/data/org.ppsspp.ppsspp/files/PSP/SYSTEM
check 'grep -qx "Save State = 10-110:10-103" "$P/controls.ini"'
check '! grep -q "^#" "$P/controls.ini"'
check 'grep -qx "GraphicsBackend = VULKAN" "$P/ppsspp.ini"'
D=$T/sd/Android/data/org.dolphinemu.dolphinemu/files/Config
check 'grep -qx "Device = Android/0/Moorechip Gamepad" "$D/GCPadNew.ini"'
check 'grep -qx "GFXBackend = Vulkan" "$D/Dolphin.ini"'
check 'grep -qx "pvr.rend = 4" "$T/sd/Android/data/com.flycast.emulator/files/emu.cfg"'
check 'grep -q "retroarch.cfg" "$T/out1" && [ -s "$T/sd/Android/data/com.retroarch.aarch64/files/retroarch.cfg" ]'
# Azahar: the owner's file is kept without --merge
check 'grep -qx "layout_option = 2" "$T/sd/Azahar/config/config.ini"'
check '! grep -q "hotkey_enable" "$T/sd/Azahar/config/config.ini"'

# the owner has changed things: an existing value stays, an empty one is filled, missing keys and sections added
printf '[ControlMapping]\nCross = 10-97\nSave State = \nPause = 10-104\n' >"$P/controls.ini"
run --merge ppsspp azahar >"$T/out2" 2>&1
check 'grep -qx "Cross = 10-97" "$P/controls.ini"'
check 'grep -qx "Save State = 10-110:10-103" "$P/controls.ini"'
check 'grep -qx "Pause = 10-104" "$P/controls.ini"'
check 'grep -qx "Load State = 10-110:10-102" "$P/controls.ini"'
check '[ $(grep -c "^Save State" "$P/controls.ini") -eq 1 ]'
check '[ -f "$P/controls.ini.before-hypnos" ]'
A=$T/sd/Azahar/config/config.ini
check 'grep -qx "layout_option = 2" "$A"'
check 'grep -qx "secondary_display_layout = 4" "$A"'
check 'grep -qx "\[Controls\]" "$A" && grep -qx "hotkey_enable = engine:gamepad,code:110" "$A"'
check '[ $(grep -c "^\[Layout\]" "$A") -eq 1 ]'
# merging again adds nothing, and the copy is still of the owner's file before the first merge
run --merge ppsspp >"$T/out3" 2>&1
check 'grep -q "(0 key(s) added" "$T/out3"'
check 'grep -qx "Save State = " "$P/controls.ini.before-hypnos" && ! grep -q "Load State" "$P/controls.ini.before-hypnos"'

# RetroArch --merge on settings whose last line has no newline: that line stays whole, ours go on lines of their own
RA=$T/sd/Android/data/com.retroarch.aarch64/files/retroarch.cfg
printf 'video_driver = "gl"\nmenu_driver = "rgui"' >"$RA"
HYPNOS_RA_DIR=$(dirname "$RA") ${SEED_SHELL:-sh} "$EMU/../retroarch/seed-retroarch.sh" --merge >"$T/out5" 2>&1
check 'grep -qx "menu_driver = \"rgui\"" "$RA"'
check 'grep -qx "video_driver = \"gl\"" "$RA"'
check '[ $(grep -c "^menu_driver" "$RA") -eq 1 ]'
check 'grep -q "key(s) added" "$T/out5" && ! grep -q "(0 key(s)" "$T/out5"'
# merged again: the copy is still the owner's file from before the first merge
HYPNOS_RA_DIR=$(dirname "$RA") ${SEED_SHELL:-sh} "$EMU/../retroarch/seed-retroarch.sh" --merge >"$T/out6" 2>&1
check 'grep -q "(0 key(s)\|: 0 key(s)" "$T/out6" && [ $(wc -l <"$RA.before-hypnos") -eq 1 ]'

# RetroArch's script failing (its folder can't be made: a file is in the way) fails seed-emulators.sh too
: >"$T/notadir"
PATH="$T/bin:$PATH" HYPNOS_STORAGE="$T/sd" TMPDIR="$T/tmp" HYPNOS_RA_DIR="$T/notadir/files" \
    ${SEED_SHELL:-sh} "$EMU/seed-emulators.sh" retroarch >"$T/out7" 2>&1
rc=$?
check '[ $rc -eq 1 ] && ! grep -q "written" "$T/out7"'

# no pad found: Dolphin's pad file is not written, the rest is
rm -rf "$T/sd/Android/data/org.dolphinemu.dolphinemu"
printf '#!/bin/sh\necho none\n' >"$T/bin/dumpsys"
run dolphin >"$T/out4" 2>&1
check '[ ! -f "$D/GCPadNew.ini" ] && [ -f "$D/GFX.ini" ]'
check 'grep -q "HYPNOS_PAD_NAME" "$T/out4"'
HYPNOS_PAD_NAME="Thor Pad" run dolphin >/dev/null 2>&1
check 'grep -qx "Device = Android/0/Thor Pad" "$D/GCPadNew.ini"'

echo "seed-emulators: $checks checks, $fails failed"
[ $fails -eq 0 ]
