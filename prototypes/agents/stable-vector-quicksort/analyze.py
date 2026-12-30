"""Stable key-value kill test summary. CSV: dist,n,seed,round,method,ms,bit.
Rows from several processes are pooled per (dist, seed, method); the ratio is best reference median / candidate median."""
import csv, statistics as st, collections, sys
d = collections.defaultdict(list)
for f in sys.argv[1:]:
    for r in csv.reader(open(f)):
        d[(r[0], r[1], r[2], r[4])].append(float(r[5]))
cells = sorted({k[:3] for k in d})
for c in cells:
    rows = {k[3]: v for k, v in d.items() if k[:3] == c}
    refs = {m: st.median(v) for m, v in rows.items() if not m.startswith('vsq')}
    bm = min(refs, key=refs.get)
    line = ", ".join(f"{m} {st.median(v):.0f}" for m, v in sorted(rows.items(), key=lambda x: st.median(x[1])))
    print(f"{c[0]:8s} n={c[1]} seed={c[2]:>5}: {line}")
    for cand in sorted(m for m in rows if m.startswith('vsq')):
        print(f"    {cand}: best ref {bm} -> {refs[bm]/st.median(rows[cand]):.3f}x  (n={len(rows[cand])} samples)")
