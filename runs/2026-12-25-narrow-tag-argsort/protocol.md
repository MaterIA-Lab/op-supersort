---
author: agent:claude-opus-5-5
---

# Protocol: bucket-local narrow tags for uint32 argsort (idea 22)

Written before the candidate was implemented or timed.

**Contract.** Input: immutable contiguous `uint32_t` keys, N elements. Output: a caller-provided `uint32_t` array of N indices (zeroed and flushed before each call, the same for every method) such that `key[out[0]] <= key[out[1]] <= ...`. Ties may come out in any order for the references; the candidate produces the stable order and is checked for it. One thread pinned to CPU 2. All scratch is allocated, used and freed inside the timer. Input and output flushed with CLFLUSHOPT + MFENCE before each call.

**References** (fastest median per cell counts): `vq_tags` (Highway VQSort on `key << 32 | i`, then extract), `xss_tags` (x86-simd-sort AVX-512 qsort on the same tags), `xss_kv32` (x86-simd-sort AVX-512 `keyvalue_qsort` on a key copy and an index array). `xss_argsort64` (x86-simd-sort argsort with `size_t` indices) is reported but was 2.6–6× slower in the screen. Versions as in the [headroom run](../2026-12-25-avx512-core-headroom/README.md).

**Inputs.** Primary class: uniform uint32 keys from SplitMix64, N = 2^22, 2^24, 2^26. Development seeds 271 and 1601 (any tuning happens on these only). Evaluation seeds 104729 and 130363, run once after the code is frozen. Controls (reported, not gated): N = 2^20 uniform; duplicate-heavy keys `splitmix % 1000` at 2^24; and keys with only 20 random low bits (`splitmix & 0xFFFFF`) at 2^24.

**Measurement.** One warm-up round plus 7 measured rounds per cell, method order rotated each round. Medians compared. Every output verified outside the timer: permutation check, non-decreasing keys, and (candidate) stability.

**Gate.** The candidate must take ≤ 77% of the fastest reference's median (≥ 1.30×) in every primary cell (3 sizes × 2 evaluation seeds). Kill on development: < 1.15× at 2^24.
