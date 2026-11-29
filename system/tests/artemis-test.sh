#!/bin/sh
# usr/libexec/banana/run-artemis and artemis-tool against stand-ins (Artemis itself is never run here): a stand-in
# artemis.sh that logs what it is asked and lists apps, stand-in swaymsg / iw / pidof, and a stand-in Apollo web API
# over TLS (python3, a throwaway certificate that the stand-in Artemis.conf's pairing pinned). Checks: the app, a tile,
# a stream, the bitrate restart (exit 75), wrong calls, the Home button file, the Wi-Fi's power saving, the sway rules
# once; Steam games with an API token (the app made once, found again by its steam-id), with a certificate that isn't
# the paired PC's (no token sent), without a token (an app of the game's name, else Steam Big Picture, else nothing);
# the tab's tiles (scan: made, unchanged the second time, a PC that doesn't answer keeps its own); the tab in the Thor's
# systems lists and the theme's short name.
HERE=$(cd "$(dirname "$0")/.." && pwd)
R=$HERE/rootfs
X=$R/usr/libexec/banana/run-artemis
TOOL=$R/usr/libexec/banana/artemis-tool
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill $SRV 2>/dev/null; rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL artemis: $*"; fail=1; }
command -v python3 >/dev/null && command -v openssl >/dev/null && command -v setsid >/dev/null || { echo "artemis: python3, openssl and setsid needed, skipped"; exit 0; }
mkdir -p "$T/lib" "$T/run" "$T/bin" "$T/artemis/share" "$T/data" "$T/conf"
cp "$R/usr/libexec/banana/notify" "$T/lib/notify"
echo "abc1234" > "$T/artemis/share/VERSION"

# the stand-in program: its arguments and the environment run-artemis set, one line each; "list <host> --csv" prints
# $T/apps.<host> (no such file: the PC doesn't answer); the exit codes in $T/rcs are used one per call, then 0
cat > "$T/artemis/artemis.sh" <<SH
#!/bin/sh
if [ "\$1" = list ]; then
    [ -f "$T/apps.\$2" ] || { echo "Failed to connect to \$2" >&2; exit 1; }
    echo "Name, ID, HDR Support, App Collection Game, Hidden, Direct Launch, Boxart URL"
    i=1; while IFS= read -r a; do echo "\"\$a\",\$i,false,false,false,false,\"file:///x\""; i=\$((i+1)); done < "$T/apps.\$2"
    exit 0
fi
echo "artemis \$*" >> "$T/log"
echo "title=\$ARTEMIS_WINDOW_TITLE own=\$ARTEMIS_HOME_OWN_FILE exists=\$( [ -f "\$ARTEMIS_HOME_OWN_FILE" ] && echo yes || echo no) ps=\$(cat "$T/ps")" >> "$T/log"
rc=0
echo \$\$ > "$T/child.pid"
[ -f "$T/hold" ] && sleep 5
if [ -s "$T/rcs" ]; then rc=\$(head -n 1 "$T/rcs"); sed -i 1d "$T/rcs"; fi
# (a switch to another app: the stand-in writes the next app's name as the bottom screen's menu does)
[ -f "$T/next" ] && [ -n "\$ARTEMIS_NEXT_APP_FILE" ] && { cat "$T/next" > "\$ARTEMIS_NEXT_APP_FILE"; rm -f "$T/next"; }
# (the bottom screen's menu asking for the panel refresh: the stand-in writes the file as Artemis does)
[ -f "$T/askrefresh" ] && [ -n "\$ARTEMIS_REFRESH_FILE" ] && { echo asked > "\$ARTEMIS_REFRESH_FILE"; rm -f "$T/askrefresh"; }
# (Artemis writes the file itself while the stream runs: the stand-in does too)
[ -n "\$ARTEMIS_HOME_OWN_FILE" ] && echo "\$\$ artemis" > "\$ARTEMIS_HOME_OWN_FILE"
exit \$rc
SH
chmod +x "$T/artemis/artemis.sh"
cat > "$T/bin/swaymsg" <<SH
#!/bin/sh
echo "swaymsg \$*" >> "$T/sway"
SH
cat > "$T/bin/iw" <<SH
#!/bin/sh
case "\$*" in
"dev wlan0 get power_save") echo "Power save: \$(cat "$T/ps")" ;;
"dev wlan0 set power_save "*) echo "\$5" > "$T/ps"; echo "iw \$*" >> "$T/iwlog" ;;
esac
SH
printf '#!/bin/sh\necho 4242\n' > "$T/bin/pidof"
chmod +x "$T/bin/"*
echo on > "$T/ps"

