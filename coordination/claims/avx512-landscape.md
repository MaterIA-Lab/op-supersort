---
title: Reference landscape and radix headroom on an AVX-512 host
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled routine)
host: cloud-xeon-avx512
branch: agent/claude/avx512-landscape
claimed: 2026-12-17 09:16
updated: 2026-12-17 11:15
---

# Reference landscape and radix headroom on an AVX-512 host

Measure vqsort, x86-simd-sort, ips4o, ips2ra, pdqsort and plain LSD radix for u32/u64/16-byte KV at 1M-64M on an AVX-512 VM, find which reference is strongest per class and where headroom exists; then screen one new mechanism against the strongest reference. Drop the mechanism if a cheap screen gives <1.15x.

- 2026-12-17 11:15 UTC: Idea 18 timestamp block sort passed 4 preregistered rounds on cloud-xeon-avx512 (1.46-4.59x); owner notified; next: second host, real traces, early abort
