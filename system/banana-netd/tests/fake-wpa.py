#!/usr/bin/env python3
# A stand-in wpa_supplicant for banana-netd's host tests: started as the real one is ("-i wlan0 -c wpa.conf"), it
# opens the control socket named by the file's ctrl_interface= and speaks its protocol (PING, ATTACH, ADD_NETWORK,
# SET_NETWORK, SELECT/ENABLE_NETWORK, SCAN, SCAN_RESULTS, STATUS, DISCONNECT, RECONNECT, TERMINATE ...) with events
# (<3>CTRL-EVENT-...) to the attached sockets.
#
# The radio world is $FAKE_WPA_WORLD, read again whenever it changes: one access point a line,
# "<ssid as hex> <password|-> [signal]"; a network block whose SSID bytes and psk match one connects, a wrong psk
# gets SSID-TEMP-DISABLED reason=WRONG_KEY, an access point gone from the file disconnects (reason=4).
# Every request goes to $FAKE_WPA_LOG, SET_NETWORK's ssid as the bytes it decoded to (hex), psk values hidden.
# $FAKE_IP_FILE (written by the fake udhcpc): its address goes in STATUS's ip_address, as the real one reads wlan0's.
# $FAKE_WPA_START_DELAY_FILE, when it exists: the seconds before it opens its socket (else $FAKE_WPA_START_DELAY).
# Test-only requests: REINIT (re-creates its control socket at the same path, as wpas_ctrl_iface_reinit does after a
# send to a monitor fails with ENOBUFS/EAGAIN: monitors still connected to the old one get nothing more), DETACHALL
# (drops every monitor without a word, as after more than 10 failed sends).
import os, select, signal, socket, sys, time

args = sys.argv[1:]
iface = args[args.index('-i') + 1]
conf = args[args.index('-c') + 1]
ctrl = None
for ln in open(conf):
    if ln.startswith('ctrl_interface='):
        ctrl = ln.strip().split('=', 1)[1]
assert ctrl, 'no ctrl_interface in ' + conf
WORLD = os.environ.get('FAKE_WPA_WORLD', '')
LOG = os.environ.get('FAKE_WPA_LOG', '/dev/null')
IPF = os.environ.get('FAKE_IP_FILE', '')
os.makedirs(ctrl, exist_ok=True)
path = os.path.join(ctrl, iface)
try:
    os.unlink(path)
except FileNotFoundError:
    pass
_df = os.environ.get('FAKE_WPA_START_DELAY_FILE', '')
time.sleep(float(open(_df).read()) if _df and os.path.exists(_df) else float(os.environ.get('FAKE_WPA_START_DELAY', '0.1')))     # a real one takes a moment to open it
sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
sock.bind(path)

def log(s):
    with open(LOG, 'a') as f:
        f.write(s + '\n')

def hexs(b):
    return b.hex()

def txt(b):
    # wpa_ssid_txt / printf_encode: \\ \" \e \n \r \t, anything outside 32..126 as \xNN
    o = ''
    for c in b:
        if c == 0x5c: o += '\\\\'
        elif c == 0x22: o += '\\"'
        elif c == 0x1b: o += '\\e'
        elif c == 0x0a: o += '\\n'
        elif c == 0x0d: o += '\\r'
        elif c == 0x09: o += '\\t'
        elif 32 <= c < 127: o += chr(c)
        else: o += '\\x%02x' % c
    return o

def decode(v):
    # a config value as wpa_supplicant reads it: "...", P"...", hex
    if v.startswith('"'):
        e = v.rfind('"')
        return v[1:e].encode('latin-1') if e > 0 else None
    if v.startswith('P"'):
        e = v.rfind('"')
        s = v[2:e].encode('latin-1')
        o = bytearray(); i = 0
        while i < len(s):
            c = s[i]
            if c == 0x5c and i + 1 < len(s):
                n = chr(s[i + 1]); i += 2
                if n == 'x': o.append(int(s[i:i + 2], 16)); i += 2
                elif n == 'n': o.append(10)
                elif n == 't': o.append(9)
                elif n == 'r': o.append(13)
                elif n == 'e': o.append(27)
                else: o.append(ord(n))
            else:
                o.append(c); i += 1
        return bytes(o)
    try:
        return bytes.fromhex(v)
    except ValueError:
        return None

