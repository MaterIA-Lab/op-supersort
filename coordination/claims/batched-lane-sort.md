---
title: Batched small sorts across SIMD lanes (segmented sort)
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-avx512
branch: agent/claude/batched-lane-sort
claimed: 2026-12-29 09:03
updated: 2026-12-29 09:50
idea: 4. Batches of small sorts across SIMD lanes
---

# Batched small sorts across SIMD lanes (segmented sort)

Hypothesis: sorting many short uint32 segments with a vertical (lane-transposed) sorting network over 16 segments per AVX-512 vector beats per-segment calls of x86-simd-sort/vqsort by >=1.3x. Kill test: fixed-size segments n=16/32/64 in a 128 MiB CSR array, transposition charged; drop if <1.3x vs best per-segment reference on the best-case fixed sizes. Then variable-size power-law segments.

- 2026-12-29 09:50 UTC: holdouts done: 23/34 cells pass; push blocked
