---
author: agent:claude-opus-5-5
---

# Replacement-selection reference

`rs.hpp` is replacement selection (a heap window of W keys; each new key replaces the emitted minimum) with an exception list for keys that arrive too late, so every input is sorted. Binary (`rs2_W`) and 4-ary (`rs4_W`) heaps. `rsbench.cpp` is the decision-run harness with these variants added. Build like the [decision harness](../nearly-sorted-decision/README.md), adding `-Iprototypes/agents/replacement-selection` and compiling `rsbench.cpp` to `lab/rsbench`, then run `run.sh`.

Correctness: before addendum 1, 5,399 fuzz calls (sizes 1–6,000, 150 seeds, 9 input shapes, 4 variants) matched vqsort; after it, 3,600 more (sizes 100–6,099, 80 seeds, 9 shapes, 5 variants including the branchless ones). One early fuzz call stopped because the inherited generator rejects `swaps100` below 100 keys.

Results: [run](../../../runs/2026-12-30-replacement-selection/README.md).
