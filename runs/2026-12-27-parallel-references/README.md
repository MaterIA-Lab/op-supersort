---
title: Which four-thread sort to beat on an AVX-512 machine
date: 2026-12-27 10:05
verdict: diagnostic
summary: With four threads on large random uint32 arrays, Intel's x86-simd-sort with its OpenMP option was fastest, at 1.59–1.92 ns per key, about three times single-threaded vqsort. A sample sort with vqsort leaves, the obvious combination, came second. The widely used parallel sorts IPS4o, IPS2Ra, GNU parallel mode and std::execution::par were all slower than one thread of vqsort.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-linux-x86-avx512
idea: 33. Traffic headroom on AVX-512 hosts
result: x86-simd-sort OpenMP 1.59–1.92 ns/key; next best 2.23–2.45 (sample sort + vqsort); best other library 5.05–5.91
baseline: single-threaded vqsort on the same host (4.97–5.63 ns/key)
opens: [x86-simd-sort OpenMP as the four-thread reference for large random keys]
cost: not captured
how: Race the available parallel sorting libraries on four threads against each other and against one thread of the fastest single-threaded sorter, on 16M to 128M random 32-bit keys. Also build the obvious combination, a sample sort that cuts the array into 64 buckets and sorts each with vqsort.
compared_with: x86-simd-sort with OpenMP (latest upstream), IPS4o and IPS2Ra in parallel mode, GNU parallel mode merge sort, std::sort with std::execution::par (oneTBB), a sample sort with vqsort leaves, and single-threaded vqsort.
faster_where: Nothing was raced as a candidate. x86-simd-sort with OpenMP led all three sizes. The sample sort was 1.19–1.54× slower than it, and IPS2Ra, the best other library, 2.68–3.72× slower. GNU parallel mode and std::execution::par took 4–6× as long as one thread of vqsort.
title_es: Qué ordenación con cuatro hilos hay que batir en una máquina AVX-512
how_es: Comparar las bibliotecas de ordenación paralela disponibles con cuatro hilos entre sí y con un hilo del ordenador secuencial más rápido, con 16M a 128M claves aleatorias de 32 bits. Construir también la combinación obvia, un sample sort que corta el array en 64 cubos y ordena cada uno con vqsort.
compared_with_es: x86-simd-sort con OpenMP (última versión), IPS4o e IPS2Ra en modo paralelo, el merge sort paralelo de GNU, std::sort con std::execution::par (oneTBB), un sample sort con hojas vqsort y vqsort con un hilo.
faster_where_es: No se compitió con ningún candidato. x86-simd-sort con OpenMP fue el más rápido en los tres tamaños. El sample sort fue 1,19–1,54× más lento y IPS2Ra, la mejor otra biblioteca, 2,68–3,72× más lento. El modo paralelo de GNU y std::execution::par tardaron 4–6 veces lo que un hilo de vqsort.
---

# Which four-thread sort to beat on an AVX-512 machine

The project has measured almost exclusively single-threaded contracts. GOAL.md includes multithreaded sorting, so a future candidate needs a known strongest reference. This run measures one on the 4-vCPU AVX-512 host. Code: [`par.cpp`](../../prototypes/agents/avx512-roofline/par.cpp).

## Protocol

- **Contract.** In-place ascending sort of a mutable `uint32_t` array with four threads on CPUs 0–3. One-thread vqsort is pinned to CPU 3 for comparison. A resident scratch array of `n` keys and `n` bytes is available, and only the sample sort uses it. Array, scratch and source are flushed before each call. One warm-up and three measured rounds with rotated order. Every output was compared byte for byte with a sorted copy.
- **Inputs.** Uniform SplitMix64 keys, seed 104729, at n = 16M, 64M and 128M. Development checks used seed 271.
- **Methods.**
  - `xss_omp`: `x86simdsortStatic::qsort` from x86-simd-sort `f752fdf` (2026-12-21) compiled with `XSS_USE_OPENMP` and `-fopenmp`, `OMP_NUM_THREADS=4`. This is a newer commit than the single-thread pin, which has no OpenMP path.
  - `ips4o_par` and `ips2ra_par`: `parallel::sort(..., 4)`.
  - `gnu_par`: `__gnu_parallel::sort` with a four-way multiway mergesort.
  - `std_par`: `std::sort(std::execution::par)` on oneTBB 2021.11.
  - `psvq`: the obvious combination, a sample sort with 64 buckets. Splitters come from a 2,048-key sample. AVX-512 lane-wise binary search over the splitters, a scatter through L1 write-combining buffers with non-temporal full-line stores, then each bucket sorted with vqsort and copied back. Buckets are assigned to threads by size.

## Results (medians of 3, ns per key; all outputs verified)

| n | xss_omp | psvq | vqsort, 1 thread | ips2ra_par | ips4o_par | gnu_par | std_par |
|---|---|---|---|---|---|---|---|
| 16M | **1.589** | 2.451 | 4.966 | 5.913 | 6.910 | 20.849 | 27.040 |
| 64M | **1.918** | 2.381 | 5.205 | 5.288 | 6.723 | 22.624 | 27.499 |
| 128M | **1.881** | 2.231 | 5.630 | 5.045 | 6.800 | 23.608 | 30.554 |

Raw rows: [`par.csv`](par.csv) (`n,seed,round,method,ms,ns_per_key`). `psvq` phases ([`psvq-phases.txt`](psvq-phases.txt)): classification 0.53–0.77, scatter 0.57–0.79 and bucket sorts with copy-back 1.07–1.17 ns/key of wall time.

## What it means

- **The four-thread reference for large random keys on this host is x86-simd-sort with OpenMP.** It scales 2.7–3.1× over one thread of vqsort. Four threads reach a combined 65 GB/s here, or 0.12 ns per `u32` round trip ([roofline run](../2026-12-27-avx512-roofline/README.md)), so it still runs at about 13–15 round trips per key.
- **The common parallel sorts are weak on this machine.** IPS2Ra and IPS4o on four threads did not beat one thread of vqsort at 16M and 64M. At 128M, IPS2Ra was 1.12× faster. GNU parallel mode and std::execution::par were 4–6× slower than one vqsort thread. A candidate that beats only these has not met the bar.
- `xss_omp` runs the first partition of the whole array on one thread and gains parallelism only as tasks split. By the per-level costs of the roofline run, that serial top costs at most about 0.4–0.6 ns/key at 128M. Removing it would give about 1.25× or less. Doing so would also mean patching an existing sorter.

## Limitations

- One host and uniform keys only. Library thread pools were left unpinned inside the four-CPU mask, while `psvq` threads were pinned.
- `xss_omp` comes from a different x86-simd-sort commit than the single-thread pin. Record it as a separate reference.
