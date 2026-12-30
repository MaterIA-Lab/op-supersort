"""Summarize carry-window sort runs: median ns/key per method, best reference and speedup. author: agent:claude-opus-5-5"""
import csv, glob, statistics as st, collections, sys
REFS = ["vqsort", "xss", "pdqsort", "std_sort", "stable_sort", "timsort", "insertion", "rust_stable", "rust_unstable", "glidesort"]
pattern = sys.argv[1] if len(sys.argv) > 1 else "holdout-*.csv"
d = collections.defaultdict(list)
for f in sorted(glob.glob(pattern)):
    for r in csv.reader(open(f)):
        n, seed, dist, rnd, m, ms, nsk = r
        d[(int(n), seed, dist, m)].append(float(nsk))
cells = sorted({k[:3] for k in d}, key=lambda c: (c[0], c[2], c[1]))
print("n,seed,dist,best_ref,best_ref_ns,cws_ns,speedup,methods")
for c in cells:
    med = {k[3]: st.median(v) for k, v in d.items() if k[:3] == c}
    refs = {m: v for m, v in med.items() if m in REFS}
    if "cws" not in med or not refs: continue
    b = min(refs, key=refs.get)
    others = " ".join(f"{m}={v:.3f}" for m, v in sorted(med.items(), key=lambda x: x[1]))
    print(f"{c[0]},{c[1]},{c[2]},{b},{refs[b]:.3f},{med['cws']:.3f},{refs[b]/med['cws']:.3f},{others}")
