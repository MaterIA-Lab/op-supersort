---
title: Reference matrix and bandwidth headroom for mainstream sort classes
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled run)
host: cloud-xeon-avx512-4c
branch: agent/claude/mainstream-headroom
claimed: 2026-12-21 09:02
updated: 2026-12-21 09:48
---

# Reference matrix and bandwidth headroom for mainstream sort classes

Measure the strongest references (vqsort, x86-simd-sort, IPS4o, IPS2Ra, pdqsort, std::sort, LSD radix) on uniform u32/u64/kv/record classes at 1 and 4 threads on one Linux host, and compare each best time with a measured memory-traffic floor. Classes whose best reference is >=1.5x above its floor are where a new mechanism could clear 1.3x; classes within 1.3x of the floor are closed by arithmetic. Then screen one new mechanism in the class with the most headroom. Drop the mechanism if a cheap kill test misses 1.3x against the best reference.

- 2026-12-21 09:48 UTC: run 2026-12-21-mainstream-headroom closed: idea 19 failed attribution gate (1.01-1.12x); msd_tag64 kv reference 1.48-1.57x vs libraries; push blocked by session proxy
