---
title: Auditing cyclic byte slots against a compact age-tag reference
date: 2026-11-30 00:50
verdict: failed
summary: Stable rolling argsort passed all output checks. Cyclic slots reached 0.971–1.048× on four fresh primary inputs against compact AVX2 age tags and missed the 1.30× target on all four.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 15b. Audit cyclic byte slots against compact age counters
result: 0.971–1.048× on all four native primary inputs, with zero passes
baseline: Fastest verified median among age-tagged AVX2 updates and the seven original references
closes: [the 1.30× cyclic-slot claim for complete width-32 rolling argsort]
speedup: 0.971-1.048
how: Keep the entire sorted window in 32 bytes. The cyclic implementation reuses the departing key's slot. The reference decrements the remaining keys' byte-sized distances from the oldest key and assigns the arriving key the newest position.
compared_with: AVX2 age tags and the seven original methods, including independent Highway VQSort. All return every stable absolute index. Both compact implementations were timed with cached and streaming output.
faster_where: The four fresh 16 MiB cases reached 0.971–1.048× on the Ryzen with native flags and 0.984–1.042× with alternate flags. The original two flight segments reached 0.990–0.999× against age tags with native flags.
title_es: Auditoría de las posiciones circulares frente a las etiquetas de edad
how_es: Los dos métodos mantienen el orden en 32 bytes. Uno reutiliza la posición circular del dato que sale. El otro actualiza la distancia de cada dato al más antiguo y asigna al nuevo la posición más reciente.
compared_with_es: Etiquetas de edad en AVX2 y los siete métodos originales, incluido Highway VQSort por ventana. Todos devuelven los índices absolutos y mantienen el orden de los empates.
faster_where_es: Las cuatro pruebas nuevas de 16 MiB dieron 0,971–1,048 veces la velocidad de la referencia en el Ryzen con la compilación original y 0,984–1,042 con la alternativa. Los dos tramos originales de vuelos dieron 0,990–0,999 con la compilación original.
---

# Auditing cyclic byte slots against a compact age-tag reference

The width-32 implementation returned the correct order and preserved
ties. **It missed the project's 1.30× gate on all four fresh primary
inputs.** The best cyclic variant per case reached 0.971–1.048×
against the compact AVX2 age tags and 1.568–1.678× against the old
full-index reference in the same trials. The earlier measurements
remain evidence for the comparison with full indices.
[Registered protocol](protocol.md) · [Original run](../2026-11-29-rolling-slot-state/README.md) · [Audit harness](../../prototypes/agents/rolling-slot-audit/README.md)

## Results on the registered Ryzen thread

Every primary input uses 131,072 stride-one windows of 32 immutable
`uint32_t` keys and writes 16 MiB of stable absolute indices. A speed
ratio divides the reference's median time by the candidate's median.
Each native primary row uses the same public, streaming C++20 header.
For the full matrix, take the fastest cyclic variant for each case as
an upper bound on the performance of a fixed candidate.

| Fresh uniform seed | Public cyclic slots, ms | Best AVX2 age tags, ms | Old index blend, ms | Ratio vs. age tags | Ratio vs. old blend |
|---:|---:|---:|---:|---:|---:|
| 2946259 | 1.035 | 1.027 | 1.664 | 0.993× | 1.608× |
| 3203059 | 1.032 | 1.081 | 1.700 | 1.048× | 1.648× |
| 3583131 | 1.001 | 1.036 | 1.680 | 1.034× | 1.678× |
| 3845549 | 1.050 | 1.020 | 1.646 | 0.971× | 1.568× |

| Input | Size of full output | Native ratio vs. age tags | Alternate flags, same CPU |
|---|---:|---:|---:|
| Four fresh uniform seeds | 16 MiB | 0.971–1.048× | 0.984–1.042× |
| Two fresh duplicate-heavy controls, 16 possible keys | 16 MiB | 0.971–0.995× | 0.998× in both |
| Two OpenIntro NYC flight-delay segments | 1 MiB | 1.017–1.092× | 0.943–0.970× |
| Two original BTS actual flight-duration segments | 16 MiB | 0.990–0.999× | 0.987–0.999× |

The BTS replay reached 1.601–1.639× against the old index blend with
native flags. Age tags led the references in all 20 cases across both
builds. All three cyclic variants fell below 1.30× in every case. The
gate uses the unrounded medians and requires a candidate to take at
most 77% of the fastest reference time. Each method ran two warm-ups
and seven measured calls per input, with deterministic shuffling
within each round. The 2,520 calls across both builds all returned
the exact ordered indices from an independent per-window stable sort.

