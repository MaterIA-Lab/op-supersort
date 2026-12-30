"""Overlap-width and placement sweep for the huge-page remap (edge layout, 2^22 records)."""
import csv, statistics as st, collections, sys
d = collections.defaultdict(list); mapped = {}
for r in csv.DictReader(open(sys.argv[1])):
    if r['records'] == 'records' or r['warmup'] == '1':
        continue
    k = (r['prepared'], int(r['overlap_div']), r['seed'])
    d[k + (r['method'],)].append(int(r['total_ns']) / 1e6)
    if r['method'] == 'remap_huge':
        mapped[k] = int(r['mapped_bytes']) / (int(r['records']) * 128)
c = collections.defaultdict(dict)
for (p, dv, s, m), v in d.items():
    c[(p, dv, s)][m] = st.median(v)
print('prepared,overlap,seed,mapped,best_fresh_ms,existing_ms,remap4k_ms,remap2m_ms,fresh/remap2m,existing/remap2m,fresh/remap4k')
for k in sorted(c, key=lambda k: (k[0], -k[1], k[2])):
    x = c[k]; f = min(x[m] for m in ('scalar', 'bulk', 'hybrid', 'hybrid_thp', 'hybrid_thp_nt') if m in x)
    ex = min(x[m] for m in ('hybrid_reused', 'hybrid_reused_thp', 'hybrid_reused_nt', 'hybrid_reused_thp_nt') if m in x)
    print(f"{k[0]},1/{k[1]},{k[2]},{mapped[k]:.3f},{f:.1f},{ex:.1f},{x['remap']:.1f},{x['remap_huge']:.1f},"
          f"{f / x['remap_huge']:.3f},{ex / x['remap_huge']:.3f},{f / x['remap']:.3f}")
