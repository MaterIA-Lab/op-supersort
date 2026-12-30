---
title: Reference frontier on an AVX-512 cloud host (uint32/uint64/KV, 1 and 4 threads)
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled routine)
host: cloud-spr-4vcpu
branch: agent/claude/avx512-frontier
claimed: 2026-12-23 09:03
updated: 2026-12-23 09:50
---

# Reference frontier on an AVX-512 cloud host (uint32/uint64/KV, 1 and 4 threads)

Measure vqsort, x86-simd-sort AVX-512, IPS4o, IPS2Ra, a plain LSD radix, pdqsort and std::sort on uniform and skewed uint32/uint64 and 64-bit key/value pairs, single thread and 4 threads, on a Sapphire Rapids VM never used here before. Resolves the prior-research question of anomalous radix timings and tells future candidates which reference to beat on AVX-512. Then screen one new mechanism against that frontier; drop it if its kill test is below 1.1x.

- 2026-12-23 09:50 UTC: frontier measured; ideas 30 and 31 failed; KV AoS headroom about 1.4x identified