## Closest prior work and competitive comparisons

| Work | What it establishes | How the audit uses it |
|---|---|---|
| Lucke and Parhi, running order sorters (1992) | Incremental sorted states and compare-exchange structures for running order statistics were already known in hardware. | Establishes prior work on maintaining order as the window moves. [Paper](https://doi.org/10.1109/ISCAS.1992.230004) |
| Moshnyaga and Hashimoto, 1-D median filter (2009) | Each sorted cell has a compact age counter. The design ages surviving entries, removes the oldest and inserts the new sample in order. | The AVX2 reference implements that rule with byte offsets from the oldest key and widens them into all 32 absolute indices. [Paper](https://doi.org/10.1109/MWSCAS.2009.5236059) · [Full text](https://www.academia.edu/7117006/An_efficient_implementation_of_1_D_median_filter) |
| Raffel, `Mediator.h` | A sliding median uses a heap of identities into a circular queue. Each insertion reuses the oldest slot. | Establishes precedent for circular sample identity. The heap returns the median. [Source](https://github.com/craffel/median-filter/blob/master/Mediator.h) |
| Suomela (2014) and Raykov (2023) | Shared block sorting and modern sliding order statistics can extract a median or specified rank. | These methods target a different output contract. The audit includes an archived shared-order implementation that writes every rank. [Suomela](https://arxiv.org/abs/1406.1717) · [Raykov](https://doi.org/10.4230/LIPIcs.ICDT.2023.5) |
| Berger et al., ordinal patterns (2019) | Overlapping windows can reuse inversion counts to produce a code for their relative order. | An equivalent full-output competitor must decode the representation and emit every stable absolute index. [Paper](https://doi.org/10.3390/e21101023) |
| Blacher et al., vectorized quicksort (2022) | Highway VQSort provides a vectorized independent sort. | Measured on packed key-index pairs for every window. The indices provide the stable tie break. [Paper](https://arxiv.org/abs/2205.05982) · [Pinned source](https://github.com/google/highway/tree/a3f6f68fcc368e5e3025ca25805eabda9d8a456f/hwy/contrib/sort) |

The age-tag comparison shares the candidate's one-register state,
stable initialization, arriving-rank scan, output size and store
options. The two update schedules each allow cached and non-temporal
output. The circular form leaves surviving IDs alone and adjusts
the window phase at output. The age form decrements the survivors
and can widen their offsets directly. The review found precedents
for both compact age tracking and circular slot reuse. The AVX2
implementation of complete stable index output remains a concrete
application of these ideas. It missed the project's performance gate.

## Correctness, environment and scope

- Both builds passed 630 additional fixture calls each, including all
  equal, ascending and descending keys, unsigned endpoint values
  and counts around the 32-window wrap.
- The unmodified public header passed a separate 131,072-call test.
  It covers the Cartesian product of 32 cyclic phases, 32 departing
  ranks and 32 arriving ranks, with distinct arrivals and ties where
  feasible and aligned and unaligned output. The two rows around
  each transition were verified by independent stable sorting, with
  guard values around the output. [Verification log](transition-verification.txt)
- AMD Ryzen 7 5800X, Windows 11, one thread pinned to logical CPU 8.
  GCC 16.1 used `-O3 -march=znver3` or
  `-O3 -march=haswell -mclflushopt` on the same machine. Highway
  revision `a3f6f68fcc368e5e3025ca25805eabda9d8a456f`.
- Primary input and output buffers take about 0.50 MiB and 16 MiB.
  The age and cyclic states take one 32-byte SIMD register each.
  Every call starts with the input and output flushed. The timer
  covers initialization, all windows, the full output and the fence
  for streaming writes. Allocation and the oracle are outside timing
  for all methods because the contract uses a reusable caller buffer.
  In all primary cases, the fastest reference and fastest candidate
  use non-temporal stores and a fence. The 1 MiB cached controls
  measure return with the output available to the caller.
- This audit measures complete index output for width 32 on one CPU.
  The different compiler targets test code generation on that CPU.
  The separate rank-displacement consumer still has its original
  reference set. [Consumer experiment](../2026-11-29-rolling-output-consumer/README.md)
- External compute spend was zero. Model token use and session cost
  were not captured.

[Input hashes](inputs.json) · [Native metadata](native/metadata.json) · [Native raw calls](native/raw.csv.gz) · [Alternate metadata](portable/metadata.json) · [Alternate raw calls](portable/raw.csv.gz)
