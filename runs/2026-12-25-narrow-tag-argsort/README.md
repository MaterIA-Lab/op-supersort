---
title: Bucket-local narrow tags for uint32 argsort
date: 2026-12-25 10:40
verdict: failed
summary: Making each index local to its bucket lets key and index share one 32-bit tag, and the stable argsort ran 1.31–1.40× faster than the best library reference on fresh inputs of 16 and 64 million keys. It missed the preregistered gate at 4 million keys (1.10–1.13×), and against the same pipeline without narrow tags the mechanism itself contributed 1.15–1.23×.
model: claude-opus-5-5 (Claude Code, scheduled routine)
agent: claude
host: cloud-linux-xeon-avx512
idea: 20. Bucket-local narrow tags for uint32 argsort
result: 1.103–1.404× against the fastest library reference on six fresh primary cells (1.309–1.404× at 2^24 and 2^26); 1.15–1.23× against the same MSD pipeline with 64-bit tags
baseline: Fastest of VQSort and x86-simd-sort on (key, index) uint64 tags and x86-simd-sort keyvalue_qsort, each with ordinary and huge-page scratch
opens: [narrow-tag argsort for large arrays, with the wide-tag MSD pipeline as a required reference]
cost: not captured
speedup: 1.103–1.404
how: To return the sorted order of 32-bit numbers, existing sorters sort 64-bit pairs of (number, position). The idea first splits the numbers into a few thousand ranges in one pass. Inside a range, a position only needs about 11 bits and the number only the bits not fixed by its range, so both fit in a single 32-bit value, which vector instructions sort twice as many at a time.
compared_with: Google's vqsort and Intel's x86-simd-sort on 64-bit (number, position) pairs, and x86-simd-sort's key-value sort, each allowed huge-page scratch memory, plus the same splitting pipeline with 64-bit pairs inside each range.
faster_where: On fresh random 32-bit keys it was 1.31–1.40× faster than the best library at 16 and 64 million keys, but only 1.10–1.13× at 4 million and 0.97× at 1 million, so the registered gate (1.30× at all three sizes) failed. Against the same splitting step followed by ordinary 64-bit pairs it was 1.15–1.23× faster. On keys with only 1,000 distinct values it was slower (0.66×).
title_es: Etiquetas estrechas locales a cada cubeta para argsort de uint32
how_es: Para devolver el orden de números de 32 bits, los ordenadores existentes ordenan pares de 64 bits (número, posición). La idea primero reparte los números en unos miles de rangos en una pasada. Dentro de un rango, la posición solo necesita unos 11 bits y el número solo los bits que el rango no fija, así que ambos caben en un único valor de 32 bits, y las instrucciones vectoriales ordenan el doble a la vez.
compared_with_es: vqsort de Google y x86-simd-sort de Intel sobre pares de 64 bits (número, posición), y la ordenación clave-valor de x86-simd-sort, todos con memoria auxiliar en páginas grandes, además del mismo reparto seguido de pares de 64 bits dentro de cada rango.
faster_where_es: Con claves aleatorias nuevas de 32 bits fue entre 1,31 y 1,40 veces más rápido que la mejor biblioteca con 16 y 64 millones de claves, pero solo 1,10–1,13 veces con 4 millones y 0,97 veces con 1 millón, así que el umbral registrado (1,30 veces en los tres tamaños) no se cumplió. Frente al mismo reparto seguido de pares de 64 bits normales fue entre 1,15 y 1,23 veces más rápido. Con claves de solo 1.000 valores distintos fue más lento (0,66 veces).
---

# Bucket-local narrow tags for uint32 argsort

