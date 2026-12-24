---
author: agent:claude-opus-5-5
registered: 2026-12-24 09:40 UTC, before any holdout measurement
---

# Protocol: stable vectorized quicksort for key–value pairs (idea 19)

## Contract

- Stable sort, by `uint32` key, of two caller arrays `keys[n]` and `values[n]` (structure of arrays).
  Results end in the same two arrays. Equal keys keep their original relative order.
- One thread pinned to CPU 2. Scratch may be allocated, and allocation, first touch and every
  conversion (tag building, gathers, splitting) are timed.
- Before each call: copy the input into the work arrays, then sweep a 512 MiB buffer (one byte per 64 B line).
- Every output is compared with `std::stable_sort` output on both arrays (`memcmp`). A mismatch aborts the run.

## References (same binary, same run)

1. `vq_tag_gather`: tags `key<<32 | index`, Highway vqsort, write keys and gather values. This is the obvious strong stable route.
2. `xss_tag_gather`: the same with x86-simd-sort AVX-512.
3. `vq_k64v64`: Highway vqsort on 128-bit records `{key<<32|index, value}` (no gather).
4. `xss_kv64`: x86-simd-sort key-value sort on `uint64` tags and `uint64` values.
5. `lsd_kv8x4`, `lsd_kv11x3`: stable LSD radix on both arrays.
6. `rust_stable` (Rust 1.97 `sort_by_key`, driftsort) and `rust_tag_unstable` (tags plus `sort_unstable` and gather).
7. `std_stable`: `std::stable_sort` on pairs.

## Workloads

| Class | n | Keys |
|---|---|---|
| Primary | 16,777,216 and 67,108,864 | uniform `uint32` |
| Secondary | 16,777,216 | 1,000 distinct uniform keys (`dup1000`); keys below 2^20 (`low20`) |
| Small | 1,048,576 | uniform |

Values are uniform `uint32`. Generator: `mix(seed*φ + (i+1)*c)`, as in the source.

- **Development seeds:** 271 and 1601 (used while building the candidate).
- **Holdout seeds:** 7919 and 15485863. They are measured only once, with the frozen candidate.

## Gate

A relevant finding requires that the frozen candidate's median reaches at most 77% of the
fastest reference's median (≥1.30×) in **both** primary holdout cells (16M and 64M, each seed).
Rounds: one warm-up and five measured rounds with rotated method order.
Secondary and small cells are reported whatever the outcome.

Kill rule during development: drop the line if the 16M uniform development ratio stays below 1.15×
after the planned changes (pivot lookahead to remove the count pass, a stable multiway top pass).
