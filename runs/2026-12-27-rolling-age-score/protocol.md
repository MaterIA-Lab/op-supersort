---
author: agent:claude-opus-5-5
---

# Protocol: matched age-tag reference for fused rank-displacement scoring (idea 15a)

Registered 2026-12-27 09:40 UTC, before any age-tag scoring code was written or timed.

## Question

Run [2026-11-29-rolling-output-consumer](../2026-11-29-rolling-output-consumer/README.md) is still marked `promising`. Its fused cyclic-slot method computed the rank-displacement score while writing the full stable index output, and reached 1.495–1.581× on the Ryzen and 1.228–1.272× on Linux. That was against references that keep full 32-bit indices. The later audit ([2026-11-30-rolling-slot-audit](../2026-11-30-rolling-slot-audit/README.md)) found that compact age tags emit the same indices as fast as cyclic slots, at 0.971–1.048×. Age tags hold the same 32 offset bytes in rank order, so they can compute the same score in their emit step. The brief names this matched reference as the open next step. Does the fused cyclic-slot method keep a 1.3× lead once age tags also score while they write?

## Methods

- **Unchanged.** The 12 methods of the consumer benchmark: slots and blend; sort only, separate scan and fused; cached and streaming stores.
- **Added.** `age_*` variants using the audit's `update_ages<Before>` kernel, copied verbatim:
  - `sort_age_{before,after}_{cached,stream}`;
  - `scan_age_{before,after}_{cached,stream}`, which scan with `score_row`;
  - `fused_age_{before,after}_{cached,stream}`, which compute `rank_twice_squares − 2·dot(ranks, offsets)` with `maddubs`/`madd` in the emit step, exactly as `emit_slots_and_score` does.
- Fixtures: the consumer benchmark's fixture set, run on all methods before timing.

## Contract and inputs

The same as the consumer benchmark: 32-key windows, full stable absolute uint32 indices plus one uint32 score per window, a reused output, keys, output and scores flushed before each call, two warm-ups and seven measured rounds with a shuffled order, and every call verified against the oracle.

- **Host.** `cloud-linux-x86-avx512`, one thread on CPU 3, GCC 13.3 with the consumer run's flags (`-O3 -march=haswell -mclflushopt -std=c++20 -DNDEBUG`), so all kernels are the same AVX2 code.
- **Inputs.** Uniform keys with 131,072 windows (16 MiB of indices). Seeds 2110247 and 2287219, the consumer run's primary seeds as set in its `run.py`, plus a fresh seed 524287. Flight replays are not available on this host.

## Decision

For each input, compute the best fused cyclic-slot median ÷ the best fused age-tag median, and the same ratio for sort only.

- If the fused ratio is below 1.30 on all inputs, 15a is not a mechanism advantage of cyclic slots over compact age tags, and its `promising` status should be withdrawn.
- If it is at least 1.30 on all inputs, the earlier result stands against the matched reference.

The cross-family results against the original references are also reported, as a third-host reproduction.
