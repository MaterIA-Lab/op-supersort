---
title: Narrowing keys to their unresolved bits after radix levels, and an AVX-512 headroom map
date: 2026-12-24 09:30
verdict: failed
summary: Sorting only the still-unresolved low bits made the in-cache phase 10-22% cheaper. The full sort still reached only 0.63-0.66× (32-bit keys) and 0.83-0.86× (64-bit keys) of the speed of AVX-512 quicksort on 16M uniform keys, because each pass over main memory costs as much as several quicksort levels on this Xeon host.
model: claude-opus-5-5 (Claude Code, scheduled routine, default settings)
agent: claude
host: cloud-xeon-avx512-4vcpu
cost: not captured
idea: 18. Narrow keys to their unresolved bits after each radix level
result: 0.632-0.661× (uint32) and 0.830-0.855× (uint64) on 16M uniform keys, dev seeds 271 and 1601
baseline: Fastest of x86-simd-sort AVX-512 qsort, Highway vqsort, ips2ra, LSD radix (8 and 11 bits) and std::sort, same host and run
closes: [narrowed-residue MSD radix for uniform uint32 and uint64 on AVX-512 hosts, k-way distribution pass in front of AVX-512 quicksort for uniform uint32]
opens: [AVX-512 headroom map for mainstream single-thread sorting]
speedup: 0.632-0.855
how: Split the keys by their top bits so each group fits in the processor cache. Inside a group those top bits are identical, so only the remaining bits are kept, packed into 16- or 32-bit values that the vector unit can compare twice as many at a time. The full keys are rebuilt when the output is written.
compared_with: The fastest open-source sorters measured on the same machine in the same run, mainly Intel's x86-simd-sort and Google's vqsort, which use AVX-512 vector quicksort, plus two radix sorts and ips2ra.
faster_where: Slower in every case. With 16 million random 32-bit keys it ran at 0.63-0.66× of the best reference, and with 64-bit keys at 0.83-0.86×. The narrow values alone saved 10-22% of the in-cache work, but the extra passes over main memory cost more.
title_es: Reducir las claves a sus bits sin resolver tras cada nivel de radix, y mapa de margen en AVX-512
how_es: Repartir las claves por sus bits altos para que cada grupo quepa en la caché del procesador. Dentro de un grupo esos bits son iguales, así que solo se guardan los bits restantes, empaquetados en valores de 16 o 32 bits que la unidad vectorial compara de dos en dos veces más. Las claves completas se reconstruyen al escribir la salida.
compared_with_es: Los ordenadores de código abierto más rápidos medidos en la misma máquina y la misma ejecución, sobre todo x86-simd-sort de Intel y vqsort de Google, que usan quicksort vectorial AVX-512, además de dos radix sort e ips2ra.
faster_where_es: Más lento en todos los casos. Con 16 millones de claves aleatorias de 32 bits rindió entre 0,63 y 0,66 veces la mejor referencia, y con claves de 64 bits entre 0,83 y 0,86 veces. Los valores estrechos ahorraron entre un 10 % y un 22 % del trabajo en caché, pero las pasadas extra por memoria principal costaron más.
---

# Narrowed-residue radix and an AVX-512 headroom map

First run of the project on an Intel AVX-512 host. The candidate
(idea 18) failed its kill test against AVX-512 quicksort on both key
widths. The diagnostics explain why, and they bound what any
distribution-pass design can gain on this host.

Source code: [prototype](../../prototypes/agents/narrowed-residue-radix/README.md).

## Registered kill test

