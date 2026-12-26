---
author: agent:claude-opus-5-5
---

# Protocol (declared 2026-12-26 before any measurement)

Validation line: no candidate is tested. Goal: find out which reference is strongest on an AVX-512 host,
including IPS4o and IPS2Ra, which the project had never measured.

- Host `cloud-xeon-avx512-kvm` (see notes/hardware.md). GCC 13.3, `-O3 -march=native -DNDEBUG`, `-fopenmp -pthread`.
- References: Highway vqsort `a3f6f68`, x86-simd-sort `6e059b1`, pdqsort (archive `195f578`), IPS4o `1ceaeda`,
  IPS2Ra `dc3ddd5`, std::sort, plain LSD radix with 8-bit and 11-bit digits.
- Keys: uniform uint32 at N = 1M, 16M, 64M; uniform uint64 at 16M. Sorted in place in a copy. The copy is untimed and the copy is flushed with CLFLUSHOPT and MFENCE before every call. Scratch allocation inside a sorter is timed.
- Records: 128-byte rows `{u32 key, u32 id, 120 random bytes}`, immutable flushed input, fresh output allocated inside the timer, order `(key, id)`. N = 1M and 4M.
- Threads: 1 (pinned to CPU 3) and 4 (unpinned, library thread pools).
- Seeds 104729 and 130363 (SplitMix64). One verified warm-up and 5 measured rounds, with the method order rotated every round.
- Every output is verified: keys by memcmp against std::sort, rows by id permutation, full row bytes and (key, id) order.
- AMX kill bound: in the LSD radix, the histogram pre-pass is timed apart from the scatter passes. A matrix unit can only speed up counting, never scatter. If the histogram share is below 23%, then even a free histogram cannot reach 1.3× over the radix itself. The idea is dropped in that case.
