"""Idea 18 analysis: best prefetched gather vs NT row scatter per cell (median of rounds)."""
import csv, statistics as st, collections, sys
d = collections.defaultdict(list)
for r in csv.DictReader(open(sys.argv[1])):
    d[(int(r['w']), r['dist'], int(r['n']), r['seed'], r['hugeout'], r['method'])].append(float(r['ms']))
c = collections.defaultdict(dict)
for (w, di, n, s, h, m), v in d.items():
    c[(w, di, n, s, h)][m] = st.median(v)
G = ['vq_gather_pf', 'xss_gather_pf', 'vq_gather_pf_nt', 'xss_gather_pf_nt']
S = ['vq_scatter_nt', 'xss_scatter_nt', 'xss_scatter']
print('w,dist,n,seed,thp,best_gather,ms,best_scatter,ms,ratio_best,ratio_vq_scatter_nt')
agg = collections.defaultdict(list)
for k in sorted(c):
    x = c[k]
    g = min(G, key=x.get); s = min(S, key=x.get)
    rb = x[g] / x[s]; rf = x[g] / x['vq_scatter_nt']
    agg[k[4]].append(rf)
    print(f"{k[0]},{k[1]},{k[2]},{k[3]},{k[4]},{g},{x[g]:.1f},{s},{x[s]:.1f},{rb:.3f},{rf:.3f}")
for h, v in sorted(agg.items()):
    print(f"# thp={h}: fixed vq_scatter_nt ratio min {min(v):.3f} median {st.median(v):.3f} max {max(v):.3f}; cells>=1.30: {sum(r >= 1.3 for r in v)}/{len(v)}; >=1.15: {sum(r >= 1.15 for r in v)}/{len(v)}")
