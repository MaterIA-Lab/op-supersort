---
author: agent:claude-opus-5-5
---

# Protocol: AVX-512 reference frontier and composite KV references

Declared 2026-12-23 at 09:10–09:40 UTC, before any matrix cell was measured. The KV composite part (section 3) was declared at 09:30 UTC, before either composite was compiled or timed.

## 1. Host

`cloud-spr-4vcpu`: a Firecracker microVM (kernel `6.18.44-fc`) with 4 vCPUs of an Intel Xeon reported as `@ 2.30GHz` (family 6, reported model 167, which the hypervisor may mask; AMX-capable, so Sapphire Rapids generation or later; AVX-512 F/BW/VL/VBMI2/BITALG/VPOPCNTDQ/FP16 and AMX), 1 thread per core, 15 GiB RAM, THP `madvise`, Ubuntu 24.04.5, GCC 13.3.0 `-O3 -march=native -std=c++20`. See `notes/hardware.md`.

## 2. Reference frontier matrix

- **Types:** `u32`, `u64` (in-place array) and `kv` = 16-byte AoS records `{u64 key, u64 value}` sorted by key, unstable.
- **Distributions:** `uniform` (SplitMix64), `dense16` (keys < 65,536), `almost` (sorted with 1% of positions overwritten by random keys), `fewdist` (256 distinct spread keys; 1 thread only).
- **Sizes:** 1 thread at 2^16, 2^20 and 2^24. 4 threads at 2^20, 2^24 and 2^26 (`kv` stops at 2^24).
- **Seeds:** 104729 on every cell, plus 130363 on the uniform cells.
- **References, 1 thread (pinned to vCPU 2):** `std::sort`, Highway vqsort (`a3f6f68f`), x86-simd-sort (`6e059b14`, AVX-512 static), IPS4o (`1ceaeda6`), IPS2Ra (`dc3ddd51`), a plain 8-bit LSD radix, and a copy-out/copy-back probe (`memcpy`). For `kv`, vqsort sorts `hwy::K64V64` and x86-simd-sort sorts split key and value arrays (`xss_soa`). Both layout conversions are timed.
- **References, 4 threads:** IPS4o and IPS2Ra parallel, libstdc++ parallel mode `__gnu_parallel::sort`, x86-simd-sort built with `XSS_USE_OPENMP` (`OMP_NUM_THREADS=4`), and single-thread vqsort as a marker.
- **Timing:** for each repetition, copy the pristine input into the work array, then write a 768 MiB eviction sweep, then time the complete call. Any scratch allocation and release inside a method is timed. There is 1 warm-up, then 5 measured repetitions with the method order rotated. The median is reported.
- **Verification:** every timed output is checked outside the timer. `u32`/`u64` outputs are compared byte-for-byte with `std::sort`. For `kv`, every key is compared with the sorted key column, and the sum of a 64-bit hash of every `(key, value)` pair must be unchanged (multiset check).

## 3. KV composite references (`kvtag.hpp`)

These are compositions of known techniques. They are **references**, not candidates for a finding (GOAL: combinations of known algorithms do not count).

- `tag_gather`: a min/max pass, then u64 tags `((key-min) >> s) << ib | row`. Sort them with x86-simd-sort, gather records with a 32-row software prefetch into scratch, repair equal-prefix runs exactly, and copy back.
- `msd_tag`: a min/max pass, then a 65,536-bin histogram of the normalized key and an equi-depth lookup table for buckets of about 32 Ki records (512 KiB). One scatter pass moves whole records into scratch. For each bucket, build bucket-relative prefix and local-index tags, sort them with x86-simd-sort while the bucket is cache-resident, gather directly into the caller array and repair equal-prefix runs.
- **Development seeds:** 271 and 1601 only. **Evaluation seeds (fresh):** 524287 and 6700417. The `kv` class uses 1 thread pinned to vCPU 2, 2^20 and 2^24 records, `uniform` as the primary class, and `dense16`, `almost` and `fewdist` as controls. The method set is `xss_soa`, `ips2ra`, `ips4o`, `vqsort`, `tag_gather` and `msd_tag`, with 7 measured repetitions.
- **Gate (reference correction, not a finding):** `msd_tag` time ≤ 0.77 × the fastest library reference on both fresh uniform seeds at 2^24. If it passes, the composite becomes the KV control that future candidates must beat. If it fails, record the cause.
