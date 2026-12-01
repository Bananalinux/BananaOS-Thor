#!/usr/bin/env python3
# A fake netlink event for banana-netd (BANANA_NETD_FAKE_NETLINK): the rtnetlink message the kernel would multicast,
# sent to the daemon's datagram socket.
#   nlsend.py <socket> newlink|dellink <ifname> <index>
#   nlsend.py <socket> newaddr|deladdr <ifname> <index> <a.b.c.d>
# <socket> netlink:<port>: sent as a real netlink unicast from this (non-kernel) process instead, to that port: a
# forged message, which the daemon must drop.
import socket, struct, sys

RTM = dict(newlink=16, dellink=17, newaddr=20, deladdr=21)

def rta(t, data):
    l = 4 + len(data)
    return struct.pack('=HH', l, t) + data + b'\0' * ((4 - l % 4) % 4)

sockp, kind, name, index = sys.argv[1], sys.argv[2], sys.argv[3].encode(), int(sys.argv[4])
if kind in ('newlink', 'dellink'):
    body = struct.pack('=BxHiII', 0, 1, index, 0x1043 if kind == 'newlink' else 0, 0) + rta(3, name + b'\0')  # IFLA_IFNAME
else:
    ip = socket.inet_aton(sys.argv[5])
    body = struct.pack('=BBBBI', socket.AF_INET, 24, 0, 0, index) + rta(1, ip) + rta(2, ip) + rta(3, name + b'\0')  # IFA_ADDRESS, IFA_LOCAL, IFA_LABEL
msg = struct.pack('=IHHII', 16 + len(body), RTM[kind], 0, 0, 0) + body
if sockp.startswith('netlink:'):
    s = socket.socket(socket.AF_NETLINK, socket.SOCK_RAW, 0)	# NETLINK_ROUTE
    s.sendto(msg, (int(sockp[8:]), 0))
else:
    s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    s.sendto(msg, sockp)
