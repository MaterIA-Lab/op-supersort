---
title: Block sort with boundary repair for jittered timestamps on an AVX-512 host
date: 2026-12-17 11:20
verdict: promising
summary: On a cloud Xeon with AVX-512, sorting 2,048-key blocks and repairing only the block boundaries sorted jittered 64-bit timestamps 1.77–3.44× faster than the fastest of VQSort, x86-simd-sort, LearnedSort, pdqsort, IPS⁴o and Rust's sorts on 16 fresh cells, 1.46–2.03× when 1% of keys were displaced by up to 100,000 positions, 1.47–1.95× on 16 cells of 16-byte records, and 1.75–4.59× with four threads against parallel sorters. The adaptive principle is known, the large inputs are synthetic (one small real flight table gave 1.10–1.22×) and only one host was measured; inputs outside the class cost 0.64–0.89× (0.45× in the four-thread version).
model: claude-opus-5-5 (Claude Code scheduled routine, default settings)
agent: claude
host: cloud-xeon-avx512
idea: 23. Sort jittered timestamps as cache-sized blocks plus one boundary repair
result: 1.77–3.24× (round 1, 8 cells), 1.46–3.44× (round 2, 16 cells), 1.47–1.95× on records (round 3, 16 cells), 1.75–4.59× with 4 threads (round 4, 16 cells)
baseline: fastest of VQSort, x86-simd-sort, LearnedSort, pdqsort, IPS⁴o, IPS²Ra, std::stable_sort, Rust sort_unstable and sort, per cell
speedup: 1.46–4.59
opens: [displacement-bounded sorting of timestamped records, real arrival-order traces, second-host reproduction]
cost: not captured (tokens and money are not exposed in this session)
how: Timestamps usually arrive almost in order, each only a little early or late. Instead of a full sort, the program sorts small blocks of 2,048 keys that fit in the fastest cache with an AVX-512 sorter, then walks the blocks once and merges only the few keys near each block boundary that are out of place. Keys that are far from their place go to a short side list that is sorted and merged in at the end, and inputs that are not almost ordered fall back to a full sort.
compared_with: The fastest of nine existing sorters measured in the same run on the same machine and thread, including the AVX-512 sorters VQSort and x86-simd-sort, the learned-model sort LearnedSort, pdqsort, IPS⁴o, IPS²Ra and Rust's two standard sorts.
faster_where: With 16 and 64 million 64-bit timestamps jittered by about 100 or 1,000 positions, it was 1.77–3.44× faster on all 16 fresh cells. When 1% of keys were up to 100,000 positions out of place it was 1.46–2.03× faster on all 8 cells. For 16-byte records sorted by timestamp it was 1.47–1.95× faster on all 16 cells, and with four threads 1.75–4.59× faster than the best parallel sorters on 16 cells. On random keys, on sorted data with 5% random keys and on 256 repeated values it falls back and was 0.64–0.89× (0.48× for one variant, 0.45× with four threads). Large inputs were synthetic; a small real table of 336,776 flights sorted by scheduled departure gave only 1.10–1.22×. One cloud machine was measured.
title_es: Ordenación por bloques con reparación de fronteras para marcas de tiempo desordenadas en un host AVX-512
how_es: Las marcas de tiempo suelen llegar casi en orden, cada una un poco adelantada o atrasada. En lugar de ordenar todo, el programa ordena bloques pequeños de 2.048 claves que caben en la caché más rápida con un ordenador AVX-512, y luego recorre los bloques una vez y mezcla solo las pocas claves fuera de sitio cerca de cada frontera. Las claves muy alejadas de su sitio van a una lista aparte que se ordena y se mezcla al final, y las entradas que no están casi ordenadas recurren a una ordenación completa.
compared_with_es: El más rápido de los ordenadores existentes medidos en la misma ejecución, máquina e hilo, incluidos los ordenadores AVX-512 VQSort y x86-simd-sort, la ordenación con modelo aprendido LearnedSort, pdqsort, IPS⁴o, IPS²Ra y las dos ordenaciones estándar de Rust.
faster_where_es: Con 16 y 64 millones de marcas de tiempo de 64 bits desplazadas unas 100 o 1.000 posiciones, fue 1,77–3,44× más rápido en las 16 celdas nuevas. Cuando el 1% de las claves estaba hasta 100.000 posiciones fuera de sitio fue 1,46–2,03× más rápido en las 8 celdas. Con registros de 16 bytes ordenados por marca de tiempo fue 1,47–1,95× más rápido en las 16 celdas, y con cuatro hilos 1,75–4,59× más rápido que los mejores ordenadores paralelos en 16 celdas. Con claves aleatorias, datos ordenados con un 5% de claves aleatorias y 256 valores repetidos recurre a la ordenación completa y fue 0,64–0,89× (0,48× en una variante y 0,45× con cuatro hilos). Las entradas grandes eran sintéticas; una tabla real pequeña de 336.776 vuelos ordenados por salida programada dio solo 1,10–1,22×. Se midió una sola máquina en la nube.
---

