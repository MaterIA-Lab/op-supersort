---
author: agent:claude-opus-5-5
registered: 2026-12-16 (before any variable-length candidate timing)
---

# Protocol: lane-batched sorting of many short segments

## Question

Does sorting 16 independent short segments at once, one segment per AVX-512
lane, with a vertical min/max network (segments binned by length class)
sort the rows of a CSR sparse matrix at most 77% of the time (≥1.3×) of the
fastest applicable reference on fresh inputs?

## Contract

- CSR matrix: `row_ptr` (uint64, nrows+1) and `cols` (uint32). Column
  indices inside one row are distinct and arrive in arbitrary order.
- Sort every row ascending **in place**. Two modes:
  - `keys`: only `cols`.
  - `kv`: `cols` plus a parallel uint32 payload (`vals`, e.g. edge id or
    float bits) moved with its key.
- One thread pinned to logical CPU 2. All scratch the method needs is
  allocated and freed inside the timer.
- Before each timed call: copy the original arrays in, then write a 1 GiB
  eviction buffer (host L3 is reported as 504 MiB).
- Every output is compared with the expected rows (keys and payloads)
  after each call, outside the timer.
- One warm-up round plus 7 measured rounds, method order rotated each round.
  Report medians, minimum and all raw samples.

## Workloads (fixed before candidate timing)

| id | rows | row lengths | columns |
|---|---|---|---|
| U32 | 2^20 | uniform in [1, 32] | uniform in [0, 2^20) |
| U16 | 2^21 | uniform in [1, 16] | uniform in [0, 2^20) |
| RMAT | 2^20 vertices, 16·2^20 generated edges | natural degrees of a Graph500 R-MAT generator (a=0.57, b=0.19, c=0.19), duplicates removed per row | target vertex ids |
| P | 2^20 | Pareto: `ceil(2 / u^(1/1.5))` capped at 512 | uniform in [0, 2^20) |

Development seeds: 271, 1601. Holdout seeds (not used before the final
measurement): 7919 and 104723.

## References (same thread, same contract)

1. `xss_per_row`: x86-simd-sort `x86simdsortStatic::qsort` / `keyvalue_qsort`
   per row (AVX-512, header-only, pinned commit
   6e059b14975df2e3c74260ec905167a1be5a34ca).
2. `vqsort_per_row`: Highway VQSort per row (keys) or on packed
   `(key<<32|val)` u64 per row (kv). Highway a3f6f68fcc368e5e3025ca25805eabda9d8a456f.
3. `insertion_per_row` and `std_sort_per_row` (libstdc++, packed u64 for kv).
4. `double_transpose`: stable counting transpose CSR→CSC→CSR (the classic
   sparse-library way to sort all rows in O(nnz + nrows + ncols)), scratch
   charged.

The fastest reference per workload and mode is the comparison target.

## Gate

Relevant if candidate median ≤ 0.77 × the fastest reference median on both
holdout seeds of a workload, for each mode separately. Fixed-length results
from the kill test are diagnostics, not the gate.

## Follow-up workloads (registered 2026-12-16 after the holdout, before measuring them)

Real data hosts (SuiteSparse, SNAP) are blocked from the measuring
host. As a substitute for a real producer, rows are produced by an
actual sparse product C = A·A computed with Gustavson's row-wise
algorithm, where A is a finite-difference Laplacian. The unsorted row
order is the order the product algorithm emits:

| id | A | C rows | entries per C row | row order |
|---|---|---|---|---|
| L2D_FT | 2D 5-point stencil, 1024×1024 grid | 2^20 | ≤13 | first touch (dense-marker accumulator) |
| L2D_HASH | same | 2^20 | ≤13 | slot order of a linear-probing hash accumulator (size = next power of two ≥ 2·row bound, hash `j·0x9E3779B1 >> shift`) |
| L3D_FT | 3D 7-point stencil, 128×128×64 grid | 2^20 | ≤25 | first touch |
| L3D_HASH | same | 2^20 | ≤25 | hash-slot order |

Natural grid numbering. The inputs are deterministic (seed ignored).
The kv payload is the product value bit pattern position id as in the
main workloads. Methods, timing, verification and the 1.30× gate are as
above; the comparison includes `grouped_net_ctrl`. One invocation per
cell, 7 measured rounds, clang build of the frozen candidate.

## Second follow-up: uniform-length rows (registered 2026-12-16 after the prefetch control, before measuring)

Hypothesis left standing by the prefetch control: the lane layout wins
when all rows have the same length. Fresh inputs, never used before:

| id | rows | row length | columns | seeds |
|---|---|---|---|---|
| F8 | 2^21 | exactly 8 | uniform in [0, 2^20) | 31337, 65537 |
| F13 | 2^20 + 2^19 | exactly 13 | uniform | 31337, 65537 |
| F16 | 2^20 | exactly 16 | uniform | 31337, 65537 |
| F24 | 2^19 + 2^18 | exactly 24 | uniform | 31337, 65537 |
| L2D9 | 2^20 | ≤25 (A·A of the 2D 9-point stencil on 1024×1024, first touch) | grid ids | deterministic |

Candidate: the frozen `lane_bf_pow2` (clang). Strongest references:
`exact_scalar6_net_pf`, `exact_scalar6_net`, `xss_net_direct`,
`grouped_net_ctrl`, `vqsort_per_row`, `vqsort_per_row_pf`. Gate 1.30×
against the fastest of them, both seeds, keys and kv separately.
`lane_bf_pow2_pf` is reported as a diagnostic.
