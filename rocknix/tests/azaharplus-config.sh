#!/bin/sh
# usr/libexec/banana/azaharplus-config: a game's AzaharPlus screen rows (system.cfg, the game's over the system's over
# the defaults) written into qt-config.ini's [Layout] and [Renderer], Azahar desktop's values for Android's names,
# keys added where the file hasn't got them, the rest of the file left as it was.
HERE=$(cd "$(dirname "$0")/.." && pwd)
H=$HERE/../system/rootfs/usr/libexec/banana/azaharplus-config
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL azaharplus-config: $*"; fail=1; }
export ROCKNIX_SETTINGS="$T/system.cfg"
I=$T/qt-config.ini
mkini() {
    cat > "$I" <<'INI'
[Controls]
profile=0
[Layout]
layout_option=@Variant(\0\0\0\x84\0\0\0\0\0\0\0\x4)
layout_option\default=false
swap_screen=true
swap_screen\default=false
large_screen_proportion=4
[Renderer]
resolution_factor=@Variant(\0\0\0\x84\0\0\0\0\0\0\0\x1)
resolution_factor\default=true
use_shader_jit=true
[UI]
fullscreen=true
INI
}
# (the section and key through the environment: awk -v would eat the key's backslash)
val() { S="[$1]" K="$2" awk '/^\[/{in_s=($0==ENVIRON["S"])} in_s && index($0, ENVIRON["K"] "=")==1 {print substr($0, length(ENVIRON["K"])+2)}' "$I"; }
# nothing chosen: Single Screen on top, the opposite screen below (today's split), native resolution
mkini; : > "$T/system.cfg"
sh "$H" "$I" 3ds "Game.3ds" || bad "exit $?"
[ "$(val Layout layout_option)" = 1 ] || bad "default layout: $(val Layout layout_option)"
[ "$(val Layout 'layout_option\default')" = false ] || bad "layout's default flag: $(val Layout 'layout_option\default')"
[ "$(val Layout secondary_display_layout)" = 4 ] || bad "default second display: $(val Layout secondary_display_layout)"
[ "$(val Layout swap_screen)" = false ] || bad "swap kept from the old file"
[ "$(val Layout large_screen_proportion)" = 2.25 ] || bad "proportion: $(val Layout large_screen_proportion)"
[ "$(val Layout aspect_ratio)" = 0 ] && [ "$(val Layout screen_gap)" = 0 ] && [ "$(val Layout small_screen_position)" = 2 ] || bad "added keys"
[ "$(val Renderer resolution_factor)" = 1 ] || bad "default resolution: $(val Renderer resolution_factor)"
[ "$(val Renderer use_shader_jit)" = false ] || bad "shader JIT not off"
[ "$(val Controls profile)" = 0 ] && [ "$(val UI fullscreen)" = true ] || bad "other sections changed"
[ "$(grep -c '^secondary_display_layout=' "$I")" = 1 ] || bad "key written twice"
# no "confirm before closing" dialog: the menu quits a game with SIGTERM and a dialog nobody can see would hold it
[ "$(val UI confirmClose)" = false ] || bad "confirmClose: $(val UI confirmClose)"
# the system's choices, one game's over them; Android's Hybrid is the desktop's 5 (4 is Separate Windows there)
printf '3ds.screen_layout=hybrid\n3ds.internal_resolution=auto\n3ds["Game.3ds"].internal_resolution=3\n3ds["Game.3ds"].secondary_display_layout=large\n3ds.swap_screens=on\n3ds.aspect_ratio=5\n3ds.large_screen_proportion=3\n3ds.screen_gap=20\n3ds.small_screen_position=7\n' > "$T/system.cfg"
mkini; sh "$H" "$I" 3ds "Game.3ds"
[ "$(val Layout layout_option)" = 5 ] || bad "hybrid: $(val Layout layout_option)"
[ "$(val Renderer resolution_factor)" = 3 ] || bad "the game's resolution: $(val Renderer resolution_factor)"
[ "$(val Layout secondary_display_layout)" = 7 ] || bad "the game's second display: $(val Layout secondary_display_layout)"
[ "$(val Layout swap_screen)" = true ] && [ "$(val Layout aspect_ratio)" = 5 ] && [ "$(val Layout large_screen_proportion)" = 3 ] &&
    [ "$(val Layout screen_gap)" = 20 ] && [ "$(val Layout small_screen_position)" = 7 ] || bad "the system's values"
