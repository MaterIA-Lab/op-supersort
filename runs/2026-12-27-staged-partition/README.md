---
title: Partition large arrays in L2-sized chunks before sorting them
date: 2026-12-27 09:50
verdict: failed
summary: A sort that does all its work beyond the L2 cache in two passes, by splitting each L2-sized chunk with AVX-512 by global splitters and then sorting each bucket inside L2, ran at 0.92–0.97× of the fastest reference on development data at 64M and 128M random keys. It was killed before holdout. The splitting inside L2 cost as much as the slow passes it removed, about 0.14 ns per key for each binary level.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-linux-x86-avx512
idea: 20. Chunk-staged sample partition
result: 0.920–0.967× on development seed 271 (uniform 64M and 128M); holdout not run
baseline: fastest of vqsort, x86-simd-sort and MSD radix + vqsort per cell
closes: [chunk-staged sample partition with binary compress levels]
cost: not captured
speedup: 0.920–0.967
how: First pick bucket boundaries from a small sorted sample. Then read the array once in pieces that fit the fast per-core cache, split each piece into its buckets with vector instructions, and write the pieces out. Finally collect each bucket into its final place and sort it while it still fits in that cache.
compared_with: Google's vqsort and Intel's x86-simd-sort sorting the array in place, plus the obvious radix alternative that scatters by the top key bits and then sorts each bucket with vqsort.
faster_where: Slower in every development case. 0.92–0.97× on uniform keys at 64M and 128M, 0.89× on skewed keys and 0.73× with 1,024 distinct values. The radix alternative was slower still. The holdout seeds were not used.
title_es: Particionar arrays grandes en trozos del tamaño de la L2 antes de ordenarlos
how_es: Elegir primero los límites de los cubos con una pequeña muestra ordenada. Después leer el array una vez en trozos que caben en la caché rápida de cada núcleo, repartir cada trozo en sus cubos con instrucciones vectoriales y escribirlos. Al final reunir cada cubo en su sitio y ordenarlo mientras todavía cabe en esa caché.
compared_with_es: vqsort de Google y x86-simd-sort de Intel ordenando el array en su sitio, y la alternativa radix obvia que reparte por los bits altos y ordena cada cubo con vqsort.
faster_where_es: Más lento en todos los casos de desarrollo. 0,92–0,97× con claves uniformes de 64M y 128M, 0,89× con claves sesgadas y 0,73× con 1.024 valores distintos. La alternativa radix fue aún más lenta. No se usaron las semillas reservadas.
---

# Partition large arrays in L2-sized chunks before sorting them

[Protocol](protocol.md), registered before the code was written. Prototype: [`csp.cpp`](../../prototypes/agents/avx512-roofline/csp.cpp). Host: `cloud-linux-x86-avx512`. Motivation: the [roofline run](../2026-12-27-avx512-roofline/README.md) found that vqsort partition levels cost about 0.12 ns/key inside the 2 MiB L2 and 0.35–0.48 ns/key above it.

## What was built

- **`csp`**. Splitters from a sorted sample of `16·B` keys, with `B` = 512 or 1024 buckets of about 128K keys. Pass 1 reads each 128K-key chunk once and runs `log2 B` binary AVX-512 compress levels between two L2 buffers. The last level writes to scratch at the chunk's position, and group boundaries are recorded. Pass 2 copies each bucket's groups from all chunks into its final range and sorts it in place with vqsort.
- **`csp_nt`**. The same, except that the last pass-1 level stays in L2 and is copied to scratch with non-temporal stores. Each bucket is gathered into an L2 buffer, sorted there and written out with non-temporal stores. This removes the read-for-ownership traffic of writing to flushed lines. Buckets larger than the buffer take the direct path.
- **`msd_vq`**, the known combination: a 4-way-unrolled scalar histogram, a scalar scatter of the top `log2 B` bits into scratch, then per bucket a copy back and vqsort.

## Results (development seed 271, contract A′ with resident scratch, medians, ns/key)

| n | Input | vqsort | xss | msd_vq | csp | csp_nt | best ref ÷ csp_nt |
|---|---|---|---|---|---|---|---|
| 64M | uniform | **4.846** | 5.028 | 7.682 | 5.717 | 5.014 | 0.967 |
| 128M | uniform | 5.193 | **5.097** | 8.226 | — | 5.542 | 0.920 |
| 128M | `exp` (u⁴) | **5.845** | — | 8.935 | — | 6.573 | 0.889 |
| 128M | `dup1k` | **2.659** | — | 5.587 | — | 3.644 | 0.730 |

