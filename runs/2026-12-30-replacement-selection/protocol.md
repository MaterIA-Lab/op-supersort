---
author: agent:claude-opus-5-5
registered: 2026-12-30, before the replacement-selection code was written and before any timing
---

# Protocol: carry-window sort against a tuned replacement-selection reference

## Question

The [decision run](../2026-12-30-nearly-sorted-decision/README.md) found the carry-window sort (idea 38) 2.63–5.21× faster than library sorts and Cook-Kim on bounded-displacement inputs. Its closest prior work is replacement selection for single-pass sorting of logs with bounded disorder (Chandramouli and Goldstein, "Patience is a Virtue", SIGMOD 2014). Replacement selection keeps a window of W keys in a heap, reads one key and emits the smallest. Is the carry window more than an implementation of that algorithm?

## Reference: replacement selection (`rs`)

Written for this run in `prototypes/agents/replacement-selection/rs.hpp`, in place, one thread:

1. Heapify the first W keys.
2. For each next key x: let t be the heap minimum and L the last emitted key.
   - If x ≥ t, emit t and replace the heap top with x (one sift-down).
   - Else if x ≥ L, emit x directly.
   - Else x arrived too late: append it to an exception list.
3. Drain the heap in order.
4. If there are exceptions, sort them with vqsort and merge them backwards into the free tail of the array.

The output is sorted for every input. Variants: binary heap (`rs2`) and 4-ary heap (`rs4`), each with W = 256, 1,024 and 4,096. The 4-ary heap is the usual faster layout. The reference for each cell is the fastest of these six variants.

## Other methods

The same as the decision run, for context: `cws` (candidate), `dblock2`, `xss`, `vqsort`, `timsort` and `ck_scalar`.

## Inputs, sizes, seeds

uint32, the decision-run generators: `jitter16`, `jitter256`, `ts100`, `ts1000`, `tsheavy`, `tslate`, `swaps100` and `tail100`. n = 2^24 and 2^27. Fresh seeds 900011 and 900013. Seed 777 at 1M keys is used only to check correctness. One warm-up round and 5 rounds, rotated method order, cold caches, CPU 2, every output verified against vqsort. The statistic is the median.

## Decision rule

speedup = (best `rs` median) ÷ (`cws` median).

- The carry window is **more than an implementation of replacement selection** if speedup ≥ 1.30 in all four cells (2 seeds × 2 sizes) of `jitter16` or of `jitter256`.
- It is a **major** improvement over it at ≥ 1.50 in all four cells.
- Otherwise the gain belongs to replacement selection, a known algorithm, and the carry window is an implementation result only.

Speedups against the full reference set (libraries, Cook-Kim and `rs`) are also reported.

## Addendum 1 (registered 2026-12-30 ~10:45 UTC, before any timing with the new seeds)

The first holdout was stopped after one 16M seed (900011; kept in `aborted/`) because the reference was too weak. Replacement selection cost about 38 ns per key with W = 256, and the protocol allowed no window below 256, while `jitter16` needs only W = 16. A strawman reference cannot decide this question, so the reference is strengthened, and fresh seeds are used:

- Added a branchless bottom-up replace-top (Floyd's variant: the hole goes down along the smallest children chosen with conditional moves, then the new key sifts up), as `rs<D>b_<W>`.
- Window sweep W ∈ {16, 32, 64, 256, 1024, 4096} for `rs2b` and `rs4b` at 16M (12 variants), plus the original `rs2_W` and `rs4_W` at W = 16 and 256. The reference per cell is the fastest variant, which gives replacement selection an oracle choice of window.
- At 128M, to keep the run under about an hour: `rs2b` and `rs4b` with W ∈ {16, 64, 256, 1024}, on `jitter16`, `jitter256` and `ts100` only.
- New seeds 900017 and 900019. The decision rule is unchanged.

Seen before this addendum: the aborted seed's medians (`jitter16` best replacement selection 635 ms against 22.7 ms for the carry window at 16M) and a 4M development diagnostic on seed 777 (best variant about 14 ns per key at W = 16).
