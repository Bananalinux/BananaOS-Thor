#!/bin/sh
# usr/libexec/banana/volume's sound-server and Bluetooth paths against stand-ins (wpctl, bluealsa-cli): a key press
# moves the level from where it is; a level that can't be read changes nothing (it used to be taken as 0, and the
# key set 5%).
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/volume
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL volume: $*"; fail=1; }
mkdir -p "$T/bin" "$T/run"
cat > "$T/bin/wpctl" <<SH
#!/bin/sh
echo "wpctl \$*" >> "$T/log"
case \$1 in get-volume) [ -f "$T/level" ] && echo "Volume: \$(cat "$T/level")" ;; inspect) echo "id 45, type PipeWire:Interface:Node" ;; esac
exit 0
SH
cat > "$T/bin/bluealsa-cli" <<SH
#!/bin/sh
echo "bluealsa-cli \$*" >> "$T/log"
[ \$# = 2 ] && [ -f "$T/bt" ] && echo "Volume: L: \$(cat "$T/bt") R: \$(cat "$T/bt")"
exit 0
SH
chmod +x "$T/bin/"*
vol() { env PATH="$T/bin:$PATH" BANANA_RUN="$T/run" PIPEWIRE_RUNTIME_DIR="$T/pw" sh "$X" "$@"; }
echo "pipewire @DEFAULT_AUDIO_SINK@" > "$T/run/mixer"
echo 0.40 > "$T/level"; : > "$T/log"
vol up 5 >/dev/null
grep -qx "wpctl set-volume @DEFAULT_AUDIO_SINK@ 45%" "$T/log" || bad "up from 40%: $(tr '\n' '|' < "$T/log")"
rm -f "$T/level"; : > "$T/log"
vol up 5 >/dev/null && bad "up with no level read said yes"
grep -q "set-volume" "$T/log" && bad "a level that couldn't be read was changed: $(tr '\n' '|' < "$T/log")"
# a balance set: put back over the new level after the change (sound-server balance, its pw-cli a stand-in)
mkdir -p "$T/data"; echo "sound_balance = -50" > "$T/data/settings.conf"
printf '#!/bin/sh\necho "pw-cli $*" >> "%s/log"\n' "$T" > "$T/bin/pw-cli"; chmod +x "$T/bin/pw-cli"
echo 0.40 > "$T/level"; : > "$T/log"
env PATH="$T/bin:$PATH" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_LIBEXEC="$HERE/rootfs/usr/libexec/banana" PIPEWIRE_RUNTIME_DIR="$T/pw" sh "$X" set 60
grep -q "^pw-cli set-param" "$T/log" || bad "the balance wasn't put back after a change of level: $(tr '\n' '|' < "$T/log")"
rm -f "$T/data/settings.conf"
echo "bluealsa /org/bluealsa/hci0/dev_00_11_22_33_44_55/a2dpsrc/sink" > "$T/run/mixer"
echo 64 > "$T/bt"; : > "$T/log"
vol down 10 >/dev/null
grep -qx "bluealsa-cli volume /org/bluealsa/hci0/dev_00_11_22_33_44_55/a2dpsrc/sink 51" "$T/log" || bad "Bluetooth down from 50%: $(tr '\n' '|' < "$T/log")"
rm -f "$T/bt"; : > "$T/log"
vol up 5 >/dev/null && bad "Bluetooth up with no level read said yes"
[ "$(grep -c "volume .* [0-9]*$" "$T/log")" = 0 ] || bad "a Bluetooth level that couldn't be read was changed: $(tr '\n' '|' < "$T/log")"
[ $fail = 0 ] && echo "volume: all checks passed"
exit $fail
