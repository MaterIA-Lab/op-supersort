# Medians per cell; candidate ratio against the fastest library and the fastest composition. author: agent:claude-opus-5-5
import csv, statistics as st, collections, sys
f = sys.argv[1] if len(sys.argv) > 1 else 'eval.csv'
LIB = ('vq_k64v64', 'xss_kv64', 'xss_argsort64'); COMP = ('msd_wide64', 'msd_wide64_xss'); C = 'nta64'
d = collections.defaultdict(lambda: collections.defaultdict(list)); bad = 0; calls = 0
for r in csv.reader(open(f)):
    _, n, seed, dist, rnd, m, ms, ok = r; calls += 1
    bad += ok != 'ok'
    d[(int(dist), int(n), int(seed))][m].append(float(ms))
print(f'calls {calls}, verification failures {bad}')
print('| dist | N | seed | fastest library (ns/key) | fastest composition (ns/key) | narrow tags (ns/key) | vs library | vs composition | vs all |')
print('|---|---:|---:|---|---|---:|---:|---:|---:|')
for cell in sorted(d):
    med = {m: st.median(v) * 1e6 / cell[1] for m, v in d[cell].items()}
    bl = min(LIB, key=lambda m: med[m]); bc = min(COMP, key=lambda m: med[m]); c = med[C]
    print(f'| {cell[0]} | 2^{cell[1].bit_length()-1} | {cell[2]} | {bl} {med[bl]:.2f} | {bc} {med[bc]:.2f} | {c:.2f} | {med[bl]/c:.3f} | {med[bc]/c:.3f} | {min(med[bl],med[bc])/c:.3f} |')
