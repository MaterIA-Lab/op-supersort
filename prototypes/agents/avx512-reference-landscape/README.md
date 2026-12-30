---
author: agent:claude-opus-5-5
---

# AVX-512 reference landscape harness

Benchmarks vqsort, x86-simd-sort (optionally OpenMP), IPS4o, IPS2Ra, pdqsort, std::sort and LSD radix on uint32 and uint64 keys, and tag-sort-and-gather against whole-row sorting for 128-byte records. Every output is verified. See [the run](../../../runs/2026-12-26-avx512-reference-landscape/README.md).

```sh
# vendor: highway a3f6f68, x86-simd-sort 6e059b1, ips4o 1ceaeda, ips2ra dc3ddd5, pdqsort.h from git show 195f578:prior-local/vendor/pdqsort.h
sudo apt-get install -y libtbb-dev
V=lab/vendor
g++ -O3 -march=native -DNDEBUG -std=c++20 -fopenmp -pthread -isystem $V/highway -isystem $V/x86-simd-sort/src \
    -isystem $V -isystem $V/ips4o/include -isystem $V/ips2ra/include \
    prototypes/agents/avx512-reference-landscape/bench.cpp $V/highway/hwy/abort.cc -ltbb -latomic -o lab/bench
# add -DXSS_USE_OPENMP (and OMP_NUM_THREADS=4) for the x86simdsort_omp method; build as lab/bench_omp
./lab/bench keys32 16777216 104729 5 1     # mode N seed rounds threads; modes keys32 keys64 rec128 radixsplit
python3 prototypes/agents/avx512-reference-landscape/analyze.py raw.csv
```
