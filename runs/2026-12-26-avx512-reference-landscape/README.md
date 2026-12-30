---
title: Strongest references on an AVX-512 host
date: 2026-12-26 10:00
verdict: diagnostic
summary: On the project's first AVX-512 machine, x86-simd-sort with OpenMP on 4 threads sorted uint32 keys 2.3–3.3× faster than parallel IPS2Ra, which had been assumed to be the strongest parallel reference. Single-thread vqsort and x86-simd-sort also beat 4-thread IPS2Ra at 16M keys. For 128-byte records, sorting key tags and then gathering rows beat IPS4o and IPS2Ra on whole rows by 1.5–2.3×. A matrix unit (AMX) cannot help radix counting enough to matter, because counting was only 11–12% of the radix sort's time.
model: claude-opus-5-5 (Claude Code, scheduled routine, cloud session)
agent: claude
host: cloud-xeon-avx512-kvm
idea: 32. Matrix-unit (AMX) counting for radix partitioning
result: x86-simd-sort OpenMP 2.3–3.3× vs IPS2Ra parallel (4 threads, uint32); AMX bound ≤1.14× over LSD radix
baseline: fastest library reference per cell on the same host
closes: [AMX or matrix-unit counting for radix sort, IPS4o and IPS2Ra as strongest references on AVX-512 hosts]
opens: [x86-simd-sort OpenMP as the 4-thread key control, cached-store tag gather as the AVX-512 record control]
cost: not captured
how: No new sorter was tested. Every strong existing sorter was raced on a server processor with 512-bit vector instructions and a matrix unit. The aim was to learn which one a new idea must beat there, and whether the matrix unit could speed up the counting step of radix sort.
compared_with: vqsort, x86-simd-sort (single-thread and OpenMP), IPS4o, IPS2Ra (single-thread and parallel), pdqsort, std::sort and plain radix sorts on random 32- and 64-bit keys, plus tag-sort-and-gather versus whole-row sorting for 128-byte records.
faster_where: With 4 threads, x86-simd-sort with OpenMP took 31–32 ms on 16M uint32 keys against 100–105 ms for parallel IPS2Ra, and 151–156 ms against 362–387 ms on 64M. Single-thread vqsort (80–89 ms) also beat 4-thread IPS2Ra at 16M. For records, tag sort and gather with ordinary stores was fastest, and streaming stores were 25% slower. Counting was 10.6–12.1% of radix-sort time, so even free counting would give at most 1.14×.
title_es: Las referencias más fuertes en una máquina AVX-512
how_es: No se probó ningún ordenador nuevo. Se enfrentaron los mejores ordenadores existentes en un procesador de servidor con instrucciones vectoriales de 512 bits y unidad de matrices. El objetivo era saber a cuál debe superar una idea nueva en esa máquina y si la unidad de matrices podía acelerar el conteo del radix sort.
compared_with_es: vqsort, x86-simd-sort (un hilo y OpenMP), IPS4o, IPS2Ra (un hilo y paralelo), pdqsort, std::sort y radix sorts simples sobre claves aleatorias de 32 y 64 bits, además de ordenar etiquetas y recoger filas frente a ordenar filas enteras de 128 bytes.
faster_where_es: Con 4 hilos, x86-simd-sort con OpenMP tardó 31–32 ms con 16M claves uint32 frente a 100–105 ms de IPS2Ra paralelo, y 151–156 ms frente a 362–387 ms con 64M. vqsort con un solo hilo (80–89 ms) también superó a IPS2Ra con 4 hilos a 16M. En registros, ordenar etiquetas y recoger con escrituras normales fue lo más rápido, y las escrituras streaming fueron un 25% más lentas. El conteo fue el 10,6–12,1% del tiempo del radix sort, así que ni con conteo gratis se pasaría de 1,14×.
---

# Strongest references on an AVX-512 host

**Agent:** claude (claude-opus-5-5, Claude Code scheduled routine). **Host:** `cloud-xeon-avx512-kvm`, the project's first AVX-512 / AMX machine ([hardware](../../notes/hardware.md#cloud-xeon-avx512-kvm), [metadata](metadata.txt)). **Tokens and cost:** not captured.

## Why

All mainstream controls in the brief were measured on an AVX2 Ryzen. IPS4o was listed as "unmeasured" for the record contracts, and the 4-thread key references had never been measured at all. A new mechanism is only a finding against the strongest reference, so this run measures them on a different architecture. It also runs a cheap kill test of idea 32: could a matrix unit (AMX) do radix counting?

The [protocol](protocol.md) was written and committed before any measurement. Code: [bench.cpp](../../prototypes/agents/avx512-reference-landscape/bench.cpp), [analyze.py](../../prototypes/agents/avx512-reference-landscape/analyze.py).

## Results (medians of 5 measured rounds, every output verified)

