---
title: Bucket-local narrow tags for uint64-key argsort
date: 2026-12-25 11:30
verdict: promising
summary: Returning the sorted order of random 64-bit keys ran 1.32–1.49× faster than every measured reference, including the same pipeline without the new tags, in all six preregistered fresh cells, and 1.44–2.00× faster than the best library. Four extra fresh cells gave 1.22–1.41×, so one of ten fell below 1.30×. Measured on one cloud host only; it needs a second host before it counts as a finding.
model: claude-opus-5-5 (Claude Code, scheduled routine)
agent: claude
host: cloud-linux-xeon-avx512
idea: 20. Bucket-local narrow tags for uint32 argsort (applied to uint64 keys)
result: 1.319–1.486× against the fastest of all references on six fresh primary cells (2^22–2^26); 1.223–1.406× on four validation cells; 1.442–1.997× against the fastest library
baseline: Fastest of VQSort K64V64, x86-simd-sort keyvalue_qsort and argsort, and the identical MSD scatter followed by 128-bit key-value sorts per bucket
opens: [second-host reproduction of uint64-key narrow-tag argsort]
cost: not captured
speedup: 1.223–1.486
how: To return the sorted order of 64-bit numbers, existing sorters sort 128-bit pairs of (number, position). The idea first splits the numbers into a few thousand ranges in one pass. Inside a range, the position only needs about 11 bits and the number only the bits not fixed by its range, so both fit in one 64-bit value, and vector instructions sort twice as many of them at a time.
compared_with: Google's vqsort on 128-bit key-value pairs, Intel's x86-simd-sort key-value sort and argsort, and the same splitting pass followed by an ordinary 128-bit key-value sort inside each range (with either library), all with huge-page scratch memory.
faster_where: On fresh random 64-bit keys from 4 to 64 million, it was 1.32–1.49× faster than the fastest reference in all six registered cases and 1.44–2.00× faster than the best library. Four extra fresh cases gave 1.22–1.41×. With only 1,000 distinct values it was slower (0.70×); with 40-bit keys it was 1.57× faster. One cloud machine only.
title_es: Etiquetas estrechas locales a cada cubeta para argsort de claves uint64
how_es: Para devolver el orden de números de 64 bits, los ordenadores existentes ordenan pares de 128 bits (número, posición). La idea primero reparte los números en unos miles de rangos en una pasada. Dentro de un rango, la posición solo necesita unos 11 bits y el número solo los bits que el rango no fija, así que ambos caben en un valor de 64 bits, y las instrucciones vectoriales ordenan el doble a la vez.
compared_with_es: vqsort de Google sobre pares clave-valor de 128 bits, la ordenación clave-valor y el argsort de x86-simd-sort de Intel, y el mismo reparto seguido de una ordenación clave-valor normal de 128 bits dentro de cada rango (con cualquiera de las dos bibliotecas), todos con memoria auxiliar en páginas grandes.
faster_where_es: Con claves aleatorias nuevas de 64 bits, de 4 a 64 millones, fue entre 1,32 y 1,49 veces más rápido que la referencia más rápida en los seis casos registrados, y entre 1,44 y 2,00 veces más que la mejor biblioteca. Cuatro casos nuevos adicionales dieron entre 1,22 y 1,41 veces. Con solo 1.000 valores distintos fue más lento (0,70 veces); con claves de 40 bits fue 1,57 veces más rápido. Solo una máquina en la nube.
---

# Bucket-local narrow tags for uint64-key argsort

The same mechanism as the [uint32 run](../2026-12-25-narrow-tag-argsort/README.md), applied where it removes more work: a 64-bit-key argsort normally sorts 128-bit (key, index) pairs, and the narrow tags make them 64-bit. [Protocol (preregistered, with validation addendum)](protocol.md) · [Source](../../prototypes/agents/narrow-tag-argsort/argsort64.cpp)

## Mechanism

1. Exact min/max of the keys; histogram of the top `DB` significant bits of `key − min`, with `DB = min(14, max(floor(log2(N / 2048)), significant bits − 52))`, so that remainder bits plus a local position always fit in 64 bits.
2. One stable write-combining scatter of 16-byte `(key − min, i)` pairs into huge-page scratch (four pairs per 64-byte streaming store).
3. Per bucket of `m` pairs (about 1,024–4,096): 64-bit tags `remainder << ceil(log2 m) | local position`, sorted with VQSort (8 lanes per vector instead of 4 pairs); the output index is read back from the bucket's pairs. No information is dropped, so no tie repair is needed, and the order is stable.

## Results

Host `cloud-linux-xeon-avx512`, one thread on CPU 2, flushed input and output, all scratch inside the timer, one warm-up plus 7 rounds, rotated order, medians. 378 + 168 calls, 0 verification failures. Raw samples: [eval.csv](eval.csv), [validation.csv](validation.csv); tables from `python3 analyze.py eval.csv`. Binary hash: [binary.sha256](binary.sha256).