world, world_m = {}, None
def read_world():
    global world, world_m
    try:
        m = os.stat(WORLD).st_mtime_ns
    except OSError:
        m = -1
    if m == world_m:
        return False
    world_m = m
    w = {}
    if m != -1:
        for ln in open(WORLD):
            f = ln.split()
            if len(f) >= 2:
                w[bytes.fromhex(f[0])] = (None if f[1] == '-' else f[1], int(f[2]) if len(f) > 2 else -50)
    world = w
    return True

nets = {}           # id -> dict(ssid, psk, priority, disabled, temp_until, failures)
attached = []
state = 'DISCONNECTED'
cur = None          # id connected to
user_disc = False   # DISCONNECT: nothing until RECONNECT
scan_due = None
next_try = time.time() + 0.3

def event(s):
    log('EVENT ' + s)
    for a in list(attached):
        try:
            sock.sendto(('<3>' + s).encode('latin-1'), a)
        except OSError:
            attached.remove(a)

def disconnect(reason, local=False):
    global state, cur
    if cur is not None:
        event('CTRL-EVENT-DISCONNECTED bssid=02:00:00:00:00:01 reason=%d%s' % (reason, ' locally_generated=1' if local else ''))
    cur = None
    state = 'DISCONNECTED'

def try_connect():
    global state, cur
    if user_disc or cur is not None:
        return
    now = time.time()
    cands = [(n['priority'], -i, i) for i, n in nets.items() if not n['disabled'] and n['temp_until'] <= now and n['ssid'] in world]
    if not cands:
        state = 'SCANNING' if any(not n['disabled'] for n in nets.values()) else 'INACTIVE'
        return
    i = max(cands)[2]
    n = nets[i]
    want = world[n['ssid']][0]
    have = n['psk']
    if want == have or (want is None and n.get('key_mgmt') == 'NONE'):
        cur = i
        state = 'COMPLETED'
        n['failures'] = 0
        event('CTRL-EVENT-CONNECTED - Connection to 02:00:00:00:00:01 completed [id=%d id_str=]' % i)
    else:
        n['failures'] += 1
        d = float(os.environ.get('FAKE_WPA_TEMP_DISABLE', '1')) * n['failures']
        n['temp_until'] = now + d
        state = 'DISCONNECTED'
        event('CTRL-EVENT-SSID-TEMP-DISABLED id=%d ssid="%s" auth_failures=%d duration=%d reason=WRONG_KEY' % (i, txt(n['ssid']), n['failures'], d))

def status():
    s = ''
    if cur is not None:
        s += 'bssid=02:00:00:00:00:01\nfreq=2437\nssid=%s\nid=%d\nmode=station\nkey_mgmt=WPA2-PSK\n' % (txt(nets[cur]['ssid']), cur)
    s += 'wpa_state=%s\n' % state
    if cur is not None and IPF and os.path.exists(IPF):
        s += 'ip_address=%s\n' % open(IPF).read().strip()
    s += 'address=02:00:00:00:00:aa\n'
    return s

def scan_results():
    s = 'bssid / frequency / signal level / flags / ssid\n'
    for k, (pw, sig) in sorted(world.items(), key=lambda kv: -kv[1][1]):
        s += '02:00:00:00:00:%02x\t2437\t%d\t%s\t%s\n' % (len(k), sig, '[ESS]' if pw is None else '[WPA2-PSK-CCMP][ESS]', txt(k))
    return s

def reinit():
    global sock
    sock.close()
    os.unlink(path)
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    sock.bind(path)

