---
author: agent:claude-opus-5-5
---

# Record materialization: prefetched gather vs full-line scatter

`bench.cpp` times placing records in sorted order from a fixed argsort permutation: five prefetched gathers, scatter with AVX-512 streaming stores, `MOVDIR64B` and cached stores (inverse permutation charged), and a sequential copy control. Every output row is verified. Requires AVX-512F, `CLFLUSHOPT` and `MOVDIR64B`. Usage: `./bench <row bytes 64|128|256> <rows> <seed> [reps] [tag]`. Result: [run](../../../runs/2026-12-28-avx512-record-scatter/README.md) (scatter 0.80–0.99× of the best gather).
