#!/bin/sh
# `steam friends` (usr/libexec/banana/steam) against a made-up Steam (fake-steam-api.py): the signed-in account's
# friends with their state and public game in pc/steam/friends.tsv, online first; requests and blocked people left
# out; a friend's hidden game left out; the avatars fetched once; the token never in a log; the last list kept when
# Steam can't be reached; nothing without a login; logout forgets the list. No real account, no internet.
HERE=$(cd "$(dirname "$0")/.." && pwd)
TOOL=$HERE/../system/rootfs/usr/libexec/banana/steam
T=$(mktemp -d)
trap 'kill $P1 $P2 $P3 2>/dev/null; rm -rf "$T"' EXIT
fail=0
no() { echo "FAIL steam friends: $*"; fail=1; }

# a made-up DepotDownloader token store: account.config, raw-deflated protobuf, field 4 = { 1: account, 2: token }
mkdir -p "$T/data/banana" "$T/pc/steam/home/.local/share/DepotDownloader" "$T/run" "$T/roms"
echo "steam_user=Owner" > "$T/data/banana/accounts.conf"
python3 -I - "$T/pc/steam/home/.local/share/DepotDownloader/account.config" <<'EOF'
import base64, json, sys, zlib
b64 = lambda d: base64.urlsafe_b64encode(d).rstrip(b'=')
jwt = b64(b'{"alg":"EdDSA","typ":"JWT"}') + b'.' + b64(json.dumps({"sub": "76561198000000001", "aud": ["client"]}).encode()) + b'.' + b64(b's' * 40)
def field(f, b):
    n, out = len(b), b''
    while True:
        c = n & 0x7f; n >>= 7
        out += bytes([c | (0x80 if n else 0)])
        if not n: break
    return bytes([f << 3 | 2]) + out + b
entry = field(1, b'owner') + field(2, jwt)
c = zlib.compressobj(9, zlib.DEFLATED, -15)
open(sys.argv[1], 'wb').write(c.compress(field(4, entry)) + c.flush())
EOF

python3 -I "$HERE/tests/fake-steam-api.py" "$T/port" & P1=$!
FAKE_STEAM_API=down python3 -I "$HERE/tests/fake-steam-api.py" "$T/port-down" & P2=$!
FAKE_STEAM_API=notoken python3 -I "$HERE/tests/fake-steam-api.py" "$T/port-nt" & P3=$!
for i in $(seq 50); do [ -s "$T/port" ] && [ -s "$T/port-down" ] && [ -s "$T/port-nt" ] && break; sleep 0.1; done
[ -s "$T/port" ] || { echo "FAIL steam friends: the made-up Steam didn't start"; exit 1; }
base="http://127.0.0.1:$(cat "$T/port")"
st() { BANANA_PC=$T/pc BANANA_PC_ROMS=$T/roms BANANA_RUN=$T/run BANANA_DATA=$T/data/banana BANANA_STEAM_DD=/bin/true \
    BANANA_LIBEXEC=$HERE/../system/rootfs/usr/libexec/banana BANANA_HW_CONF=$T/none \
    BANANA_STEAM_API=$1 BANANA_STEAM_AVATARS=$1/avatar sh "$TOOL" "$2"; }
F=$T/pc/steam/friends.tsv

