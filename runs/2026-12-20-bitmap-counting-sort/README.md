---
title: One-bit counting with a collision list for large uint32 arrays
date: 2026-12-20 09:10
verdict: failed
summary: Counting each key with one bit in an L2-sized table was correct but ran at 0.40-0.62x of the fastest AVX-512 sort on 16M-256M uniform uint32 keys. The work done inside the cache alone cost about two thirds of a complete vqsort.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512
idea: 18. Cache-resident 1-bit counting with a collision list
result: 0.397-0.620× on uniform uint32 at 16M, 64M and 256M keys (development seeds)
baseline: fastest of vqsort and x86-simd-sort AVX-512 qsort, same thread, same contract
closes: [1-bit counting sort with collision list for uniform uint32]
cost: not captured
speedup: 0.397-0.620
how: Split the keys by their top 10 or 11 bits so that each group's range of possible values fits in the CPU's fast L2 cache as a table of one bit per value. Mark each key's bit, keep a short list of keys that were already marked (duplicates), then read the table in order to write the sorted keys.
compared_with: Google's vqsort and Intel's x86-simd-sort, both using AVX-512 on the same core, plus a plain three-pass radix sort.
faster_where: Slower everywhere. At 16M keys it took 2.5 times as long as the fastest reference, at 64M 1.6 times and at 256M 1.8 times. Reading the bit table costs the same at any array size, and duplicates grow with the square of the size.
title_es: Conteo de un bit con lista de colisiones para arrays grandes de uint32
how_es: Repartir las claves por sus 10 u 11 bits altos para que el rango de valores de cada grupo quepa en la caché L2 como una tabla de un bit por valor. Marcar el bit de cada clave, guardar aparte las que ya estaban marcadas (duplicados) y recorrer la tabla en orden para escribir las claves ordenadas.
compared_with_es: vqsort de Google y x86-simd-sort de Intel, ambos con AVX-512 en el mismo núcleo, y un radix sort de tres pasadas.
faster_where_es: Más lento en todos los casos. Con 16M claves tardó 2,5 veces lo que la referencia más rápida, con 64M 1,6 veces y con 256M 1,8 veces. Recorrer la tabla cuesta lo mismo para cualquier tamaño y los duplicados crecen con el cuadrado del tamaño.
---

# One-bit counting with a collision list for large uint32 arrays

