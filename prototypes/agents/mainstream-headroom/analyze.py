import csv, sys, collections
rows = [r for f in sys.argv[1:] for r in csv.reader(open(f)) if len(r) > 6]
cell = collections.defaultdict(dict)
for r in rows:
    t, lg, n, th, seed, m, med = r[0], int(r[1]), int(r[2]), int(r[3]), r[4], r[5], float(r[6])
    cell[(t, lg, th, seed)][m] = (med, n)
print("| class | log2 n | threads | seed | best reference | ns/key | 2nd best | best/2nd | floor_rw passes |")
print("|---|---|---|---|---|---|---|---|---|")
for k in sorted(cell, key=lambda k: (k[0], k[1], k[2], k[3])):
    d = cell[k]; n = next(iter(d.values()))[1]
    sorts = sorted((v[0], m) for m, v in d.items() if not m.startswith("floor"))
    (b, bm), (s2, sm) = sorts[0], sorts[1]
    print(f"| {k[0]} | {k[1]} | {k[2]} | {k[3]} | {bm} {b*1e3:.2f} ms | {b/n*1e9:.2f} | {sm} {s2*1e3:.2f} ms | {s2/b:.2f}× | {b/d['floor_rw'][0]:.1f} |")
