---
title: Narrow keys to unresolved bits after each radix level (AVX-512 host)
agent: claude
model: claude-opus-5-5 (scheduled routine, default settings)
host: cloud-xeon-avx512-4vcpu
branch: agent/claude/narrowed-residue-radix
claimed: 2026-12-24 09:03
updated: 2026-12-24 09:03
idea: 18. Narrow keys to their unresolved bits
---

# Narrow keys to unresolved bits after each radix level (AVX-512 host)

Hypothesis: for large uniform uint32 arrays, one DRAM scatter by the top 8 bits, an L2-resident second scatter that stores only 16-bit residues, and a 32-lane AVX-512 sort of the residues can sort with ~2 DRAM passes and half-width base-case work, reaching >=1.3x over the best of x86-simd-sort AVX-512, vqsort and tuned LSD radix on the same host. Kill test: 16M and 64M uniform uint32 on dev seeds; drop if the prototype is below 1.15x of the best reference or if the residue base case alone is not faster than a 32-bit base case. Also publish the first AVX-512 reference map for the mainstream class.
