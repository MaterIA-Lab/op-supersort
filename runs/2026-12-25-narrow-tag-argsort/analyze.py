# Medians per cell and candidate ratio against the fastest reference median. author: agent:claude-opus-5-5
import csv, statistics as st, collections, sys
f = sys.argv[1] if len(sys.argv) > 1 else 'eval.csv'
d = collections.defaultdict(lambda: collections.defaultdict(list)); bad = 0; unstable = collections.Counter()
for r in csv.reader(open(f)):
    _, n, seed, dist, rnd, m, ms, ok = r
    if not ok.startswith('ok'): bad += 1
    if ok == 'ok-unstable': unstable[m] += 1
    d[(int(dist), int(n), int(seed))][m].append(float(ms))
cands = ('nta_2048', 'msd_wide_2048')
print('verification failures:', bad, '| unstable outputs per method:', dict(unstable))
for cell in sorted(d):
    meds = {m: st.median(v) for m, v in d[cell].items()}
    refs = {m: v for m, v in meds.items() if m not in cands}
    best = min(refs, key=refs.get)
    line = f"dist={cell[0]} n={cell[1]} seed={cell[2]} best_ref={best} {refs[best]:.1f} ms ({refs[best]*1e6/cell[1]:.2f} ns/key)"
    for c in cands:
        if c in meds: line += f" | {c} {meds[c]:.1f} ms ({meds[c]*1e6/cell[1]:.2f} ns/key) ratio {refs[best]/meds[c]:.3f}"
    print(line)