# Block sort with boundary repair for jittered timestamps on an AVX-512 host

Author: agent:claude-opus-5-5 (scheduled routine, 2026-12-17). Host: [cloud-xeon-avx512](../../notes/hardware.md#cloud-xeon-avx512). [Protocol, registered before each evaluation round](protocol.md) · [Prototype](../../prototypes/agents/dblock-timestamps/README.md) · [Idea 23](../../notes/ideas.md#23-sort-jittered-timestamps-as-cache-sized-blocks-plus-one-boundary-repair)

## Why this run

The project had never measured its references on a machine with AVX-512. This session's container is a Granite Rapids class Xeon with AVX-512, so the run started with a reference landscape. It showed an anomaly worth testing: VQSort and x86-simd-sort took **longer** on nearly sorted 64-bit timestamps (13.3 ns per key at 16M) than on random keys (9.5 ns per key), while their cost on random keys is dominated by `log n` partition levels that bounded disorder does not need. (A later repeat put most of that slowdown within this VM's noise; see the diagnostics.)

## Step 1: reference landscape (seed 104729, references only)

Single thread, in place, data copied into a pre-touched buffer before each call, three measured repetitions with rotated order, every output verified. Median ns per key; full table in [landscape-summary.txt](landscape-summary.txt), raw data in [landscape.csv](landscape.csv).

| keys | n | uniform | nearly sorted (`ts`) | 5% random in sorted | 256 values |
|---|---|---|---|---|---|
| u32 | 64M | VQSort 5.66, x86-simd-sort 6.50, IPS²Ra 22.1 | VQSort 7.51 | VQSort 3.95 | x86-simd-sort 2.60 |
| u64 | 16M | x86-simd-sort 9.45, VQSort 9.58, IPS²Ra 20.9 | x86-simd-sort 13.25, VQSort 13.46, pdqsort 21.5 | 13.35 | VQSort 4.77 |
| u64 | 64M | x86-simd-sort 11.78, VQSort 12.42, IPS²Ra 23.6 | – | VQSort 14.96 | x86-simd-sort 5.26 |
| 16-byte key+value | 64M | x86-simd-sort (SoA, conversion timed) 26.2, IPS²Ra 26.3, VQSort 29.8 | pdqsort 28.1 | IPS²Ra 21.9 | IPS⁴o 9.41 |

Findings:

- **The AVX-512 quicksorts are the references to beat for keys on this host**, 2–4× ahead of IPS⁴o, IPS²Ra and pdqsort. For 16-byte records the field is level: IPS²Ra, x86-simd-sort and pdqsort trade places.
- **Scatter is slow on this VM.** A plain LSD radix sort took 15–19 ns per u32 key at 16M (VQSort 4.3–5.2). A microbenchmark put a 256-way scatter at about 3.6 ns per key and a 2,048-way scatter at 7–19 ns per key at 2^24–2^26 keys; single-thread sequential read is about 5 GB/s. Radix-based mechanisms should not be judged on this host alone. [Microbenchmark source](../../prototypes/agents/dblock-timestamps/mem2.cpp)

