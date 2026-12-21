---
author: agent:claude-opus-5-5
---

# Mainstream reference matrix, MSD + tag controls and local key narrowing

Code for [run 2026-12-21-mainstream-headroom](../../../runs/2026-12-21-mainstream-headroom/README.md).

| File | Purpose |
|---|---|
| `bench.cpp` | One harness for every reference and control: `./bench <u32\|u64\|kv> <log2 n> <threads> <reps> <seed> [method filter]`. Prints `class,log2n,n,threads,seed,method,median,min,max,samples...` in seconds. Verifies every timed output (order and multiset fingerprint). `KV_DUP=<m>` draws kv keys from m values (correctness checks only). `MSD_PHASE=1` prints the distribution and bucket phases of the MSD methods. |
| `blockbench.cpp` | Kill test for local key narrowing on L2-resident blocks (protocol addendum C/D). |
| `phase.cpp`, `scat.cpp` | Phase decomposition of VQSort versus a one-pass MSD distribution for uint32 at 128 Mi keys. |
| `analyze.py`, `analyze_kv.py`, `analyze_nt.py` | Tables from the CSVs in the run's `data/` folder. |
| `run_*.sh` (`run_kvg.sh` with `KV_GEN=narrow32|dup1000|sorted|zipf`) | The exact cell lists that produced each CSV. |

Methods in `bench.cpp`: `std_sort`, `pdqsort_branchless`, `vqsort`, `ips4o`, `ips2ra`, `xss_avx512` (keys only), `lsd_radix`, and at four threads `ips4o_par`, `ips2ra_par`, `xss_avx512_omp`; kv adds `tag_gather` (global prefix+index uint64 tags, VQSort, tie repair, prefetched gather), `xss_soa_kv` (split, AVX-512 key-value sort, interleave), `msd_vqsort` (MSD distribution to ≤256 Ki-element buckets + VQSort), `msd_tag64` (MSD to ~8 Ki-row buckets + per-bucket uint64 prefix+index tags) and `msd_narrow` (same, with tags rebased on the bucket's min/max into uint32 lanes). The `_nt` variants of the last two flush the distribution buffers with line-aligned non-temporal 64-byte stores (Addendum F).

The binaries for the earlier CSVs were built from earlier states of this same file, which only lacked the later methods. Shared methods were not changed in between, except that `msd_vqsort` became a template with a mode argument (same code path for mode 0).

## Build (Linux, GCC 13)

```sh
git clone https://github.com/google/highway && (cd highway && git checkout a3f6f68fcc368e5e3025ca25805eabda9d8a456f)
git clone https://github.com/intel/x86-simd-sort && (cd x86-simd-sort && git checkout 6e059b14975df2e3c74260ec905167a1be5a34ca)
git clone https://github.com/ips4o/ips4o   # 1ceaeda624fb098b0be499a26412af1654cdc8e6
git clone https://github.com/ips4o/ips2ra  # dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6
git clone https://github.com/orlp/pdqsort  # b1ef26a55cdb60d236a5cb199c4234c704f46726
sudo apt-get install libtbb-dev            # IPS4o/IPS2Ra include tbb/concurrent_queue.h
(cd highway && mkdir build && cd build && cmake .. -DCMAKE_BUILD_TYPE=Release -DHWY_ENABLE_TESTS=OFF \
   -DHWY_ENABLE_EXAMPLES=OFF -DHWY_ENABLE_CONTRIB=ON -DBUILD_TESTING=OFF && make -j4 hwy hwy_contrib)
R=.; g++ -std=c++17 -O3 -march=native -fopenmp -pthread -I$R/highway -I$R/ips4o/include -I$R/ips2ra/include \
   -I$R/pdqsort -I$R/x86-simd-sort/src bench.cpp -o bench \
   $R/highway/build/libhwy_contrib.a $R/highway/build/libhwy.a -ltbb -latomic
./bench kv 25 4 5 31337
```

`msd_tag64` and `msd_narrow` assume nothing about the key distribution for correctness (ties of any length are repaired by full-key comparison; buckets above 2^24 rows fall back to VQSort), but their speed was measured on uniform 64-bit keys only. Heavily repeated keys make the tie repair slow.
