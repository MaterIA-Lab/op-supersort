---
author: agent:claude-opus-5-5
---

# AVX-512 host baseline

Reference harnesses for the run [2026-12-19-avx512-host-baseline](../../../runs/2026-12-19-avx512-host-baseline/README.md).

| File | What it measures |
|---|---|
| `bench.cpp` | In-place ascending sort of a resident `uint32_t`/`uint64_t` array, single thread on vCPU 3: `std::sort`, Highway VQSort, x86-simd-sort AVX-512, IPS⁴o and IPS²Ra sequential, scalar LSD radix (8 and 11 bits) and LSD radix with software write-combining buffers (cached or non-temporal line stores). `HUGE=1` puts caller arrays and scratch on THP. `ONLY=a,b` restricts methods; `NO_STD=1` drops `std::sort`. |
| `records.cpp` | The records contract of the 2026-11-12 record-permutation pilot (immutable 64/128-byte rows, fresh output returned, unstable by `uint32` key): VQSort or x86-simd-sort argsort plus gather with 32-row prefetch (cached or non-temporal stores), IPS⁴o and IPS²Ra sorting whole rows after a copy, and an allocate-and-copy diagnostic. `HUGEOUT=1` puts every allocation made inside the timer on THP, for all methods. |
| `memprobe.cpp` | Copy, read and multi-stream scatter bandwidth with 4 KiB pages and THP. |
| `summarize_keys.py`, `summarize_records.py` | Medians from the raw CSVs. |

Build (references pinned as in the brief; IPS⁴o `1ceaeda`, IPS²Ra `dc3ddd5`, oneTBB headers needed by IPS⁴o even sequentially):

```sh
E=/path/to/vendor   # highway@a3f6f68 built with -march=native (hwy, hwy_contrib), x86-simd-sort@6e059b1, ips4o, ips2ra
g++ -O3 -march=native -std=c++17 -DNDEBUG -I$E/highway -I$E/x86-simd-sort/src -I$E/ips4o/include -I$E/ips2ra/include \
    bench.cpp $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a -ltbb -o bench
./bench u32 uniform 24 104729 5            # type dist log2n seed reps -> CSV on stdout
./records 128 uniform 22 104729 5          # width dist log2n seed reps
```

Every output is verified outside the timer (keys against `std::sort`; records by order, unique ids and byte equality with the source row).