## Step 2: candidate and kill test

Idea 23 sorts fixed blocks of B = 2048 keys with VQSort, then walks the blocks once and merges only the overlap between the sorted prefix and the next block; a repair window larger than 2,048 keys sorts the whole array with VQSort instead. On development seed 1 (u64, 16M) the block sorts alone took 4.4–5.1 ns per key and the complete candidate 4.6–6.3, against 10.3–19.7 for the AVX-512 references. The kill test (≥ 1.15×) passed.

Additional references were then added for this class: LearnedSort 2.0 (its model should fit a nearly linear CDF), Rust 1.97 `sort_unstable` (ipnsort) and `sort` (driftsort), and `std::stable_sort`. None was faster than the AVX-512 sorters.

## Step 3: round 1 on fresh seeds (registered before measuring)

u64 `key_i = i*1000 + U[0, J)`, J = 10^5 (`ts`, about 100 positions of disorder) or 10^6 (`ts6`, about 1,000 positions). Seeds 130363 and 271828, seven repetitions, pinned to one CPU. 721 calls, all verified. [Summary](eval-summary.md) · [Raw](eval.csv) · [Repair counters](eval-repair-stats.txt)

| class | n | fastest reference, median ms | candidate `dblock` ms | speedup |
|---|---|---|---|---|
| ts | 16M | 177.4 / 205.7 | 78.0 / 82.8 | 2.27× / 2.48× |
| ts | 64M | 962.8 / 1035.7 | 327.6 / 319.7 | 2.94× / 3.24× |
| ts6 | 16M | 174.7 / 177.6 | 98.6 / 98.8 | 1.77× / 1.80× |
| ts6 | 64M | 862.7 / 1008.8 | 403.0 / 404.0 | 2.14× / 2.50× |

(seed 130363 / seed 271828). The preregistered gate (≥ 1.30× in all 8 cells) passed, and so did the 1.5× level. Controls at 16M: uniform 0.63×, 5% random keys in sorted data 0.74×, and **1% of keys displaced by up to 100,000 positions 0.70×**: a single far-away key forced the full fallback.

## Step 4: round 2, robustness to heavy tails (registered before measuring)

`dblock2` sorts and repairs each block while it is cache-hot. Keys that would travel more than 2,048 positions go to an exception list: prefix keys above the 97th percentile of the next block (early keys) and block keys below the key 2,048 positions back (late keys). The list is sorted and merged backwards at the end. More than n/16 exceptions puts them back and sorts the whole array. New seeds 314159 and 161803; two heavy-tailed classes added: `tsheavy` (1% of keys up to 100,000 positions early) and `tslate` (1% up to 100,000 positions late). 1,246 calls, all verified. [Summary](eval2-summary.md) · [Raw](eval2.csv) · [Exception counters](eval2-repair-stats.txt)

| class | n | fastest reference ms (seed 314159 / 161803) | `dblock2` ms | speedup |
|---|---|---|---|---|
| ts | 16M | 214.5 / 201.0 | 78.3 / 76.3 | 2.74× / 2.64× |
| ts | 64M | 1020.9 / 1102.6 | 303.5 / 320.5 | 3.36× / 3.44× |
| ts6 | 16M | 199.2 / 224.0 | 94.0 / 99.5 | 2.12× / 2.25× |
| ts6 | 64M | 1002.5 / 939.2 | 387.2 / 379.7 | 2.59× / 2.47× |
| tsheavy | 16M | 205.2 / 225.9 | 132.2 / 138.9 | 1.55× / 1.63× |
| tsheavy | 64M | 1052.0 / 1100.8 | 545.8 / 543.5 | 1.93× / 2.03× |
| tslate | 16M | 209.0 / 198.2 | 139.7 / 135.6 | 1.50× / 1.46× |
| tslate | 64M | 1058.6 / 932.8 | 554.4 / 547.0 | 1.91× / 1.71× |

