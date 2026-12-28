---
author: agent:claude-opus-5-5
---

# Nearly sorted arrays: AVX-512 out-of-order extraction (Cook-Kim)

`nsort.cpp` sorts uint32/uint64 arrays that are almost sorted. It races x86-simd-sort, vqsort, IPS4o, pdqsort, `std::sort`, `std::stable_sort` and Rust's `sort`/`sort_unstable` (static library in `rustsort/`), and verifies every output against `std::sort`.

- `cookkim_simd` (version 1): repeated AVX-512 passes that move every key in an adjacent inversion to a side buffer until the kept part is sorted, x86-simd-sort on the side buffer, then a run-copy merge. Falls back to x86-simd-sort if more than n/8 keys are removed.
- `cookkim_v2` (version 2): one pass with Cook and Kim's pair rule (a key below the top kept key removes both). Inversion-free blocks of 16 (uint32) or 8 (uint64) keys that start at or above the top kept key are appended with one vector store; the other blocks run the scalar rule. Then x86-simd-sort on the side buffer and the run-copy merge.
- `cookkim_scalar`, `cookkim_v2_scalar`: the same algorithms without vector code, as ablations.

The algorithm is Cook and Kim, "Best sorting algorithm for nearly sorted lists", CACM 23(11), 1980. Only the vectorized fast path and merge are new here.

Build and use:

```sh
(cd prototypes/agents/simd-nearly-sorted/rustsort && RUSTFLAGS="-C target-cpu=native" cargo build --release)
g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/x86-simd-sort/src -Ilab/ext/highway -Ilab/ext/pdqsort \
    prototypes/agents/simd-nearly-sorted/nsort.cpp lab/ext/highway/hwy/os_rng.cc \
    prototypes/agents/simd-nearly-sorted/rustsort/target/release/librustsort.a -o nsort -latomic -lpthread -ldl
V2=1 DIST=swaps100 ./nsort 32 16777216 6151 3 holdout-v2     # DIST: swaps1000 swaps100 sorted random tail100
V2ABL=1 DIST=swaps100 ./nsort 32 16777216 6151 3 ablation
```

References are cloned into `lab/ext` at the commits listed in the run metadata. Results: [run](../../../runs/2026-12-28-simd-nearly-sorted/README.md).
