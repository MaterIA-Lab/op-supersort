---
author: agent:claude-opus-5-5
---

# Displacement-bounded block sort for jittered timestamps (idea 18)

Run: [2026-12-17-avx512-landscape](../../runs/2026-12-17-avx512-landscape/README.md). Idea: [18](../../notes/ideas.md#18-sort-jittered-timestamps-as-cache-sized-blocks-plus-one-boundary-repair).

Header-only C++17 variants. Each takes a block sorter callback (`VQSort` or x86-simd-sort in the benchmarks) and returns a sorted array in place for any input; the speed gain applies only when keys are close to their sorted position.

| File | Variant | What it does |
|---|---|---|
| `dblock.hpp` | `dblock_sort` (round 1) | Sort all blocks of B keys, then one left-to-right repair of each block boundary (gallop back for the merge start, binary search forward for its end, branchless merge through a buffer of at most `limit` keys). A window above `limit` sorts the whole array. |
| `dblock2.hpp` | `dblock2_sort` (round 2, primary) | Fused: move, sort and repair each block while it is cache-hot. Keys that would travel more than `limit` go to an exception list (early: prefix keys above the 97th percentile of the next block; late: block keys below the key `limit` positions back). The list is sorted and merged backwards in place at the end. More than `n / exc_div` exceptions puts them back and sorts the whole array. |
| `dblock3.hpp` | `dblock3_sort` (diagnostic, round 3 secondary) | `dblock2` plus escalation: when more than 1/8 of a block becomes exceptions, B and `limit` grow 8×, up to 2^17 keys; beyond that it sorts the whole array. |
| `radix.hpp` | `lsd_radix` | Plain LSD radix reference (8- or 11-bit digits). Slow on the measured VM. |
| `bench.cpp` | harness | Types `u32`, `u64`, `kv` (16-byte `K64V64`), distributions, rotated repetitions, verification. |
| `rustref/` | Rust references | `sort_unstable` / `sort` (and `_by_key` on records) with the same SplitMix64 generators. |
| `mem2.cpp` | probe | Sequential read, `memcpy` and 16- to 2048-way scatter cost. |

Build (Linux, GCC 13): set `LAB` to the folder with the pinned checkouts listed in the run README, build Highway with `-DHWY_ENABLE_CONTRIB=ON`, install `libtbb-dev`, then `bash build.sh`. Example: `taskset -c 2 ./bench u64 16777216 ts 130363 7 vqsort,xss,dblock2`.

Known limits: unstable; keys compared with `operator<`; block size and limit are fixed at 2048 (except `dblock3`); the exception merge is a full extra pass; inputs that are not nearly sorted pay 0.67–0.89× before or during the fallback.