mkini; sh "$H" "$I" 3ds "Other.3ds"
[ "$(val Renderer resolution_factor)" = 0 ] || bad "auto for another game: $(val Renderer resolution_factor)"
[ "$(val Layout secondary_display_layout)" = 4 ] || bad "another game took this game's second display"
# every main layout by name
for p in original:0 single:1 large:2 sidebyside:3 hybrid:5; do
    printf '3ds.screen_layout=%s\n' "${p%%:*}" > "$T/system.cfg"; mkini; sh "$H" "$I" 3ds g.3ds
    [ "$(val Layout layout_option)" = "${p#*:}" ] || bad "layout ${p%%:*}: $(val Layout layout_option)"
done
for p in opposite:4 top:1 bottom:2 sidebyside:3 original:5 hybrid:6 large:7; do
    printf '3ds.secondary_display_layout=%s\n' "${p%%:*}" > "$T/system.cfg"; mkini; sh "$H" "$I" 3ds g.3ds
    [ "$(val Layout secondary_display_layout)" = "${p#*:}" ] || bad "second ${p%%:*}: $(val Layout secondary_display_layout)"
done
# the second display off: None (the window stays, black)
printf '3ds.secondary_display_layout=top\n3ds.enable_secondary_display=off\n' > "$T/system.cfg"; mkini; sh "$H" "$I" 3ds g.3ds
[ "$(val Layout secondary_display_layout)" = 0 ] || bad "second display off: $(val Layout secondary_display_layout)"
# a value it doesn't know: the default, not garbage in the file
printf '3ds.screen_layout=sideways\n3ds.internal_resolution=x;rm\n3ds.large_screen_proportion=9e9\n' > "$T/system.cfg"; mkini; sh "$H" "$I" 3ds g.3ds
[ "$(val Layout layout_option)" = 1 ] && [ "$(val Renderer resolution_factor)" = 1 ] && [ "$(val Layout large_screen_proportion)" = 2.25 ] ||
    bad "unknown values: $(val Layout layout_option) $(val Renderer resolution_factor) $(val Layout large_screen_proportion)"
# a file without a [Layout] section gets one
printf '[Renderer]\nresolution_factor=2\n' > "$I"; : > "$T/system.cfg"; sh "$H" "$I" 3ds g.3ds
[ "$(val Layout layout_option)" = 1 ] || bad "no [Layout] section made"
# es_features-extra.cfg's default= values are what nothing chosen gives here: the two files written the same
X=$HERE/sideload/es_features-extra.cfg
: > "$T/system.cfg"; mkini; sh "$H" "$I" 3ds g.3ds; cp "$I" "$T/none.out"
python3 -I -c 'import sys,xml.etree.ElementTree as E
for f in E.parse(sys.argv[1]).getroot().iter("feature"):
    if f.get("default"): print("3ds.%s=%s" % (f.get("name").replace(" ", "_"), f.get("default")))' "$X" > "$T/system.cfg"
[ -s "$T/system.cfg" ] || bad "no default= in es_features-extra.cfg"
mkini; sh "$H" "$I" 3ds g.3ds
cmp -s "$I" "$T/none.out" || bad "es_features-extra.cfg's defaults differ from azaharplus-config's: $(diff "$T/none.out" "$I" | tr '\n' ' ')"
# no file: an error, nothing made up
sh "$H" "$T/none.ini" 3ds g.3ds 2>/dev/null && bad "a missing file was taken"
[ $fail = 0 ] && echo "azaharplus-config: all passed"
exit $fail
