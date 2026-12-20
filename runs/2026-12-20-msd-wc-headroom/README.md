---
title: Headroom for one-pass partitioning before an in-cache AVX-512 sort
date: 2026-12-20 09:40
verdict: diagnostic
summary: On the AVX-512 cloud host one write-combined pass by the top bits followed by x86-simd-sort inside L2 ran at 1.01-1.11x of vqsort. The in-cache sort is about half of the time, so cutting memory passes cannot reach 1.30x on uniform uint32.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512
idea: 18. Cache-resident 1-bit counting with a collision list
result: 1.01-1.11× for the best known-parts hybrid on uniform uint32 at 16M and 64M keys (fresh seed)
baseline: fastest of vqsort and x86-simd-sort AVX-512 qsort
opens: [in-cache sorting cost as the bound for uniform uint32 on AVX-512]
cost: not captured
speedup: 1.01-1.11
how: Split the keys into 256 to 4096 groups by their top bits in one pass. A small staging buffer per group, kept in the fastest cache, is written out as whole 64-byte lines that bypass the cache. Then each group, now small enough for the L2 cache, is sorted with Intel's AVX-512 quicksort. This combines known techniques to measure how much a single partitioning pass can save.
compared_with: Google's vqsort and Intel's x86-simd-sort, both with AVX-512 on the same core.
faster_where: At 64M keys the best split took 358 ms against 398 ms for vqsort (1.11×). At 16M keys it was 1.01×. Sorting inside the cache took about half the time, so saving memory traffic alone cannot reach 1.3×.
title_es: Margen de una sola pasada de partición antes de ordenar en caché con AVX-512
how_es: Repartir las claves en 256 a 4096 grupos según sus bits altos en una sola pasada. Un pequeño búfer por grupo, en la caché más rápida, se escribe en líneas completas de 64 bytes que no pasan por la caché. Después cada grupo, que ya cabe en la caché L2, se ordena con el quicksort AVX-512 de Intel. Combina técnicas conocidas para medir cuánto puede ahorrar una única pasada.
compared_with_es: vqsort de Google y x86-simd-sort de Intel, ambos con AVX-512 en el mismo núcleo.
faster_where_es: Con 64M claves la mejor partición tardó 358 ms frente a 398 ms de vqsort (1,11×). Con 16M claves, 1,01×. Ordenar dentro de la caché ocupó cerca de la mitad del tiempo, así que ahorrar tráfico de memoria no basta para llegar a 1,3×.
---

# Headroom for one-pass partitioning before an in-cache AVX-512 sort

A diagnostic made after [the bitmap kill test](../2026-12-20-bitmap-counting-sort/README.md).
It answers this question: on this host, how close to 1.30× can any
mechanism get just by reducing passes over memory? The method
combines known parts and is **not** a candidate finding.
Write-combining buffers for radix partitioning come from Satish et
al. (SIGMOD 2010) and Wassenberg and Sanders (Euro-Par 2011). The
finisher is x86-simd-sort.

## Methods

- `msdwcB`: one histogram pass, then a scatter into `2^B` buckets via 64-byte per-bucket staging buffers. Full lines go out with `_mm512_stream_si512` and partial lines with masked stores. Then `x86simdsortStatic::qsort` sorts each bucket in place in the output. No scratch array is used. [msd_wc.hpp](../../prototypes/agents/bitmap-counting-sort/msd_wc.hpp)
- `msd2_B_B2`: the same first pass, then a second in-cache scatter of each bucket by the next `B2` bits into an L2 scratch, and x86-simd-sort on sub-buckets of about 256 keys.
- `phase_hist10`, `phase_scatter10`: the same code stopped after the histogram, or after the scatter, to attribute time. Their outputs are not sorted and are not checked.
- The contract, references, eviction, pinning and verification are the same as in the [bitmap run](../2026-12-20-bitmap-counting-sort/README.md#contract-and-protocol-declared-before-the-first-timing). Fresh seed 104729, 1 warm-up and 5 measured rounds. All 50 timed outputs of the sorting methods matched.

## Results

Medians in ms (min–max).

| N | vqsort | x86-simd-sort | msdwc8 | msdwc10 | msdwc12 | msd2 (10,8 / 8,8) | Best ratio |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 16M | 83.6 (81.4–85.9) | 87.4 (85.8–93.0) | 95.7 | 82.6 (82.0–89.1) | — | 100.4 | 1.01× |
| 64M | 398.3 (368.7–445.9) | 401.8 (385.3–475.5) | — | 358.5 (352.0–453.9) | 373.8 (324.3–414.9) | 462.1 | 1.11× |

Phase attribution for `msdwc10` at 64M: the histogram took 80.7 ms, histogram plus write-combined scatter 182.8 ms, and so the in-cache finisher took about 176 ms, or 2.6 ns/key. For comparison, a 256 MiB `memcpy` takes about 46 ms on this host.

Raw samples: [raw.csv](raw.csv).

## What it shows

- **Write combining is essential on this host.** A plain 1024-bucket scatter took 280–400 ms at 64M ([bitmap run](../2026-12-20-bitmap-counting-sort/README.md#why-it-failed)). With staging buffers and streaming stores it took about 100 ms.
- **The bound is the in-cache sort.** Even with a free histogram and scatter, the finisher alone (about 176 ms) gives at most about 2.3× over vqsort. With the measured partitioning cost, the gain is 1.11×. To reach 1.30× at 64M the finisher would have to drop to about 125 ms (1.9 ns/key, about 4.3 cycles per key at 2.3 GHz) with no other change.
- **A second in-cache radix level did not help.** `msd2` was slower than letting x86-simd-sort handle a whole L2 bucket.
- vqsort and x86-simd-sort are within noise of each other, and both are 3.5 to 8 times slower than a `memcpy` of the data. Uniform uint32 sorting on this host is bound by computation in cache, not by DRAM bandwidth.

## Implication for future candidates

For uniform 32-bit keys on AVX-512, a new mechanism has to make the in-cache phase about twice as cheap, for example fewer instructions per key than a bitonic network or a quicksort level. Mechanisms that only save passes over memory are bounded near 1.1× here.

## Reproduce

```sh
lab/bench uniform 67108864 104729 5 vqsort,xss_avx512,msdwc10,msdwc12,msd2_10_8,phase_hist10,phase_scatter10
lab/bench uniform 16777216 104729 5 vqsort,xss_avx512,msdwc8,msdwc10,msd2_8_8
```

Build as in the [bitmap run](../2026-12-20-bitmap-counting-sort/README.md#reproduce). Tokens and cost: not captured.
