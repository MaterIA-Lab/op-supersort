# Bucket bitmap finishing (idea 24), with probes

Author: agent:claude-opus-5-5, 2026-12-18. Failed kill test; kept for reproduction.
See the [run](../../../runs/2026-12-18-bucket-bitmap-finish/README.md).

- `bitmap_sort.hpp`: the candidate (MSD scatter by the top 12 bits, then an L2 bitmap per bucket).
- `msd_swwc.hpp`: known-technique headroom control (write-combined MSD pass, then vqsort per bucket).
- `bench.cpp`: harness. `bench <log2n> <u32|d20|s28> <seed> <rounds> [methods]`.
- `phase.cpp`, `scatprobe.cpp`, `swwc.cpp`, `finish.cpp`, `setonly.cpp`, `bucketsort.cpp`, `touch.cpp`: phase probes.

Build (references pinned in the run protocol: Highway `a3f6f68`, x86-simd-sort `6e059b1`, ips2ra `dc3ddd5`, ips4o `1ceaeda`; needs `libtbb-dev` for ips2ra headers):

```sh
E=lab/ext   # clones of the four references; build Highway with -DHWY_ENABLE_CONTRIB=ON
g++ -O3 -march=native -std=c++17 bench.cpp -I. -I$E/highway -I$E/x86-simd-sort/src \
  -I$E/ips2ra/include/ips2ra -I$E/ips4o/include -I$E/ips4o/include/ips4o \
  -L$E/highway/build -lhwy_contrib -lhwy -o bench
```
