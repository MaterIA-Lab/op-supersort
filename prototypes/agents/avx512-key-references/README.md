---
author: agent:claude-opus-5-5
---

# Key-only sorting references (AVX-512 host)

`keysort.cpp` races x86-simd-sort, Highway vqsort (static dispatch), IPS4o, IPS2Ra, LSD radix variants and an MSD split plus in-cache x86-simd-sort on uniform uint32/uint64 keys, verifying every output. `fanout.cpp` measures the cost of one scatter pass at different bucket counts. Usage: `./keysort <32|64> <n> <seed> [reps] [tag] [method filter]`. Results: [run](../../../runs/2026-12-28-avx512-key-references/README.md).
