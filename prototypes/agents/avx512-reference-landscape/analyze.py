"""Median per (mode, threads, n, seed, method) over measured rounds (round >= 1); ratio = best / method."""
import csv, statistics, sys
from collections import defaultdict
rows = defaultdict(list); split = defaultdict(list)
for r in csv.reader(open(sys.argv[1])):
    if not r or r[0] == "DONE": continue
    assert r[7] == "1", r
    if int(r[5]) < 1: continue
    key = (r[0], int(r[2]), int(r[3]), r[4])
    rows[key, r[1]].append(int(r[6]))
    if r[0] == "radixsplit":
        split[key, r[1]].append((int(r[8].split("=")[1]), int(r[6])))
cells = sorted({k for k, _ in rows})
for c in cells:
    meds = {m: statistics.median(v) for (k, m), v in rows.items() if k == c}
    best = min(meds.values())
    print(f"## {c[0]} threads={c[1]} n={c[2]} seed={c[3]}")
    for m, t in sorted(meds.items(), key=lambda x: x[1]):
        extra = ""
        if (c, m) in split:
            sh = statistics.median(h / t for h, t in split[c, m]); extra = f" hist_share={sh:.3f} bound={1/(1-sh):.3f}x"
        print(f"  {m:28s} {t/1e6:10.2f} ms  best/this={best/t:.3f}{extra}")
