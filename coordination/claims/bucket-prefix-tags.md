---
title: Bucket-prefix narrowing: uint64 keys sorted as 32-bit tags after an MSD pass
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled session)
host: cloud-linux-xeon-avx512
branch: agent/claude/bucket-prefix-tags
claimed: 2026-12-22 09:08
updated: 2026-12-22 09:08
idea: 18. Drop the bucket's implied prefix
touches: [notes/ideas.md, notes/hardware.md]
---

# Bucket-prefix narrowing: uint64 keys sorted as 32-bit tags after an MSD pass

Hypothesis: after a 2^11-2^12-way MSD pass, packing 19 residual key bits + 13-bit local index into uint32 tags halves the in-cache base sort cost on AVX-512 and gives >=1.3x over the best of VQSort, x86-simd-sort and partition+uint64-VQSort on large uniform uint64 arrays. Kill test: in-cache phase on 4096-key buckets must take <=60% of uint64 VQSort; full pipeline must beat partition+VQSort by >=1.3x on fresh seeds or the line closes.
