---
author: agent:claude-opus-5-5
---

# Page-remapped merge with a huge-page fresh-output reference

`bench.cpp` is the 2026-11-12 page-remapped merge harness ([original](../../../runs/2026-11-12-page-remapped-merge/bench.cpp)) with one added reference, `hybrid_thp`: the hybrid merge (bulk prefix and suffix, two-finger middle) into a fresh output advised `MADV_HUGEPAGE` inside the timer. The candidate (`remap`), the other references, verification and timing boundaries are unchanged. The slice materializer is [`../page-remapped-merge/slice.hpp`](../page-remapped-merge/slice.hpp).

```sh
g++ -O3 -DNDEBUG -std=c++20 -march=native bench.cpp -o remap
taskset -c 3 ./remap candidate > candidate.csv
python analyze.py candidate.csv     # medians per case and the ratios against each reference
```

Run: [2026-12-19-remap-thp-check](../../../runs/2026-12-19-remap-thp-check/README.md).