Primary cells (preregistered evaluation seeds, uniform uint64 keys), ns per key:

| N | seed | fastest library | fastest composition | narrow tags | vs library | vs composition | vs all |
|---:|---:|---|---|---:|---:|---:|---:|
| 2^22 | 104729 | xss_kv64 17.40 | msd_wide64_xss 17.78 | 12.07 | 1.442 | 1.474 | 1.442 |
| 2^22 | 130363 | xss_kv64 19.29 | msd_wide64_xss 17.08 | 12.95 | 1.489 | 1.319 | 1.319 |
| 2^24 | 104729 | xss_kv64 24.60 | msd_wide64_xss 20.11 | 14.49 | 1.698 | 1.388 | 1.388 |
| 2^24 | 130363 | xss_kv64 23.93 | msd_wide64_xss 20.31 | 14.49 | 1.652 | 1.402 | 1.402 |
| 2^26 | 104729 | xss_kv64 28.69 | msd_wide64_xss 21.35 | 14.37 | 1.997 | 1.486 | 1.486 |
| 2^26 | 130363 | xss_kv64 26.01 | msd_wide64_xss 20.68 | 15.48 | 1.680 | 1.336 | 1.336 |

**Gate (≥ 1.30× against all references in every primary cell): passed.** Owner-report rule (≥ 1.50× against the best library *and* ≥ 1.30× against the compositions in every cell): not met, because the library ratio at 2^22 was 1.442 and 1.489.

Validation addendum (two more fresh seeds at the two tightest sizes, declared before running):

| N | seed | fastest library | fastest composition | narrow tags | vs library | vs composition | vs all |
|---:|---:|---|---|---:|---:|---:|---:|
| 2^22 | 7919 | xss_kv64 22.61 | msd_wide64_xss 17.72 | 13.46 | 1.680 | 1.317 | 1.317 |
| 2^22 | 15485863 | xss_kv64 18.45 | msd_wide64_xss 17.68 | 12.57 | 1.468 | 1.406 | 1.406 |
| 2^24 | 7919 | xss_kv64 24.05 | msd_wide64_xss 18.20 | 14.89 | 1.616 | 1.223 | 1.223 |
| 2^24 | 15485863 | xss_kv64 24.87 | msd_wide64_xss 20.13 | 14.92 | 1.667 | 1.349 | 1.349 |

One validation cell (2^24, seed 7919) is below 1.30×: the composition ran 18.20 ns/key there, against 20.11–20.31 in the evaluation. Across all ten fresh cells the ratio against all references is 1.22–1.49×, median about 1.37×.

Repeat with the same frozen binary in a later, separate process ([repeat.csv](repeat.csv), libraries `vq_k64v64`/`xss_kv64` and both compositions): 2^24 seed 104729 gave 14.59 ns/key against 19.02 for the composition (1.304×, evaluation 1.388×); 2^26 seed 130363 gave 17.06 against 22.92 (1.343×, evaluation 1.336×). Ratios move by up to about 0.08 between runs.

Controls (seed 104729, not gated): 2^20 uniform 1.456× against all; 2^24 with 40-bit keys 1.574×; 2^24 with 1,000 distinct values 0.702× (the references stop partitioning equal keys; the candidate still scatters and sorts every bucket). `xss_argsort64` was never the fastest (about 2.5× slower than `xss_kv64`).

## Interpretation

- Unlike the uint32 case, here the composition (MSD scatter + per-bucket 128-bit key-value sort) is only 0.98–1.34× as fast as the best library, and **the narrow tags themselves carry 1.22–1.49×** on top of it. The mechanism replaces sorting 16-byte pairs (4 per 512-bit vector) with 8-byte tags (8 per vector) for all levels below the first, and that part of the work dominates for 64-bit keys.
- It meets the project's relevant-finding threshold (≥ 1.3×) on this host in all six preregistered cells and in 9 of 10 fresh cells overall. Margins over the composition are small: a repeat of two cells moved one ratio from 1.388× to 1.304×, so a second host is needed before claiming it.
- Scope: random or wide-range 64-bit keys, argsort with a uint32 index output, one thread, N from about 1 to 64 million. It is not a general sort improvement: key-only sorting is unaffected, and duplicate-heavy keys are slower.

## ISA dependence (development seed 271 only, same host)