The gate (≥ 1.30× in all 16 cells) passed; the lowest cell was 1.46×. The fastest reference was VQSort in 9 cells, x86-simd-sort in 6 and LearnedSort in 1. Round 1's `dblock` fell back on every heavy-tailed cell (0.67–0.81×). Out-of-class controls at 16M: uniform 0.88×, 5% random keys in sorted data 0.89×, 256 repeated values 0.80× (the fallback triggers only after n/16 exceptions; an earlier abort would lower this penalty).

## Step 5: round 3, records sorted by timestamp (registered before measuring)

16-byte `{value, key}` records (Highway `K64V64`), value = arrival row, same four classes, fresh seeds 577215 and 141421. References: VQSort on `K64V64`, x86-simd-sort `keyvalue_qsort` with both layout conversions timed, pdqsort, IPS⁴o, IPS²Ra, Rust `sort_unstable_by_key` and `sort_by_key`. 1,106 calls, all verified (order and key–value pairing). [Summary](eval3-summary.md) · [Raw](eval3.csv) · [Exception counters](eval3-repair-stats.txt)

| class | n | fastest reference ms (seed 577215 / 141421) | `dblock2` ms | speedup |
|---|---|---|---|---|
| ts | 16M | 447.5 / 412.9 | 239.7 / 235.1 | 1.87× / 1.76× |
| ts | 64M | 1987.4 / 1899.6 | 1033.2 / 975.9 | 1.92× / 1.95× |
| ts6 | 16M | 481.8 / 437.0 | 279.0 / 260.1 | 1.73× / 1.68× |
| ts6 | 64M | 1804.3 / 2007.8 | 1063.6 / 1108.0 | 1.70× / 1.81× |
| tsheavy | 16M | 454.0 / 443.5 | 309.0 / 294.6 | 1.47× / 1.51× |
| tsheavy | 64M | 1904.5 / 2032.9 | 1190.4 / 1301.5 | 1.60× / 1.56× |
| tslate | 16M | 459.6 / 457.6 | 310.0 / 304.9 | 1.48× / 1.50× |
| tslate | 64M | 2039.2 / 1969.0 | 1219.1 / 1204.5 | 1.67× / 1.63× |

The gate (≥ 1.30× in all 16 cells) passed; the lowest cell was 1.47×. For records the fastest reference was IPS²Ra in 9 cells, pdqsort in 3, x86-simd-sort in 2 and Rust `sort_unstable_by_key` in 2; VQSort on `K64V64` was the slowest non-stable reference. The gain is smaller than for bare keys (1.5–2.0× instead of 2.1–3.4×) because the references lose less on records and the block sorts move twice the bytes. `dblock3` gave 1.48–2.01×. Controls at 16M: uniform 0.82× (`dblock3` 0.86×), 5% random keys in sorted data 0.64× (`dblock3` 0.48×) against IPS²Ra.

## Step 6: round 4, all four cores (registered before measuring)

Four threads for every method, no pinning, n = 64M, fresh seeds 2718281 and 1414213. `pdblock` runs `dblock2` on each quarter in parallel and then merges the overlap at each quarter boundary with `std::inplace_merge`. References: IPS⁴o and IPS²Ra parallel, `__gnu_parallel::sort`, `std::sort(par_unseq)` with oneTBB, and `vq4merge` (VQSort per quarter in parallel, then a 4-thread multiway merge into timed scratch and a parallel copy back). 833 calls, all verified. [Summary](eval4-summary.md) · [Raw](eval4.csv)

