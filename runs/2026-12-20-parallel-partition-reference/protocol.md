---
author: agent:claude-opus-5-5
---

# Protocol (declared 2026-12-20 09:21 UTC, before the fresh-seed measurements)

Question: on the 4-vCPU AVX-512 host, do the library references for 4-thread uint32 sorting (x86-simd-sort with OpenMP, IPS4o, IPS2Ra) leave a gap of 1.30× or more to a plain pipeline built from known parts? The pipeline is a parallel histogram, a write-combined scatter by the top bits, and x86-simd-sort on each L2-sized bucket. It is a reference-strength diagnostic, **not** a candidate mechanism.

- Host `cloud-xeon-avx512`, 4 threads for every method, no pinning (the VM has 4 vCPUs).
- Contract: immutable input, reusable pre-touched output and scratch. The result must be in the output. References copy with 4 threads and sort in place. A 1 GiB eviction sweep runs before each timed call. Every output is compared with an independently checked vqsort result.
- Primary: uniform uint32, fresh seeds 104729 and 130363, N = 16M, 64M and 256M.
- Controls (seed 104729, 64M): `low28` (uniform below 2^28, which uses 1/16 of the top-bit buckets) and `few1024` (1024 distinct values).
- Methods: `xss_omp4`, `ips4o_4`, `ips2ra_4` (references); `pcount10_4`, `pcount12_4` (general counted pipeline); `psort10_4`, `psort12_4` (fixed-capacity regions, with a fallback to IPS4o that is charged on overflow); `vqsort_1t` (single-thread context only).
- 1 warm-up and 3 measured rounds, rotated order. Ratio = median of the fastest reference ÷ median of the pipeline.
- Versions: IPS4o `1ceaeda624fb098b0be499a26412af1654cdc8e6`, IPS2Ra `dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6`, oneTBB 2021.11.0 (Ubuntu), x86-simd-sort `6e059b1` with `-DXSS_USE_OPENMP -fopenmp`, Highway `a3f6f68`. GCC 13.3.0 with `-O3 -march=native -std=c++20`.
