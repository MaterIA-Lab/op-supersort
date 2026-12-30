import csv, sys, collections
cand = {"msd_narrow", "msd_tag64"}
cell = collections.defaultdict(dict)
for f in sys.argv[1:]:
    for r in csv.reader(open(f)):
        if len(r) > 6: cell[(int(r[1]), int(r[3]), r[4], f.split('/')[-1])][r[5]] = float(r[6])
print("| file | log2 n | threads | seed | best prior reference | msd_tag64 | msd_narrow | ref/tag64 | ref/narrow | tag64/narrow |")
print("|---|---|---|---|---|---|---|---|---|---|")
for k in sorted(cell, key=lambda k: (k[3], k[0], k[1], k[2])):
    d = cell[k]
    if "msd_narrow" not in d: continue
    refs = sorted((v, m) for m, v in d.items() if not m.startswith("floor") and m not in cand)
    b, bm = refs[0]; t64 = d.get("msd_tag64"); nw = d["msd_narrow"]
    t64s = f"{t64*1e3:.2f} ms" if t64 else "not run"
    r1 = f"{b/t64:.2f}×" if t64 else "–"; r3 = f"{t64/nw:.2f}×" if t64 else "–"
    print(f"| {k[3]} | {k[0]} | {k[1]} | {k[2]} | {bm} {b*1e3:.2f} ms | {t64s} | {nw*1e3:.2f} ms | {r1} | {b/nw:.2f}× | {r3} |")