# the stand-in pairing: a throwaway certificate, the PC "gamepc" at 127.0.0.1 paired with it (Qt's INI escapes)
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$T/key.pem" -out "$T/cert.pem" -days 1 \
    -subj "/CN=NVIDIA GameStream Server" >/dev/null 2>&1 || { bad "no test certificate"; exit 1; }
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$T/key2.pem" -out "$T/cert2.pem" -days 1 \
    -subj "/CN=someone else" >/dev/null 2>&1
pem=$(awk '{printf "%s\\n", $0}' "$T/cert.pem")
cat > "$T/conf/Artemis.conf" <<EOF
[General]
bitrate=20000

[hosts]
1\\hostname=gamepc
1\\localaddress=127.0.0.1
1\\localport=47989
1\\srvcert="@ByteArray($pem)"
1\\uuid=AAA
2\\hostname=unpaired
2\\localaddress=192.168.9.9
2\\srvcert=@ByteArray()
size=2
EOF

# the stand-in web API: /api/apps GET and POST with the right token; each request a line in $T/api.log
cat > "$T/api.py" <<'PY'
import json, ssl, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
cert, key, log, token = sys.argv[1:5]
apps = [{"name": "Desktop", "cmd": "", "uuid": "1"}, {"name": "Steam Big Picture", "cmd": "steam://open/bigpicture", "uuid": "2"}]
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def reply(self, code, obj):
        b = json.dumps(obj).encode()
        self.send_response(code); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def ok(self):
        open(log, "a").write("%s %s %s\n" % (self.command, self.path, self.headers.get("Authorization", "-")))
        if self.headers.get("Authorization") != "Bearer " + token:
            self.reply(401, {"error": "unauthorized"}); return False
        return True
    def do_GET(self):
        if self.ok(): self.reply(200, {"apps": apps})
    def do_POST(self):
        if not self.ok(): return
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        open(log, "a").write("BODY %s\n" % json.dumps(body, sort_keys=True))
        body["uuid"] = str(len(apps) + 1); apps.append(body)
        self.reply(200, {"status": True})
