"""Median per method and cell, and ratio to the fastest method, from raw.csv."""
import csv, statistics, sys
from collections import defaultdict
t = defaultdict(list)
for r in csv.reader(open(sys.argv[1])):
    if r and r[0] == 'raw':
        t[(r[2], int(r[3]), r[4], r[6])].append(float(r[7]))
cells = sorted({k[:3] for k in t})
for c in cells:
    med = {k[3]: statistics.median(v) for k, v in t.items() if k[:3] == c}
    sorts = {m: v for m, v in med.items() if m != 'copy'}
    best = min(sorts.values())
    order = sorted(sorts.items(), key=lambda x: x[1])
    print(f"{c[0]} n={c[1]} seed={c[2]} copy={med['copy']:.1f}ms | " + ' '.join(f"{m}={v:.1f}({v/best:.2f})" for m, v in order))