def handle(cmd, addr):
    global user_disc, scan_due, state, next_try
    w = cmd.split(' ', 3)
    c = w[0]
    if c == 'SET_NETWORK' and len(w) == 4:
        if w[2] == 'ssid':
            b = decode(w[3])
            log('SET_NETWORK %s ssid %s' % (w[1], hexs(b) if b is not None else 'BAD'))
        else:
            log('SET_NETWORK %s %s %s' % (w[1], w[2], '***' if w[2] == 'psk' else w[3]))
    elif c not in ('PING',):
        log(cmd)
    if c == 'PING': return 'PONG\n'
    if c == 'ATTACH': attached.append(addr); return 'OK\n'
    if c == 'DETACH':
        if addr in attached: attached.remove(addr)
        return 'OK\n'
    if c == 'ADD_NETWORK':
        i = max(nets) + 1 if nets else 0     # as wpa_config_add_network: one past the highest
        nets[i] = dict(ssid=None, psk=None, priority=0, disabled=True, temp_until=0, failures=0)
        return '%d\n' % i
    if c == 'SET_NETWORK':
        i = int(w[1]); k = w[2]; v = w[3]
        if i not in nets: return 'FAIL\n'
        if k == 'ssid':
            b = decode(v)
            if not b or len(b) > 32: return 'FAIL\n'
            nets[i]['ssid'] = b
        elif k == 'psk':
            if not (v.startswith('"') and v.endswith('"')): return 'FAIL\n'
            nets[i]['psk'] = v[1:-1]
        elif k == 'priority': nets[i]['priority'] = int(v, 0)
        elif k == 'key_mgmt': nets[i]['key_mgmt'] = v
        elif k in ('ieee80211w', 'scan_ssid', 'disabled'): pass
        else: return 'FAIL\n'
        return 'OK\n'
    if c == 'REMOVE_NETWORK':
        if w[1] == 'all':
            if cur is not None: disconnect(3, True)
            nets.clear()
        return 'OK\n'
    if c == 'ENABLE_NETWORK':
        for i, n in nets.items():
            if w[1] == 'all' or int(w[1]) == i: n['disabled'] = False
        next_try = time.time() + 0.2
        return 'OK\n'
    if c == 'SELECT_NETWORK':
        i = int(w[1])
        if i not in nets: return 'FAIL\n'
        for j, n in nets.items(): n['disabled'] = j != i
        if cur is not None and cur != i: disconnect(3, True)
        user_disc = False
        next_try = time.time() + 0.2
        return 'OK\n'
    if c == 'SCAN':
        if scan_due: return 'FAIL-BUSY\n'
        scan_due = time.time() + 0.3
        event('CTRL-EVENT-SCAN-STARTED ')
        return 'OK\n'
    if c == 'SCAN_RESULTS': return scan_results()
    if c == 'STATUS': return status()
    if c == 'DISCONNECT':
        user_disc = True
        disconnect(3, True)
        return 'OK\n'
    if c in ('RECONNECT', 'REASSOCIATE'):
        user_disc = False
        next_try = time.time() + 0.2
        return 'OK\n'
    if c == 'AUTOSCAN': return 'OK\n'
    if c == 'REINIT':
        sock.sendto(b'OK\n', addr)
        reinit()
        return None
    if c == 'DETACHALL':
        attached.clear()
        return 'OK\n'
    if c == 'TERMINATE':
        sock.sendto(b'OK\n', addr)
        bye()
    return 'UNKNOWN COMMAND\n'

def bye(*_):
    event('CTRL-EVENT-TERMINATING')
    try:
        os.unlink(path)
    except OSError:
        pass
    log('EXIT')
    os._exit(0)

signal.signal(signal.SIGTERM, bye)
signal.signal(signal.SIGINT, bye)
log('START %s' % iface)
read_world()
scan_due = time.time() + 0.3     # its first scan, as the real one starts with
while True:
    r, _, _ = select.select([sock], [], [], 0.05)
    if r:
        data, addr = sock.recvfrom(4096)
        rep = handle(data.decode('latin-1'), addr)
        if rep is not None:
            sock.sendto(rep.encode('latin-1'), addr)
    now = time.time()
    if read_world() and cur is not None and nets[cur]['ssid'] not in world:
        disconnect(4)
        next_try = now + 0.3
    if scan_due and now >= scan_due:
        scan_due = None
        event('CTRL-EVENT-SCAN-RESULTS ')
    if cur is None and now >= next_try:
        try_connect()
        next_try = now + 0.3
