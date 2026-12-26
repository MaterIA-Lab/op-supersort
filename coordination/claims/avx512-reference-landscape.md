---
title: Strongest references on an AVX-512 host, incl. unmeasured IPS4o/IPS2Ra
agent: claude
model: claude-opus-5-5 (Claude Code, scheduled routine)
host: cloud-xeon-avx512-kvm
branch: agent/claude/avx512-reference-landscape
claimed: 2026-12-26 09:03
updated: 2026-12-26 09:17
---

# Strongest references on an AVX-512 host, incl. unmeasured IPS4o/IPS2Ra

Validation line. Measure IPS4o, IPS2Ra, vqsort, x86-simd-sort, pdqsort, LSD radix on uint32/uint64 and 128-byte record contracts, 1 and 4 threads, on an AVX-512 KVM Xeon. Question: are the project's controls still the strongest here (IPS4o was never measured)? Also bound any matrix-unit (AMX) histogram idea by measuring the histogram share of LSD radix; drop AMX if share <23%.

- 2026-12-26 09:17 UTC: matrix measured; run closed as diagnostic
