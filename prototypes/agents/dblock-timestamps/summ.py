import csv,statistics as st,collections,sys
d=collections.defaultdict(list)
for f in sys.argv[1:]:
  for r in csv.reader(open(f)):
    d[(r[0],int(r[1]),r[2],r[5])].append(float(r[7]))
    if r[8]!='ok': print("FAIL",r)
cases=sorted({k[:3] for k in d})
for c in cases:
    ms={k[3]:st.median(v) for k,v in d.items() if k[:3]==c}
    print(c, '  '.join(f"{m}={t:.2f}" for m,t in sorted(ms.items(),key=lambda x:x[1])))
