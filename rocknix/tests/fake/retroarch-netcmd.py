#!/usr/bin/env python3
# A stand-in for RetroArch 1.22.2's network commands, for game-ctl's test: the state slot as retroarch.c moves it
# (STATE_SLOT_MINUS stops at -1, the auto slot; PLUS has no top), SAVE_STATE into the slot's file (or, with
# savestate_auto_index, into the next free index as command_event_get_next_savestate_auto_index picks it) with a
# picture beside it, LOAD_STATE_SLOT n answered as command.c answers it (the number as unsigned, then printed as %d),
# GET_STATUS, and the rest logged. Each datagram is one press (the real one takes a press per frame).
#   retroarch-netcmd.py <port file> <log> <state base> <start slot> <auto_index 0|1>
import os
import socket
import sys

port_file, log, base, slot, auto_index = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5] == '1'
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(('127.0.0.1', 0))
with open(port_file + '.new', 'w') as f:
    f.write(str(s.getsockname()[1]))
os.replace(port_file + '.new', port_file)
counter = 0


def path(n):
    return base + ('.state.auto' if n < 0 else '.state' + (str(n) if n else ''))


def next_index():
    d, stem = os.path.split(base)
    best = 0
    for n in os.listdir(d):
        rest = n[len(stem) + 6:] if n.startswith(stem + '.state') else ''
        if rest.isdigit():
            best = max(best, int(rest))
    return best + 1


while True:
    data, addr = s.recvfrom(4096)
    for cmd in data.decode().splitlines():
        cmd = cmd.strip()
        with open(log, 'a') as f:
            f.write(cmd + ' (slot %d)\n' % slot)
        if cmd == 'STATE_SLOT_MINUS':
            if slot >= 0:
                slot -= 1
        elif cmd == 'STATE_SLOT_PLUS':
            slot += 1
        elif cmd == 'SAVE_STATE':
            if auto_index:
                slot = next_index()
            counter += 1
            with open(path(slot), 'w') as f:
                f.write('state %d\n' % counter)
            with open(path(slot) + '.png', 'w') as f:
                f.write('picture %d\n' % counter)
        elif cmd.startswith('LOAD_STATE_SLOT '):
            n = int(cmd.split()[1]) & 0xffffffff
            signed = n - (1 << 32) if n >= 1 << 31 else n
            with open(log, 'a') as f:
                f.write('loaded %s\n' % (open(path(signed)).read().strip() if os.path.exists(path(signed)) else 'nothing'))
            s.sendto(('LOAD_STATE_SLOT %d' % signed).encode(), addr)
        elif cmd == 'GET_STATUS':
            s.sendto(b'GET_STATUS PLAYING game_boy_advance,Test,crc32=0\n', addr)
        elif cmd == 'QUIT':
            sys.exit(0)
