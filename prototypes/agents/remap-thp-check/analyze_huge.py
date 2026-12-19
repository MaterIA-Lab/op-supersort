import csv,statistics as st,collections,sys
d=collections.defaultdict(list); mapped={}
for r in csv.DictReader(open(sys.argv[1])):
  if r['warmup']=='1': continue
  k=(int(r['records']),r['layout'],r['seed']); d[k+(r['method'],)].append(int(r['total_ns'])/1e6)
  if r['method']=='remap': mapped[k]=int(r['mapped_bytes'])/(int(r['records'])*128)
c=collections.defaultdict(dict)
for (n,l,s,m),v in d.items(): c[(n,l,s)][m]=st.median(v)
hm={}
for r in csv.DictReader(open(sys.argv[1])):
  if r['warmup']=='0' and r['method']=='remap_huge': hm[(int(r['records']),r['layout'],r['seed'])]=int(r['mapped_bytes'])/(int(r['records'])*128)
print("records,layout,seed,mapped_frac_4k,mapped_frac_huge,best_fresh_incl_thp,hybrid_reused,remap,remap_huge,best_fresh/remap,best_fresh/remap_huge,reused/remap_huge")
for k in sorted(c):
  x=c[k]; f4=min(x['scalar'],x['bulk'],x['hybrid']); ft=min(f4,x['hybrid_thp'])
  rh=x['remap_huge']
  print(f"{k[0]},{k[1]},{k[2]},{mapped[k]:.3f},{hm[k]:.3f},{ft:.1f},{x['hybrid_reused']:.1f},{x['remap']:.1f},{rh:.1f},{ft/x['remap']:.3f},{ft/rh:.3f},{x['hybrid_reused']/rh:.3f}")
