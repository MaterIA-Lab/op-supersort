---
title: AVX-512 host references for large uint32/uint64 key sorting, then a pass-reducing candidate
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-spr-4vcpu
branch: agent/claude/avx512-key-references
claimed: 2026-12-28 09:26
updated: 2026-12-28 09:26
idea: 20. (to be registered after the reference pass)
---

# AVX-512 host references for large uint32/uint64 key sorting, then a pass-reducing candidate

Reference-first: measure x86-simd-sort AVX-512, vqsort (Highway static), IPS4o, IPS2Ra, LSD radix (8- and 11-bit digits) and an MSD+in-cache hybrid on uniform uint32/uint64 at 2^24 and 2^26 keys, single thread, flushed. Then register a candidate only if a mechanism can remove a DRAM pass from the best reference; drop if its pass-count bound is below 1.3x.
