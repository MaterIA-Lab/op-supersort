"""Analyze the nearly-sorted decision run (protocol.md in this folder).

usage: python analyze.py [csv ...]   (defaults to every u*.csv in this folder)
Prints per-cell medians, the best reference, candidate speedups and the registered decision.
"""
import csv, glob, os, statistics, sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = ["vqsort", "xss", "pdqsort", "timsort", "std_sort", "stable_sort"]
KNOWN = ["ck_scalar", "ck1_scalar", "p3_style"]
REFS = LIB + KNOWN
CANDS = ["cws", "dblock2", "ck_simd"]
OWN = {"cws": ["jitter16", "jitter256"], "dblock2": ["ts100", "ts1000", "tsheavy", "tslate"]}

files = sys.argv[1:] or sorted(glob.glob(os.path.join(HERE, "u*.csv")))
t = defaultdict(list)
for f in files:
    for row in csv.reader(open(f)):
        if row and row[0] == "raw":
            _, bits, n, seed, inp, rnd, m, ms = row
            t[(int(bits), int(n), int(seed), inp, m)].append(float(ms))

cells = sorted({k[:4] for k in t})
med = {k: statistics.median(v) for k, v in t.items()}
out = []
print("bits,n,seed,input,best_ref,best_ref_ms,best_lib,best_lib_ms,ck_scalar_ms,cand,cand_ms,speedup_vs_refs,speedup_vs_libs,rounds")
for c in cells:
    refs = [(med[c + (m,)], m) for m in REFS if c + (m,) in med]
    libs = [(med[c + (m,)], m) for m in LIB if c + (m,) in med]
    br, bm = min(refs); bl, blm = min(libs)
    ck = med.get(c + ("ck_scalar",), float("nan"))
    for x in CANDS:
        if c + (x,) not in med:
            continue
        v = med[c + (x,)]
        r = len(t[c + (x,)])
        out.append((c, x, br / v))
        print(f"{c[0]},{c[1]},{c[2]},{c[3]},{bm},{br:.3f},{blm},{bl:.3f},{ck:.3f},{x},{v:.3f},{br / v:.3f},{bl / v:.3f},{r}")

print()
print("Decision (registered rule: all four cells of one own class, uint32, 2 seeds x 2 sizes)")
for x, classes in OWN.items():
    best = None
    for cls in classes:
        sp = [s for (c, cx, s) in out if cx == x and c[0] == 32 and c[3] == cls]
        if not sp:
            continue
        lo, hi = min(sp), max(sp)
        tag = "MAJOR" if len(sp) == 4 and lo >= 1.5 else "RELEVANT" if len(sp) == 4 and lo >= 1.3 else "fail"
        print(f"  {x:8s} {cls:10s} cells={len(sp)} speedup {lo:.3f}-{hi:.3f}  {tag}")
        rank = {"MAJOR": 2, "RELEVANT": 1, "fail": 0}[tag]
        best = max(best or 0, rank)
    print(f"  => {x}: {['FAIL', 'RELEVANT', 'MAJOR'][best or 0]}")
