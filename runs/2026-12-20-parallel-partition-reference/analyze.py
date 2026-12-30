"""Medians and ratios for the 4-thread reference diagnostic. Usage: python analyze.py raw.csv"""
import csv, statistics as st, sys, collections
d = collections.defaultdict(list)
for r in csv.DictReader(open(sys.argv[1])):
    d[(r['dist'], int(r['n']), r['method'])].append(float(r['ms']))
refs = ('xss_omp4', 'ips4o_4', 'ips2ra_4')
for case in sorted({k[:2] for k in d}):
    med = {m: st.median(v) for (a, b, m), v in d.items() if (a, b) == case}
    best = min(refs, key=lambda m: med[m])
    row = ' '.join(f"{m}={med[m]:.1f}" for m in sorted(med))
    print(f"{case[0]} {case[1]}: best ref {best} {med[best]:.1f} | " + ' | '.join(
        f"{c} {med[best]/med[c]:.2f}x" for c in ('pcount10_4', 'pcount12_4', 'psort10_4', 'psort12_4')))
    print('   ', row)
