# SPDX-License-Identifier: MIT
# the results table of run-real.sh runs (their output, concatenated): python3 table.py <output file>
import re, sys
txt = open(sys.argv[1]).read()
rows = []
for blk in txt.split('\n== ')[0:] :
    blk = blk if blk.startswith('== ') else '== ' + blk
    m = re.search(r'== (\S+) \(([^)]*)\) (\d+) s, display errors (\d+) -> (\d+)', blk)
    if not m: continue
    g = lambda p, d='': (re.search(p, blk) or [None, d])[1]
    rows.append([m.group(1), g(r'Video stream: \S+ ([\d.]+) FPS \(Codec: (\S+)'), g(r'Codec: ([^)]*)\)'),
        g(r'Incoming frame rate from network: ([\d.]+)'), g(r'Rendering frame rate: ([\d.]+)'),
        g(r'Host processing latency min/max/average: [\d.]+/[\d.]+/([\d.]+)'), g(r'Average network latency: (\d+)'),
        g(r'Average decoding time: ([\d.]+)'), g(r'Average frame queue delay: ([\d.]+)'), g(r'Average rendering time[^:]*: ([\d.]+)'),
        g(r'network jitter: ([\d.]+)%'), g(r'interval mean [\d.]+ ms, stdev ([\d.]+)'), g(r'(\d+) late'),
        g(r'cpu (\d+)%'), g(r'gpu (\d+) MHz'), g(r'temps cpu (\d+)'), g(r'video (\d+)'), g(r'battery (\d+) mW'),
        g(r'wifi (\d+) Mbit'), g(r'power save (\w+)'), '%s->%s' % (m.group(4), m.group(5))])
hdr = ['run','fps','codec','in fps','render fps','host','net','decode','queue','render','jitter%','stdev','late','cpu%','gpuMHz','Tcpu','Tvid','mW','wifi','ps','dsi']
print('| ' + ' | '.join(hdr) + ' |'); print('|' + '---|' * len(hdr))
for r in rows:
    try:
        tot = sum(float(x) for x in (r[5], r[6], r[7], r[8], r[9]))
    except ValueError:
        tot = None
    r[0] = r[0] + (' (%.1f ms)' % tot if tot else '')
    print('| ' + ' | '.join(str(x) for x in r) + ' |')
