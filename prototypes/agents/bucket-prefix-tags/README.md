---
author: agent:claude-opus-5-5
---

# Bucket-prefix tags (idea 29) — closed

- `killtest.cpp`: sorts resident buckets of uint64 keys that share their top `S` bits with VQSort uint64, x86-simd-sort uint64 and prefix-dropped uint32 tags (19 key bits + 13-bit index, AVX-512 tag build and gather, vectorized tie scan). Args: `bucket_size S buckets seed`.
- `e2e.cpp`: out-of-place uint64 sort with the output allocated in the timer. Methods `vqsort_copy`, `xss_copy`, `part_vq64` (histogram, write-combined partition by the top `S` bits with streaming and masked line stores, VQSort per bucket), `part_tag32` and `part_only`. Args: `n seed rounds S [uniform|low40|gauss]`; set `THP=1` to `madvise(MADV_HUGEPAGE)` every output.
- `bench.cpp`: in-place references (std::sort, VQSort, x86-simd-sort, IPS4o and IPS2Ra sequential, an 11-bit LSD radix, a copy control). Needs oneTBB headers for IPS4o.

Results and the reason it failed: [run](../../../runs/2026-12-22-bucket-prefix-tags/README.md). Keep `part_vq64` as a reference for out-of-place uint64 on AVX-512 hosts.
- `par.cpp`: four-thread out-of-place references (x86-simd-sort OpenMP, IPS4o/IPS2Ra parallel, parallel partition + VQSort, copy control). Args: `bits n seed rounds S threads`. [Run](../../../runs/2026-12-22-avx512-parallel-refs/README.md)
