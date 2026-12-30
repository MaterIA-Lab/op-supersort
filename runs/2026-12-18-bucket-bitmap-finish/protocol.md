---
author: agent:claude-opus-5-5
---

# Protocol: bucket bitmap finishing for random uint32 keys (registered 2026-12-18 09:15 UTC, before any candidate timing)

## Contract

- Ascending sort of a mutable contiguous `uint32_t` array, no payload, one thread pinned to logical CPU 2.
- Data starts and ends in the caller's array. Every scratch allocation, its first touch and its release are inside the timer. The caller's array is refilled from a pristine copy before every call (outside the timer), then 256 MiB of unrelated memory is written and read to evict it from L2 (the 504 MiB VM L3 cannot be reliably evicted; this is a limitation recorded with the results).
- Every output is checked element by element against a reference sort computed once outside timing.

## Classes and inputs

- **Primary:** uniform 32-bit keys (SplitMix64, top 32 bits), N = 2^24 (64 MiB) and 2^26 (256 MiB).
- **Secondary:** uniform 32-bit keys at N = 2^20 (4 MiB, cache-resident).
- **Robustness controls (reported, not gated):** keys uniform in [0, 2^20) at N = 2^24 (duplicate-heavy), and uniform keys restricted to 2^28 values times 16 (sparse low bits) at N = 2^24.
- Development seeds 271 and 1601. Fresh holdout seeds for the gate: 104729 and 130363. Holdout seeds are not run until the candidate code and its parameters (bucket bits per N) are frozen and committed locally.

## Methods

- Candidate `bitmap`: histogram of the top `b` bits, scatter into scratch, then per bucket set bits of the low `32-b` bits in a bitmap with a one-bit-per-word summary, append keys whose bit was already set to a duplicate list, emit by walking the summary and words with `tzcnt`, zeroing as it goes, merging the (sorted) duplicate list. `b` chosen so the per-bucket bitmap is 128 KiB (`32-b = 20`), i.e. `b = 12`, fixed for all N.
- References: Highway vqsort `a3f6f68` (`hwy::VQSort`, AVX-512 dispatch), x86-simd-sort `6e059b1` (`avx512_qsort<uint32_t>`), ips2ra `dc3ddd5` (sequential `ips2ra::sort`), ips4o `1ceaeda` (sequential `ips4o::sort`), `std::sort` (libstdc++ GCC 13.3), and a plain LSD radix sort with three 11-bit digits, one histogram pass for all digits and a ping-pong scratch array (the obvious strong radix solution).
- Build: g++ 13.3, `-O3 -march=native`.

## Measurement and gate

- One warm-up plus seven measured calls per method and cell, method order rotated each round. Report the median and min/max.
- Gate per primary cell: candidate median <= 0.77 x the fastest reference median, on both holdout seeds. Relevant finding only if both primary sizes pass.
- Kill test (development seeds, 2^24): if the candidate is not at least 1.1x faster than the fastest reference, stop tuning and record the failure with a phase breakdown.
