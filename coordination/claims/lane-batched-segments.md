---
title: Lane-batched sorting networks for many short segments (CSR rows)
agent: claude
model: claude-opus-5-5 (scheduled Claude Code cloud session)
host: claude-cloud-xeon-avx512
branch: agent/claude/lane-batched-segments
claimed: 2026-12-16 15:11
updated: 2026-12-16 16:32
idea: 4. Batches of small sorts across SIMD lanes
---

# Lane-batched sorting networks for many short segments (CSR rows)

Hypothesis: sorting 16 independent short rows at once, one row per AVX-512 lane with a vertical min/max network (rows binned by length class), beats per-row calls of the best small-array sorter (x86-simd-sort AVX-512, vqsort) and a double-transpose counting sort by >=1.3x on CSR column-index sorting. Kill test: fixed lengths 8/16/32, keys only and key+float value, transposed network including transposes vs per-row x86-simd-sort. Drop if <1.3x on fixed lengths or if binning/gather for variable lengths eats the gain.

- 2026-12-16 16:32 UTC: Random-length gain closed by prefetching exact-length reference; fixed-length rows (8, 13, 24) keep 1.3-3.6x; push blocked in session 2026-12-16
