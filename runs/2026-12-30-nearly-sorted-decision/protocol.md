---
author: agent:claude-opus-5-5
registered: 2026-12-30 09:05 UTC, before any timing in this run
---

# Protocol: decisive comparison of the nearly-sorted candidates against Cook-Kim

## Question

Three December sessions reported large gains on nearly sorted arrays against library sorts:

- the carry-window sort (idea 38, [27 Dec](../2026-12-27-carry-window-sort/README.md)): 2.89–4.69×;
- the block sort with boundary repair (idea 23, [17 Dec](../2026-12-17-avx512-landscape/README.md)): 1.46–4.59×;
- AVX-512 Cook-Kim (idea 43, [28 Dec](../2026-12-28-simd-nearly-sorted/README.md)): 2.13–4.24×.

The 28 December session found that the 1980 algorithm of Cook and Kim, in plain scalar code, already ran 1.80–3.83× faster than the libraries. The other two candidates were never timed against it. This run decides whether either of them is faster than the strongest known method by a relevant margin. The owner decided on 30 December that the project closes if neither is.

## Host and build

This session's container: 4 vCPU KVM guest, `Intel(R) Xeon(R) Processor @ 2.30GHz`, AVX-512 (F/BW/VL/DQ/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/IFMA/BF16/FP16), 15 GiB RAM. Host id `cloud-xeon-avx512-2026-12-30`. `lscpu` is saved with the results. GCC 13.3.0, `-O3 -march=native -std=c++20`, one thread pinned to one CPU.

The references are pinned as in the earlier runs: highway `a3f6f68`, x86-simd-sort `6e059b1`, pdqsort `b1ef26a`, ips4o `1ceaeda` (header only, needed to build the Cook-Kim file), cpp-TimSort `3f5ebd0`. The candidate sources are used unchanged as found on `main` on 30 December: `prototypes/agents/avx512-roofline/cws.hpp` (with the fix of 27 December), `prototypes/agents/dblock-timestamps/dblock2.hpp`, and the Cook-Kim functions in `prototypes/agents/simd-nearly-sorted/nsort.cpp`.

## Methods

| Group | Method | Source and settings |
|---|---|---|
| Library | `vqsort` | `hwy::VQSort` |
| Library | `xss` | `x86simdsortStatic::qsort` |
| Library | `pdqsort` | `pdqsort_branchless` |
| Library | `timsort` | `gfx::timsort` |
| Library (16M only) | `std_sort`, `stable_sort` | libstdc++ |
| Known algorithm | `ck_scalar` | Cook-Kim version 2 without vector code (`cookkim_v2<T, false>`) |
| Known algorithm | `ck1_scalar` | Cook-Kim version 1 without vector code (`cookkim<T, false>`) |
| Known algorithm | `p3_style` | the P3-style reference of 28 December (`p3_style<T>`) |
| Candidate | `cws` | carry-window sort, `cws::sort` (uint32 only) |
| Candidate | `dblock2` | block sort with repair, `dblock2_sort` with B = 2048, limit = 2048, exc_div = 16 and vqsort inside, as on 17 December |
| Candidate (reported, not a reference) | `ck_simd` | AVX-512 Cook-Kim version 2 (`cookkim_v2<T, true>`) |

The **reference set** is every library and known-algorithm method. `ck_simd` is reported but is not a reference, because it is the 28 December candidate.

## Inputs (uint32, primary)

Each input generator is a translation of the generator used by the session that claimed it. Displacements are kept in ranks. For uint32, keys are `4i + offset`, so ranks are preserved and the values fit in 32 bits.

| Input | Definition | From |
|---|---|---|
| `jitter16`, `jitter256` | `a[i] = 4i + U[0, 4d)` with d = 16 or 256 | 27 Dec, unchanged |
| `ts100` | `a[i] = 4i + U[0, 400)` (17 Dec `ts`: jitter of 100 ranks) | 17 Dec |
| `ts1000` | `a[i] = 4i + U[0, 4000)` (17 Dec `ts6`) | 17 Dec |
| `tsheavy` | as `ts100`, but 1% of keys get `U[0, 400000)` (up to 100,000 ranks late) | 17 Dec |
| `tslate` | `a[i] = 4i + 400000 − (1%: U[0, 400000), else U[0, 400))` | 17 Dec |
| `swaps100`, `swaps1000` | sorted uniform keys, then n/100 or n/1000 random swaps | 28 Dec, unchanged |
| `tail100` | sorted uniform keys, the last 1% replaced by uniform keys | 28 Dec, unchanged |
| controls: `random`, `sorted` | uniform keys; sorted uniform keys | — |

Sizes: n = 2^24 (16M) for every input and method, and n = 2^27 (128M) for the eight non-control inputs, without `std_sort` and `stable_sort`.

Secondary (uint64, `dblock2` only, 16M): the original 17 December generators `ts`, `ts6`, `tsheavy` and `tslate` (`i·1000 + jitter`), against the same reference set except `cws`.

## Timing

Fresh seeds 900001 and 900007, never used before. Seed 777 is used only to check that everything builds and verifies, and is not reported. For each cell: one warm-up round, then 5 rounds. The method order rotates each round. Before each call the input is copied into the work buffer, and the work, source and reference buffers are flushed from cache. The timed region is the sort call only. Every output is compared with `vqsort` applied to a copy, and a mismatch stops the run. The statistic is the median of the 5 rounds.

## Decision rule (fixed before timing)

For a candidate X and an input, speedup = (lowest median in the reference set) ÷ (median of X).

- A candidate's **own classes** are the inputs its session claimed. For `cws` these are `jitter16` and `jitter256`. For `dblock2` they are `ts100`, `ts1000`, `tsheavy` and `tslate`.
- **Relevant:** speedup ≥ 1.30 in all four cells (2 seeds × 2 sizes) of at least one of the candidate's own classes.
- **Major:** speedup ≥ 1.50 in all four cells of at least one own class.
- **Otherwise the candidate fails**, and if both fail the owner's decision applies: the project closes.

Speedups on the other inputs and on the controls are reported, with any losses.