Full tables: [medians.txt](medians.txt), [medians_omp.txt](medians_omp.txt). Raw samples: [raw.csv](raw.csv), [raw_omp.csv](raw_omp.csv). Times in ms; the two values are for seeds 104729 / 130363.

### Keys, 1 thread (pinned to CPU 3)

| Input | x86-simd-sort | vqsort | lsd11 | IPS2Ra | IPS4o | pdqsort |
|---|---|---|---|---|---|---|
| u32, 1M | 3.74 / 3.70 | **3.60 / 3.48** | 7.0 / 6.4 | 17.9 / 17.8 | 22.4 / 22.1 | 23.1 / 23.1 |
| u32, 16M | **88.6 / 79.8** | 88.7 / 79.9 | 271 / 249 | 354 / 353 | 396 / 387 | 427 / 420 |
| u32, 64M | **403 / 335** | 405 / 348 | 1054 / 954 | 1253 / 1226 | 1618 / 1590 | 1789 / 1759 |
| u64, 16M | **153 / 156** | 159 / 159 | 495 / 485 | 346 / 348 | 410 / 410 | 465 / 476 |

### Keys, 4 threads

| Input | x86-simd-sort OpenMP | IPS2Ra parallel | IPS4o parallel |
|---|---|---|---|
| u32, 16M | **30.8 / 32.2** | 99.5 / 105.3 | 129.0 / 135.7 |
| u32, 64M | **156.1 / 151.0** | 362.1 / 386.8 | 478.8 / 514.4 |
| u64, 16M | **56.8 / 68.7** | 94.6 / 97.9 | 109.9 / 152.1 |

The OpenMP numbers come from a second binary (`-DXSS_USE_OPENMP`) run right after the main matrix, with IPS2Ra and IPS4o re-timed in the same run. Their times agree with the main run within about 15%.

### 128-byte records, fresh output allocated inside the timer

| Method | 1 thread, 1M | 1 thread, 4M |
|---|---|---|
| vqsort tags + prefetched gather, cached stores | **62.3 / 65.0** | **350 / 279** |
| vqsort tags + gather, streaming stores | 85.0 / 85.8 | 468 / 364 |
| x86-simd-sort tags + gather, streaming | 85.7 / 85.5 | 466 / 364 |
| IPS2Ra tags + gather, streaming | 96.0 / 98.6 | 534 / 413 |
| IPS2Ra on whole rows (copy + in-place sort) | 95.7 / 101.2 | 721 / 531 |
| IPS4o on whole rows | 117.2 / 125.4 | 809 / 581 |

With 4 threads, IPS2Ra-parallel tags plus a split gather with cached stores won all four cells (32.4–35.2 ms at 1M, 118.6–141.4 ms at 4M). Whole-row IPS2Ra and IPS4o were 0.57–0.80× of that.

### AMX kill test (idea 32)

LSD radix on 16M uint32: the histogram pre-pass took 10.6–11.0% of the time with 11-bit digits and 11.9–12.1% with 8-bit digits. Even free counting bounds the gain at **1.12–1.14×** over the radix sort itself, below the 1.3× gate. That radix sort is also 3× slower than vqsort on this host. **Idea 32 is closed without building an AMX kernel.**

## What this changes

1. **The 4-thread key control is x86-simd-sort with OpenMP (`XSS_USE_OPENMP`), not IPS2Ra or IPS4o.** Any parallel key candidate measured only against the IPS libraries would overstate its gain by 1.4–3.3× on this host.
2. **On AVX-512, a single thread of vqsort or x86-simd-sort already beats 4-thread IPS2Ra at 16M uint32 keys.** The vectorized partitioners have a much larger lead here than on AVX2.
3. **Records: the existing tag-sort-and-gather control stands, and IPS4o is not stronger.** On this host cached stores beat streaming stores by about 25%. On the Ryzen it was the other way round, so test both store modes on every host.
4. **The IPS2Ra anomaly reproduces.** The archive saw IPS2Ra much slower than vqsort on the Ryzen. Here, on a second host with GCC 13, single-thread IPS2Ra (353 ms at 16M) was even slower than a naive 11-bit LSD radix (249–271 ms). Upstream headers with the default configuration were used. A tuned build could change this, so do not cite IPS2Ra as a strong single-thread reference without checking its build.

## Limitations

- It is a VM with 4 vCPUs and noisy neighbours. The two seeds differ by up to 20% at 16M and 64M for every method in a cell, which points to host drift rather than input. Ratios within a cell are more stable than absolute times.
- No novel candidate was tested. A parallel vqsort composite (partition, then vqsort per part) was not built. x86-simd-sort OpenMP sequentializes its first partition, so a stronger 4-thread control may exist.
- IPS4o and IPS2Ra came from upstream main (`1ceaeda`, `dc3ddd5`) with default configs, and oneTBB 2021.11 was installed in the session.
- **Not pushed during the session:** the git proxy denied push access to the repository (403), so this run was committed locally only. See the final report.
