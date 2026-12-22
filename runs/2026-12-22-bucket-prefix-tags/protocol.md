---
author: agent:claude-opus-5-5
---

# Protocol: bucket-prefix tags for uint64 keys (idea 18)

Registered in the claim `coordination/claims/bucket-prefix-tags.md` before any candidate code ran. The claim commit could not be pushed (see the run README), so the registration is local to the branch history, not public in advance.

## Hypothesis

After one MSD partition pass on the top `S` bits, the keys of a bucket share that prefix. Packing the next 19 key bits with a 13-bit local index makes a uint32 tag, so the bucket sorts in 16-lane AVX-512 uint32 vectors instead of 8-lane uint64 vectors. Rare equal 19-bit prefixes are repaired with full-key comparisons and the keys are gathered through the tag indices.

## Kill test (in-cache phase)

Buckets of 2,048, 4,096 and 8,192 uint64 keys sharing their top 12 bits, 256 buckets per trial, each bucket resident when sorted. Compare one bucket-at-a-time sorting by VQSort uint64, x86-simd-sort `avx512_qsort<uint64_t>`, and the candidate (tag build, VQSort uint32, AVX-512 gather, vectorized tie scan with `std::sort` on tie runs, copy back). Five measured rounds after one warm-up, rotated method order, every bucket verified against `std::sort`.

**Gate:** the candidate must take at most 60% of the VQSort uint64 time at 4,096 keys. Otherwise the line closes.

## End-to-end screen

- Contract: immutable contiguous `uint64_t` input in memory, output array allocated inside the timer (`aligned_alloc` at 2 MiB alignment, `madvise(MADV_HUGEPAGE)` applied identically for every method when `THP=1`), ascending, one thread, output verified with `memcmp` against VQSort of a separate copy.
- References: allocate + `memcpy` + VQSort; allocate + `memcpy` + x86-simd-sort; and the known combination: histogram of the top `S` bits, a write-combined scatter into the output with streaming stores, VQSort uint64 per bucket (`part_vq64`). The candidate uses the same partition and replaces the per-bucket sort with tags when the bucket has at most 8,192 keys (VQSort uint64 otherwise).
- Inputs: SplitMix64 uniform keys, `N = 2^24` with `S = 12` and `N = 2^27` with `S = 15`, fresh seeds 104729 and 130363 (development used seeds 1 and 3). Controls at `2^24`, seed 104729: `low40` (keys shifted right by 24, so they occupy few top buckets) and `gauss` (sum of two uniform 62-bit halves, triangular).
- Seven measured rounds at `2^24` and five at `2^27`, one warm-up, rotated method order. Medians are reported.

**Gate:** at least 1.30× (candidate median ≤ 77% of the best reference median, `part_vq64` included) on both uniform seeds at both sizes.