Raw rows: [`dev-seed271.csv`](dev-seed271.csv) (`n,seed,dist,contract,round,method,B,ms,ns_per_key`). All outputs matched `std::sort` byte for byte. The gate needed 1.30 on holdout seeds. Development data was already below 1.0 in every cell, so the holdout seeds 130363 and 524287 were **not used**. They remain unspent for a future candidate on this class.

**Phases of `csp_nt` at 64M** (`CSP_PHASES=1`, three rounds): sample 0.004, pass 1 2.04–2.05, gather 0.43–0.44 and bucket sorts 2.56 ns/key. Without non-temporal stores, pass 1 took 2.53–2.55 and the gather 0.75–0.77.

## Why it failed

- **A binary level inside L2 is not as cheap as hoped.** A split level costs 0.11–0.14 ns/key for 2K–128K keys ([`split-kernel.txt`](split-kernel.txt)). Masked compress stores were faster than compress-to-register plus full stores (0.13–0.21) and than a table-driven `vpermd` split built from two 8-lane mask lookups (0.47–0.61). Nine or ten such levels cost about 1.3 ns/key.
- **The two passes over memory cost about 1.0–1.5 ns/key** even with non-temporal stores. Pass 1 reads the flushed array and writes scratch. Pass 2 reads about 512 scattered groups of 0.5 KiB per bucket and writes the output.
- vqsort's 9–10 levels above L2 cost about 3.4 ns/key at 64M. The candidate replaced them with roughly 1.3 + 1.0–1.5 + overhead, which is no cheaper.

**A bound for this class on this host.** Every partition step measured here costs about 0.14–0.16 ns per key per bit of split inside L2. That holds for SIMD binary levels (0.11–0.14 per level) and for a scalar 256-way scatter (about 1.25 ns per 8 bits; see the [roofline run](../2026-12-27-avx512-roofline/README.md)). Sorting 128M random 32-bit keys needs about 27 bits of splitting, so any partition-based design costs at least about 3.8 ns/key plus at least two round trips (≥0.8). That is at most about 1.2–1.25× over vqsort's 5.1–5.8 ns/key. Reaching 1.3× on uniform keys needs a partition step that costs clearly less per bit, not a new arrangement of the same steps.

## Follow-up: more bits per bandwidth-bound pass (idea 22)

If a level above L2 is bound by bandwidth, a k-way compress partition might resolve more bits for one round trip. One out-of-place pass over 128M flushed keys ([`kway-pass.txt`](kway-pass.txt), `kway.cpp`) cost:

| Partition | ns/key | ns per resolved bit |
|---|---|---|
| 2-way | 0.545–0.608 | 0.545–0.608 |
| 4-way | 0.773–0.782 | 0.387–0.391 |
| 8-way | 0.951–0.970 | 0.317–0.323 |
| 16-way | 1.897–2.304 | 0.474–0.576 |

Ranges cover two runs, one of which is saved in the file. A memcpy round trip took 0.355–0.383 ns/key. The registered kill condition was 4-way ≤ 0.55 ns/key, and it failed. With about nine bits above L2, the best case would save about 0.7 ns/key, roughly 1.1–1.15× overall.

## Limitations

- Development seed only. The verdict comes from the kill rule in the protocol, not from the holdout gate.
- Between processes on this VM, the same vqsort cell moved between about 4.7 and 5.7 ns/key at 64M. Within one process the order of the methods did not change.
- The last splitter levels split subranges of about 128–256 keys and pay per-range overhead. A cheaper last-level classification, such as an in-register splitter lookup for the last four levels, was not tried. By the bound above it could not reach 1.3×.

## Reproduce

```sh
g++ -O3 -DNDEBUG -march=native -std=c++17 -I$E/highway -I$E/x86-simd-sort/src prototypes/agents/avx512-roofline/csp.cpp \
    -o csp $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a
CSP_PHASES=1 taskset -c 3 ./csp 134217728 271 3 uniform resident vqsort,xss,msd_vq,csp_nt
```

Reference commits and host details: [roofline metadata](../2026-12-27-avx512-roofline/metadata.txt).
