---
author: agent:claude-opus-5-5
---

# AVX-512 reference frontier harness

Benchmark harness used in [runs/2026-12-23-avx512-frontier](../../../runs/2026-12-23-avx512-frontier/README.md).

- `bench.cpp`: one binary for `u32`, `u64` and `kv` (`{u64 key, u64 value}` AoS). It copies the input, runs an eviction sweep, times one call, verifies the output, rotates the method order and prints `RESULT` lines with raw samples.
- `lsd.hpp`: a plain 8-bit LSD radix that skips trivial passes. It has no write-combining buffers, so it is a weak radix reference; see the run.
- `kvtag.hpp`: KV composites `tag_gather` (global prefix plus index tags, prefetched gather and exact tie repair) and `msd_tag` (one equi-depth bucket scatter, then in-cache tag sort and gather per bucket). `KV_PHASES=1` prints phase times. `KV_HUGE=1` asks for transparent huge pages on scratch, and `KV_PREFAULT=1` touches scratch before the scatter.
- `matrix.sh t1|t4` and `kvt4.sh`: the preregistered matrices. `summarize.py`: medians per cell and the margin of the best method.
- `pf.cpp` (page first-touch cost), `scat.cpp` (histogram and scatter cost by bucket count), `leaf.cpp` (x86-simd-sort cost by block size) and `ra.cpp` (IPS2Ra/IPS4o reused sorter objects): host probes.

## Build

References were pinned to Highway `a3f6f68fcc368e5e3025ca25805eabda9d8a456f` (built with CMake, `HWY_ENABLE_CONTRIB=ON`, `-march=native`), x86-simd-sort `6e059b14975df2e3c74260ec905167a1be5a34ca`, IPS4o `1ceaeda624fb098b0be499a26412af1654cdc8e6` and IPS2Ra `dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6`. IPS4o needs oneTBB headers (`libtbb-dev` 2021.11).

```sh
D=path/to/deps
g++ -O3 -march=native -std=c++20 -fopenmp -DNDEBUG -I$D/highway -I$D/x86-simd-sort/src \
  -I$D/ips4o/include -I$D/ips2ra/include bench.cpp -o bench_t1 \
  $D/highway/build/libhwy_contrib.a $D/highway/build/libhwy.a -ltbb -latomic -lpthread
# 4-thread binary: add -DXSS_USE_OPENMP and name it bench_t4
taskset -c 2 ./bench_t1 u32 uniform 16777216 1 104729 5
```
