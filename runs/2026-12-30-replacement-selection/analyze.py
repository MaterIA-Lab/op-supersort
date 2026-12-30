"""Analyze the replacement-selection run (protocol.md in this folder).

usage: python analyze.py [csv ...]   (defaults to u32-*.csv in this folder)
"""
import csv, glob, os, statistics, sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
files = sys.argv[1:] or sorted(glob.glob(os.path.join(HERE, "u32-*.csv")))
t = defaultdict(list)
for f in files:
    for r in csv.reader(open(f)):
        if r and r[0] == "raw":
            t[(int(r[2]), int(r[3]), r[4], r[6])].append(float(r[7]))
med = {k: statistics.median(v) for k, v in t.items()}
cells = sorted({k[:3] for k in t}, key=lambda c: (c[2], c[0], c[1]))
RS = [m for m in sorted({k[3] for k in t}) if m.startswith("rs")]
OTHER = ["vqsort", "xss", "timsort", "ck_scalar", "dblock2"]

print("input,n,seed,best_rs,best_rs_ms,cws_ms,cws_vs_rs,best_all,best_all_ms,cws_vs_all,dblock2_vs_rs")
res = defaultdict(list)
for c in cells:
    rs = min((med[c + (m,)], m) for m in RS if c + (m,) in med)
    allr = min([(med[c + (m,)], m) for m in OTHER + RS if c + (m,) in med and m != "dblock2"])
    cw = med[c + ("cws",)]
    db = med.get(c + ("dblock2",), float("nan"))
    res[c[2]].append(rs[0] / cw)
    print(f"{c[2]},{c[0]},{c[1]},{rs[1]},{rs[0]:.3f},{cw:.3f},{rs[0]/cw:.3f},{allr[1]},{allr[0]:.3f},{allr[0]/cw:.3f},{rs[0]/db:.3f}")

print()
print("Decision (cws vs best replacement selection, all four cells)")
best = "implementation result only"
for cls in ["jitter16", "jitter256"]:
    sp = res.get(cls, [])
    lo = min(sp) if sp else 0
    tag = "MAJOR" if len(sp) == 4 and lo >= 1.5 else "RELEVANT" if len(sp) == 4 and lo >= 1.3 else "fail"
    print(f"  {cls}: cells={len(sp)} {lo:.3f}-{max(sp) if sp else 0:.3f} {tag}")
    if tag == "MAJOR": best = "major improvement over replacement selection"
    elif tag == "RELEVANT" and best.startswith("impl"): best = "more than replacement selection"
print("  =>", best)
