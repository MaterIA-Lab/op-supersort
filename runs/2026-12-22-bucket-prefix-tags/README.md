---
title: Bucket-prefix tags for uint64 keys
date: 2026-12-22 09:20
verdict: failed
summary: After a partition pass, dropping each bucket's shared top bits let 64-bit keys sort as 32-bit tags, but the bucket sort only fell to 68-77% of 64-bit VQSort and the whole sort was 1.10-1.19× faster than the best reference, short of 1.30×. A plain partition pass followed by VQSort was itself 1.08-1.27× faster than VQSort on this AVX-512 host.
model: claude-opus-5-5 (Claude Code, scheduled cloud session)
agent: claude
host: cloud-linux-xeon-avx512
idea: 29. Drop the bucket's implied prefix so 64-bit keys sort in 32-bit lanes
result: 1.104–1.192× (end to end, uniform uint64, fresh seeds)
baseline: fastest of VQSort, x86-simd-sort and partition + per-bucket VQSort, same process
closes: [bucket-prefix uint32 tags for uniform uint64 keys]
opens: [partition + VQSort as a required out-of-place uint64 reference on AVX-512]
cost: not captured
speedup: 1.104–1.192
how: Split the 64-bit keys by their top bits into small buckets in one pass. Inside a bucket all keys share those bits, so drop them and pack the next 19 bits with the key's position into a 32-bit tag. Sorting 32-bit tags fits twice as many keys in each AVX-512 instruction; rare equal tags are fixed by comparing the full keys.
compared_with: Google's VQSort and Intel's x86-simd-sort (both AVX-512), each after copying into a new output array, and the same partition pass followed by a 64-bit VQSort of each bucket.
faster_where: On 16 and 128 million uniform 64-bit keys it was 1.10–1.19× faster than the best of the three, below the 1.30× goal, and 1.26–1.51× faster than VQSort alone, most of which came from the known partition pass. The bucket sort itself took 68–77% of 64-bit VQSort's time. It was slower (0.81×) on keys concentrated in a few buckets and 1.03× on a triangular distribution.
title_es: Etiquetas con prefijo de cubeta para claves de 64 bits
how_es: Dividir las claves de 64 bits por sus bits altos en cubetas pequeñas en una pasada. Dentro de una cubeta todas las claves comparten esos bits, así que se descartan y los 19 bits siguientes se empaquetan con la posición de la clave en una etiqueta de 32 bits. Ordenar etiquetas de 32 bits mete el doble de claves en cada instrucción AVX-512; los raros empates se corrigen comparando las claves completas.
compared_with_es: VQSort de Google y x86-simd-sort de Intel (ambos AVX-512), cada uno tras copiar a un nuevo arreglo de salida, y la misma pasada de partición seguida de VQSort de 64 bits en cada cubeta.
faster_where_es: Con 16 y 128 millones de claves uniformes de 64 bits fue 1,10–1,19× más rápido que la mejor de las tres, por debajo del objetivo de 1,30×, y 1,26–1,51× más rápido que VQSort solo, sobre todo gracias a la pasada de partición ya conocida. La ordenación de cada cubeta tardó el 68–77% del tiempo de VQSort de 64 bits. Fue más lento (0,81×) con claves concentradas en pocas cubetas y 1,03× con una distribución triangular.
---

# Bucket-prefix tags for uint64 keys (idea 29)

