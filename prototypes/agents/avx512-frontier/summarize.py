import sys,re,collections
rows=collections.OrderedDict()
for line in open(sys.argv[1]):
    if not line.startswith('RESULT'): 
        if line.strip() and line.strip()!='DONE': print('NOTE',line.strip())
        continue
    d=dict(kv.split('=',1) for kv in line.split()[1:])
    key=(d['type'],d['n'],d['threads'],d['dist'],d['seed'])
    rows.setdefault(key,{})[d['method']]=float(d['median_ms'])
for key,m in rows.items():
    cand={k:v for k,v in m.items() if k!='memcpy'}
    best=min(cand,key=cand.get)
    s=' '.join(f"{k}={v:.2f}" for k,v in sorted(m.items(),key=lambda x:x[1]))
    second=sorted(cand.values())[1] if len(cand)>1 else float('nan')
    print(' '.join(key),'| best',best,f'margin {second/cand[best]:.2f}x |',s)
