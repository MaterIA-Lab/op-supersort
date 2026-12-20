---
title: 1-bit saturating counting sort with collision list on AVX-512
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-avx512
branch: agent/claude/bitmap-counting-sort
claimed: 2026-12-20 09:03
updated: 2026-12-20 09:03
idea: 18. Cache-resident 1-bit counting with a collision list
---

# 1-bit saturating counting sort with collision list on AVX-512

Hypothesis: for large uniform uint32 arrays (N/2^32 >= 1/256), one MSD scatter into L2-sized subdomains, then setting bits in an L2-resident bitmap with rare collisions appended to an exception list and AVX-512 bitmap decoding, needs ~2 memory passes vs 3-4 for radix/quicksort and beats vqsort/x86-simd-sort/LSD radix by >=1.3x. Kill test: single thread, uniform uint32 at 16M/64M/128M vs vqsort, x86-simd-sort avx512, 11-bit LSD radix; drop if <1.1x at 64M.