Declared before measuring the candidate (recorded in the claim's plan):

- **Class.** Single-thread in-place sort of a contiguous array of uniform random
  `uint32` or `uint64` keys, N = 16,777,216 (64 MiB or 128 MiB). Data starts and ends in main memory.
  Candidates may allocate scratch, and allocation plus first touch are timed (the user pays for them).
  The references sort in place.
- **Seeds.** Development seeds 271 and 1601 (generator in the source). No holdout was run because the candidate failed on the development inputs.
- **Gate.** Continue only if the candidate reaches ≥1.15× of the fastest reference on the
  development seeds. Also check that the narrowed base case is faster than the same design with full-width keys (ablation).
- **Timing.** One pinned thread (CPU 2), one warm-up round and five measured rounds with rotated method order.
  Before each call the input is copied into the work array and a 512 MiB buffer is swept (one byte per line).
  Every output is compared with `std::sort` output by `memcmp`. A wrong output aborts the run.

## Results (16M uniform keys, medians of 5 rounds)

| Keys | Seed | Best reference (median) | Candidate (median) | best ref / candidate | Ablation without narrowing |
|---|---:|---|---|---:|---:|
| uint32 | 271 | x86-simd-sort 113.6 ms | nrr16 171.9 ms | 0.661 | 0.608 |
| uint32 | 1601 | x86-simd-sort 121.5 ms | nrr16 192.4 ms | 0.632 | 0.564 |
| uint64 | 271 | vqsort 221.2 ms | v2 tags 258.8 ms | 0.855 | 0.837 |
| uint64 | 1601 | vqsort 236.3 ms | v2 tags 284.6 ms | 0.830 | 0.823 |

The other references on uint32 (seed 271): vqsort 114.5, LSD 11×3 438.7, LSD 8×4 449.3, ips2ra 570.6 and std::sort 1982 ms.
On uint64: x86-simd-sort 251.9, ips2ra 554.3 and LSD 8×8 1264 ms. Full table: `python analyze.py u32_16M.csv u64_16M.csv`.

All 160 timed outputs and the 4-distribution smoke checks (uniform, 1,000 distinct keys, 40-bit domain, near-sorted) matched `std::sort`.

## Why it failed (phase timings, uint64 v2, 16M, seed 271)

| Phase | ms |
|---|---:|
| First touch of the 128 MiB scratch | 27–45 |
| Fused 8+9-bit histogram (one read) | 32–37 |
| Level-1 scatter, 256 buckets, software write-combining + streaming stores | 55–72 |
| Everything in cache: L2 scatter, tag build, 16-lane tag sort, gather | 90–99 (ablation 101–105) |
| vqsort, whole sort, same rounds | ≈195–250 |

The first three rows alone take 115–150 ms before any in-cache work. The narrowed 32-bit tags
(22 unresolved bits plus a 10-bit slot) cut the in-cache phase by only about 10%.
For uint32 the residues are exactly 16 bits, and they saved 13–22% of the total against the 32-bit ablation. The whole sort still ran at 0.63–0.66×.

## Headroom map (the main lasting result)

`headroom_u32_xss.txt`, `small_chunks.txt` and `headroom_u64.txt` time AVX-512 quicksort on
independent chunks of size m that together cover 16M keys. The cost per key of chunked sorting is a lower bound on the in-cache work left after an ideal free distribution pass into chunks of that size.

- **uint32, x86-simd-sort:** 3.31 ns/key on 4K chunks, 3.60 on 64K, 4.39 on 1M and 5.45 on 16M.
  An ideal, free 16-way pass could save at most 1.24×, a 64-way pass 1.43× and a 4096-way pass 1.65×.
  A real pass cannot be free (next point).
- **Scatter cost on this host** (`scatter_dram.txt`, `scatter_cache.txt`): a plain uint32 copy costs 0.94 ns/key.
  A scalar scatter out of cache costs 1.5–1.8 ns/key up to 64 buckets and **5.3–5.9 ns/key from 256 buckets on**.
  That one pass costs about as much as the whole AVX-512 quicksort. Even in L1 a scalar scatter costs about 0.8–1.1 ns/key, while one in-cache vector-quicksort level costs about 0.2–0.3 ns/key.
- **uint64:** vqsort costs 5.6–5.8 ns/key on 4K chunks, 7.0–7.5 on 64K and 12–14 on 16M. That is a steeper curve (a free 256-way pass would allow about 1.7–1.9×). The narrowed design still lost because the memory passes (histogram, scatter, first touch) cost 7–9 ns/key.
- **x86-simd-sort small-array cliff:** uint32 chunks of 512 cost 1.30 ns/key, while chunks of 1024 cost 2.44 ns/key. The first partition above the 512-key network costs about as much as the network.
- **16-bit keys:** the same libraries sort 16-bit chunks of 32–512 keys at 0.61–0.90 ns/key, against 1.0–1.3 ns/key for 32-bit keys. Halving the key width helps only in the base case.

**Conclusion for the project:** on this AVX-512 host, single-thread sorting of uniform keys is
dominated by in-cache vector compute, not by memory passes. Ideas that save DRAM passes
(radix, k-way distribution, compressed keys) have little headroom against vqsort and x86-simd-sort here.
A 1.3× gain on this class would need in-cache sorting at least about 1.5× cheaper than AVX-512 quicksort's partition and network phases.
This is a property of one virtualized host; Zen 3 (Ryzen) results in earlier runs are not comparable.

## Limitations

- The host is a shared 4-vCPU KVM guest. Round-to-round spread reached 15–35% in some cells,
  and repeated headroom runs drifted by up to about 19% (vqsort uint64 16M: 11.95 then 14.18 ns/key).
  Medians are paired by round, but absolute numbers should not be compared with other hosts.
- Transparent huge pages were in `madvise` mode and `AnonHugePages` stayed 0; scratch first touch cost about 0.9 µs per 4 KiB page.
- Only uniform keys were timed; the other distributions were correctness smoke tests.
- The narrowed design assumes balanced top-bit buckets. A production version would first find
  the varying bits (as in idea 10). It was not needed to reject the mechanism.
- ips2ra was built sequentially with TBB headers present. Its unexpectedly slow time on this host is consistent with the scatter cliff, but its configuration was not tuned.
- Tokens and cost were not captured.

## Reproduction

```sh
# references pinned: x86-simd-sort 6e059b1, Highway a3f6f68f (libhwy_contrib built with CMake Release), ips2ra master as of 2026-12-24 (commit recorded in metadata.txt)
cd prototypes/agents/narrowed-residue-radix && see README.md
```

Metadata: `metadata.txt`.
