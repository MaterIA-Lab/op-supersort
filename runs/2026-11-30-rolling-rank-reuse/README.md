---
title: Reusing arrival comparisons to find the departing rank
date: 2026-11-30 14:12
verdict: failed
summary: Live inversion counts reached 0.999-1.017× against the best reference on four fresh 16 MiB inputs across two builds. Writing known ordered rows reached 1.054× against an ordinary age-tag sort in a separate 16 MiB diagnostic.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 15e. Reuse arrival comparisons to obtain the departing rank
result: 0.999-1.017× on four fresh 16 MiB inputs across both builds
baseline: Fastest verified width-32 reference, including compact AVX2 age tags, cyclic slots and two input-based rank scans
closes: [live right inversion counts for 32-key rolling argsort with full absolute index output]
speedup: 0.999-1.017
how: Compare each entering key with the keys that stay. Keep a count of how many later keys are smaller than each active key. When a key leaves, its count already gives its position in the sorted window.
compared_with: Incremental sorters that find the departing position in the previous order or compute it from the input keys. Each timed sorter writes the full stable order for every window.
faster_where: On four fresh 16 MiB inputs on the Ryzen, reusing comparisons reached 0.999-1.017× across two builds. All variants missed 1.30×. The two flight segments reached 0.957-1.004×.
title_es: Reutilizar las comparaciones de entrada para obtener el rango de salida
how_es: Comparar cada dato nuevo con los que permanecen en la ventana. Guardar para cada dato cuántos de los que llegaron después son más pequeños. Ese recuento da la posición ordenada del dato más antiguo cuando sale.
compared_with_es: Métodos incrementales que buscan la posición del dato saliente en el orden anterior o la calculan a partir de las claves. Todos escriben el orden completo y mantienen el orden de los empates.
faster_where_es: En cuatro entradas nuevas de 16 MiB en el Ryzen, la reutilización rindió entre 0,999 y 1,017 veces la mejor referencia probada en las dos compilaciones. Los dos tramos de vuelos dieron entre 0,957 y 1,004 veces la referencia.
---

# Reusing arrival comparisons to find the departing rank

The live-count mechanism returned every stable index correctly.
It missed the 77% time gate on all four fresh primary inputs with
both builds. Both counter layouts stayed close to the strongest
existing comparator.
[Registered screen](protocol.md) · [Reproduction](../../prototypes/agents/rolling-rank-reuse/README.md)

## Results

The four primary sequences each contain 131,103 uint32 keys.
Every method writes 131,072 rows of 32 stable absolute indices,
or 16 MiB. Ratios divide the median reference time by the median
candidate time. The table allows the candidate its fastest layout
and store mode for each input. The gate tests each fixed variant
on all four inputs.

| GCC target on the same Ryzen | Reuse vs. fastest reference | Reuse vs. matched packed arrival-only | Prepared ranks vs. fastest reference |
|---|---:|---:|---:|
| Native Zen 3 | 1.002-1.017× | 1.008-1.043× | 0.950-0.995× |
| Haswell-compatible | 0.999-1.006× | 1.000-1.019× | 0.993-1.006× |

| Fresh seed | Native, reference / live counts, ms | Haswell-compatible, reference / live counts, ms |
|---:|---:|---:|
| 7118291 | 1.029 / 1.025 | 1.007 / 1.007 |
| 7346047 | 1.025 / 1.008 | 1.012 / 1.006 |
| 7595833 | 1.006 / 0.999 | 1.016 / 1.011 |
| 7821491 | 1.010 / 1.008 | 1.016 / 1.017 |

The best live-count variant led the matching fastest reference in
27 of 56 paired measured rounds on the primary cases. The tie-heavy
controls reached 0.958-1.002× across both builds. The 64 MiB control
reached 0.992-1.045×, and the two BTS flight-duration segments
reached 0.957-1.004×. On the small 128 KiB input the best live-count
and reference medians were equal in both builds at the timer's
reported resolution.

## Headroom in the output path

Loading both ranks from a cold two-byte pair and applying the
same interval move reached at most 1.006× on the primary cases.
A separate calibration gave the age-tag emitter an ascending
order it could compute directly from the window position. It
still wrote every absolute index. The table compares the best
median over cached and streaming stores for that emitter and
for the ordinary age-tag sorter on random keys in the same trial
sequence.
[Registered calibration](store-protocol.md) · [Raw calibration](store-calibration.csv) · [Build metadata](store-calibration-metadata.json)

| Index output | Age-tag sort, ms | Known-order emission, ms | Sort time / emission time |
|---|---:|---:|---:|
| 128 KiB | 0.0076 | 0.0074 | 1.027× |
| 16 MiB | 1.0630 | 1.0083 | 1.054× |
| 64 MiB | 4.1047 | 4.3717 | 0.939× |

At 16 MiB, direct emission cut about 5% of the ordinary sort's
time in this calibration. The replay includes reading precomputed
ranks. The calibration includes generation of absolute indices
and the streaming fence when applicable. Together they measure
limited headroom for reducing rank work with this output path.
The full-call measurements leave compute and memory costs
unpartitioned.

## Mechanism and closest work

An active key's right inversion count is the number of strictly
smaller keys that arrived later. For the oldest key that count
is exactly its stable rank, since any equal key is newer. The
arrival comparison mask gives the new key's rank and determines
which surviving counts increase. AVX2 packs that mask to bytes.
Two implementations shift the counts in one 256-bit vector or
in two 128-bit halves. Both feed the same sorted-byte movement
and index writer as the controls.

Berger et al. maintain right inversion counts across overlapping
windows in their 2019 ordinal-pattern encoder. Hirschl and
Yaroslavsky's FIFO hardware sorter maintains full ranks in
arrival order. The CPU experiment uses the first inversion count
and the population count of the new comparisons as the two ranks
needed to move a separate byte permutation. The measured results
give no performance case for this adaptation under the registered
output contract.
[Berger et al.](https://doi.org/10.3390/e21101023) · [Hirschl and Yaroslavsky](https://www.eurasip.org/Proceedings/Eusipco/Eusipco2004/defevent/papers/cr1074.pdf)

## Verification and accounting

- The main matrix verified 3,360 measured and 960 warm-up calls
  against stable comparison sorting. Another 2,160 fixture calls
  checked all-equal, ascending, descending, unsigned edge keys,
  zero windows and output guards. All 108 calibration calls
  verified, including 84 measured calls.
- One logical CPU on a Ryzen 7 5800X, Windows 11 build 26300
  and GCC 16.1.0 with two targets. Independently sorting each
  window uses Highway revision
  `a3f6f68fcc368e5e3025ca25805eabda9d8a456f`.
- The primary input is about 512 KiB and the reusable output
  holds 16 MiB. The candidate keeps 32 extra counter bytes over
  the 32-byte sorted permutation. The replay reads 256 KiB of
  prepared rank pairs at this size. Initialization, exact output
  and the streaming fence are timed. Allocation, preparation,
  cache flushing and correctness checks stay outside timing.
- External paid compute spend was zero. Model token use and
  session cost were not captured.

| Target | Samples | Metadata and input hashes | Fixture log |
|---|---|---|---|
| Native Zen 3 | [Raw calls](native/raw.csv.gz) | [Metadata](native/metadata.json) | [Verification](native/verification.txt) |
| Haswell-compatible | [Raw calls](portable/raw.csv.gz) | [Metadata](portable/metadata.json) | [Verification](portable/verification.txt) |
