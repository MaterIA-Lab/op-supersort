"""Per cell: fastest reference median, candidate medians, speedups and gate (<= 77% of the best reference).

Usage: python analyze.py <raw.csv> [candidate]   candidate: cookkim_simd (v1, default) or cookkim_v2.
"""
import csv, statistics, sys
from collections import defaultdict
path = sys.argv[1]
cand_name = sys.argv[2] if len(sys.argv) > 2 else 'cookkim_simd'
t = defaultdict(list)
for r in csv.reader(open(path)):
    if r and r[0] == 'raw':
        _, tag, dist, w, n, seed, rep, m, ms = r
        t[(dist, w, int(n), seed, m)].append(float(ms))
NONREF = {'cookkim_simd', 'cookkim_v2', 'cookkim_scalar', 'copy'}
cells = sorted({k[:4] for k in t})
print('dist,width,n,seed,best_reference,ref_ms,candidate,cand_ms,speedup,gate,other_cookkim_ms')
for c in cells:
    med = {k[4]: statistics.median(v) for k, v in t.items() if k[:4] == c}
    refs = {m: v for m, v in med.items() if m not in NONREF}
    br = min(refs, key=refs.get)
    cand = med[cand_name]
    other = ';'.join(f"{m}={v:.2f}" for m, v in med.items() if m in NONREF - {cand_name, 'copy'})
    print(f"{c[0]},{c[1]},{c[2]},{c[3]},{br},{refs[br]:.2f},{cand_name},{cand:.2f},{refs[br] / cand:.3f},"
          f"{'pass' if cand <= 0.77 * refs[br] else 'fail'},{other}")
