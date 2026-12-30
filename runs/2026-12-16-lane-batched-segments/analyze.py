"""Summarize lane-batched CSR holdout CSVs. author: agent:claude-opus-5-5
Usage: python analyze.py holdout_clang.csv [more.csv ...]
Speedup = median of the fastest reference / median of the candidate (same invocation)."""
import csv, sys
from collections import defaultdict
CAND = "lane_bf_pow2"
for path in sys.argv[1:]:
    rows = defaultdict(dict)
    with open(path) as f:
        for r in csv.DictReader(f):
            rows[(r["workload"], r["seed"], r["kv"])][r["method"]] = float(r["median_ms"])
    print(f"## {path}\n")
    print("| workload | mode | seed | candidate ms | fastest reference | ref ms | speedup | gate (≥1.30) | stream floor ms |")
    print("|---|---|---:|---:|---|---:|---:|---|---:|")
    for (w, s, kv), m in sorted(rows.items(), key=lambda x: (x[0][0], x[0][2], x[0][1])):
        refs = {k: v for k, v in m.items() if k != CAND and not k.startswith("diag")}
        best = min(refs, key=refs.get)
        sp = refs[best] / m[CAND]
        print(f"| {w} | {'kv' if kv == '1' else 'keys'} | {s} | {m[CAND]:.2f} | {best} | {refs[best]:.2f} | {sp:.3f} | {'pass' if sp >= 1.3 else 'miss'} | {m.get('diag_stream_touch', float('nan')):.2f} |")
    print()
