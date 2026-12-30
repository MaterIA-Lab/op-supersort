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

## Huge-page variant (idea 1f)

`bench_huge.cpp` adds, on top of `bench.cpp`: a huge-page `memfd` input for all methods, a 2 MiB-aligned THP output for `hybrid_thp`, the candidate `remap_huge` (2 MiB mappings of congruent slice interiors, original 4 KiB rule at the edges), `hybrid_reused_thp` (existing buffer on huge pages), `hybrid_reused_nt`, `hybrid_reused_thp_nt` and `hybrid_thp_nt` (bulk copies with AVX-512 non-temporal stores), and environment switches `SEEDS=a,b`, `PREPARED=1` (second run right after the first in the file), `OVERLAP_DIV=d` (interleaved middle = count/d), `SWEEP=1|20` (edge layout at 2^22 or 2^20 only) and `PMD_DEBUG=1` (prints `ShmemPmdMapped`/`AnonHugePages` outside the timer). Defaults reproduce the original layout.

Second-host reproduction in one command (needs `shmem_enabled` other than `never`):

```sh
bash prototypes/agents/remap-thp-check/run_sweep.sh lab/remap-sweep 2718281,3141592 22
```

Runs: [registered test](../../../runs/2026-12-19-remap-huge-shmem/README.md) · [mapped-fraction sweep](../../../runs/2026-12-19-remap-huge-sweep/README.md).