First run on a new host class: an AVX-512 Xeon cloud VM ([`cloud-linux-xeon-avx512`](../../notes/hardware.md#cloud-linux-xeon-avx512)). All earlier runs used the AVX2-only Ryzen or GitHub runners. Registered method: [protocol](protocol.md). Code: [prototype](../../prototypes/agents/bucket-prefix-tags/README.md).

## Why try it

Measured on this host before the candidate existed (in-place, resident, VQSort `a3f6f68`):

| Keys sorted | uint32 ns/key | uint64 ns/key |
|---|---|---|
| 4,096 | 1.6–1.9 | 3.6–3.7 |
| 65,536 | 2.5 | 4.7 |
| 2^24 | 4.3 | 9.2 |

The in-cache base case dominates large sorts here, and 32-bit sorting costs about half of 64-bit sorting. Idea 29 tries to get the 32-bit rate for 64-bit keys by using the prefix that a partition pass already implies.

## Kill test: one resident bucket at a time

Fresh seed 104729, 256 buckets with shared top 12 bits, ns per key, five rounds:

| Bucket size | VQSort uint64 | x86-simd-sort uint64 | Prefix tags | Tags / VQSort |
|---|---|---|---|---|
| 2,048 | 3.607–3.700 | 3.723–3.790 | 2.473–2.509 | 0.68 |
| 4,096 | 3.829–3.857 | 4.016–4.572 | 2.697–3.192 | 0.71 |
| 8,192 | 4.285–4.638 | 4.437–4.870 | 3.366–3.545 | 0.77 |

**Gate missed** (≤ 0.60 required at 4,096). Cycle counts on the development seed at 4,096 keys: tag build 0.8, VQSort uint32 4.6, gather 0.55, tie scan 0.43, copy back 0.25 cycles per key (2.3 GHz TSC). The 32-bit sort itself is about 52% of the 64-bit sort; the four extra passes over the bucket consume most of the remaining saving. A first, scalar tie scan cost 1.4 cycles per key; it was vectorized before the fresh measurement.

## End to end, out of place

Medians in ms, output allocated inside the timer with `MADV_HUGEPAGE` for every method, every output verified (`bad 0`). Raw rows: [e2e_fresh.csv](e2e_fresh.csv) (columns: n, distribution, seed, S, round, method, ms, ns/key, ok).

| N, input, seed | VQSort + copy | xss + copy | Partition + VQSort64 | Prefix tags | Tags vs best | Tags vs VQSort |
|---|---|---|---|---|---|---|
| 2^24 uniform 104729 | 210.1 | 208.8 | 174.0 | 157.6 | **1.104×** | 1.333× |
| 2^24 uniform 130363 | 201.2 | 206.6 | 157.8 | 133.3 | **1.183×** | 1.509× |
| 2^27 uniform 104729 | 1934.8 | 1874.3 | 1738.8 | 1539.5 | **1.129×** | 1.257× |
| 2^27 uniform 130363 | 1939.1 | 1878.2 | 1559.2 | 1307.6 | **1.192×** | 1.483× |
| 2^24 low40 control | 204.4 | 195.6 | 238.5 | 242.1 | 0.808× | 0.844× |
| 2^24 gauss control | 211.3 | 204.3 | 171.6 | 167.1 | 1.027× | 1.264× |

**Gate missed** in all four uniform cells. The partition pass alone (with output allocation) took 77.8–92.3 ms at 2^24. Because partition and allocation cost at least about 2.5 ns/key and the tags save about 1.1 ns/key in the bucket sort, the ratio against partition + VQSort64 cannot reach 1.30× with this mechanism: (2.5 + 3.9) / (2.5 + 2.8) ≈ 1.21 even with a perfect partition.

## What this shows

- **Idea 29 closes.** Halving the lane width works for the sort itself, but tag build, gather, tie scan and copy back cost about 2 cycles per key, and the partition cost is shared by the candidate and the known combination.
- **The reference set for out-of-place uint64 on AVX-512 must include partition + VQSort.** A simple 4,096- or 32,768-way write-combined partition followed by VQSort per bucket was 1.08–1.27× faster than the best library call (VQSort or x86-simd-sort after a copy) on uniform keys. This is a known combination, not a finding, but it is the strongest reference measured here.
- **On this host IPS2Ra and IPS4o are far behind** (sequential, in place, 2^24 uint64: 20.8–26.1 ns/key for IPS2Ra and 25.0–33.5 for IPS4o, against 10.3–12.2 for VQSort; [raw](inplace_refs_u64_16M.csv), [uint32](inplace_refs_u32_16M.csv)). The prior research also saw IPS2Ra far slower than VQSort. Neither is configured for AVX-512 base cases, so they are not the strongest references on this class.
- **Skewed keys break the partition.** With all keys in a few top buckets (`low40`), buckets exceed 8,192 keys and both partition variants lose (0.81–0.84×). A sample-based splitter would be needed, which would make it a known sample sort.

## Limitations

- One VM, one session. Process-to-process drift was up to about 30% (the same `vqsort_copy` cell ranged from 11.0 to 15.3 ns/key in development), so only same-process ratios are reported. No second host.
- The partition pass is a simple scalar loop with AVX-512 masked and streaming line stores. A faster partition helps the candidate and the reference equally.
- The claim and the kill gate were recorded in a local commit that could not be pushed: this session had no write access to the repository. The fresh seeds were the project's usual holdout seeds and were not used during development.
- In-place contracts were not screened end to end; the partition would then need an in-place block permutation (IPS2Ra style).

## Reproduce

```sh
# references: Highway a3f6f68 (cmake, -march=native, target hwy_contrib), x86-simd-sort 6e059b1
g++ -O3 -march=native -std=c++17 killtest.cpp -I$HWY -I$XSS/src $HWY/build/libhwy_contrib.a $HWY/build/libhwy.a -o killtest
g++ -O3 -march=native -std=c++17 e2e.cpp      -I$HWY -I$XSS/src $HWY/build/libhwy_contrib.a $HWY/build/libhwy.a -o e2e
for m in 2048 4096 8192; do ./killtest $m 12 256 104729; done
for s in 104729 130363; do THP=1 ./e2e 16777216 $s 7 12; THP=1 ./e2e 134217728 $s 5 15; done
for d in low40 gauss; do THP=1 ./e2e 16777216 104729 5 12 $d; done
```
