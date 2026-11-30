#!/usr/bin/env python3
# A stand-in for RetroArch 1.22.2's network commands and cheat hotkeys, for banana-cheats' live test (cheats.sh). It
# copies what the real one does (command.c, input_driver.c, runloop.c, cheat_manager.c):
# - each frame's poll clears the command state, then reads every datagram waiting (command_network_poll's loop);
#   VERSION is answered at once (command_version); CHEAT_INDEX_PLUS/MINUS and CHEAT_TOGGLE set their bit
# - the cheat hotkeys act on a press's first frame (HOTKEY_CHECK3: pressed && !old_pressed, one of the three a frame,
#   in that order; old_pressed kept per key)
# - the index wraps both ways (cheat_manager_index_next/prev); TOGGLE flips the cheat at the index
# - the list is the .cht's `cheats = N` entries as loaded at the start (headings too)
# Frames are FRAME s apart, and every STALL_EVERY frames one takes STALL s (a slow frame: datagrams pile up and are
# read in one poll), so a sender that only waits between presses gets merged or held presses.
#   fake-retroarch.py <port> <cheat file> <state out> [frame s] [stall every] [stall s]
# The state out file is rewritten after every frame that changed something: "ptr=N" then "on=i,j,...".
import re
import socket
import sys
import time

port, cht, out = int(sys.argv[1]), sys.argv[2], sys.argv[3]
FRAME = float(sys.argv[4]) if len(sys.argv) > 4 else 0.016
STALL_EVERY = int(sys.argv[5]) if len(sys.argv) > 5 else 0
STALL = float(sys.argv[6]) if len(sys.argv) > 6 else 0.0

text = open(cht, encoding='utf-8').read()
m = re.search(r'(?m)^\s*cheats\s*=\s*"?(\d+)', text)
size = int(m.group(1))
on = set()
for mm in re.finditer(r'(?m)^\s*cheat(\d+)_enable\s*=\s*"?true', text):
    on.add(int(mm.group(1)))
ptr = 0
old = {'PLUS': False, 'MINUS': False, 'TOGGLE': False}

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(('127.0.0.1', port))
s.setblocking(False)


def dump():
    with open(out + '.new', 'w') as f:
        f.write('ptr=%d\non=%s\n' % (ptr, ','.join(str(i) for i in sorted(on))))
    import os
    os.replace(out + '.new', out)


dump()
frame = 0
while True:
    frame += 1
    state = {'PLUS': False, 'MINUS': False, 'TOGGLE': False}
    while True:
        try:
            d, src = s.recvfrom(4096)
        except BlockingIOError:
            break
        cmd = d.decode(errors='replace').strip()
        if cmd == 'VERSION':
            s.sendto(b'1.22.2\n', src)
        elif cmd == 'CHEAT_INDEX_PLUS':
            state['PLUS'] = True
        elif cmd == 'CHEAT_INDEX_MINUS':
            state['MINUS'] = True
        elif cmd == 'CHEAT_TOGGLE':
            state['TOGGLE'] = True
        elif cmd == 'QUIT':
            sys.exit(0)
    changed = False
    if state['PLUS'] and not old['PLUS']:
        ptr = (ptr + 1) % size
        changed = True
    elif state['MINUS'] and not old['MINUS']:
        ptr = size - 1 if ptr == 0 else ptr - 1
        changed = True
    elif state['TOGGLE'] and not old['TOGGLE']:
        on ^= {ptr}
        changed = True
    old = state
    if changed:
        dump()
    time.sleep(STALL if STALL_EVERY and frame % STALL_EVERY == 0 else FRAME)
