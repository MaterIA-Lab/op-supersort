#!/usr/bin/env python3
"""Variable-length holdout summary. author: agent:claude-opus-5-5"""
import sys, collections
CAND = "lane-stream8"
REFS = {"xss", "vqsort", "xss-net", "xss-net-pf", "xss-net8-pf", "ins+xss-net", "std"}
cells = collections.defaultdict(dict)
for line in open(sys.argv[1]):
    if line.startswith("FAIL"): print(line.strip()); continue
    d = dict(kv.split("=", 1) for kv in line.split() if "=" in kv)
    key = (d["seed"], d["dist"], d["rows"], d["keys"])
    cfg = f'h{d["hint"]}/{d["pfb"]}'; m = d["method"]; t = float(d["median_ms"])
    if m == CAND and d["hint"] != "0": continue
    if m == CAND and d["pfb"] != "2048": continue
    if m in REFS or m == CAND:
        name = m + ("@" + cfg if m.endswith("-pf") else "")
        cells[key][name] = min(t, cells[key].get(name, 1e18))
print("seed,dist,rows,keys,best_ref,best_ref_ms,cand_ms,speedup,pass")
n = 0
for key in sorted(cells):
    c = cells[key]; refs = {k: v for k, v in c.items() if k.split("@")[0] in REFS}
    br = min(refs, key=refs.get); sp = refs[br] / c[CAND]; ok = c[CAND] <= 0.77 * refs[br]; n += ok
    print(f"{','.join(key)},{br},{refs[br]:.3f},{c[CAND]:.3f},{sp:.3f},{'yes' if ok else 'no'}")
print(f"# passes: {n}/{len(cells)}")
