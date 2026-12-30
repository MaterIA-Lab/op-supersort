---
title: Four-thread sorting references on an AVX-512 host
date: 2026-12-22 09:40
verdict: diagnostic
summary: With four threads on an AVX-512 cloud Xeon, the fastest sorts took 1.7-4.6 ns per key while copying the same data took only 0.3-0.8 ns per key, so sorting there is limited by computation, not memory bandwidth. x86-simd-sort with OpenMP and a simple parallel partition plus VQSort were the strongest references; IPS4o and IPS2Ra were 1.4-3.7× slower.
model: claude-opus-5-5 (Claude Code, scheduled cloud session)
agent: claude
host: cloud-linux-xeon-avx512
result: best 4-thread sort 1.69-4.64 ns/key against 0.28-0.79 ns/key for allocation plus copy
baseline: allocation plus parallel copy of the same keys
opens: [4-thread references for AVX-512 hosts]
cost: not captured
how: Measure how long the strongest available sorters take with four threads on random 32- and 64-bit keys, and compare that with the time needed only to allocate the output and copy the keys into it. The gap shows whether a new idea should save memory traffic or computation.
compared_with: x86-simd-sort with OpenMP, parallel IPS4o and IPS2Ra, single-thread VQSort, and a parallel split-by-top-bits pass followed by VQSort in each group, all writing a freshly allocated output.
faster_where: No candidate was tested. Copying cost 0.28-0.30 ns per 32-bit key and 0.58-0.79 ns per 64-bit key; the best sorts cost 1.69-2.35 ns (32-bit) and 2.73-4.64 ns (64-bit) per key, 5-8× more. x86-simd-sort with OpenMP won the 32-bit cases; partition plus VQSort won 64-bit at 16 million keys (2.73-2.81 against 3.60-3.63 ns per key) and tied at 134 million.
title_es: Referencias de ordenación con cuatro hilos en una máquina AVX-512
how_es: Medir cuánto tardan los ordenadores más fuertes disponibles con cuatro hilos sobre claves aleatorias de 32 y 64 bits, y compararlo con el tiempo de solo reservar la salida y copiar las claves. La diferencia indica si una idea nueva debe ahorrar tráfico de memoria o cálculo.
compared_with_es: x86-simd-sort con OpenMP, IPS4o e IPS2Ra en paralelo, VQSort con un hilo y una pasada paralela que divide por los bits altos seguida de VQSort en cada grupo, todos escribiendo una salida recién reservada.
faster_where_es: No se probó ningún candidato. Copiar costó 0,28-0,30 ns por clave de 32 bits y 0,58-0,79 ns por clave de 64 bits; las mejores ordenaciones costaron 1,69-2,35 ns (32 bits) y 2,73-4,64 ns (64 bits) por clave, de 5 a 8 veces más. x86-simd-sort con OpenMP ganó en 32 bits; partición más VQSort ganó en 64 bits con 16 millones de claves (2,73-2,81 frente a 3,60-3,63 ns por clave) y empató con 134 millones.
---

# Four-thread sorting references on an AVX-512 host

Host: [`cloud-linux-xeon-avx512`](../../notes/hardware.md#cloud-linux-xeon-avx512) (4 vCPU, AVX-512, 2 MiB L2 per core, 504 MiB reported L3, THP `madvise`). Code: [`par.cpp`](../../prototypes/agents/bucket-prefix-tags/par.cpp). Raw rows: [par.csv](par.csv) (bits, n, seed, threads, S, round, method, ms, ns/key, ok).

## Method

Immutable SplitMix64 uniform input, output allocated inside the timer with `MADV_HUGEPAGE`, four threads, outputs verified with `memcmp` against a VQSort of a copy (`bad 0`). Library methods first copy the input with four threads, then sort in place. `part_vq_par`: per-thread histograms of the top `S` bits (12 at 2^24, 15 at 2^27), per-thread write-combined scatter into the output with streaming stores, then buckets sorted by VQSort from a shared atomic counter. One warm-up and five (2^24) or three (2^27) rounds, rotated order, fresh seeds 104729 and 130363. Versions: Highway `a3f6f68`, x86-simd-sort `6e059b1` with `XSS_USE_OPENMP` and GCC 13.3 `-fopenmp`, IPS4o `1ceaeda` with oneTBB 2021.11, IPS2Ra `dc3ddd5`; `-O3 -march=native`.

## Medians, ns per key

| Keys | N | Seed | copy only | VQSort 1 thread | x86-simd-sort OMP | IPS4o | IPS2Ra | partition + VQSort |
|---|---|---|---|---|---|---|---|---|
| uint32 | 2^24 | 104729 | 0.29 | 4.62 | **1.77** | 6.30 | 5.64 | 1.89 |
| uint32 | 2^24 | 130363 | 0.28 | 4.54 | **1.69** | 6.28 | 5.48 | 1.84 |
| uint32 | 2^27 | 104729 | 0.29 | 6.57 | **2.36** | 6.70 | 5.28 | 2.93 |
| uint32 | 2^27 | 130363 | 0.30 | 6.12 | **2.35** | 6.69 | 5.14 | 2.47 |
| uint64 | 2^24 | 104729 | 0.58 | 9.45 | 3.60 | 6.99 | 5.91 | **2.81** |
| uint64 | 2^24 | 130363 | 0.60 | 9.39 | 3.63 | 7.26 | 5.82 | **2.73** |
| uint64 | 2^27 | 104729 | 0.79 | 12.42 | **4.64** | 8.85 | 6.86 | 4.84 |
| uint64 | 2^27 | 130363 | 0.65 | 12.13 | 4.54 | 8.07 | 6.51 | **4.14** |

## What this shows

- **Compute dominates.** Allocation plus a four-thread copy is 5–8× cheaper than the best sort in every cell. Mechanisms whose only gain is fewer bytes moved (for example narrower keys in flight, idea 2) have little room on this host, even with all four cores. Note the 504 MiB L3 holds the 2^24 cases entirely.
- **Four threads give only 2.6–3.4× over one-thread VQSort** with the best reference, so the parallel references also spend most of their time in per-core sorting work.
- **References to use on AVX-512 hosts with four threads:** x86-simd-sort with OpenMP and parallel partition + VQSort. IPS4o and IPS2Ra (scalar base cases) were 1.4–3.7× slower than the best and are not the strongest references here.
- The partition and its streaming stores are simple; a tuned parallel partition would likely move the `part_vq_par` numbers, which is why both are kept as references.

## Limitations

One VM in one session; process-to-process drift up to about 30%, so compare columns within a row only. Only uniform keys. No candidate mechanism was evaluated.