# the downloader's sign-in alone: Steam gives it no web access token (the owner's Thor, 2026-11-23: its answer empty,
# x-eresult 15, so the Friends window never showed anyone). The tool says what to do, and writes no list
out=$(st "$base" friends); rc=$?
[ $rc = 1 ] && [ "$out" = "failed Steam gave no access token (log in again)" ] || no "with the downloader's sign-in alone: exit $rc, '$out'"
[ -e "$F" ] && no "a list was written without a web sign-in"
# the web sign-in by a code: the code drawn (a square of 0 and 1), drawn again when Steam changes it, then the token
# kept where only the owner reads it, and the state the menu waits for
( while [ ! -s "$T/run/steam.qr" ]; do sleep 0.02; done; cp "$T/run/steam.qr" "$T/qr.seen" ) & W=$!
st "$base" web-login-qr; rc=$?
kill $W 2>/dev/null
[ $rc = 0 ] || no "web-login-qr exited $rc ($(cat "$T/run/steam.state" 2>/dev/null))"
[ "$(cat "$T/run/steam.state" 2>/dev/null)" = "ok Owner" ] || no "the sign-in's state: '$(cat "$T/run/steam.state" 2>/dev/null)'"
[ -s "$T/qr.seen" ] && ! grep -q '[^01]' "$T/qr.seen" && [ "$(wc -l < "$T/qr.seen")" = "$(head -n 1 "$T/qr.seen" | tr -d '\n' | wc -c)" ] || no "no square code was drawn in steam.qr"
[ -e "$T/run/steam.qr" ] && no "the code was left behind after the sign-in"
W=$T/pc/steam/web-token
[ -s "$W" ] && [ "$(stat -c %a "$W")" = 600 ] || no "the web token's file: mode $(stat -c %a "$W" 2>/dev/null)"
grep -c 'PollAuthSessionStatus' "$T/port.log" | grep -qx 3 || no "the sign-in polled $(grep -c PollAuthSessionStatus "$T/port.log") times, not 3 (waiting, a new code, signed in)"
grep -rqF "$(cut -d. -f3 "$W")" "$T/data" "$T/run" 2>/dev/null && no "the web token is in a log or the run folder"
# the list now: with the access token the sign-in gave (Steam renews no token of the downloader's or a web sign-in's)
[ -s "$T/pc/steam/web-access" ] && [ "$(stat -c %a "$T/pc/steam/web-access")" = 600 ] || no "the sign-in's access token wasn't kept"
: > "$T/port.log"
out=$(st "$base" friends); rc=$?
[ $rc = 0 ] && [ "$out" = "friends 156 online 4" ] || no "friends after the web sign-in: exit $rc, '$out'"
grep -q GenerateAccessTokenForApp "$T/port.log" && no "a renewal was asked for with a good access token kept"
# its access token run out: renewed with the sign-in's own token (the mobile kind Steam renews), kept for next time
printf 'x.%s.y\n' "$(printf '{"sub":"76561198000000001","exp":1}' | base64 | tr '+/' '-_' | tr -d '=\n')" > "$T/pc/steam/web-access"
python3 -I - "$T/pc/steam/web-token" <<'PY'
import base64, json, sys
b64 = lambda d: base64.urlsafe_b64encode(d).rstrip(b'=').decode()
open(sys.argv[1], 'w').write(b64(b'{"alg":"EdDSA"}') + '.' + b64(json.dumps({"sub": "76561198000000001", "aud": ["mobile", "renew"]}).encode()) + '.' + b64(b'm' * 40) + '\n')
PY
out=$(st "$base" friends); rc=$?
[ $rc = 0 ] && [ "$out" = "friends 156 online 4" ] && grep -q GenerateAccessTokenForApp "$T/port.log" || no "friends with the access token run out: exit $rc, '$out'"
[ "$(cat "$T/pc/steam/web-access")" = access.fake.token ] || no "the renewed access token wasn't kept"
: > "$T/port.log"; rm -rf "$T/pc/steam/avatars" "$F"	# (the checks below count from a first list, as before the sign-in)
# (Steam not answering: said, no token kept)
mv "$W" "$W.kept"; st "http://127.0.0.1:$(cat "$T/port-down")" web-login-qr; rc=$?
[ $rc = 1 ] && [ "$(cat "$T/run/steam.state")" = "failed Steam answered 503" ] && [ ! -e "$W" ] || no "web-login-qr with Steam down: exit $rc, '$(cat "$T/run/steam.state")'"
mv "$W.kept" "$W"

