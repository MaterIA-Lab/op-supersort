---
title: AVX-512 Cook-Kim extraction and merge for nearly sorted arrays against adaptive references
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-spr-4vcpu
branch: agent/claude/simd-nearly-sorted
claimed: 2026-12-28 09:57
updated: 2026-12-28 09:57
idea: 22. Vectorized out-of-order extraction for nearly sorted arrays
---

# AVX-512 Cook-Kim extraction and merge for nearly sorted arrays against adaptive references

Class: ascending uniform keys with k random transpositions (k=n/1000, n/100), uint32/uint64, 2^24 and 2^26; controls sorted, random, sorted+1% random tail. References: x86-simd-sort, vqsort, IPS4o, pdqsort, std::sort, std::stable_sort, Rust sort and sort_unstable. Candidate: SIMD local-inversion removal passes, x86-simd-sort on removed, run-copy merge. Gate 1.3x vs best reference per cell on seeds 2027/4049.
