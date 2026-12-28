---
title: Full-line streaming scatter vs prefetched gather for record materialization on an AVX-512 Linux host, with IPS4o/IPS2Ra references
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-spr-4vcpu
branch: agent/claude/avx512-record-scatter
claimed: 2026-12-28 09:04
updated: 2026-12-28 09:04
idea: 18. Scatter full records to their ranks with posted line stores
---

# Full-line streaming scatter vs prefetched gather for record materialization on an AVX-512 Linux host, with IPS4o/IPS2Ra references

Hypothesis: materializing sorted 64/128-byte records by reading sources sequentially and writing each full line to its final rank with non-temporal or MOVDIR64B stores beats the brief's best prefetched gather by >=1.3x on the materialization phase, because full-line streaming writes are posted (no read latency, no RFO) while gathers wait on random reads. Kill test: fixed random permutation, 2^20 x 128B and 2^21 x 64B rows, gather+prefetch+NT vs inverse-permutation scatter (inverse cost charged). Drop if <1.3x. Also measure the never-measured IPS4o/IPS2Ra references for the records contract on this host.
