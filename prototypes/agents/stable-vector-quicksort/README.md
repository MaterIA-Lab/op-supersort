---
author: agent:claude-opus-5-5
---

# Stable vectorized quicksort for key–value pairs (idea 19)

Benchmark and candidate for [the 2026-12-24 run](../../../runs/2026-12-24-stable-vector-quicksort/README.md).
`st.cpp` is the frozen source used for the holdout (md5 recorded in the run metadata).

## What is in `st.cpp`

| Name | What it is |
|---|---|
| `vsq3` (frozen candidate) | Stable 256-way top pass (range digit, write-combined streaming stores into scratch), then per bucket `vsq2::rec`. |
| `vsq2` (ablation) | Stable vector quicksort alone. Out-of-place two-way partition with `VPCOMPRESSD` on separate key and value streams, ping-pong between the caller arrays and scratch, an equal-key exit, and a narrowed 32-bit tag base case (≤256 rows). |
| `vsq`, `vsq4`, `vsq5` | Development variants: masked stores only, pivot lookahead, and a second in-cache radix pass. All were slower or no better and were not run on holdouts. |
| `vq_tag_gather`, `xss_tag_gather` | `key<<32 | index` tags, Highway vqsort or x86-simd-sort, gather values. |
| `vq_k64v64`, `xss_kv64` | 128-bit records or key–value sort carrying the value (no gather). |
| `lsd_kv8x4`, `lsd_kv11x3` | Plain stable LSD radix. |
| `lsd_wc8x4`, `lsd_wc11x3`, `lsd_wcp8x4` | Stable LSD radix with fused histograms and software write-combining (separate or joint key/value state). |
| `distinct_count` | Low-cardinality reference: hash ≤4096 distinct keys, remember row bucket ids, sort distinct keys, one write-combined stable scatter. |
| `rust_stable`, `rust_tag_unstable` | Rust 1.97 `sort_by_key` (driftsort) and tags with `sort_unstable` plus gather (`rs/`). |
| `std_stable` | `std::stable_sort` on pairs. |

## Build and run

```sh
# x86-simd-sort 6e059b1 and Highway a3f6f68f as in prototypes/agents/narrowed-residue-radix/README.md
(cd rs && RUSTFLAGS="-C target-cpu=native" cargo build --release)
H=highway; g++ -O3 -march=native -std=c++17 -Ix86-simd-sort/src -I$H st.cpp \
   $H/build/libhwy_contrib.a $H/build/libhwy.a rs/target/release/librsref.a -lpthread -ldl -o st
./st N seed rounds dist "method filters"     # dist: uniform dup1000 dup16 low20 sorted allsame
./holdout.sh && python3 analyze.py holdout_16M.csv holdout_64M.csv
```

Every call is checked against `std::stable_sort` on both arrays. The CSV columns are `dist,n,seed,round,method,ms,bit`.

## Limits

- `vsq3` uses a fixed pivot sample (15 equally spaced keys). There is no introsort-style guard against adversarial inputs, so worst-case behavior was not studied.
- Keys are unsigned 32-bit and values 32-bit. Other widths were not implemented.