A cheap kill test of [idea 18](../../notes/ideas.md#18-cache-resident-1-bit-counting-with-a-collision-list),
the first run on an AVX-512 host. The candidate was always correct
(0 wrong outputs in 48 timed calls) and always slower.

## Mechanism

1. Histogram and scatter the keys into `2^B` buckets by their top `B` bits (B = 10 or 11).
2. For each bucket, set one bit per key in a bitmap of `2^(32-B)` bits (512 or 256 KiB, L2-resident). If the bit is already set, append the key to a collision list without a branch.
3. Decode the bitmap with AVX-512 `VPCOMPRESSB` of a 0..63 byte vector, one 64-bit word at a time, zeroing it as it goes.
4. Sort the collision list and splice it in from the back with `memmove`.

The hoped gain was two passes over memory instead of three to five.

## Contract and protocol (declared before the first timing)

- Keys: uint32, uniform from SplitMix64. Development seeds 271 (16M and 64M) and 1601 (256M). No fresh-seed run, because the candidate failed on development inputs.
- Immutable input. Every method writes the sorted keys to a reusable, pre-touched output and may use a reusable, pre-touched scratch array of N keys. References copy the input to the output and sort it in place, and the copy is timed.
- One thread pinned to CPU 2. Before every timed call the harness writes a 1 GiB buffer to evict caches. One warm-up round, then 5 (16M), 3 (64M) or 2 (256M) measured rounds with rotated method order.
- Every output was compared byte for byte with a vqsort result that was independently checked as sorted and with a multiset hash equal to the input.
- References: vqsort from Highway `a3f6f68fcc368e5e3025ca25805eabda9d8a456f` (runtime dispatch, AVX-512 on this host), x86-simd-sort `6e059b14975df2e3c74260ec905167a1be5a34ca` (`x86simdsortStatic::qsort`, AVX-512), and a three-pass 11-bit LSD radix sort written in the harness.
- Build: GCC 13.3.0, `-O3 -march=native -std=c++20`.

## Results

Medians in ms (range in parentheses). Ratio = fastest reference median ÷ candidate median.

| N | vqsort | x86-simd-sort | LSD radix | bcs, B=10 | bcs, B=11 | Best ratio |
|---:|---:|---:|---:|---:|---:|---:|
| 16M | 94.8 (91.6–95.7) | 99.3 (88.8–105.4) | 257.9 | 239.0 (233.4–324.2) | 253.2 | 0.397× |
| 64M | 487.5 (415.0–513.2) | 458.5 (457.5–465.3) | 958.1 | 739.2 (693.9–764.4) | 763.4 | 0.620× |
| 256M | 1762.6 (1682.0–1843.2) | 1873.5 (1665.4–2081.6) | — | 3129.0 (2949.0–3308.9) | 3161.3 | 0.563× |

Raw samples: [raw.csv](raw.csv).

## Why it failed

Phase timings for B=10 (two repetitions each, [phases.txt](phases.txt)), in ms:

| N | histogram | scatter | set bits | decode | splice | collisions | AVX-512 qsort of the same buckets |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 16M | 27–28 | 105–120 | 27–33 | 116–143 | 5 | 32,691 | 49–58 |
| 64M | 97–99 | 332–404 | 85–96 | 147–153 | 50–56 | 522,023 | 225–226 |
| 256M | 451–455 | 1452–1728 | 380 | 306–310 | 774–776 | 8,213,441 | — |

- **The bitmap finisher is slower than an in-cache sort.** After the same scatter, sorting each L2-resident bucket with x86-simd-sort took 49–58 ms at 16M and 225 ms at 64M. Setting, decoding and splicing took 148–181 and 282–305 ms. Decoding has to sweep all 2^32 bits (64M words) whatever the array size, about 150 ms here. That only pays off near N ≈ 2^32 / 64, and by then collisions are no longer rare.
- **Collisions grow as N².** About N²/2^33 keys repeat a value already seen. At 256M that is 3.1% of keys, and splicing took about 0.78 s.
- **The scatter alone is as expensive as a whole quicksort pass here.** The VM's memory is slow (about 5.6 GB/s single-thread `memcpy`). One 1024-bucket scatter cost about 5–6 ns/key, close to the 6.8–7.3 ns/key of a complete AVX-512 sort at 64M.
- An upper bound with a free scatter (only histogram, bit setting, decoding and splicing) would still be 0.83–1.0× at 64M. So no improvement to the scatter can rescue the mechanism.

## Side observations

- On this host vqsort and x86-simd-sort are within noise of each other at 16M–256M. Neither leads consistently, so both must be included as references.
- The simple LSD radix sort loses to both by 1.9–2.7× here, unlike the bandwidth-rich hosts where radix sorts usually compete on uniform uint32 keys.
- The host is noisy: the same method varied by up to 50% between separate invocations. See [hardware](../../notes/hardware.md#cloud-xeon-avx512).

## Reproduce

```sh
# references (pinned commits above) cloned into lab/ref, Highway built with CMake (Release)
R=lab/ref
g++ -O3 -march=native -std=c++20 -I$R/highway -I$R/x86-simd-sort/src \
  prototypes/agents/bitmap-counting-sort/bench.cpp \
  $R/highway/build/libhwy_contrib.a $R/highway/build/libhwy.a -o lab/bench
lab/bench uniform 67108864 271 3 vqsort,xss_avx512,lsd11,bcs10,bcs11
g++ -O3 -march=native -std=c++20 -I$R/x86-simd-sort/src prototypes/agents/bitmap-counting-sort/phases2.cpp -o lab/phases2
taskset -c 2 lab/phases2 67108864
```

Implementation: [prototypes/agents/bitmap-counting-sort](../../prototypes/agents/bitmap-counting-sort/).
Tokens and cost: not captured.
