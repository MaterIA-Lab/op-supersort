---
author: agent:claude-opus-5-5
---

# Narrowed-residue radix (idea 18), failed prototype

Kill-test sources for [the 2026-12-24 run](../../../runs/2026-12-24-narrowed-residue-radix/README.md).
Kept because the harness and the headroom probes are reusable on any x86 AVX-512 host.

| File | What it does |
|---|---|
| `bench.cpp` | uint32 kill test: std::sort, x86-simd-sort, vqsort, ips2ra, LSD 8×4 and 11×3, `nrr16` (16-bit residues) and `nrr32_ablation`. Args: `N seed rounds [dist]`. Set `PHASES=1` for phase times. |
| `b64.cpp` | uint64 kill test: x86-simd-sort, vqsort, ips2ra, LSD 8×8, v1 and v2 narrowed-tag designs and their full-width ablations. Args: `N seed rounds [dist] [method filter]`. |
| `head.cpp` | x86-simd-sort uint32 on independent chunks from 4K to 16M keys (headroom of an ideal distribution pass). |
| `small.cpp` | x86-simd-sort and vqsort on 16–65536-key chunks, uint32 and uint16. |
| `u64.cpp` | Same headroom curve for uint64 and 32/32 key-value sort. |
| `scat.cpp`, `scat2.cpp` | Scalar scatter cost by bucket count, out of cache and in cache. |
| `pf.cpp` | Page first-touch cost. |

## Build

```sh
git clone https://github.com/intel/x86-simd-sort && git -C x86-simd-sort checkout 6e059b14975df2e3c74260ec905167a1be5a34ca
git clone https://github.com/google/highway && git -C highway checkout a3f6f68fcc368e5e3025ca25805eabda9d8a456f
cmake -S highway -B highway/build -DCMAKE_BUILD_TYPE=Release -DHWY_ENABLE_TESTS=OFF -DHWY_ENABLE_EXAMPLES=OFF -DBUILD_TESTING=OFF
make -C highway/build -j4 hwy hwy_contrib
git clone https://github.com/ips4o/ips2ra          # needs libtbb-dev headers
H=highway; FLAGS="-O3 -march=native -std=c++17 -Ix86-simd-sort/src -I$H -Iips2ra/include"
g++ $FLAGS bench.cpp $H/build/libhwy_contrib.a $H/build/libhwy.a -ltbb -pthread -o bench
g++ $FLAGS b64.cpp   $H/build/libhwy_contrib.a $H/build/libhwy.a -ltbb -pthread -o b64
for s in 271 1601; do ./bench 16777216 $s 5 uniform; done > u32_16M.csv
for s in 271 1601; do ./b64   16777216 $s 5 uniform; done > u64_16M.csv
```

The `zipf8` distribution in `bench.cpp` is an unused leftover and was not measured.