[Idea 20](../../notes/ideas.md#20-bucket-local-narrow-tags-for-uint32-argsort) · [Protocol, written before the candidate existed](protocol.md) · [Source](../../prototypes/agents/narrow-tag-argsort/README.md)

## Mechanism

Argsort of uint32 keys: return the stable permutation that sorts the keys. On this host it costs 2–2.5× a key-only sort, because the references carry a 32-bit index through every level ([headroom run](../2026-12-25-avx512-core-headroom/README.md)).

1. Two read passes: exact min/max, then a histogram of the top `DB` significant bits of `key − min` (`DB = floor(log2(N / 2048))`, at most 14).
2. One stable write-combining scatter of `(key − min) << 32 | i` into a huge-page scratch array, in 64-byte lines with streaming stores.
3. For each bucket of `m` tags (about 2,048–4,096, L1/L2 resident): `L = ceil(log2 m)` bits for the local position `j`, and the remaining `32 − L` bits for the top of the key remainder. Sort the 32-bit tags `rem << L | j` with VQSort (16 lanes). If remainder bits had to be dropped, adjacent tags with equal kept bits are re-ordered by full key with a stable insertion step. Write `global index = T[j]` for each sorted tag. Buckets larger than 2^20 fall back to sorting their 64-bit tags.

Local positions follow input order and every tie is broken by local position, so the output is stable. All outputs were checked as stable permutations with non-decreasing keys.

## Results

Host `cloud-linux-xeon-avx512`, one thread on CPU 2, input and output flushed before each call, all scratch allocated and freed inside the timer. One warm-up plus 7 measured rounds (5 for the ablation) with rotated order; medians. The frozen evaluation binary's hash is in [binary.sha256](binary.sha256). Raw samples: [eval.csv](eval.csv), [ablation.csv](ablation.csv); recompute with `python3 analyze.py eval.csv`. 441 + 120 timed calls, 0 verification failures. `xss_kv32` is not stable (63 of its outputs reordered ties); the contract allowed that for references.

Primary cells (fresh seeds, uniform uint32 keys):

| N | seed | fastest reference | its median | narrow tags | ratio |
|---:|---:|---|---:|---:|---:|
| 2^22 | 104729 | xss_kv32 | 10.17 ns/key | 9.00 | 1.130 |
| 2^22 | 130363 | xss_kv32_huge | 8.64 | 7.83 | 1.103 |
| 2^24 | 104729 | xss_kv32_huge | 11.60 | 8.30 | 1.398 |
| 2^24 | 130363 | xss_tags_huge | 11.45 | 8.75 | 1.309 |
| 2^26 | 104729 | xss_kv32_huge | 13.18 | 9.61 | 1.372 |
| 2^26 | 130363 | xss_kv32_huge | 13.05 | 9.30 | 1.404 |

Gate (≥ 1.30× in all six): **failed** at 2^22. Controls (seed 104729): 2^20 uniform 0.974×; 2^24 with 1,000 distinct values 0.664× (the references get faster on duplicates, 5.35 ns/key, while the candidate does not); 2^24 with only 20 random low bits 1.407×.

Ablation (`msd_wide_2048`: identical min/max, histogram and scatter, then VQSort on each bucket's 64-bit tags in place), separate run:

| N | seed | best reference | wide-tag MSD | narrow tags | narrow ÷ wide gain |
|---:|---:|---:|---:|---:|---:|
| 2^22 | 104729 | 10.85 ns/key | 11.02 (0.984×) | 9.57 (1.134×) | 1.15× |
| 2^22 | 130363 | 10.85 | 11.03 (0.983×) | 9.48 (1.144×) | 1.16× |
| 2^24 | 104729 | 11.41 | 10.03 (1.138×) | 8.18 (1.396×) | 1.23× |
| 2^24 | 130363 | 11.88 | 10.88 (1.092×) | 8.67 (1.369×) | 1.25× |
| 2^26 | 104729 | 14.19 | 11.59 (1.225×) | 9.78 (1.452×) | 1.19× |
| 2^26 | 130363 | 13.65 | 11.58 (1.178×) | 9.82 (1.390×) | 1.18× |

**Late reference check.** VQSort's `K32V32` key-value type (compares only the 32-bit key) was missed in the protocol. A later run at seed 104729 ([k32v32_check.csv](k32v32_check.csv)) gave `vq_k32v32` 11.13, 12.24 and 13.31 ns/key at 2^22, 2^24 and 2^26, slower than the best reference in each cell (10.05, 10.98, 12.29), so the tables above are unchanged. In that run the candidate reached 1.122, 1.281 and 1.281×, below the evaluation's ratios: run-to-run noise on this host is enough to move ratios by ±0.1.

## Interpretation

- **The candidate's own mechanism is worth 1.15–1.25×**, measured against the same pipeline with ordinary 64-bit tags. The rest of the gain at large N comes from replacing the top partition levels with one radix pass, which is a known composition (MSD radix plus a SIMD sort per bucket). The wide-tag MSD pipeline itself beats the libraries by 1.09–1.23× at 2^24–2^26 and has to be a reference from now on.
- **Where the time goes** (development seed, 2^24, separate phase probe): min/max 0.25 ns/key, histogram 0.7, scatter 4.4–5.3, buckets 3.4 (of which VQSort on 32-bit tags about 2.7). The scatter, a known component, is now the largest cost; on this host it runs at about 9 cycles per key.
- **Why small N fails:** at 2^22 the references sort mostly in cache (8.6–10.2 ns/key) while the scatter cost per key stays fixed; at 2^20 (512 buckets) the whole problem fits in cache for the references too, and the extra passes of the candidate cancel the narrower tags (0.97×).
- **Duplicate-heavy keys:** with 1,000 distinct values the references' partition stops early on equal keys; the candidate still scatters and sorts every bucket. A run-length or equal-key check would be needed before this is a library default.

No result here reaches 1.5× against the libraries on an evaluation cell under the registered gate, and the mechanism's isolated gain is below 1.3×, so no owner escalation is needed.

## Limitations

- One host, noise about ±10% between runs (the same reference moved from 10.17 to 10.85 ns/key between the evaluation and the ablation run). Ratios near 1.3 should not be read to two decimals.
- The development tuning chose the 2,048 target on seeds 271 and 1601 only; the in-place fallback for oversized buckets was changed after the evaluation (it copied before); the primary cells never use it.
- Not compared: IPS2Ra-based argsort, radix argsort libraries with key-value support. The ablation stands in for the obvious MSD composition.

## Next steps

- Register a new run for N ≥ 2^24 with `msd_wide` as a required reference, on a second host. The mechanism needs to give ≥ 1.3× over that reference to count; today it gives 1.15–1.25×.
- Narrower still: buckets of ≤ 256 elements would allow 16-bit local positions and 16-bit key bits (32 lanes per vector with `vpcompressw`), but need a second scatter level; estimate before building.
- Reduce the scatter: it is shared by the candidate and the ablation, so a cheaper scatter raises both and does not change the mechanism's ratio.
