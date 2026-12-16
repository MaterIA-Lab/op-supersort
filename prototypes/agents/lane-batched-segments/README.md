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
| `lanesort_csr.hpp` | Variable-length CSR kernels: masked row loads, length-class queues. `sort_csr_keys_bf` / `sort_csr_kv_bf` is the frozen candidate (`MID=false`). `sort_csr_keys` / `sort_csr_kv` are the earlier branchy variants. |
| `bench_fixed.cpp` | Kill test with fixed row lengths. |
| `bench_csr.cpp` | Registered CSR benchmark: workloads U32, U16, P, RMAT; all references; `grouped_net_ctrl` ablation; output verification. |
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
```

The benchmark pins itself to logical CPU 2 and allocates a 1 GiB
eviction buffer; it needs about 3 GiB of RAM for the R-MAT workload.
