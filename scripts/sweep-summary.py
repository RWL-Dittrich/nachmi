#!/usr/bin/env python3
"""Summarise a sigsweep log (tools-src/sigsweep): every id that changed, with its name, change count and value range.

usage: scripts/sweep-summary.py SWEEP/sweep-*.log [id ...]
With ids: a table of those ids' values every 60 s (hex; 1..4 byte values also as a number).
"""
import collections, re, sys
names = {}
for l in open(__file__.rsplit('/', 2)[0] + '/car-controls/signal-ids.txt'):
    m = re.match(r'\s*(\d+)\s+(\S+)', l)
    if m: names.setdefault(int(m.group(1)), m.group(2))
ser = collections.defaultdict(list)
for l in open(sys.argv[1]):
    p = l.split()
    if l[0] != '#' and len(p) >= 4: ser[int(p[2])].append((float(p[0]), p[1], p[3]))
t0 = min(v[0][0] for v in ser.values()); t1 = max(v[-1][0] for v in ser.values())
def num(h): return int(h, 16) if len(h) <= 8 else None
if len(sys.argv) > 2:
    ids = [int(a) for a in sys.argv[2:]]; pos = {i: 0 for i in ids}
    print('time     ' + ' '.join('%8d' % i for i in ids))
    t = t0
    while t <= t1 + 60:
        row = []
        for i in ids:
            v = ser[i]
            while pos[i] + 1 < len(v) and v[pos[i] + 1][0] <= t: pos[i] += 1
            row.append('%8s' % (num(v[pos[i]][2]) if v and v[0][0] <= t and num(v[pos[i]][2]) is not None else '-'))
        clock = next((c for tt, c, _ in ser[368] if tt >= t), '')
        print('%-8s ' % clock + ' '.join(row)); t += 60
    sys.exit()
print('%d ids with values, %.0f s (%s to %s), %d named' % (len(ser), t1 - t0, min(v[0][1] for v in ser.values()), max(v[-1][1] for v in ser.values()), sum(i in names for i in ser)))
for c, i in sorted(((len(v) - 1, i) for i, v in ser.items()), reverse=True):
    if not c: break
    vals = [x[2] for x in ser[i]]; n = [num(x) for x in vals]
    rng = 'min %d max %d' % (min(n), max(n)) if n[0] is not None else '%d bytes' % (len(vals[0]) // 2)
    print('%5d %-36s changes %5d distinct %5d %s first %s last %s' % (i, names.get(i, '?'), c, len(set(vals)), rng, vals[0][:16], vals[-1][:16]))
print('static: %d ids' % sum(len(v) == 1 for v in ser.values()))
