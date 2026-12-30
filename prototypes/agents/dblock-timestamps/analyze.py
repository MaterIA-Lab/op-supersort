"""Summarize eval.csv: median per method per cell, speedup of candidates vs fastest reference."""
import csv, statistics as st, collections, sys
import os
CANDS = {"dblock", "dblock_x", "dblock2", "dblock2_x", "dblock3", "pdblock", "vqsort_scale"}
PRIM = os.environ.get("PRIM", "dblock").split(",")
rows = list(csv.reader(open(sys.argv[1])))
fails = [r for r in rows if r[8] != "ok"]
d = collections.defaultdict(list)
for r in rows: d[(r[0], int(r[1]), r[2], r[3], r[5])].append(float(r[6]))
cells = sorted({k[:4] for k in d}, key=lambda c: (c[2] not in ("ts","ts6"), c[2], c[1], c[3]))
print(f"rows={len(rows)} verify_failures={len(fails)}")
hdr = "| class | n | seed | fastest reference (ms) | " + " | ".join(f"{m} (ms) | speedup" for m in PRIM) + " | other references (ms) |"
print(hdr); print("|---" * (4 + 2 * len(PRIM) + 1) + "|")
for c in cells:
    med = {k[4]: st.median(v) for k, v in d.items() if k[:4] == c}
    refs = {m: t for m, t in med.items() if m not in CANDS}
    bm, bt = min(refs.items(), key=lambda x: x[1])
    others = ", ".join(f"{m} {t:.1f}" for m, t in sorted(refs.items(), key=lambda x: x[1]) if m != bm)
    cols = " | ".join((f"{med[m]:.1f} | {bt/med[m]:.2f}×" if m in med else "- | -") for m in PRIM)
    print(f"| {c[0]} {c[2]} | {c[1]} | {c[3]} | {bm} {bt:.1f} | {cols} | {others} |")