out=$(st "$base" friends); rc=$?
[ $rc = 0 ] || no "exited $rc ($out)"
[ "$out" = "friends 156 online 4" ] || no "said '$out', not 'friends 156 online 4'"
[ "$(cut -f3 "$F" | head -5 | tr '\n' '|')" = "amy in game|Away Al|Private Pete|Zed Online|bob offline|" ] ||
    no "the order isn't online first by name: $(cut -f3 "$F" | head -5 | tr '\n' '|')"
[ "$(grep -c . "$F")" = 156 ] || no "$(grep -c . "$F") lines, not 156"
grep -q 'Request Rita\|Blocked Bea' "$F" && no "a request or a blocked account is in the list"
line() { grep "	$1	" "$F"; }
[ "$(line 'amy in game' | cut -f1,2,5,6)" = "$(printf '76561198000000011\tonline\t1145360\tHades')" ] ||
    no "a friend in a game: '$(line 'amy in game' | cut -f1,2,5,6)'"
[ "$(line 'Private Pete' | cut -f2,5,6)" = "$(printf 'online\t\t')" ] || no "a friend's private game shown: '$(line 'Private Pete' | cut -f2,5,6)'"
[ "$(line 'Away Al' | cut -f2)" = away ] || no "away isn't away: '$(line 'Away Al' | cut -f2)'"
[ "$(line 'bob offline' | cut -f2,4,7)" = "$(printf 'offline\t\t1763500000')" ] || no "offline friend: '$(line 'bob offline' | cut -f2,4,7)'"
[ "$(line 'Hidden Hal' | cut -f2)" = offline ] || no "a friend with no private data isn't offline"
a=$(line 'Zed Online' | cut -f4)
[ "$a" = "$T/pc/steam/avatars/$(printf 'aa%.0s' $(seq 20)).jpg" ] && [ -s "$a" ] || no "the avatar file: '$a'"
[ -s "$(line 'amy in game' | cut -f4)" ] || no "the second avatar isn't there"
[ "$(stat -c %a "$F")" = 600 ] || no "friends.tsv is mode $(stat -c %a "$F"), not 600"
[ "$(grep -c 'GetPlayerLinkDetails' "$T/port.log")" = 2 ] || no "the details took $(grep -c GetPlayerLinkDetails "$T/port.log") calls, not 2"

# again: same list, no avatar fetched twice
st "$base" friends >/dev/null || no "the second run failed"
[ "$(grep -c '/avatar/aaaa' "$T/port.log")" = 1 ] || no "an avatar fetched $(grep -c '/avatar/aaaa' "$T/port.log") times"

# no token in any log
grep -rqa 'access.fake.token\|eyJhbGci' "$T/data/banana/logs" "$T/port.log" "$T/run" 2>/dev/null && no "a token is in a log"

# Steam down: exit 1, the reason, the last list kept
cp "$F" "$T/before.tsv"
out=$(st "http://127.0.0.1:$(cat "$T/port-down")" friends); rc=$?
[ $rc = 1 ] || no "Steam down: exited $rc"
case $out in failed*) ;; *) no "Steam down: said '$out'" ;; esac
cmp -s "$F" "$T/before.tsv" || no "Steam down: the last list wasn't kept"

# a sign-in Steam no longer takes: said so (the menu offers the sign-in again), the last list kept
out=$(st "http://127.0.0.1:$(cat "$T/port-nt")" friends); rc=$?
[ $rc = 1 ] && [ "$out" = "failed Steam gave no access token (log in again)" ] || no "no token: exited $rc, said '$out'"
grep -q 'GenerateAccessTokenForApp: no access_token' "$T/data/banana/logs/steam.log" || no "no token: not in the log"
cmp -s "$F" "$T/before.tsv" || no "no token: the last list wasn't kept"

# logout forgets the list and the avatars; not logged in: nothing
st "$base" logout >/dev/null
[ -e "$F" ] || [ -e "$T/pc/steam/avatars" ] && no "logout left the friends list or avatars"
out=$(st "$base" friends); rc=$?
[ $rc = 1 ] && [ ! -e "$F" ] || no "not logged in: exited $rc, said '$out'"

[ $fail = 0 ] && echo "steam friends: all checks passed"
exit $fail
