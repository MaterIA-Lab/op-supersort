import csv,statistics as st,collections,sys
d=collections.defaultdict(list); mapped={}
for r in csv.DictReader(open(sys.argv[1])):
  if r['warmup']=='1': continue
  k=(int(r['records']),r['layout'],r['seed']); d[k+(r['method'],)].append(int(r['total_ns'])/1e6)
  if r['method']=='remap': mapped[k]=int(r['mapped_bytes'])/(int(r['records'])*128)
c=collections.defaultdict(dict)
for (n,l,s,m),v in d.items(): c[(n,l,s)][m]=st.median(v)
print("records,layout,seed,mapped_frac,scalar,bulk,hybrid,hybrid_thp,hybrid_reused,remap,fresh4k/remap,thp/remap,best_fresh_incl_thp/remap,reused/remap")
for k in sorted(c):
  x=c[k]; f4=min(x['scalar'],x['bulk'],x['hybrid']); ft=min(f4,x['hybrid_thp'])
  print(f"{k[0]},{k[1]},{k[2]},{mapped[k]:.3f},{x['scalar']:.1f},{x['bulk']:.1f},{x['hybrid']:.1f},{x['hybrid_thp']:.1f},{x['hybrid_reused']:.1f},{x['remap']:.1f},{f4/x['remap']:.3f},{x['hybrid_thp']/x['remap']:.3f},{ft/x['remap']:.3f},{x['hybrid_reused']/x['remap']:.3f}")
