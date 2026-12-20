---
title: Four-thread uint32 sorting references on an AVX-512 host
date: 2026-12-20 10:30
verdict: diagnostic
summary: With four threads, x86-simd-sort's OpenMP mode was the fastest library reference by 2.3-3.5x over IPS4o and IPS2Ra. A plain parallel pipeline built from known parts reached 1.04-1.33x against it on fresh uniform keys. A variant without the counting pass reached 1.73x but only works when keys are spread evenly.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512
result: general known-parts pipeline 1.04-1.33×; uniform-only variant 1.14-1.73× and 0.29-0.62× on skewed controls
baseline: fastest of x86-simd-sort (OpenMP), IPS4o and IPS2Ra with 4 threads
opens: [stronger 4-thread reference for uniform uint32 on AVX-512]
cost: not captured
speedup: 1.04-1.33
how: Four threads count how many keys fall in each of 1024 or 4096 ranges of the top bits, write every key straight into its range using small staging buffers, and then each range, now small enough for the L2 cache, is sorted with Intel's AVX-512 quicksort. All these parts are known. The run measures how far the libraries are from this simple design.
compared_with: Intel x86-simd-sort in its OpenMP mode, and the parallel sorters IPS4o and IPS2Ra, all with four threads on the same machine.
faster_where: On fresh uniform keys from 16M to 256M the general pipeline took 1.04-1.33 times less time than x86-simd-sort, with too much spread to call it a 1.3× gain. Skipping the counting pass gave up to 1.73× on uniform keys but was 2-3 times slower on skewed keys.
title_es: Referencias de ordenación uint32 con cuatro hilos en una máquina AVX-512
how_es: Cuatro hilos cuentan cuántas claves caen en cada uno de 1024 o 4096 rangos de los bits altos, escriben cada clave en su rango con pequeños búferes intermedios y luego ordenan cada rango, que ya cabe en la caché L2, con el quicksort AVX-512 de Intel. Todas las piezas son conocidas. El experimento mide cuánto se alejan las bibliotecas de este diseño simple.
compared_with_es: x86-simd-sort de Intel en modo OpenMP y los ordenadores paralelos IPS4o e IPS2Ra, todos con cuatro hilos en la misma máquina.
faster_where_es: Con claves uniformes nuevas de 16M a 256M, la versión general fue entre 1,04 y 1,33 veces más rápida que x86-simd-sort, con demasiada dispersión para hablar de una ganancia de 1,3×. Sin la pasada de conteo llegó a 1,73× con claves uniformes, pero fue 2 o 3 veces más lenta con claves sesgadas.
---

# Four-thread uint32 sorting references on an AVX-512 host

A reference-strength diagnostic, declared in [protocol.md](protocol.md)
before the fresh-seed timings. The pipeline is made of known parts:
a parallel radix partition with software write-combining, then a
SIMD sort of each bucket in the cache. It is **not** a candidate
mechanism under [GOAL.md](../../GOAL.md). The run sets the bar that
a new 4-thread idea must beat on this host.

## Results

Medians of 3 rounds in ms. Ratio = fastest reference ÷ method. All 192 timed outputs matched the checked reference.

| Input | N | x86-simd-sort OMP | IPS2Ra | IPS4o | Counted, B=10 | Counted, B=12 | Fixed capacity, B=10 | Fixed capacity, B=12 | vqsort, 1 thread |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform 104729 | 16M | 34.2 | 100.8 | 124.5 | 30.8 (1.11×) | 32.8 (1.04×) | 23.9 (1.43×) | 24.8 (1.38×) | 101.4 |
| uniform 130363 | 16M | 32.8 | 102.3 | 110.4 | 28.6 (1.15×) | 29.5 (1.11×) | 22.7 (1.44×) | 24.0 (1.37×) | 87.2 |
| uniform 104729 | 64M | 146.8 | 337.7 | 475.5 | 113.3 (1.30×) | 110.6 (1.33×) | 94.6 (1.55×) | 102.5 (1.43×) | 388.5 |
| uniform 130363 | 64M | 139.6 | 371.1 | 509.1 | 122.9 (1.14×) | 134.1 (1.04×) | 122.2 (1.14×) | 97.9 (1.43×) | 403.8 |
| uniform 104729 | 256M | 607.6 | 1356.7 | 1832.9 | 484.2 (1.25×) | 457.5 (1.33×) | 385.7 (1.58×) | 368.7 (1.65×) | 1734.3 |
| uniform 130363 | 256M | 643.7 | 1435.0 | 2057.0 | 505.9 (1.27×) | 581.9 (1.11×) | 399.2 (1.61×) | 373.1 (1.73×) | 1701.3 |
| low28 control | 64M | 139.9 | 428.4 | 464.5 | 128.4 (1.09×) | 114.1 (1.23×) | 449.9 (0.31×) | 488.6 (0.29×) | 385.4 |
| few1024 control | 64M | 96.5 | 142.7 | 177.5 | 82.2 (1.17×) | 79.5 (1.21×) | 173.7 (0.56×) | 156.5 (0.62×) | 182.5 |

Raw samples: [raw.csv](raw.csv). Recompute: `python runs/2026-12-20-parallel-partition-reference/analyze.py runs/2026-12-20-parallel-partition-reference/raw.csv`.

## What it shows

- **x86-simd-sort with OpenMP is the strongest library reference for 4-thread uint32 on AVX-512.** IPS2Ra and IPS4o ran 2.3–3.5× slower, and both were close to single-thread vqsort at 256M. Earlier runs on the Ryzen also found IPS2Ra slow ([prior research](../../notes/prior-research.md)). Do not use the IPS libraries as the only parallel reference on AVX-512.
- **The counted known-parts pipeline gives at most about 1.3×.** The fastest counted variant per uniform case reached 1.11–1.33×, but the same variant moved between 1.04× and 1.33× across seeds. This host's run-to-run noise is large ([hardware](../../notes/hardware.md#cloud-xeon-avx512)).
- **The counting pass is the difference.** Without it, writing into fixed-capacity regions reached 1.14–1.73× on uniform keys. The low28 and few1024 controls overflowed and paid for the fallback: 0.29–0.62×. A robust way to skip the count is IPS4o-style block buckets, which are also known. Adding SIMD classification and an AVX-512 finisher to that design is the next stronger reference to measure.
- **Scaling:** 4 threads made a `memcpy` only about 1.5× faster (15–18 GB/s), but four independent 16M vqsorts finished in about 80 ms against 350 ms for one 64M vqsort. Uniform uint32 sorting is limited by computation in the cache on this host, so it scales with cores.

## Limits

- One host and one VM with noisy timing, 3 rounds per cell. No second host.
- Threads were not pinned. OpenMP and TBB chose their own placement.
- The x86-simd-sort OpenMP mode spawns tasks only below its top partition. That is the library's design, and it is measured as shipped.

## Reproduce

```sh
R=lab/ref   # Highway a3f6f68 (built), x86-simd-sort 6e059b1, ips4o 1ceaeda, ips2ra dc3ddd5; apt install libtbb-dev
g++ -O3 -march=native -std=c++20 -fopenmp -DXSS_USE_OPENMP -D_REENTRANT -I$R/highway -I$R/x86-simd-sort/src \
  -I$R/ips4o/include -I$R/ips2ra/include prototypes/agents/bitmap-counting-sort/mtbench.cpp \
  $R/highway/build/libhwy_contrib.a $R/highway/build/libhwy.a -o lab/mtbench -ltbb -latomic
lab/mtbench uniform 67108864 104729 3
```

Tokens and cost: not captured.
