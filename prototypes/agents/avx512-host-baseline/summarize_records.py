import csv,statistics as st,collections,sys
def load(f):
  d=collections.defaultdict(list)
  for r in csv.DictReader(open(f)): d[(int(r['w']),r['dist'],int(r['n']),r['seed'],r['method'])].append(float(r['ms']))
  c=collections.defaultdict(dict)
  for (w,di,n,s,m),v in d.items(): c[(w,di,n,s)][m]=st.median(v)
  return c
a=load(sys.argv[1]); b=load(sys.argv[2])
print("w dist n seed | best_argsort 4K | best_ips 4K | copy 4K || best_argsort THP | best_ips THP | copy THP | ips/argsort THP | argsort 4K/THP")
for k in sorted(a):
  def bs(c): 
    ar=min(c[x] for x in c if 'gather' in x); ip=min(c['ips4o_rows'],c['ips2ra_rows']); return ar,ip,c['copy_diag']
  x=bs(a[k]); y=bs(b[k])
  print(*k,'| %.1f | %.1f | %.1f || %.1f | %.1f | %.1f | %.2f | %.2f'%(x+y+(y[1]/y[0],x[0]/y[0])))