s = HTTPServer(("127.0.0.1", 0), H)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(cert, key)
s.socket = ctx.wrap_socket(s.socket, server_side=True)
print(s.server_address[1], flush=True)
s.serve_forever()
PY
start_api() {
    [ -n "$SRV" ] && kill $SRV 2>/dev/null && wait $SRV 2>/dev/null
    : > "$T/port"
    python3 -I "$T/api.py" "$1" "$2" "$T/api.log" secret-token > "$T/port" 2>/dev/null &
    SRV=$!
    i=0; while [ ! -s "$T/port" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
    PORT=$(head -n 1 "$T/port")
}
start_api "$T/cert.pem" "$T/key.pem"
[ -n "$PORT" ] || { bad "the stand-in API didn't start"; exit 1; }

ra() {
    env ARTEMIS_WAKE_PORT="${WPORT:-$PORT}" PATH="$T/bin:$PATH" BANANA_LIBEXEC="$T/lib" BANANA_RUN="$T/run" ARTEMIS_SH="$T/artemis/artemis.sh" \
        ARTEMIS_TOOL="$TOOL" ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/conf/Artemis.conf" sh "$X" "$@"
}
tool() { env ARTEMIS_WAKE_PORT="${WPORT:-$PORT}" ARTEMIS_SH="$T/artemis/artemis.sh" ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/conf/Artemis.conf" python3 -I "$TOOL" "$@"; }
notices() { cat "$T/run/notices/"*.n 2>/dev/null | tr '\n' '|'; }

# the app itself
: > "$T/log"; ra || bad "the app: exit $?"
[ "$(head -n 1 "$T/log")" = "artemis " ] || bad "the app wasn't started bare: $(head -n 1 "$T/log")"
grep -q "title=Artemis own=$T/run/home-own exists=no ps=off" "$T/log" || bad "the stream's surroundings: $(sed -n 2p "$T/log")"
[ "$(cat "$T/ps")" = on ] || bad "the Wi-Fi's power saving wasn't put back"
[ -e "$T/run/home-own" ] && bad "the Home button file was left behind"
grep -q 'for_window \[title="^Artemis\$"\] move window to output DSI-2, fullscreen enable' "$T/sway" || bad "no rule for the stream's window: $(cat "$T/sway")"
grep -q 'for_window \[title="^Artemis Bottom\$"\] fullscreen enable' "$T/sway" || bad "no rule for the bottom screen's window"
grep -q "focus output DSI-2" "$T/sway" || bad "the top screen wasn't focused"
: > "$T/sway"; ra open >/dev/null
grep -q for_window "$T/sway" && bad "the sway rules were added twice for one sway"
# a tile: the PC's app streamed; a tile of the app itself; a tile with nothing
printf '# x\nhost = gamepc\naddress = 127.0.0.1\napp = Desktop\n' > "$T/d.artemis"
: > "$T/log"; ra "$T/d.artemis"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Desktop" ] || bad "a tile: $(head -n 1 "$T/log")"
printf 'open = yes\n' > "$T/o.artemis"; : > "$T/log"; ra "$T/o.artemis"
[ "$(head -n 1 "$T/log")" = "artemis " ] || bad "the open tile: $(head -n 1 "$T/log")"
printf 'host = -x\napp = y\n' > "$T/b.artemis"; : > "$T/log"; ra "$T/b.artemis" 2>/dev/null && bad "a tile with an option for a host was taken"
[ -s "$T/log" ] && bad "a bad tile started something"
# stream: the bitrate restart, wrong calls
printf '75\n75\n0\n' > "$T/rcs"; : > "$T/log"
ra stream gamepc "Steam Big Picture" || bad "a restarted stream's exit"
[ "$(grep -c '^artemis stream gamepc Steam Big Picture$' "$T/log")" = 3 ] || bad "75 didn't start the stream again: $(grep -c '^artemis' "$T/log")"
# 76: the connection lost: connected again (a notice each), three times at most, then a notice and exit 1
rm -rf "$T/run/notices"; printf '76\n0\n' > "$T/rcs"; : > "$T/log"
ra stream gamepc Desktop 2>/dev/null || bad "a reconnected stream's exit"
[ "$(grep -c '^artemis stream gamepc Desktop$' "$T/log")" = 2 ] || bad "76 didn't connect again: $(grep -c '^artemis' "$T/log")"
notices | grep -q "Connecting to gamepc again (1 of 3)" || bad "no reconnect notice: $(notices)"
grep -q "ARTEMIS_RECONNECT" "$X" || bad "ARTEMIS_RECONNECT isn't set"
printf '76\n76\n76\n76\n' > "$T/rcs"; : > "$T/log"
ra stream gamepc Desktop 2>/dev/null; [ $? = 1 ] || bad "a connection that never came back didn't end with 1"
[ "$(grep -c '^artemis stream' "$T/log")" = 4 ] || bad "reconnects weren't capped at 3: $(grep -c '^artemis stream' "$T/log")"
: > "$T/rcs"
printf '75\n' > "$T/rcs"; : > "$T/log"; ra open >/dev/null
[ "$(grep -c '^artemis' "$T/log")" = 1 ] || bad "75 restarted the app (only a stream starts again)"
: > "$T/rcs"
# ended from outside mid-stream (the menu's Quit: the whole group gets SIGTERM): the Wi-Fi and the Home file put back
touch "$T/hold"; echo on > "$T/ps"; rm -f "$T/child.pid"
env PATH="$T/bin:$PATH" BANANA_LIBEXEC="$T/lib" BANANA_RUN="$T/run" ARTEMIS_SH="$T/artemis/artemis.sh" ARTEMIS_TOOL="$TOOL" \
    ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/conf/Artemis.conf" setsid sh "$X" stream gamepc Desktop & rp=$!
i=0; while [ ! -s "$T/child.pid" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
kill -TERM -- -$rp 2>/dev/null; wait $rp 2>/dev/null
rm -f "$T/hold"
[ "$(cat "$T/ps")" = on ] || bad "a stream ended from outside left the Wi-Fi's power saving off"
[ -e "$T/run/home-own" ] && bad "a stream ended from outside left the Home button file"
ra stream -bad Desktop 2>/dev/null; [ $? = 2 ] || bad "an option for a host wasn't refused"
ra stream gamepc 2>/dev/null; [ $? = 2 ] || bad "a stream with no app wasn't refused"
ra steam 12a 2>/dev/null; [ $? = 2 ] || bad "a Steam id that isn't a number wasn't refused"
ra --nope 2>/dev/null; [ $? = 2 ] || bad "an unknown option wasn't refused"

# a tile's own settings for its app
printf 'host = gamepc\napp = Desktop\nbitrate = 50000\nfps = 120\nresolution = 1280x720\ncodec = HEVC\npacing = latency\n' > "$T/o2.artemis"
: > "$T/log"; ra "$T/o2.artemis"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Desktop --bitrate 50000 --fps 120 --resolution 1280x720 --video-codec HEVC --no-vsync --no-frame-pacing" ] ||
    bad "a tile's settings: $(head -n 1 "$T/log")"
printf 'host = gamepc\napp = Desktop\nbitrate = 5;reboot\nfps = -1\nresolution = 1x1;x\ncodec = H.265\npacing = fast\n' > "$T/o3.artemis"
: > "$T/log"; ra "$T/o3.artemis"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Desktop" ] || bad "a tile's bad settings were taken: $(head -n 1 "$T/log")"
# the test keys: seconds, lowlatency, panel_page reach Artemis' environment; bad values don't
sed -i 's|^echo "title=|echo "secs=\$ARTEMIS_STREAM_SECONDS boost=\$ARTEMIS_IRIS_BOOST page=\$ARTEMIS_PANEL_PAGE top=\$ARTEMIS_TOP_IDLE_S" >> "'"$T"'/log"\necho "title=|' "$T/artemis/artemis.sh"
printf 'host = gamepc\napp = Desktop\nseconds = 90\nlowlatency = off\npanel_page = stats\ntop_idle = 45\n' > "$T/o4.artemis"; : > "$T/log"; ra "$T/o4.artemis"
grep -qx 'secs=90 boost=0 page=stats top=45' "$T/log" || bad "the test keys: $(sed -n 2p "$T/log")"
printf 'host = gamepc\napp = Desktop\nseconds = 9x\npanel_page = ../x\n' > "$T/o5.artemis"; : > "$T/log"; ra "$T/o5.artemis"
grep -qx 'secs= boost= page= top=' "$T/log" || bad "bad test keys taken: $(sed -n 2p "$T/log")"
# another app picked in the stream: the next stream is that app's, the tile's settings kept
echo "Hades" > "$T/next"; printf '75\n0\n' > "$T/rcs"; : > "$T/log"
ra "$T/o2.artemis"
[ "$(grep '^artemis' "$T/log" | sed -n 2p)" = "artemis stream gamepc Hades --bitrate 50000 --fps 120 --resolution 1280x720 --video-codec HEVC --no-vsync --no-frame-pacing" ] ||
    bad "the app switch: $(grep '^artemis' "$T/log" | tr '\n' '|')"
[ -e "$T/run/artemis-next" ] && bad "the next-app file was left behind"
: > "$T/rcs"
# Wake-on-LAN: a PC that answers isn't woken; one that doesn't, with its MAC known, gets the magic packet
WPORT=$PORT tool wake gamepc 2>"$T/wake.err" || bad "wake: a PC that answers: $(cat "$T/wake.err")"
python3 -I -c '
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 47009)); s.settimeout(8)
d, _ = s.recvfrom(200); open(sys.argv[1], "wb").write(d)' "$T/wol.bin" & wl=$!
sleep 0.3
printf 'mac = 0a:1b:2c:3d:4e:5f\n' > "$T/data/settings.conf"
env ARTEMIS_WAKE_PORT=1 ARTEMIS_WAKE_BROADCAST=127.0.0.1 ARTEMIS_WAKE_WAIT=1 ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/conf/Artemis.conf" \
    python3 -I "$TOOL" wake gamepc 2>"$T/wake.err" && bad "wake: a PC that never answered said yes"
wait $wl 2>/dev/null
[ "$(od -An -tx1 -N12 "$T/wol.bin" 2>/dev/null | tr -d ' \n')" = ffffffffffff0a1b2c3d4e5f ] || bad "no magic packet for 0a:1b:2c:3d:4e:5f: $(cat "$T/wake.err")"
rm -f "$T/data/settings.conf"
env ARTEMIS_WAKE_PORT=1 ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/conf/Artemis.conf" python3 -I "$TOOL" wake gamepc 2>"$T/wake.err" && bad "wake with no MAC said yes"
grep -q "MAC isn't known" "$T/wake.err" || bad "no MAC: $(cat "$T/wake.err")"
# the stream's numbers after it: a notice, a line in perf.csv
mkdir -p "$T/artemis/logs"
cat > "$T/artemis/logs/artemis.log" <<'LOG'
00:00:01 - SDL Info (0): Thor: decoder h264_v4l2m2m (hardware, Iris at top clock)
00:00:20 - SDL Info (0): Video stream: 1920x1080 60.00 FPS (Codec: H.264)
Average network latency: 3 ms (variance: 1 ms)
Frames dropped by your network connection: 0.10%
Average decoding time: 4.12 ms
00:00:21 - SDL Info (0): Thor pacing (whole session, 60 fps stream): 1190 presents, interval mean 16.66 ms, stdev 0.40, p99 17.10, max 18.00, 99.2% within 2 ms of 16.67, 0 late (> 1.5 intervals)
LOG
line=$(tool summary "$T/artemis/logs/artemis.log")
[ "$line" = "1920x1080 at 60 fps, H.264, decode 4.12 ms, network 3 ms, 0.10% lost, 99.2% of frames on time" ] || bad "summary: $line"
tail -n 1 "$T/artemis/logs/perf.csv" | grep -q ',1920x1080,60.00,H.264,h264_v4l2m2m (hardware; Iris at top clock),4.12,3,0.10,1190,16.66,0.40,99.2$' || bad "perf.csv: $(tail -n 1 "$T/artemis/logs/perf.csv")"
rm -rf "$T/run/notices"; : > "$T/log"; ra stream gamepc Desktop
notices | grep -q "decode 4.12 ms" || bad "no notice with the stream's numbers: $(notices)"
notices | grep -q "title=Stream from gamepc|" || bad "the notice's title: $(notices)"
printf 'summary = no\n' > "$T/data/settings.conf"; rm -rf "$T/run/notices"; ra stream gamepc Desktop
notices | grep -q "decode" && bad "summary = no still gave a notice"
rm -f "$T/data/settings.conf" "$T/artemis/logs/artemis.log"

# artemis-tool: the paired PCs (the unpaired one isn't)
[ "$(tool hosts)" = "$(printf 'gamepc\t127.0.0.1')" ] || bad "hosts: $(tool hosts)"

# Steam with a token: the app made once (steam-id, the command), streamed; found again by its steam-id
printf 'token = secret-token\napi_port = %s\n' "$PORT" > "$T/data/settings.conf"
: > "$T/api.log"; : > "$T/log"
ra steam 620 Portal 2 2>/dev/null || bad "steam with a token: exit $?"
grep -q '^BODY .*"cmd": "xdg-open steam://rungameid/620"' "$T/api.log" || bad "the app's command: $(cat "$T/api.log")"
grep -q '^BODY .*"name": "Portal 2"' "$T/api.log" || bad "the app's name"
grep -q '^BODY .*"steam-id": "620"' "$T/api.log" || bad "the app's steam-id"
grep -q '^BODY .*"auto-detach": true' "$T/api.log" || bad "the app isn't auto-detached"
grep -q '^GET /api/apps Bearer secret-token' "$T/api.log" || bad "the token wasn't sent"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Portal 2" ] || bad "the game's stream: $(head -n 1 "$T/log")"
: > "$T/api.log"; : > "$T/log"
ra steam 620 "Portal 2 (another name)" 2>/dev/null
grep -q '^POST' "$T/api.log" && bad "the app was made a second time"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Portal 2" ] || bad "the app found by its steam-id: $(head -n 1 "$T/log")"
# a steam_cmd of the owner's (a Windows PC)
printf 'token = secret-token\napi_port = %s\nsteam_cmd = cmd /c start "" steam://rungameid/%%s\n' "$PORT" > "$T/data/settings.conf"
: > "$T/api.log"; ra steam 400 Portal 2>/dev/null
grep -q '^BODY .*"cmd": "cmd /c start \\"\\" steam://rungameid/400"' "$T/api.log" || bad "steam_cmd: $(grep BODY "$T/api.log")"
# a web UI whose certificate isn't the paired PC's: the token is never sent; the PC's own apps instead
start_api "$T/cert2.pem" "$T/key2.pem"
printf 'token = secret-token\napi_port = %s\n' "$PORT" > "$T/data/settings.conf"
printf 'Desktop\nHades\n' > "$T/apps.gamepc"
: > "$T/api.log"; : > "$T/log"
why=$(ra steam 1145360 Hades 2>&1 >/dev/null)
[ -s "$T/api.log" ] && bad "a request reached a web UI with another certificate: $(cat "$T/api.log")"
echo "$why" | grep -q "another certificate" || bad "the refusal wasn't said: $why"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Hades" ] || bad "the PC's app of the game's name: $(head -n 1 "$T/log")"
# no token: Steam Big Picture with a notice, else nothing
rm -f "$T/data/settings.conf"; rm -rf "$T/run/notices"
printf 'Desktop\nSteam Big Picture\n' > "$T/apps.gamepc"; : > "$T/log"
ra steam 570 "Dota 2" 2>/dev/null || bad "Big Picture: exit $?"
[ "$(head -n 1 "$T/log")" = "artemis stream gamepc Steam Big Picture" ] || bad "Big Picture: $(head -n 1 "$T/log")"
notices | grep -q "Pick Dota 2 there" || bad "no notice about Big Picture: $(notices)"
printf 'Desktop\n' > "$T/apps.gamepc"; : > "$T/log"; rm -rf "$T/run/notices"
ra steam 570 "Dota 2" 2>/dev/null && bad "a game with no app and no Big Picture said yes"
[ -s "$T/log" ] && bad "something was streamed for it"
notices | grep -q "Dota 2 can't start" || bad "no notice for it: $(notices)"
# no paired PC at all
: > "$T/log"; rm -rf "$T/run/notices"
env PATH="$T/bin:$PATH" BANANA_LIBEXEC="$T/lib" BANANA_RUN="$T/run" ARTEMIS_SH="$T/artemis/artemis.sh" ARTEMIS_TOOL="$TOOL" \
    ARTEMIS_DATA="$T/data" ARTEMIS_CONF="$T/none.conf" sh "$X" steam 570 x 2>/dev/null && bad "no PC paired, and it said yes"
notices | grep -q "no PC paired" || bad "no notice about pairing: $(notices)"

# the tab's tiles
printf 'Desktop\nSteam Big Picture\nHalf/Life\n' > "$T/apps.gamepc"
ra scan > "$T/scan.out" || bad "scan: exit $?"
[ -f "$T/data/Artemis.artemis" ] || bad "no tile for the app itself"
grep -qx 'open = yes' "$T/data/Artemis.artemis" 2>/dev/null || bad "the app's tile"
[ "$(sed -n 's/^app = //p' "$T/data/Desktop.artemis" 2>/dev/null)" = Desktop ] || bad "no Desktop tile"
[ "$(sed -n 's/^host = //p' "$T/data/Desktop.artemis" 2>/dev/null)" = gamepc ] || bad "the tile's host"
[ "$(sed -n 's/^app = //p' "$T/data/Half Life.artemis" 2>/dev/null)" = "Half/Life" ] || bad "a name with a slash: $(ls "$T/data")"
grep -q "3 change\|4 change" "$T/scan.out" || bad "the first scan: $(cat "$T/scan.out")"
ra scan > "$T/scan.out"; grep -q " 0 change" "$T/scan.out" || bad "a second scan changed files: $(cat "$T/scan.out")"
# the owner's own tiles: kept, and not overwritten when the PC has an app of that name
printf 'host = gamepc\napp = Steam Big Picture\nfps = 120\n' > "$T/data/Steam Big Picture.artemis"
printf 'host = gamepc\napp = Desktop\nseconds = 60\n' > "$T/data/My bench.artemis"
ra scan > "$T/scan.out"
grep -qx 'fps = 120' "$T/data/Steam Big Picture.artemis" || bad "scan overwrote the owner's own tile"
[ -f "$T/data/My bench.artemis" ] || bad "scan removed a tile of the owner's own"
rm -f "$T/data/Steam Big Picture.artemis"; ra scan > /dev/null
rm -f "$T/apps.gamepc"; ra scan > "$T/scan.out" 2>/dev/null
[ -f "$T/data/Desktop.artemis" ] || bad "a PC that didn't answer lost its tiles"
printf 'Desktop\n' > "$T/apps.gamepc"; ra scan > "$T/scan.out"
[ -f "$T/data/Steam Big Picture.artemis" ] && bad "an app the PC no longer has kept its tile"
[ -f "$T/data/My bench.artemis" ] || bad "the owner's own tile went with the PC's app list"
[ -f "$T/data/Desktop.artemis" ] || bad "Desktop's tile went"
ra "$T/nothing.artemis" 2>/dev/null; [ $? = 2 ] || bad "a missing tile wasn't refused"

# the Test stream: a tile when the bundle has the clip, played with no PC through the local-stream mode
: > "$T/artemis/share/test-1080p60.264"
ra scan >/dev/null; grep -qx 'test = yes' "$T/data/Test stream.artemis" 2>/dev/null || bad "no Test stream tile"
cat > "$T/artemis/artemis.sh.real" < "$T/artemis/artemis.sh"
printf '#!/bin/sh\necho "local=$ARTEMIS_LOCAL_STREAM seconds=$ARTEMIS_LOCAL_SECONDS args=$*" >> "%s/log"\n' "$T" > "$T/artemis/artemis.sh"
: > "$T/log"; ra "$T/data/Test stream.artemis"
[ "$(head -n 1 "$T/log")" = "local=$T/artemis/share/test-1080p60.264 seconds=20 args=" ] || bad "the test stream: $(head -n 1 "$T/log")"
printf 'test = yes\nfps = 120\nseconds = 50\npacing = latency\n' > "$T/t2.artemis"
printf '#!/bin/sh\necho "local=$ARTEMIS_LOCAL_STREAM seconds=$ARTEMIS_LOCAL_SECONDS fps=$ARTEMIS_LOCAL_FPS pacing=$ARTEMIS_LOCAL_PACING" >> "%s/log"\n' "$T" > "$T/artemis/artemis.sh"
: > "$T/log"; ra "$T/t2.artemis"
[ "$(head -n 1 "$T/log")" = "local=$T/artemis/share/test-1080p60.264 seconds=50 fps=120 pacing=latency" ] || bad "the test tile's keys: $(head -n 1 "$T/log")"
cat "$T/artemis/artemis.sh.real" > "$T/artemis/artemis.sh"
rm -f "$T/artemis/share/test-1080p60.264"; ra scan >/dev/null
[ -f "$T/data/Test stream.artemis" ] && bad "a Test stream tile without its clip"

# the OLED panel refresh: on its own, and after a stream whose menu asked for it; not after one that didn't
mkdir -p "$T/artemis/bin"
printf '#!/bin/sh\necho "refresh $*" >> "%s/refresh.log"\n' "$T" > "$T/artemis/bin/artemis-refresh"; chmod +x "$T/artemis/bin/artemis-refresh"
: > "$T/refresh.log"; ra refresh 7
[ "$(cat "$T/refresh.log")" = "refresh 7" ] || bad "run-artemis refresh: $(cat "$T/refresh.log")"
: > "$T/refresh.log"; ra stream gamepc Desktop
[ -s "$T/refresh.log" ] && bad "a short stream nobody asked a refresh for got one"
touch "$T/askrefresh"; : > "$T/refresh.log"; ra stream gamepc Desktop
[ "$(cat "$T/refresh.log")" = "refresh 10" ] || bad "the menu's refresh after the stream: $(cat "$T/refresh.log")"
[ -e "$T/run/artemis-refresh" ] && bad "the refresh request was left behind"

# wifi_powersave = keep: the Wi-Fi's power saving left as it is (A/B runs)
printf 'wifi_powersave = keep\n' > "$T/data/settings.conf"; echo on > "$T/ps"; : > "$T/log"; ra stream gamepc Desktop
grep -q "ps=on" "$T/log" || bad "wifi_powersave = keep still turned power saving off: $(sed -n 2p "$T/log")"
rm -f "$T/data/settings.conf"

# the bundle's artemis.sh: the Thor's defaults once (balanced pacing), version 1's frame pacing turned off once
AS=$HERE/../rocknix/artemis/artemis.sh
mkdir -p "$T/ab/bin" "$T/ah/.config/Artemis Desktop Project"; cp "$AS" "$T/ab/artemis.sh"
printf '#!/bin/sh\necho "args:$*"\n' > "$T/ab/bin/artemis"; chmod +x "$T/ab/bin/artemis" "$T/ab/artemis.sh"
AC="$T/ah/.config/Artemis Desktop Project/Artemis.conf"
ARTEMIS_HOME="$T/ah" bash "$T/ab/artemis.sh" >/dev/null 2>&1
grep -qx 'framepacing=false' "$AC" && grep -qx 'vsync=true' "$AC" && grep -qx 'width=1920' "$AC" || bad "artemis.sh's first defaults: $(tr '\n' ' ' < "$AC")"
printf '[General]\nframepacing=true\nvsync=true\nbitrate=50000\n' > "$AC"; : > "$T/ah/.config/Artemis Desktop Project/.bananaos-thor-defaults"
ARTEMIS_HOME="$T/ah" bash "$T/ab/artemis.sh" >/dev/null 2>&1
grep -qx 'framepacing=false' "$AC" || bad "version 1's frame pacing wasn't turned off"
grep -qx 'bitrate=50000' "$AC" || bad "the owner's bitrate changed"
sed -i 's/framepacing=false/framepacing=true/' "$AC"; ARTEMIS_HOME="$T/ah" bash "$T/ab/artemis.sh" >/dev/null 2>&1
grep -qx 'framepacing=true' "$AC" || bad "the owner's own frame pacing was turned off again"
[ "$(ARTEMIS_HOME="$T/ah" bash "$T/ab/artemis.sh" list pc --csv)" = "args:list pc --csv" ] || bad "artemis.sh list doesn't print to stdout"

# the tab: the Thor image's systems list, the ROCKNIX menu's (es-systems-to-banana.py), the theme's short name
S=$HERE/../buildroot/board/thor/systems.conf
sec() { sed -n '/^\[artemis\]/,/^$/p' "$1"; }
sec "$S" | grep -qx 'run = /usr/libexec/banana/run-artemis %ROM%' || bad "the Thor's systems list has no Artemis tab"
sec "$S" | grep -qx 'ext = artemis' || bad "the tab's tiles' extension"
sec "$S" | grep -qx 'changed = /usr/libexec/banana/run-artemis scan' || bad "the tab isn't made from the PCs' apps"
CONV=$HERE/../rocknix/packages/ui/banana-frontend/sources/es-systems-to-banana.py
printf '<systemList></systemList>\n' > "$T/es.cfg"
python3 -I "$CONV" "$T/es.cfg" > "$T/sys.conf" || bad "es-systems-to-banana.py failed"
sec "$T/sys.conf" | grep -qx 'run = /usr/libexec/banana/run-artemis %ROM%' || bad "ROCKNIX's menu has no Artemis tab"
sec "$T/sys.conf" | grep -qx 'always = yes' || bad "the tab isn't there before a scan"
sec "$T/sys.conf" | grep -qx 'folder = /data/artemis' || bad "the tab's folder on ROCKNIX"
grep -q '"artemis": { "short": "Artemis"' "$R/usr/share/banana/themes/thor-oled.json" || bad "the theme has no short name for the tab"
# the menu's side of the Home button file (ui/src/home_own.h)
if command -v c++ >/dev/null; then
    c++ -std=c++17 -I"$HERE/../ui/src" -o "$T/home-own-test" "$HERE/../ui/tests/home-own-test.cpp" 2>"$T/cc.log" || bad "home-own-test didn't build: $(head -n 3 "$T/cc.log")"
    [ -x "$T/home-own-test" ] && { "$T/home-own-test" "$T/run" >"$T/ho.out" || bad "$(cat "$T/ho.out")"; }
fi
sh -n "$X" || bad "run-artemis doesn't parse"
command -v busybox >/dev/null && { busybox sh -n "$X" || bad "run-artemis doesn't parse in busybox sh"; }
[ $fail = 0 ] && echo "artemis: all checks passed"
exit $fail
