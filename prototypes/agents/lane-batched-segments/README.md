---
author: agent:claude-opus-5-5
---

# Lane-batched segmented sort (CSR rows)

Sorts every row of a CSR matrix in place by giving each AVX-512 lane
its own short row. Result and analysis:
[run 2026-12-16-lane-batched-segments](../../../runs/2026-12-16-lane-batched-segments/README.md).

| File | What it is |
|---|---|
| `lanesort.hpp` | Batcher network generator, 16×16 dword and 8×8 qword register transposes, fixed-length batch kernels (kill test). |
| `lanesort_net.hpp` | Batcher odd-even merge network generated at compile time (any size). |
| `lanesort_csr.hpp` | Variable-length CSR kernels: masked row loads, length-class queues. `sort_csr_keys_bf` / `sort_csr_kv_bf` is the frozen candidate (`MID=false`). `sort_csr_keys_pf` / `sort_csr_kv_pf` add a prefetch per queued row (post-holdout variant). `sort_csr_keys` / `sort_csr_kv` are the earlier branchy variants. |
| `lanesort_avx2.hpp` | AVX2 port (8 lanes, classes up to 16 entries). |
| `bench_fixed.cpp` | Kill test with fixed row lengths. |
| `bench_csr.cpp` | CSR benchmark: workloads U32, U16(S/R), P, RMAT, F8/F13/F16/F24, stencil products L2D_FT/L2D_HASH/L3D_FT/L3D_HASH/L2D9; all references including `grouped_net_ctrl`, `exact_scalarT_net`, `exact_scalar6_net_pf`, `vqsort_per_row_pf`, `xss_net_ymm8`; output verification; `THREADS`, `CPU_STRIDE`, `NOFLUSH`, `ROWS_DIV` environment switches. Builds for AVX-512 or, with `-march=x86-64-v3`, AVX2. |
| `run_holdout.sh` | The registered holdout invocation. |
| `test_csr.cpp` | Randomized edge-case correctness test. |

## Interface

```cpp
#include "lanesort_csr.hpp"
// row_ptr: nrows+1 offsets (any integer type), cols: column ids, distinct inside each row
lanesort::sort_csr_keys_bf(row_ptr, nrows, cols);
lanesort::sort_csr_kv_bf(row_ptr, nrows, cols, vals);   // vals: uint32 payload moved with its key
```

Requires AVX-512 F/BW/VL (tested on a Granite Rapids-class Xeon). Not
stable for equal keys. Rows longer than 32 use x86-simd-sort.

**When to use it.** On rows of random length the lane sorter was no
faster than grouping rows by exact length and prefetching them
(0.86-1.00× for keys). It pays off when rows share one length that
leaves a vector partly idle (8, 13, 24 entries: 1.3-3.6×), and not at
exactly 16. See the run for the numbers.

## Build and run

```sh
# references (pinned)
git clone https://github.com/google/highway.git && git -C highway checkout a3f6f68fcc368e5e3025ca25805eabda9d8a456f
git clone https://github.com/intel/x86-simd-sort.git && git -C x86-simd-sort checkout 6e059b14975df2e3c74260ec905167a1be5a34ca
cmake -S highway -B highway/build -DCMAKE_BUILD_TYPE=Release -DHWY_ENABLE_TESTS=OFF -DHWY_ENABLE_EXAMPLES=OFF -DCMAKE_CXX_FLAGS=-march=native
make -C highway/build -j4 hwy hwy_contrib

E=.   # directory holding highway/ and x86-simd-sort/
clang++ -O3 -march=native -std=c++20 -I$E/x86-simd-sort/src -I$E/highway bench_csr.cpp \
  $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a -o bench_csr
./run_holdout.sh ./bench_csr holdout.csv          # about 8 minutes on the 4-vCPU host
python ../../../runs/2026-12-16-lane-batched-segments/analyze.py holdout.csv

# single cell: workload seed kv rounds "method list"
./bench_csr U16 7919 1 7 "xss_net_direct vqsort_per_row grouped_net_ctrl lane_bf_pow2"

clang++ -O2 -march=native -std=c++20 -I$E/x86-simd-sort/src test_csr.cpp -o test_csr && ./test_csr

# AVX2-only build: Highway built with -march=x86-64-v3 -DHWY_COMPILE_ONLY_STATIC=1 in highway/build-avx2
clang++ -O3 -march=x86-64-v3 -DHWY_COMPILE_ONLY_STATIC=1 -std=c++20 -pthread -I$E/x86-simd-sort/src -I$E/highway \
  bench_csr.cpp $E/highway/build-avx2/libhwy_contrib.a $E/highway/build-avx2/libhwy.a -o bench_csr_avx2
```

The benchmark pins itself to logical CPU 2 and allocates a 1 GiB
eviction buffer; it needs about 3 GiB of RAM for the R-MAT workload.
