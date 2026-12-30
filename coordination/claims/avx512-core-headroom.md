---
title: AVX-512 core-class references and headroom on a cloud Sapphire Rapids-class host
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled routine)
host: cloud-linux-xeon-avx512
branch: agent/claude/avx512-core-headroom
claimed: 2026-12-25 09:03
updated: 2026-12-25 10:19
idea: 20. Core-class headroom on AVX-512 (new)
---

# AVX-512 core-class references and headroom on a cloud Sapphire Rapids-class host

Pin vqsort, x86-simd-sort (AVX-512), ips4o/ips2ra, std::sort and a plain LSD radix on uint32/uint64 random keys and 128-byte records on this host; measure DRAM bandwidth and compute a pass-count lower bound. Kill test for any candidate mechanism: best-reference/bound ratio must leave >=1.3x room, else record the wall and stop.

- 2026-12-25 09:22 UTC: idea 20 diagnostic done; idea 21 sort/gather overlap failed

- 2026-12-25 10:19 UTC: uint64-key narrow-tag argsort promising (1.32-1.49x vs all refs, 6/6 fresh cells, one host); needs second host
