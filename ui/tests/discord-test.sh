#!/bin/sh
# run-discord (usr/libexec/banana/run-discord) on the PC with made-up Legcord archives (file:// URLs, no network): the
# install checked by its sha256 and unpacked as a whole; a wrong checksum leaves what was there; Legcord's settings
# made for a handheld (no mods even when some were set, no tray, the owner's other choices kept); an update only to a
# newer release, only from Legcord's own release address, only with GitHub's digest. Never starts Legcord.
HERE=$(cd "$(dirname "$0")/.." && pwd)
TOOL=$HERE/../system/rootfs/usr/libexec/banana/run-discord
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
no() { echo "FAIL run-discord: $*"; fail=1; }
mk() {	# mk <version> <file>: a Legcord-like archive (a folder with a legcord program)
    rm -rf "$T/src"; mkdir -p "$T/src/Legcord-$1-linux-arm64/resources"
    printf '#!/bin/sh\necho legcord %s\n' "$1" > "$T/src/Legcord-$1-linux-arm64/legcord"; chmod +x "$T/src/Legcord-$1-linux-arm64/legcord"
    tar czf "$2" -C "$T/src" "Legcord-$1-linux-arm64"
}
mk 1.3.1 "$T/a.tgz"; A=$(sha256sum "$T/a.tgz" | cut -d' ' -f1)
mk 1.4.0 "$T/b.tgz"; B=$(sha256sum "$T/b.tgz" | cut -d' ' -f1)
rd() { BANANA_LEGCORD=$T/legcord BANANA_RUN=$T/run BANANA_DATA=$T/data BANANA_LEGCORD_CONF=$T/conf/settings.json \
    BANANA_LEGCORD_URL=${URL:-file://$T/a.tgz} BANANA_LEGCORD_SUM=${SUM:-$A} BANANA_LEGCORD_API=file://$T/api.json \
    BANANA_LEGCORD_FROM=file://$T/ sh "$TOOL" "$@" 2>/dev/null; }

[ "$(rd status | tr '\n' ' ')" = "installed= pinned=1.3.1 " ] || no "status before: $(rd status | tr '\n' ' ')"
# a wrong checksum: nothing installed
SUM=0000000000000000000000000000000000000000000000000000000000000000 rd install >/dev/null && no "a wrong checksum installed"
[ -e "$T/legcord" ] && no "a wrong checksum left a folder"
grep -q 'checksum is wrong' "$T/data/logs/discord.log" || no "the wrong checksum isn't in the log"
# no checksum at all: refused
SUM=none rd install >/dev/null && no "an install with no checksum went ahead"
rd install >/dev/null || no "install failed"
[ -x "$T/legcord/legcord" ] && [ "$(cat "$T/legcord/.banana-version")" = 1.3.1 ] || no "not installed as 1.3.1"
[ "$(cat "$T/run/discord.progress")" = "1.3.1 100 done" ] || no "progress: $(cat "$T/run/discord.progress")"
ls "$T" | grep -q 'legcord\.\(new\|old\|tgz\)' && no "leftovers beside the folder: $(ls "$T")"
# a failed download after: the installed one stays
URL=file://$T/missing.tgz rd install >/dev/null && no "a missing download succeeded"
[ -x "$T/legcord/legcord" ] || no "a failed download took the installed one away"

# the settings: defaults filled in, mods taken out, the owner's own choices kept
mkdir -p "$T/conf"
echo '{"mods": ["vencord"], "minimizeToTray": true, "spellcheck": false, "tray": "dynamic"}' > "$T/conf/settings.json"
rd settings || no "settings failed"
python3 -I - "$T/conf/settings.json" <<'EOF' || fail=1
import json, sys
c = json.load(open(sys.argv[1]))
bad = [k for k, v in {"mods": [], "minimizeToTray": False, "tray": "disabled", "doneSetup": True, "automaticUpdates": False,
                      "spellcheck": False, "multiInstance": False}.items() if c.get(k) != v]
if bad or "windowStyle" not in c: print("FAIL run-discord: settings wrong for", bad, "or no defaults")
sys.exit(1 if bad or "windowStyle" not in c else 0)
EOF
echo 'not json' > "$T/conf/settings.json"
rd settings && python3 -I -c 'import json,sys; c=json.load(open(sys.argv[1])); sys.exit(0 if c["mods"] == [] and c["doneSetup"] else 1)' "$T/conf/settings.json" ||
    no "a broken settings file wasn't made again"

# updates: the latest release only when newer, from Legcord's address, with GitHub's digest
api() { printf '{"tag_name": "v%s", "assets": [{"name": "Legcord-%s-linux-arm64.tar.gz", "browser_download_url": "%s", "digest": "%s"}]}' "$1" "$1" "$2" "$3" > "$T/api.json"; }
api 1.3.1 "file://$T/a.tgz" "sha256:$A"
rd update | grep -q 'is the latest' || no "the same version was fetched again"
api 1.4.0 "https://example.com/b.tgz" "sha256:$B"
rd update >/dev/null && no "an update from elsewhere went ahead"
api 1.4.0 "file://$T/b.tgz" ""
rd update >/dev/null && no "an update with no digest went ahead"
api 1.4.0 "file://$T/b.tgz" "sha256:$A"
rd update >/dev/null && no "an update with the wrong digest went ahead"
[ "$(cat "$T/legcord/.banana-version")" = 1.3.1 ] || no "a refused update changed the install"
api 1.4.0 "file://$T/b.tgz" "sha256:$B"
rd update >/dev/null || no "a good update failed"
[ "$(cat "$T/legcord/.banana-version")" = 1.4.0 ] && [ "$("$T/legcord/legcord")" = "legcord 1.4.0" ] || no "not updated to 1.4.0"
[ "$(rd status | head -n 1)" = "installed=1.4.0" ] || no "status after: $(rd status | head -n 1)"

[ $fail = 0 ] && echo "run-discord: all checks passed"
exit $fail
