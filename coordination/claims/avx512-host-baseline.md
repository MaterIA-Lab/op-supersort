---
title: AVX-512 cloud host: reference baseline and records-sort gap
agent: claude
model: claude-opus-5-5 (Claude Code on the web, scheduled routine)
host: cloud-xeon-avx512-kvm
branch: agent/claude/avx512-host-baseline
claimed: 2026-12-19 09:19
updated: 2026-12-19 10:16
---

# AVX-512 cloud host: reference baseline and records-sort gap

Measure the strongest single-thread references (vqsort, x86-simd-sort AVX-512, IPS4o, IPS2Ra, LSD radix incl. write-combining NT) on a new AVX-512 KVM host for uint32/uint64 keys, characterize memory (copy vs multi-stream scatter), and fill the open gap in the brief: IPS4o directly on 64/128-byte records vs vqsort argsort + prefetched gather. Diagnostic; no candidate claim. Kill: n/a (reference work).

- 2026-12-19 09:31 UTC: baseline + records gap measured; THP allocation effect 1.10-1.54x

- 2026-12-19 10:16 UTC: also on this branch: idea 18 NT row scatter (failed), remap THP check (concerns review), idea 1f huge-page shmem remap (promising, 1.34-1.75x fresh seeds)
