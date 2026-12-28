"""Best scatter vs best gather per cell from raw.csv (median of measured reps)."""
import csv, statistics, sys
from collections import defaultdict
t = defaultdict(list)
for row in csv.reader(open(sys.argv[1])):
    if row and row[0] == 'raw':
        _, tag, R, n, seed, rep, m, ms = row
        t[(tag, int(R), int(n), seed, m)].append(float(ms))
cells = sorted({k[:4] for k in t})
print('tag,row_bytes,rows,seed,best_gather,ms,best_scatter,ms,copy_nt_ms,scatter_speedup')
for c in cells:
    med = {k[4]: statistics.median(v) for k, v in t.items() if k[:4] == c}
    g = min((v, m) for m, v in med.items() if m.startswith('gather'))
    s = min((v, m) for m, v in med.items() if m.startswith('scatter'))
    print(f'{c[0]},{c[1]},{c[2]},{c[3]},{g[1]},{g[0]:.2f},{s[1]},{s[0]:.2f},{med["copy_nt"]:.2f},{g[0]/s[0]:.3f}')
