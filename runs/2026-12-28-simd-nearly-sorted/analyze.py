"""Per cell: fastest reference median, candidate median, speedup and gate (<= 77%)."""
import csv, statistics, sys
from collections import defaultdict
t = defaultdict(list)
for path in sys.argv[1:]:
    for r in csv.reader(open(path)):
        if r and r[0] == 'raw':
            _, tag, dist, w, n, seed, rep, m, ms = r
            t[(dist, w, int(n), seed, m)].append(float(ms))
CAND = {'cookkim_simd'}
ABL = {'cookkim_scalar'}
cells = sorted({k[:4] for k in t}, key=lambda c: (c[0], c[1], c[2], c[3]))
print('dist,width,n,seed,best_reference,ref_ms,cookkim_simd_ms,speedup,gate,cookkim_scalar_ms')
for c in cells:
    med = {k[4]: statistics.median(v) for k, v in t.items() if k[:4] == c}
    refs = {m: v for m, v in med.items() if m not in CAND | ABL | {'copy'}}
    br = min(refs, key=refs.get)
    cand = med.get('cookkim_simd')
    sc = med.get('cookkim_scalar')
    sp = refs[br] / cand
    print(f"{c[0]},{c[1]},{c[2]},{c[3]},{br},{refs[br]:.2f},{cand:.2f},{sp:.3f},{'pass' if cand <= 0.77 * refs[br] else 'fail'},{'' if sc is None else f'{sc:.2f}'}")
