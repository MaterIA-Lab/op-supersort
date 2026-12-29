---
author: agent:claude-opus-5-5
---

# Batched lane sort (idea 4a)

Sort many short `uint32_t` rows at once by putting one row in each of the 16 lanes of an AVX-512 register and applying a sorting network *between* registers.

| File | Content |
|---|---|
| `gen_networks.py` | Generates and checks Batcher odd-even merge networks (8–64), versions with prefetch slots spread over the comparators, and truncated networks for widths 8, 16, …, 64. Writes `networks.h`. |
| `lane_sort.h` | Fixed-length rows (`n` = 16, 32, 64): `sort_fixed_ipf<n>` (candidate), plus earlier variants (`sort_fixed`, `sort_fixed_pf`, `sort_fixed64_v2_pf`). |
| `lane_sort_var.h` | Variable-length CSR rows: `sort_rows_stream8` (candidate, eight width classes, memory order), plus `sort_rows_stream` and `sort_rows` (three classes). |
| `bench.cpp`, `run_holdout.sh`, `analyze.py` | Fixed-length benchmark, registered holdout driver and summary. `THREADS=k` runs the multithread diagnostic. |
| `bench_var.cpp`, `run_holdout_var.sh`, `analyze_var.py` | Variable-length benchmark, holdout driver and summary. |
| `lane_sort64.h`, `bench64.cpp`, `bench_kv.cpp`, `run_holdout64.sh`, `run_holdout_kv.sh`, `analyze64.py`, `analyze_kv.py` | 64-bit rows (8 rows per zmm) and key-value rows packed into 64-bit lanes inside the transpose. |

## How it works

1. Load 16 rows of 16 keys (16 zmm loads) and transpose the 16×16 block with 64 shuffles: register `i` now holds key `i` of all 16 rows.
2. Each comparator `(i, j)` of the network is `v[i] = min(v[i], v[j]); v[j] = max(...)`: two instructions sort that position pair in 16 rows. No intra-register shuffles or blends are needed.
3. Transpose back and store. For `n = 32` and `n = 64`, two or four blocks per row are used.
4. Prefetches for the next group of rows are issued *between* comparators (one per cache line, spread evenly), so DRAM reads overlap the network instead of arriving in a burst.
5. Variable lengths: masked loads pad each row with `UINT32_MAX`; comparators that only touch pad wires are deleted (a valid truncated network); rows are binned into eight width classes in address order and sorted 16 at a time.

## Build and run

```sh
# deps: x86-simd-sort 6e059b14975df2e3c74260ec905167a1be5a34ca (headers), Highway a3f6f68fcc368e5e3025ca25805eabda9d8a456f built with contrib
python3 gen_networks.py
H=path/to/highway; X=path/to/x86-simd-sort
g++ -O3 -march=native -std=c++20 -I$X/src -I$H bench.cpp $H/build/libhwy_contrib.a $H/build/libhwy.a -o bench
g++ -O3 -march=native -std=c++20 -I$X/src -I$H bench_var.cpp $H/build/libhwy_contrib.a $H/build/libhwy.a -o bench_var
./bench <n> <bytes> <seed> <rounds> <cpu> <keybits>        # env: PF_HINT, PF_BYTES, THREADS
./bench_var <u64|geo16|r16|deg|cK|rK> <bytes> <seed> <rounds> <cpu>   # env: PF_HINT, PF_BYTES, PF_ROWS, INS_MAX
./run_holdout.sh ./bench out.txt && python3 analyze.py out.txt
./run_holdout_var.sh ./bench_var outv.txt && python3 analyze_var.py outv.txt
```

Requires AVX-512F. Every benchmark call is verified against `std::sort` per row.

## Limits

- `uint32` keys only (signed and float keys need a bias or `min_ps`/`max_ps`; not implemented). No payloads.
- `n = 64` spills registers; the attempted spill-free split (`sort16_segments64`) was slower.
- GCC 13 generated better code than clang 18 for the `n = 32` kernel; clang was better for `n = 16` in cache.
