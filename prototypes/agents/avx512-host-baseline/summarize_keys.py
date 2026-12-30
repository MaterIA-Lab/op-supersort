import csv,statistics as st,collections,sys
d=collections.defaultdict(list)
for f in sys.argv[1:]:
  for r in csv.DictReader(open(f)): d[(r['type'],r['dist'],int(r['n']),r.get('huge') or '0',r['method'])].append(float(r['ms']))
cells=collections.defaultdict(dict)
for (t,di,n,h,m),v in d.items(): cells[(t,di,n,h)][m]=st.median(v)
for k in sorted(cells):
  c=cells[k]
  print(k[0],k[1],k[2],'huge='+k[3],' | '.join(f"{m} {c[m]:.2f}" for m in sorted(c,key=c.get)))