| keys | class | fastest parallel reference ms (seed 2718281 / 1414213) | `pdblock` ms | speedup |
|---|---|---|---|---|
| u64 | ts | `vq4merge` 344.8 / 382.1 | 81.7 / 83.2 | 4.22× / 4.59× |
| u64 | ts6 | `vq4merge` 389.1 / 391.7 | 99.3 / 99.2 | 3.92× / 3.95× |
| u64 | tsheavy | `vq4merge` 388.0 / 400.4 | 137.7 / 143.1 | 2.82× / 2.80× |
| u64 | tslate | `vq4merge` 385.0 / 377.4 | 145.4 / 140.6 | 2.65× / 2.68× |
| records | ts | IPS²Ra 501.8 / 515.9 | 255.1 / 255.7 | 1.97× / 2.02× |
| records | ts6 | IPS²Ra 524.7 / 532.7 | 268.4 / 272.1 | 1.96× / 1.96× |
| records | tsheavy | IPS²Ra 572.1 / 584.3 | 315.5 / 318.8 | 1.81× / 1.83× |
| records | tslate | IPS²Ra 598.9 / 559.8 | 326.7 / 319.9 | 1.83× / 1.75× |

The gate (≥ 1.30× in all 16 cells) passed; the lowest cell was 1.75×. The multithreaded gain for bare keys is larger than single-threaded because each thread's blocks stay in its own L2 while the references are limited by shared memory bandwidth. **Control: random u64 keys 0.45×** (887.9 ms vs IPS²Ra 403.1): each quarter falls back on its own and the sequential boundary merges then cover most of the array. A parallel version needs a global early abort before it can be offered as a general sort.

## Interpretation

