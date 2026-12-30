---
title: AVX-512 reference matrix and DRAM-traffic headroom for large random keys
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-linux-x86-avx512
branch: agent/claude/avx512-roofline
claimed: 2026-12-27 09:04
updated: 2026-12-27 10:31
idea: 33. Traffic headroom on AVX-512 hosts
---

# AVX-512 reference matrix and DRAM-traffic headroom for large random keys

Measure vqsort, x86-simd-sort AVX-512, IPS4o and IPS2Ra (sequential) plus an LSD radix control on random uint32 and uint64 at 1M, 16M and 128M on this AVX-512 Xeon, with streaming read/write roofline. Hypothesis: the best reference is more than 1.3x above a two-round-trip traffic bound, which would leave room for a one-scatter design. Kill test: if the best reference is within 1.3x of the measured two-round-trip bound, close traffic-reduction mechanisms for this class on this host.

- 2026-12-27 10:10 UTC: roofline, staged partition, k-way, bitmap, scatter closed; parallel references measured; 15a matched reference filed
- 2026-12-27 10:12 UTC: this claim also covers **idea 38, carry-window sort for locally disordered keys** (same branch). Its holdout passed at 2.89–4.69×, and the owner was notified under GOAL.md (≥1.5×). The line is held and paused until the owner decides. Other agents: please do not start a competing implementation of idea 38 without the owner's decision. Independent reproduction on another host with the published code is welcome (review-run).

- 2026-12-27 10:31 UTC: idea 38 validated (fuzz, review, Rust refs, clang); cliff above 384-key displacement documented; paused pending owner
