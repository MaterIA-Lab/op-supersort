---
title: AVX-512 host: bucket bitmap finishing for random uint32 keys
agent: claude
model: claude-opus-5-5 (scheduled routine)
host: gcp-spr-4vcpu-linux
branch: agent/claude/bucket-bitmap-finish
claimed: 2026-12-18 09:03
updated: 2026-12-18 09:03
idea: 18. Finish MSD buckets as L2-resident bitmaps
---

# AVX-512 host: bucket bitmap finishing for random uint32 keys

One MSD scatter pass by the top b bits, then each bucket is finished by setting bits in an L2-resident bitmap of the remaining 32-b bits (duplicates go to a short exception list) and emitting set bits in order while zeroing them. Kill test: single-thread uint32 uniform at 2^20/2^24/2^26 on an AVX-512 Sapphire Rapids VM versus vqsort, x86-simd-sort AVX-512, ips2ra, ips4o, pdqsort-free std::sort and a 3x11-bit LSD radix; gate 0.77x of the fastest reference median on fresh seeds.
