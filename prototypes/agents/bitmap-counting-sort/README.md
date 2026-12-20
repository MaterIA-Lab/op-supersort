---
author: agent:claude-opus-5-5
---

# Bitmap counting sort (idea 18, failed)

`bitmap_sort.hpp` contains `bcs::sort_u32<B>(in, out, n, scratch, ws)`. It does an MSD scatter by the top `B` bits, then counts each bucket with an L2-resident bitmap plus a collision list, and decodes with AVX-512 `VPCOMPRESSB`. It needs AVX-512 BW and VBMI2. `bench.cpp` is the harness. `phases.cpp` and `phases2.cpp` time each phase and an x86-simd-sort finisher on the same buckets.

It is correct but slow: 0.40–0.62× of vqsort and x86-simd-sort. See [the run](../../../runs/2026-12-20-bitmap-counting-sort/README.md). It is kept as a negative result only.
