#!/usr/bin/env python3
# A stand-in for api.steampowered.com and Steam's avatar server in the friends test: fake-steam-api.py <port-file>.
# Serves on 127.0.0.1 (a free port, written to <port-file>) the three calls `steam friends` makes, with made-up
# friends, and only for the access token GenerateAccessTokenForApp hands out (the refresh token alone is refused as
# Steam refuses it). Each request is a line in <port-file>.log: the path and parameter names, never a token's value.
# $FAKE_STEAM_API=down: every call answers 503; notoken: GenerateAccessTokenForApp answers with no token.
import http.server, json, os, sys, urllib.parse

ACCESS = 'access.fake.token'
ME = '76561198000000001'
FRIENDS = [  # (steamid, relationship, name, persona_state, game_id, game, game_is_private, avatar sha1 hex, last seen)
    ('76561198000000010', 3, 'Zed Online', 1, '', '', False, 'aa' * 20, 0),
    ('76561198000000011', 3, 'amy in game', 1, '1145360', 'Hades', False, 'bb' * 20, 0),
    ('76561198000000012', 3, 'Private Pete', 1, '570', 'Dota 2', True, '', 0),
    ('76561198000000013', 3, 'Away Al', 3, '', '', False, 'aa' * 20, 0),
    ('76561198000000014', 3, 'bob offline', 0, '', '', False, '00' * 20, 1763500000),
    ('76561198000000015', 2, 'Request Rita', 1, '', '', False, '', 0),     # a request, not a friend
    ('76561198000000016', 1, 'Blocked Bea', 1, '', '', False, '', 0),      # blocked
    ('76561198000000017', 3, 'Hidden Hal', None, '', '', False, '', 0),    # no private data for us
]
for i in range(18, 18 + 150):   # enough friends that the details take two calls (100 a call)
    FRIENDS.append(('765611980000%05d' % i, 3, 'Bulk %03d' % i, 0, '', '', False, '', 0))


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, code, obj=None, body=None, ctype='application/json'):
        if body is None:
            body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def handle_any(self, form):
        u = urllib.parse.urlsplit(self.path)
        q = urllib.parse.parse_qs(u.query)
        q.update(form)
        with open(sys.argv[1] + '.log', 'a') as f:
            f.write('%s %s %s\n' % (self.command, u.path, ','.join(sorted(q))))
        if os.environ.get('FAKE_STEAM_API') == 'down':
            return self.reply(503, body=b'down', ctype='text/plain')
        if u.path.startswith('/avatar/'):
            return self.reply(200, body=b'\xff\xd8fakejpeg' + u.path.encode(), ctype='image/jpeg')
        if u.path == '/IAuthenticationService/GenerateAccessTokenForApp/v1/':
            if q.get('steamid') != [ME] or not q.get('refresh_token', [''])[0].startswith('ey'):
                return self.reply(401, body=b'Unauthorized', ctype='text/html')
            if os.environ.get('FAKE_STEAM_API') == 'notoken':     # (a sign-in Steam no longer takes)
                return self.reply(200, {'response': {}})
            return self.reply(200, {'response': {'access_token': ACCESS}})
        if q.get('access_token') != [ACCESS]:
            return self.reply(401, body=b'<html>Unauthorized</html>', ctype='text/html')
        if u.path == '/IFriendsListService/GetFriendsList/v1/':
            fl = [{'ulfriendid': s, 'efriendrelationship': r} for s, r, *_ in FRIENDS]
            return self.reply(200, {'response': {'friendslist': {'bincremental': False, 'friends': fl}}})
        if u.path == '/IPlayerService/GetPlayerLinkDetails/v1/':
            ids = [v[0] for k, v in sorted(q.items()) if k.startswith('steamids[')]
            if len(ids) > 100:
                return self.reply(400, body=b'too many', ctype='text/html')
            accounts = []
            for s, r, name, st, gid, game, priv, sha, seen in FRIENDS:
                if s not in ids:
                    continue
                pub = {'steamid': s, 'visibility_state': 3, 'persona_name': name}
                if sha:
                    pub['sha_digest_avatar'] = __import__('base64').b64encode(bytes.fromhex(sha)).decode()
                a = {'public_data': pub}
                if st is not None:
                    pd = {'persona_state': st}
                    if gid:
                        pd['game_id'] = gid
                        pd['game_extra_info'] = game
                    if priv:
                        pd['game_is_private'] = True
                    if seen:
                        pd['last_seen_online'] = seen
                    a['private_data'] = pd
                accounts.append(a)
            return self.reply(200, {'response': {'accounts': accounts}})
        return self.reply(404, body=b'Not Found', ctype='text/html')

    def do_GET(self):
        self.handle_any({})

    def do_POST(self):
        n = int(self.headers.get('Content-Length', '0'))
        self.handle_any(urllib.parse.parse_qs(self.rfile.read(n).decode()))


s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H)
with open(sys.argv[1] + '.new', 'w') as f:
    f.write(str(s.server_address[1]))
os.rename(sys.argv[1] + '.new', sys.argv[1])
s.serve_forever()