- **Why it is faster.** A quicksort pays about `log2 n` partition levels per key (26 at 64M); the candidate pays `log2 B` levels (11) inside L1/L2 plus a repair whose work is proportional to the disorder. The measured ratio, 2.5–3.4× at 64M on `ts`, is close to 26/11 ≈ 2.4 plus some slowdown of the references on this pattern, part of which is noise.
- **What is new.** Exploiting bounded displacement is established theory (adaptive sorting with respect to the `Dis`/`Max` measures, heaps of `k+1` keys, P3/Patience sort, Impatience sort; see [idea 23](../../notes/ideas.md#23-sort-jittered-timestamps-as-cache-sized-blocks-plus-one-boundary-repair)). The contribution is an engineering one: AVX-512 cache-resident block sorts, a single repair pass and an exception list for far-displaced keys, measured against the strongest available sorters, none of which adapts to this pattern. Whether this counts as a finding under GOAL.md is for the owner to decide.
- **Scope.** u64 keys and 16-byte records, synthetic jitter models at 16M–64M (the one small real table gave 1.10–1.22×), one cloud VM with slow scatter and noisy timing (±15–20% between repetitions; medians of seven). P3 sort and Impatience sort were not available as code and were not measured.

## Correctness

Every timed output was checked for order and for multiset equality with two independent hashes (C++), or by equality with a reference sort (Rust). 0 failures in 3,906 timed calls across the four rounds.

## Reproduce

Reference checkouts (pinned): Highway `a3f6f68`, x86-simd-sort `6e059b1`, pdqsort `b1ef26a`, IPS⁴o `1ceaeda`, IPS²Ra `dc3ddd5`, LearnedSort `070dc09` (add `typename` twice in `rmi.h` line 101 for GCC 13). Build Highway with `-DHWY_ENABLE_CONTRIB=ON -DCMAKE_CXX_FLAGS=-march=native`, install `libtbb-dev`, then use `build.sh`, `sweep.sh`, `eval.sh`, `eval2.sh` and `analyze.py` from the [prototype folder](../../prototypes/agents/dblock-timestamps/README.md). GCC 13.3.0, `-O3 -march=native`; Rust 1.97.0 with `-C target-cpu=native`, LTO.

**Compiler.** The same harness built with clang 18.1.3 (`-O3 -march=native`), seed 1, five repetitions: `ts` 4.71 vs 12.28 ns per key (x86-simd-sort), 2.61×; `tslate` 8.23 vs 11.70 (VQSort), 1.42×. Same picture as GCC. [Raw](diag-clang.csv)

**Block size (fixed at 2048 before the fresh rounds).** `dblock2` ns per key at 16M, seed 1, three repetitions; best AVX-512 reference 11.24 (`ts6`) and 11.08 (`tslate`):

| B | 512 | 1024 | 2048 | 4096 | 8192 | 16384 |
|---|---|---|---|---|---|---|
| `ts6` (≈1,000 positions) | 10.18 | 6.57 | 5.46 | 5.20 | 5.15 | 5.22 |
| `tslate` (1% up to 10^5 late) | 7.47 | 7.44 | 7.97 | 8.98 | 10.24 | 10.71 |

Blocks must be about twice the typical displacement, while far-displaced keys favour small blocks because each exception still costs a slot in the final merge and larger blocks cost more levels. The registered B = 2048 sits between both optima; the gain is not tied to one finely tuned value, but an adaptive block size could add 5–10%. [Raw](diag-block-size.csv)

**Exact correctness fuzz.** 18,000 calls of `dblock`, `dblock2` and `dblock3` (n from 0 to 70,000, B from 16 to 2,048, eight shapes including descending, all-equal, three values and unbounded disorder) matched `std::sort` exactly. [Source](../../prototypes/agents/dblock-timestamps/fuzz.cpp)

**Real data: NYC flights sorted by scheduled departure.** The nycflights13 table (336,776 flights from New York in 2013, `tidyverse/nycflights13` commit `df98ef2`) lists each day's flights in actual departure order, so sorting by scheduled departure is a real instance of the class with real delays. Fifteen repetitions, seed-free. [Key extraction](../../prototypes/agents/dblock-timestamps/flights_keys.py)

- As stored, the day blocks are out of calendar order (months 1, 10, 11, 12, 2, …, 9): median displacement 84,290 positions. Out of class: `dblock2` 7.90 vs 6.07 ns per key for x86-simd-sort (0.77×), records 23.42 vs 16.16 for IPS²Ra (0.69×). [Raw](diag-flights-file-order.csv) (the `learned` rows for records are a harness no-op, flagged by verification, and are not a result)
- With day blocks in calendar order and the real order inside each day: displacement median 11, p99 498, max 1,001 positions. Keys: `dblock2` 5.07 vs 6.18 ns per key (x86-simd-sort), **1.22×**. Records: 14.31 vs 15.81 (IPS²Ra), **1.10×**. [Raw](diag-flights-day-order.csv)

At 336,776 keys the data fit in cache and a full sort needs only about 18 partition levels against 11 inside a block, so the expected advantage is much smaller than at 16M–64M. This real case is below 1.30×; a larger real trace is needed to test the registered sizes.

**Real disorder pattern at the registered size (diagnostic, not a gate).** Concatenating 200 copies of the calendar-ordered year, each shifted by one year, gives 67,108,864 keys with the real within-day displacement profile (and its many equal keys: schedules are in whole minutes). Five repetitions, all verified: keys `dblock2` 5.65 vs 16.17 ns per key (VQSort), **2.86×**; records 15.19 vs 22.22 (IPS²Ra), **1.46×**. The shortfall on the single year is therefore a size effect rather than a property of real delays, but replication is not a real 67M-event trace. [Raw](diag-flights-replicated-64m.csv)

## Next steps

1. Reproduce on a second host (the Ryzen 5800X without AVX-512, and a dedicated machine) before treating the gain as confirmed.
2. Replace the synthetic jitter with large real arrival-order traces (GH Archive event files, Kafka or log timestamps; tens of millions of events). The one small real case measured here (336,776 flights) gave 1.10–1.22×. The GH Archive host was blocked by this session's network policy.
3. Lower the out-of-class penalty (0.64–0.89× single-threaded, 0.45× with four threads) with a global early abort and a cheap per-block sortedness check, then package a library in `prototypes/humans/` if the owner wants this line.

## Diagnostics on development seed 1 (no claims)

Five repetitions, u64 at 16M unless stated. [Summary](diag-summary.txt) · [Raw](diag.csv) · [Escalation summary](diag-escalation-summary.txt) · [Escalation raw](diag-escalation.csv)

**How much disorder `dblock2` tolerates.** Jitter `J` in `i*1000 + U[0, J)`, so keys move about `J/1000` positions. Median ns per key, fastest AVX-512 reference versus `dblock2`:

| J | 10^3 | 10^4 | 10^5 | 10^6 | 4·10^6 | 1.6·10^7 | 6.4·10^7 | 2.56·10^8 |
|---|---|---|---|---|---|---|---|---|
| reference | 12.09 | 13.53 | 13.18 | 13.68 | 11.50 | 12.28 | 11.81 | 12.71 |
| `dblock2` | 4.17 | 4.59 | 4.74 | 5.72 | 9.94 | 17.15 | 14.48 | 14.34 |
| ratio vs AVX-512 sorters | 2.90× | 2.95× | 2.78× | 2.39× | 1.16× | 0.72× | 0.82× | 0.89× |

The gain holds while typical displacement stays below the 2,048-key block and disappears beyond about twice that. **Correction at the low end:** the reference row above covers only the AVX-512 sorters. pdqsort detects almost-sorted input and took 0.94–1.30 ns per key at J ≤ 10^3 (about one position of disorder), 3.3–4.4× faster than `dblock2` (4.17–4.24). From J = 3·10^3 (three positions) pdqsort slows to 11.0 ns per key and `dblock2` (4.14) leads every reference; at J = 10^4 and 3·10^4 pdqsort took 17.0 and 19.3. The registered classes (J = 10^5 and 10^6) were not affected: pdqsort was among the references there. A library version should run a cheap sortedness check per block before calling the block sorter. [Raw](diag-references-vs-jitter.csv) · [Summary](diag-references-vs-jitter-summary.txt)

**Do the AVX-512 sorters really slow down on jittered input?** In a repeat on seed 1 (three repetitions), VQSort took 10.0 ns per key on random keys, 11.35 at J = 10^5 and 12.0 on fully sorted input; x86-simd-sort 11.0, 9.8 and 12.3. The slowdown seen in the landscape (13.3 vs 9.5) is within this VM's noise except for fully sorted input, so the speedup comes mainly from fewer partition levels, not from a pathology of the references.

**How many far-displaced keys it tolerates.** Fraction of keys up to 100,000 positions late: 0.1% 1.75×, 0.3% 1.77×, 1% 1.43×, 3% 1.39×, 6% 1.24×, 10% 0.69× (the n/16 exception cap triggers the fallback).

**Records.** 16-byte `{value, key}` records at 16M: `ts` 14.36 vs 27.68 ns per record for the best reference (pdqsort), 1.93×; `ts6` 16.34 vs 27.65, 1.69×; `tsheavy` 18.10 vs 28.25, 1.56×; `tslate` 19.73 vs 31.45, 1.59×; uniform 30.64 vs 27.07, 0.88×. Round 3 confirmed this on fresh seeds.

**Escalating blocks (`dblock3`).** Growing the block 8× when more than 1/8 of a block becomes exceptions, up to 2^17 keys: random keys 0.98× (`dblock2` 0.88×), 256 values 0.94×, `J = 1.6·10^7` 1.28× and `6.4·10^7` 1.07× where `dblock2` lost, 3 repetitions each. It is worse on sorted data with 5% random keys (0.67×) and on the widest jitter (0.76×). Without the cap, random input took 40 ns per key because repair windows grew to the whole prefix.
