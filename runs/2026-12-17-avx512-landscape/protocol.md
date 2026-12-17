---
author: agent:claude-opus-5-5
---

# Protocol: displacement-bounded block sort for jittered u64 timestamps

Registered 2026-12-17 at 09:27 UTC, after a development run on seed 1 and before any candidate measurement on the seeds below.

## Workload class (declared)

Unsigned 64-bit keys that are timestamps arriving with bounded local disorder: `key_i = i * 1000 + U[0, J)`, single array, in-place, unstable (keys only), one thread.

- `ts`: J = 100,000 (each key can move by about 100 positions).
- `ts6`: J = 1,000,000 (about 1,000 positions).
- n = 16,777,216 and 67,108,864.
- Evaluation seeds 130363 and 271828 (SplitMix64). The candidate was developed only on seed 1. The landscape sweep used seed 104729 for references only.

## Candidate (primary)

`dblock`: sort blocks of B = 2048 keys in place with VQSort, then one left-to-right boundary repair that merges the part of the sorted prefix above the first key of the next block with the part of that block below the prefix maximum. If a repair window exceeds 2048 elements, the whole array is sorted with VQSort (correct for every input). `dblock_x` (x86-simd-sort blocks) is reported as a secondary variant. Parameters are fixed: no tuning on evaluation seeds.

## References (same host, same thread, same run)

VQSort (Highway `a3f6f68`), x86-simd-sort `6e059b1` (`avx512_qsort`), pdqsort_branchless (`b1ef26a`), IPS⁴o (`1ceaeda`, sequential), IPS²Ra (`dc3ddd5`, sequential), LearnedSort 2.0 (`070dc09`, only a `typename` added for GCC 13), `std::sort`-free set plus `std::stable_sort`, and Rust 1.97 `sort_unstable` (ipnsort) and `sort` (driftsort) in a separate process run right after the C++ cell.

## Timing and checks

- Data starts in a pre-touched buffer (copied from the immutable input before each call, outside timing). Scratch allocation inside a method is timed.
- One warm-up, 7 measured repetitions, method order rotated each repetition, pinned with `taskset -c 2`.
- Every output is checked for sortedness and multiset equality (two hashes); Rust outputs are compared with a reference sort.
- Metric: per cell, median time. Speedup = fastest reference median ÷ candidate median.

## Gate

Relevant if `dblock` is ≥ 1.30× in all 8 primary cells (2 classes × 2 sizes × 2 seeds). Major (owner notification) if ≥ 1.5× in all 8 cells — with the caveat that the class is bounded-disorder timestamps, not random keys, and that a single cloud host is not a confirmation.

## Controls (reported, not part of the gate)

At n = 16,777,216, seed 130363: `uniform` and `sorted95` (expected to fall back and lose), and `tsheavy` (1% of keys late by up to 100,000 positions) to show the cost when the displacement bound is violated.

## Round 2 (registered 2026-12-17 09:45 UTC, before measuring the candidate on these seeds)

Round 1 showed that one far-displaced key per hundred forces the full fallback (0.70×). Round 2 tests the fused variant `dblock2` (idea 18b, [source](../../prototypes/agents/dblock-timestamps/dblock2.hpp)): each block is sorted and repaired while cache-hot; keys that would travel more than 2,048 positions go to an exception list (prefix keys above the 97th percentile of the next block, block keys below the key 2,048 positions back), which is sorted and merged backwards at the end. More than n/16 exceptions restores the array and sorts it with VQSort. Development used seed 1 at n = 4,194,304 only.

- Primary candidate: `dblock2` (VQSort blocks, B = 2048, limit 2048). Secondary: `dblock2_x` (x86-simd-sort blocks). Round 1's `dblock` is re-measured for comparison.
- Classes: `ts`, `ts6` (as in round 1), and two heavy-tailed classes: `tsheavy` (`i*1000 + d`, with d uniform below 10^5, except 1% of keys where d is uniform below 10^8, so those keys sit up to 100,000 positions too early) and `tslate` (`i*1000 + 10^8 - d`, same d, so 1% of keys arrive up to 100,000 positions late).
- n = 16,777,216 and 67,108,864. Fresh seeds 314159 and 161803.
- References: VQSort, x86-simd-sort, pdqsort, IPS⁴o, LearnedSort, Rust `sort_unstable` and `sort`. IPS²Ra and `std::stable_sort` were dropped because they were at least 1.9× slower than the fastest reference in every round-1 cell.
- Gate for the robustness claim: `dblock2` ≥ 1.30× against the fastest reference in all 16 cells. Report the `ts`/`ts6` and heavy-tailed cells separately.
- Controls at n = 16,777,216, seed 314159: `uniform`, `sorted95`, `dup256` (expected to fall back; the measured penalty is the cost of being wrong about the class).

## Round 3: records sorted by timestamp (registered 2026-12-17 10:17 UTC, before measuring on these seeds)

Development measurements of records used seed 1 only (16M, all four classes, plus a uniform control).

- Layout: 16-byte records `{uint64 value, uint64 key}` (Highway `K64V64`), value = arrival row, sorted by key, unstable, in place, one thread.
- Classes: `ts`, `ts6`, `tsheavy`, `tslate` as in rounds 1–2. n = 16,777,216 and 67,108,864. Fresh seeds 577215 and 141421.
- Primary candidate: `dblock2` with VQSort on `K64V64` blocks (B = 2048, limit 2048, exceptions up to n/16). Secondary: `dblock3` (escalating blocks, 8× per escalation when more than 1/8 of a block becomes exceptions, capped at 2^17 keys, exceptions up to n/4; developed on seed 1 at u64 16M).
- References: VQSort `K64V64`, x86-simd-sort `keyvalue_qsort` on separate key and value arrays with both conversions timed, pdqsort, IPS⁴o, IPS²Ra, Rust `sort_unstable_by_key` and `sort_by_key` on `(u64, u64)` tuples.
- Gate: `dblock2` ≥ 1.30× against the fastest reference in all 16 cells. Same checks as before (order, and pairing of key with value through two hashes; Rust checks every value against the input row and that each row appears once).
- Controls at 16M, seed 577215: `uniform` and `sorted95`.

## Round 4: all four cores (registered 2026-12-17 10:55 UTC, before measuring on these seeds)

Development used seed 1 (u64 `ts`, 16M) for one smoke call only.

- Threads: 4 (all vCPUs of the host), no pinning, for every method.
- Candidate `pdblock`: each thread runs `dblock2` (VQSort blocks, B = 2048) on a contiguous quarter; then each quarter boundary is repaired left to right with `std::inplace_merge` of the overlap, which is correct for any input.
- References: IPS⁴o parallel and IPS²Ra parallel (OpenMP), `__gnu_parallel::sort`, `std::sort(std::execution::par_unseq)` (libstdc++ with oneTBB), and `vq4merge`: VQSort on each quarter in parallel, `__gnu_parallel::multiway_merge` with 4 threads into scratch and a parallel copy back (scratch allocation timed). Single-thread VQSort is listed for scale only.
- Cells: u64 and 16-byte `K64V64` records, classes `ts`, `ts6`, `tsheavy`, `tslate`, n = 67,108,864, fresh seeds 2718281 and 1414213 (16 cells). Seven repetitions, rotated order, every output verified.
- Gate: `pdblock` ≥ 1.30× against the fastest parallel reference in all 16 cells.
- Control: u64 `uniform` at 64M, seed 2718281.
