"""Summarize the 16M kill-test CSVs: median per method and best-reference/median ratio.
Usage: python analyze.py u32_16M.csv u64_16M.csv
CSV columns: dist,n,seed,round,method,ms,checksum_bit"""
import csv, statistics as st, collections, sys
CAND = ('nrr', 'ablation')
for f in sys.argv[1:]:
    d = collections.defaultdict(list)
    for r in csv.reader(open(f)):
        d[(r[2], r[4])].append(float(r[5]))
    print(f)
    for seed in sorted({k[0] for k in d}):
        rows = {m: v for (s, m), v in d.items() if s == seed}
        best = min(st.median(v) for m, v in rows.items() if not any(c in m for c in CAND))
        for m, v in sorted(rows.items(), key=lambda x: st.median(x[1])):
            print(f"  seed {seed:>5} {m:26s} median {st.median(v):8.1f} ms  min {min(v):8.1f}  max {max(v):8.1f}  best_ref/median {best/st.median(v):.3f}")
