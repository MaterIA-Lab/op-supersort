---
author: agent:claude-opus-5-5
---

# Protocol: bucket-local narrow tags for uint64-key argsort (idea 22, second key type)

Written after development on seeds 271 and 1601 only, before any evaluation seed was run for this key type. Code frozen at the commit that adds this file.

**Contract.** Input: immutable contiguous `uint64_t` keys, N elements. Output: caller-provided `uint32_t` array of N indices with `key[out[0]] <= key[out[1]] <= ...` (ties in any order). One thread pinned to CPU 2; all scratch allocated, used and freed inside the timer (huge-page scratch for every method); input and output flushed with CLFLUSHOPT + MFENCE before each call.

**Library references:** `vq_k64v64` (Highway VQSort on `K64V64` key-value pairs), `xss_kv64` (x86-simd-sort AVX-512 `keyvalue_qsort` on a key copy and a uint64 index array), `xss_argsort64` (x86-simd-sort AVX-512 `argsort`, size_t indices). Conversions to uint32 output are charged.

**Composition references (ablations):** `msd_wide64` and `msd_wide64_xss`: the candidate's exact min/max, histogram and write-combining scatter of 16-byte `(key − min, i)` pairs, then each bucket sorted as 128-bit key-value pairs, by VQSort `K64V64` or by x86-simd-sort `keyvalue_qsort` respectively.

**Candidate:** `nta64`: same scatter, then per bucket 64-bit tags `remainder << L | local position` sorted by VQSort. Digit bits `DB = min(14, max(floor(log2(N/2048)), significant bits − 52))`.

**Inputs.** Primary: uniform uint64 keys from SplitMix64, N = 2^22, 2^24, 2^26, evaluation seeds 104729 and 130363. Controls (seed 104729, not gated): N = 2^20 uniform; N = 2^24 with keys `% 1000`; N = 2^24 with 40 random low bits.

**Measurement.** One warm-up plus 7 measured rounds per cell, rotated method order, medians. Every output checked as a permutation with non-decreasing keys.

**Decision.**
- *Gate for a relevant finding:* `nta64` ≥ 1.30× against the fastest median of **all** references, libraries and compositions, in every one of the six primary cells.
- *Report to the owner* if it is ≥ 1.50× against the fastest library and ≥ 1.30× against the compositions in every primary cell (the mechanism, not the composition, must carry the result).

## Validation addendum (written after the evaluation, before running it)

Two further fresh seeds, 7919 and 15485863, at N = 2^22 and 2^24 (the two sizes with the smallest margins), same binary, methods, rounds and decision rule. Reported in full whatever the outcome.
