#!/usr/bin/env python3
"""Summarize holdout CSV lines: best reference vs candidate per cell. author: agent:claude-opus-5-5"""
import re, sys, collections
REFS = {"xss", "xss-net", "xss-net-pf", "vqsort", "scalar-net", "scalar-net-pf"}
CAND = "lane-ipf"
cells = collections.defaultdict(dict)
for line in open(sys.argv[1]):
    if line.startswith("FAIL"): print(line.strip()); continue
    d = dict(kv.split("=", 1) for kv in line.split() if "=" in kv)
    key = (d["seed"], d["bytes"], "64", d["n"])
    cfg = f'h{d["hint"]}/{d["pf"]}'
    m, t = d["method"], float(d["median_ms"])
    if m == CAND and cfg != "h0/2048": continue      # candidate config fixed in protocol
    if m in REFS or m == CAND:
        name = m + ("@" + cfg if m.endswith("-pf") else "")
        cells[key][name] = min(t, cells[key].get(name, 1e18))
print("seed,bytes,keybits,n,best_ref,best_ref_ms,cand_ms,speedup,pass")
npass = 0
for key in sorted(cells, key=lambda k: (k[0], -int(k[1]), -int(k[2]), int(k[3]))):
    c = cells[key]
    refs = {k: v for k, v in c.items() if k.split("@")[0] in REFS}
    br = min(refs, key=refs.get)
    sp = refs[br] / c[CAND]; ok = c[CAND] <= 0.77 * refs[br]; npass += ok
    print(f"{','.join(key)},{br},{refs[br]:.3f},{c[CAND]:.3f},{sp:.3f},{'yes' if ok else 'no'}")
print(f"# passes: {npass}/{len(cells)}")
