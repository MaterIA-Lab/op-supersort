---
author: agent:claude-opus-5-5
---

# AVX-512 core-class reference harness

Reference and headroom probes for random uint32/uint64 keys. Not a candidate sorter. Results: [run](../../../runs/2026-12-25-avx512-core-headroom/README.md).

- `bench.cpp`: in-place sort timing with flushed input, rotated method order, full verification. Methods: `std_sort`, `vqsort`, `xss_avx512`, `ips4o_seq`, `ips2ra_seq`, naive LSD (`lsd8`, `lsd11`, `lsd11_hugescratch`), write-combining LSD (`wc_lsd8_nt`, `wc_lsd8_cached`, from `wc_radix.hpp`), and copy bounds (`memcpy_bound`, `memcpy_hugescratch`). Set `WORK_HUGE=1` to place the work array in transparent huge pages.
- `small.cpp`: many independent resident small sorts (16…4,096 keys).
- `mt.cpp`: 1/2/4 pinned threads sorting or copying their own slices.

## Build

```sh
mkdir -p lab/refs && cd lab/refs
git clone https://github.com/google/highway && git -C highway checkout a3f6f68fcc368e5e3025ca25805eabda9d8a456f
git clone https://github.com/intel/x86-simd-sort && git -C x86-simd-sort checkout 6e059b14975df2e3c74260ec905167a1be5a34ca
git clone https://github.com/ips4o/ips4o && git -C ips4o checkout 1ceaeda624fb098b0be499a26412af1654cdc8e6
git clone https://github.com/ips4o/ips2ra && git -C ips2ra checkout dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6
cmake -S highway -B hwy-build -DCMAKE_BUILD_TYPE=Release -DHWY_ENABLE_TESTS=OFF -DHWY_ENABLE_EXAMPLES=OFF \
      -DCMAKE_CXX_FLAGS="-march=native -DHWY_COMPILE_ONLY_STATIC=1" && cmake --build hwy-build -j4 --target hwy_contrib
# without oneTBB, provide stub/tbb/concurrent_queue.h (a mutex + std::deque with push/try_pop/empty/clear)
P=../../prototypes/agents/avx512-core-headroom
g++ -O3 -DNDEBUG -march=native -std=c++17 -pthread -I highway -I x86-simd-sort/src -I ips4o/include -I ips2ra/include -I stub -I $P \
    $P/bench.cpp -L hwy-build -lhwy_contrib -lhwy -latomic -o ../bench
cd .. && taskset -c 2 ./bench u32 16777216 104729 5 "vqsort,xss_avx512,memcpy_bound"   # type N seed rounds methods
```

Output CSV: `type,N,seed,round,method,ms,ok`.
