#!/usr/bin/env python3
# A stand-in for AzaharPlus' control FIFO (BananaOS patch 0010), for game-ctl's test: "info", "save N", "load N",
# "reset" read a line at a time from the FIFO (made here, opened read and write as the patch does), each answered with
# a line appended to <fifo>.out; a save writes <states>/<title id>.<NN>.cst a moment later (the emulator's thread).
#   azaharplus-ctl.py <fifo> <states folder> <title id> <log>
import os
import sys
import time

fifo, states, tid, log = sys.argv[1:5]
try:
    os.mkfifo(fifo, 0o600)
except FileExistsError:
    pass
fd = os.open(fifo, os.O_RDWR)
buf = b''
n = 0
while True:
    buf += os.read(fd, 256)
    while b'\n' in buf:
        line, buf = buf.split(b'\n', 1)
        line = line.decode().strip()
        verb, _, arg = line.partition(' ')
        with open(log, 'a') as f:
            f.write(line + '\n')
        if verb == 'info':
            ans = 'info %s %s/' % (tid, states)
        elif verb in ('save', 'load'):
            ok = arg.isdigit() and 1 <= int(arg) <= 10
            ans = '%s %s %s' % (verb, arg, 'ok' if ok else 'no')
            if ok and verb == 'save':
                time.sleep(0.1)
                n += 1
                with open(os.path.join(states, '%s.%02d.cst' % (tid, int(arg))), 'w') as f:
                    f.write('state %d\n' % n)
            if ok and verb == 'load':
                with open(log, 'a') as f:
                    f.write('loaded %s\n' % open(os.path.join(states, '%s.%02d.cst' % (tid, int(arg)))).read().strip())
        elif verb == 'reset':
            ans = 'reset ok'
        elif verb == 'quit':
            sys.exit(0)
        else:
            ans = verb + ' unknown'
        with open(fifo + '.out', 'a') as f:
            f.write(ans + '\n')
