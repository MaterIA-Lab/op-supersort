import csv, sys, collections
cell = collections.defaultdict(dict)
for f in sys.argv[1:]:
    for r in csv.reader(open(f)):
        if len(r) > 6: cell[(int(r[1]), int(r[3]), r[4])][r[5]] = (float(r[6]), float(r[7]), float(r[8]))
lib = {"std_sort","pdqsort_branchless","vqsort","ips4o","ips2ra","lsd_radix","ips4o_par","ips2ra_par","xss_soa_kv","tag_gather"}
print("| log2 n | threads | seed | best library or global-tag method | msd_tag64_nt (min–max) | msd_narrow_nt (min–max) | library / tag64_nt | tag64_nt / narrow_nt |")
print("|---|---|---|---|---|---|---|---|")
for k in sorted(cell):
    d = cell[k]
    b, bm = min((v[0], m) for m, v in d.items() if m in lib)
    t = d["msd_tag64_nt"]; nw = d["msd_narrow_nt"]
    print(f"| {k[0]} | {k[1]} | {k[2]} | {bm} {b*1e3:.1f} ms | {t[0]*1e3:.1f} ({t[1]*1e3:.1f}–{t[2]*1e3:.1f}) ms | {nw[0]*1e3:.1f} ({nw[1]*1e3:.1f}–{nw[2]*1e3:.1f}) ms | {b/t[0]:.2f}× | {t[0]/nw[0]:.2f}× |")