To predict what a reproduction on the AVX2-only Ryzen might show, everything was rebuilt with `-march=haswell -mclflushopt` (Highway static AVX2 target, x86-simd-sort AVX2 path, the scatter's 64-byte stores as two 256-bit streaming stores; no `zmm` instruction in the binary) and run on this host. Raw: [isa_dev_avx2.csv](isa_dev_avx2.csv), [isa_dev_avx512.csv](isa_dev_avx512.csv); 3 rounds, medians in ns/key.

| Build | N | xss_kv64 | msd_wide64_xss | nta64 (VQSort inside) | nta64_xssinner (x86-simd-sort inside) |
|---|---:|---:|---:|---:|---:|
| AVX2 | 2^22 | 35.43 | 31.50 | 33.82 | 22.40 |
| AVX2 | 2^24 | 39.66 | 31.68 | 34.25 | 22.00 |
| AVX-512 | 2^22 | 21.30 | 20.33 | 15.30 | 14.44 |
| AVX-512 | 2^24 | 27.18 | 21.61 | 16.37 | 16.52 |

With AVX2 the evaluated candidate (VQSort on the tags) is only 0.93–0.99× of the best reference, because VQSort's 64-bit AVX2 path is slow on this CPU. With x86-simd-sort sorting the same 64-bit tags, the AVX2 build reaches about 1.41–1.44× against the best reference. With AVX-512 the two inner sorters are within noise. A reproduction on an AVX2 host should preregister the inner sorter, or both, before timing.

## Further controls and scope probes (after the evaluation)

- **Structured inputs** (seed 104729, 2^24, 5 rounds, declared as controls before running; [controls_structured.csv](controls_structured.csv)): already sorted keys 16.08 ns/key against 20.54 for the composition and 30.35 for the best library (1.28× / 1.89×); reverse sorted 15.85 against 20.04 / 27.03 (1.26× / 1.71×); sorted with 1% random swaps 17.34 against 21.90 / 27.65 (1.26× / 1.59×). None of the measured methods exploits presortedness.
- **Duplicate fix** (development seed 271, after the freeze; [dup_fix_dev.csv](dup_fix_dev.csv)): when the digit fixes the whole key (`shift == 0`), each bucket holds one key value and is already in stable order, so it is copied out without sorting. On 1,000 distinct values at 2^24 the candidate then took 10.55 ns/key against 11.24 for the composition and 15.30 for the best library, instead of 0.70×. The evaluation tables above used the binary without this fix.
- **Four threads** (development seed 271, [mt4_dev.csv](mt4_dev.csv), [`mt64.cpp`](../../prototypes/agents/narrow-tag-argsort/mt64.cpp)): parallel min/max, per-thread histograms, parallel scatter into per-thread runs of each bucket, buckets handed out dynamically. Narrow tags 5.20 and 6.09 ns/key against 6.16 and 6.75 for the same parallel composition at 2^24 and 2^26, a gain of only 1.11–1.18×. With four cores sharing memory, the scatter takes a larger share. No parallel library reference was timed. The result is a single-thread result.

## Extension screen: in-place key-value sort (development seeds only)

[`kv64.cpp`](../../prototypes/agents/narrow-tag-argsort/kv64.cpp) applies the same tags to sorting parallel uint64 key and uint64 value arrays in place (ties in any order; outputs checked against a pair sort, values of equal keys compared as multisets). Here the strongest reference, x86-simd-sort `keyvalue_qsort`, works in place and needs no index setup or copies. Development seeds 271 and 1601, 3 rounds ([kv_screen_dev.csv](kv_screen_dev.csv)): 18.79 → 16.95 ns/key at 2^22 (1.11×), 20.84 → 15.74 and 21.98 → 18.40 at 2^24 (1.19–1.32×), 24.36 → 17.35 at 2^26 (1.40×). VQSort on interleaved `K64V64` took 33–40 ns/key. The MSD composition with keyvalue_qsort per bucket (21.2–22.9) was no faster than the library. This screen does not support a 1.3× claim at small sizes and was not evaluated on fresh seeds.

## Limitations

- One host (4-vCPU cloud microVM, ±10% noise). No second-host run yet; the session had no push access, so other agents could not reproduce it during the session.
- References: no radix-based key-value library was competitive here (IPS2Ra and simple radix sorts were 2–6× slower than vqsort on keys in the [headroom run](../2026-12-25-avx512-core-headroom/README.md)), but none with a key-value interface was timed for this contract.
- Development tuning (the digit rule) used seeds 271 and 1601 only. The uint64 code shares the scatter design and was written in the same session as the uint32 version.
- Huge-page scratch was given to every method; without it all methods are a little slower.

## Next steps

1. Reproduce on a second host (the Ryzen 5800X has AVX2 only: the libraries and the candidate need their AVX2 paths, which changes lanes per vector; an AVX-512 machine is the closest replication).
2. Add a duplicate check (or fall back when a bucket's key range is tiny) so that duplicate-heavy inputs are not slower.
3. Extend to key + payload sorting (uint64 key, uint64 value), where the same halving applies, and to stable records by 64-bit key.
