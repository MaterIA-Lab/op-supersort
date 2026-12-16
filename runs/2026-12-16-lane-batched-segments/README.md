---
title: One CSR row per AVX-512 lane for sorting many short rows
date: 2026-12-16 16:05
verdict: promising
summary: Giving each AVX-512 lane its own short sparse-matrix row first looked 1.4-2.1× faster than per-row sorters, but a known-technique reference that groups rows by exact length and prefetches each row matched it on random short rows (0.86-1.00× for column numbers, 1.19-1.33× with values). The gain survives on rows of one fixed length that does not fill a vector: 1.84-3.64× at 8 entries, 2.06-2.37× at 13, 1.33-1.66× at 24-25, but about 1.0× for keys at exactly 16. One thread, one host.
model: Claude Opus 5.5 (claude-opus-5-5, scheduled Claude Code cloud session)
agent: claude
host: claude-cloud-xeon-avx512
closes: [lane-batched sort as a general win for random-length short rows]
cost: not captured
idea: 4. Batches of small sorts across SIMD lanes
result: vs strongest references incl. prefetch: random-length rows 0.86-1.00× keys, 1.19-1.33× pairs; fixed-length rows 1.84-3.64× (8), 2.06-2.37× (13), 1.28-1.66× (24-25), 0.97-1.03× keys at 16; R-MAT 0.89-0.97×
baseline: Fastest of per-row x86-simd-sort and vqsort, x86-simd-sort networks called directly, rows grouped by length class or exact length then sorted by scalar branch-free or x86-simd-sort networks with and without software prefetch, double-transpose counting sort and global vqsort, same invocation
opens: [lane-batched sorting of fixed-length segments whose length does not fill a vector]
speedup: 0.86-3.64
how: A sparse matrix stores each row's column numbers in an unsorted list that must be sorted. Instead of sorting one short list at a time, the sorter collects 16 lists of similar length, puts each list into its own lane of a 512-bit vector register so the comparisons for all 16 lists happen in the same instructions, then writes each list back.
compared_with: The fastest of several ways to sort each row on the same machine and thread, including the vectorized libraries x86-simd-sort and vqsort called per row, their small-array networks called directly, insertion sort, std::sort, and sorting the whole matrix at once by transposing it twice or with one big vectorized sort.
faster_where: One thread, one cloud Xeon with AVX-512, 13-26 million entries. Against the first set of references it ran 1.86-2.12× faster on random rows of 1-16 entries. A stronger reference built from known techniques (rows queued by exact length, a simple branch-free network for very short rows, and a prefetch of each row when it is queued) matched it: 0.86-1.00× for column numbers alone and 1.19-1.33× with values. When every row has the same length it stayed faster: 1.84-3.64× at 8 entries, 2.06-2.37× at 13 (random rows and 2D stencil products), 1.28-1.66× at 24-25, but only 0.97-1.03× for column numbers at exactly 16 entries, where one row fills one vector register. R-MAT graphs were 3-11% slower.
title_es: Una fila CSR por carril AVX-512 para ordenar muchas filas cortas
how_es: Una matriz dispersa guarda los números de columna de cada fila en una lista desordenada que hay que ordenar. En lugar de ordenar una lista corta cada vez, el método reúne 16 listas de longitud parecida, coloca cada una en su propio carril de un registro vectorial de 512 bits para que las comparaciones de las 16 listas se hagan con las mismas instrucciones, y después devuelve cada lista a su sitio.
compared_with_es: La más rápida de varias formas de ordenar cada fila en la misma máquina e hilo, incluidas las bibliotecas vectorizadas x86-simd-sort y vqsort llamadas por fila, sus redes para arreglos pequeños llamadas directamente, ordenación por inserción, std::sort, y ordenar toda la matriz de una vez transponiéndola dos veces o con una sola ordenación vectorizada.
faster_where_es: Un hilo, un Xeon en la nube con AVX-512, 13-26 millones de elementos. Frente al primer conjunto de referencias fue 1,86-2,12 veces más rápido en filas aleatorias de 1 a 16 elementos. Una referencia más fuerte hecha con técnicas conocidas (filas agrupadas por longitud exacta, una red sencilla sin saltos para filas muy cortas y una precarga de cada fila al encolarla) lo igualó: 0,86-1,00 veces solo con números de columna y 1,19-1,33 veces con valores. Cuando todas las filas tienen la misma longitud siguió siendo más rápido: 1,84-3,64 veces con 8 elementos, 2,06-2,37 con 13 (filas aleatorias y productos de estencil 2D), 1,28-1,66 con 24-25, pero solo 0,97-1,03 veces sin valores con exactamente 16, donde una fila llena un registro vectorial. Los grafos R-MAT fueron entre un 3% y un 11% más lentos.
---

# One CSR row per AVX-512 lane for sorting many short rows

**Result.** Against the references registered before the holdout, the
lane-batched sorter cleared 1.30× on rows of 1–16 entries (1.86–2.12×)
and on Pareto-length rows (1.39–1.89×). Trying to falsify that, I built
stronger references from known techniques: rows queued by exact length,
a scalar branch-free network for rows of up to 6 entries, x86-simd-sort
networks above, and **one software prefetch per row when it is
queued**. That reference matched the candidate on random short rows
(0.86–1.00× for keys, 1.19–1.33× for key/value pairs): most of the
apparent gain was memory overlap, which a prefetch also provides. What
survives is rows of uniform length produced by stencil sparse
products: 2.14–2.37× at 13 entries per row and 1.28–1.66× at 25.
See [Prefetching references](#prefetching-references-the-decisive-control).
One host only: this needs a second-host
reproduction before it can be called a finding.
[Protocol (registered before candidate timing)](protocol.md) ·
[Prototype and reproduction](../../prototypes/agents/lane-batched-segments/README.md)

## The workload

A compressed sparse row (CSR) matrix stores, for each row, the column
numbers of its nonzero entries. Many producers emit those column
numbers unsorted: sparse matrix products (SpGEMM), graph construction
from edge lists, assembly in finite elements. Libraries then sort every
row. The rows are short: typical sparse matrices and graphs have
averages of 5–50 entries per row. Sorting millions of independent
tiny arrays is a different problem from sorting one large array:
call overhead, unpredictable length-dependent branches and
partially filled vectors dominate.

## The mechanism

1. Rows are read in order. A 33-entry table maps each length to a
   class (≤1 skipped, ≤4, ≤8, ≤16, ≤32, longer). The row's pointer and
   length are appended to its class queue without a data-dependent
   branch. The only branch is "queue full", taken once per batch.
2. A full queue becomes one batch: 16 rows (keys) or 8 rows (pairs).
   Each row is read with one masked load, which pads the missing
   entries with the maximum key in the register, without touching
   memory beyond the row.
3. A 16×16 register transpose puts entry *j* of all 16 rows in vector
   *j*: each lane now holds one row. For key/value pairs each entry is
   packed as `key<<32 | value` and an 8×8 transpose of 64-bit lanes is
   used, which halves register pressure.
4. A Batcher odd–even merge network sorts all lanes at once with
   vertical `min`/`max` only (no shuffles inside the network).
5. The inverse transpose and one masked store per row write the rows
   back in place.

Rows of ≤4 and ≤8 entries share one register between 4 or 2 rows, so
a batch holds 64 or 32 rows. Rows longer than 32 go to x86-simd-sort.

**What is new.** GPU segmented sorts bind short segments to threads or
registers and bin them by length (Hou, Liu, Wang and Feng,
[Fast Segmented Sort on GPUs](https://synergy.cs.vt.edu/pubs/papers/hou-fast-segment-ics17.pdf),
ICS 2017; [bb_segsort](https://github.com/Funatiq/bb_segsort)). CPU
SIMD merge sorts use a column sort plus transpose as their first
stage for one array (Chhugani et al., VLDB 2008). The CPU libraries
x86-simd-sort and vqsort sort a short array row-wise inside
registers. I did not find a CPU implementation that gives each
independent segment its own lane with branch-free length classes and
masked in-place loads. The search was short (two web searches), so
the novelty claim is provisional.

**Novelty assessment after validation.** Where the gain survives
(rows of one fixed length), the computation is the in-register column
sort that SIMD merge sorts use as their first stage (Chhugani et al.,
VLDB 2008): load a block of rows, sort each column with vertical
min/max, transpose. What is added here is applying it to independent
segments as the final result, masked loads that pad each row in place,
the 64-bit key/value packing, and branch-free length classes for
variable rows. The variable-length part is the one that did not
survive the prefetch control. Under GOAL.md this is closer to a known
technique applied to a new workload than to a new mechanism, and the
owner should weigh it that way.

## Holdout results

Seeds 7919 and 104723, registered before any candidate timing. One
thread pinned to CPU 2, 1 GiB eviction write before every call, one
warm-up and 7 measured rounds with rotated method order. Medians in
ms. The candidate is `lane_bf_pow2`. "Stream" is a diagnostic in-place
load/xor/store pass over the same arrays (a memory floor, not a sort).

Clang 18.1.3, `-O3 -march=native`:

| workload | mode | seed | candidate | fastest reference | ref | speedup | stream |
|---|---|---:|---:|---|---:|---:|---:|
| U16 | keys | 104723 | 17.88 | vqsort_per_row | 36.77 | **2.057** | 5.72 |
| U16 | keys | 7919 | 19.12 | vqsort_per_row | 40.62 | **2.124** | 6.55 |
| U16 | kv | 104723 | 25.66 | xss_net_direct | 52.73 | **2.055** | 10.47 |
| U16 | kv | 7919 | 25.43 | xss_net_direct | 50.14 | **1.972** | 9.78 |
| P | keys | 104723 | 10.71 | vqsort_per_row | 16.37 | **1.529** | 2.46 |
| P | keys | 7919 | 10.48 | vqsort_per_row | 16.25 | **1.551** | 2.22 |
| P | kv | 104723 | 14.28 | vqsort_per_row | 26.95 | **1.888** | 2.70 |
| P | kv | 7919 | 14.73 | vqsort_per_row | 26.70 | **1.812** | 3.96 |
| U32 | keys | 104723 | 18.70 | xss_net_direct | 24.96 | 1.335 | 5.64 |
| U32 | keys | 7919 | 19.15 | xss_net_direct | 27.39 | 1.430 | 5.60 |
| U32 | kv | 104723 | 27.32 | xss_net_direct | 33.48 | 1.226 | 9.84 |
| U32 | kv | 7919 | 26.17 | hybrid_ins8_net | 38.39 | 1.467 | 9.76 |
| RMAT | keys | 104723 | 34.19 | xss_net_direct | 32.15 | 0.940 | 5.86 |
| RMAT | keys | 7919 | 36.11 | xss_net_direct | 33.18 | 0.919 | 5.96 |
| RMAT | kv | 104723 | 72.97 | vqsort_per_row | 64.71 | 0.887 | 9.64 |
| RMAT | kv | 7919 | 72.16 | vqsort_per_row | 65.62 | 0.909 | 9.24 |

GCC 13.3.0, same flags, same inputs, separate invocation:

| workload | keys | kv |
|---|---|---|
| U16 | 1.863, 1.877 | 2.006, 1.962 |
| P | 1.388, 1.512 | 1.729, 1.745 |
| U32 | 1.298, 1.279 | 1.413, 1.391 |
| RMAT | 0.970, 0.937 | 0.928, 0.962 |

All references with all raw samples: [holdout_clang.csv](holdout_clang.csv),
[holdout_gcc.csv](holdout_gcc.csv). Recompute with
`python runs/2026-12-16-lane-batched-segments/analyze.py runs/2026-12-16-lane-batched-segments/holdout_clang.csv`.
The double-transpose counting sort (the textbook sparse-library way,
O(nnz)) took 150–1,375 ms because it scatters over 2^20 columns, and
one global vqsort on `(row, column)` keys took 100–840 ms.

## Ablation: is the gain from the lanes or from grouping by length?

The candidate also removes the per-row branch on the row length. To
separate the two effects, `grouped_net_ctrl` uses exactly the same
branch-free length-class queues but sorts each queued row row-wise
with x86-simd-sort's in-register network (`sort_n` / `kvsort_n`).
This control was added after the holdout and is stronger than every
registered reference on U16 keys, so it is reported here as part of
the comparison. Clang, one invocation per row, development seed 271 and
holdout seed 7919, medians in ms ([ablation_clang.csv](ablation_clang.csv)):

| workload | mode | seed | candidate | grouped_net_ctrl | best of all others | speedup vs best incl. control |
|---|---|---:|---:|---:|---:|---:|
| U16 | keys | 271 | 18.23 | 28.04 | 39.20 | 1.54 |
| U16 | keys | 7919 | 17.35 | 27.91 | 37.83 | 1.61 |
| U16 | kv | 271 | 25.75 | 43.70 | 54.10 | 1.70 |
| U16 | kv | 7919 | 24.55 | 42.54 | 50.23 | 1.73 |
| P | keys | 271 | 10.80 | 19.28 | 16.33 | 1.51 |
| P | keys | 7919 | 10.27 | 18.60 | 15.71 | 1.53 |
| P | kv | 271 | 15.62 | 29.03 | 27.11 | 1.74 |
| P | kv | 7919 | 14.21 | 27.91 | 26.59 | 1.87 |
| U32 | keys | 271 | 18.47 | 24.31 | 25.03 | 1.32 |
| U32 | keys | 7919 | 19.72 | 23.60 | 24.97 | **1.20** |
| U32 | kv | 271 | 27.87 | 41.49 | 34.94 | 1.25 |
| U32 | kv | 7919 | 27.21 | 41.27 | 34.38 | 1.26 |

Grouping by length alone gives the row-wise network a large gain on
U16 keys (about 44 → 28 ms), but the lane layout is still 1.5–1.9×
faster on U16 and P. On U32 the stronger control brings the speedup
to 1.20–1.32×, so U32 does not robustly clear the gate.

## Follow-up: rows produced by an actual sparse product

Real matrix collections are not reachable from the measuring host.
As a substitute for a real producer, C = A·A was computed with
Gustavson's row-wise algorithm for finite-difference Laplacians (the
pattern of Galerkin products in algebraic multigrid), and each row of
C was left in the order the product emits it: first-touch order of a
dense accumulator, or slot order of a hash accumulator. These four
workloads were registered after the holdout and before measuring them
([protocol](protocol.md#follow-up-workloads-registered-2026-12-16-after-the-holdout-before-measuring-them)).
Clang, one invocation per row, 7 rounds, medians in ms
([spgemm_clang.csv](spgemm_clang.csv)):

| workload | entries/row | mode | candidate | fastest reference | ref | speedup | stream |
|---|---:|---|---:|---|---:|---:|---:|
| L2D_FT (2D 5-point, first touch) | 13 | keys | 8.88 | insertion_per_row | 18.51 | **2.08** | 3.68 |
| L2D_FT | 13 | kv | 14.09 | insertion_per_row | 24.81 | **1.76** | 7.99 |
| L2D_HASH (hash-slot order) | 13 | keys | 9.60 | grouped_net_ctrl | 23.72 | **2.47** | 3.72 |
| L2D_HASH | 13 | kv | 13.15 | grouped_net_ctrl | 30.69 | **2.33** | 6.61 |
| L3D_FT (3D 7-point, first touch) | 25 | keys | 18.16 | xss_net_direct | 31.12 | **1.71** | 8.44 |
| L3D_FT | 25 | kv | 33.06 | xss_net_direct | 42.91 | 1.30 | 15.41 |
| L3D_HASH | 25 | keys | 18.47 | xss_net_direct | 30.63 | **1.66** | 8.69 |
| L3D_HASH | 25 | kv | 31.73 | hybrid_ins8_net | 42.15 | 1.33 | 14.58 |

First-touch rows are nearly sorted, which helps insertion sort, but
the lane sorter still ran about 2× faster. With 25 entries per row
the candidate pads to a 32-entry network; the key/value cases only
just clear 1.30×. Stencil products are structured, deterministic
inputs, one matrix size each, so this is one sample per pattern.

## Prefetching references: the decisive control

The cold/warm diagnostic below suggested that part of the gain came
from memory overlap. To test it, `exact_scalar6_net_pf` issues one
`prefetcht0` for each row (and its payload) when the row is queued,
about 64 rows before it is sorted; `vqsort_per_row_pf` prefetches 16
rows ahead. `lane_bf_pow2_pf` adds the same prefetch to the candidate
(a post-holdout variant, not the frozen candidate). Clang, 9 rounds,
holdout seeds and the stencil rows
([prefetch_refs_clang.csv](prefetch_refs_clang.csv); development seed
1601 in [prefetch_dev1601_clang.csv](prefetch_dev1601_clang.csv)).
Speedup = fastest non-lane method ÷ lane method:

| workload | mode | seed | frozen candidate | strongest reference | speedup | candidate + prefetch | speedup |
|---|---|---:|---:|---|---:|---:|---:|
| U16 | keys | 7919 | 17.52 | exact_scalar6_net_pf 15.82 | 0.90 | 14.22 | 1.11 |
| U16 | keys | 104723 | 18.64 | exact_scalar6_net_pf 17.32 | 0.93 | 15.04 | 1.15 |
| U16 | kv | 7919 | 23.96 | exact_scalar6_net_pf 28.47 | 1.19 | 22.02 | 1.29 |
| U16 | kv | 104723 | 25.81 | exact_scalar6_net_pf 31.16 | 1.21 | 23.75 | 1.31 |
| P | keys | 7919 | 10.90 | exact_scalar6_net_pf 9.50 | 0.87 | 8.06 | 1.18 |
| P | keys | 104723 | 11.18 | exact_scalar6_net_pf 9.64 | 0.86 | 8.17 | 1.18 |
| P | kv | 7919 | 14.71 | exact_scalar6_net_pf 17.57 | 1.19 | 13.39 | 1.31 |
| P | kv | 104723 | 14.29 | exact_scalar6_net_pf 17.64 | 1.24 | 13.50 | 1.31 |
| U32 | keys | 7919 | 17.90 | exact_scalar6_net_pf 17.84 | 1.00 | 13.63 | 1.31 |
| U32 | keys | 104723 | 18.38 | exact_scalar6_net_pf 17.12 | 0.93 | 14.06 | 1.22 |
| U32 | kv | 7919 | 27.96 | xss_net_direct 34.69 | 1.24 | 24.76 | 1.40 |
| U32 | kv | 104723 | 25.18 | xss_net_direct 33.54 | 1.33 | 23.09 | 1.45 |
| L2D_FT | keys | – | 9.02 | exact_scalar6_net_pf 20.67 | **2.29** | 7.51 | 2.75 |
| L2D_FT | kv | – | 12.90 | exact_scalar6_net_pf 28.36 | **2.20** | 12.07 | 2.35 |
| L2D_HASH | keys | – | 8.97 | exact_scalar6_net_pf 21.25 | **2.37** | 7.90 | 2.69 |
| L2D_HASH | kv | – | 14.46 | exact_scalar6_net 30.96 | **2.14** | 13.01 | 2.38 |
| L3D_FT | keys | – | 18.96 | xss_net_direct 31.49 | **1.66** | 17.92 | 1.76 |
| L3D_FT | kv | – | 32.12 | xss_net_direct 41.76 | 1.30 | 31.78 | 1.31 |
| L3D_HASH | keys | – | 19.82 | xss_net_direct 32.44 | **1.64** | 18.53 | 1.75 |
| L3D_HASH | kv | – | 33.15 | xss_net_direct 42.40 | 1.28 | 32.13 | 1.32 |

A separate check on the 2D stencil rows also included a scalar
branch-free network of exactly 13 entries and x86-simd-sort's network
per row: neither came within 2× of the candidate (2.14–2.31×).

Reading: with prefetching on both sides, the lane layout itself is
worth about 1.1–1.3× on random rows of 1–32 entries, below the 1.30×
target for keys. It is worth 2.3–2.75× when every row has 13 entries
and 1.3–1.75× at 25: uniform lengths keep every lane busy with no
padding, and the competing row-wise network wastes 3 of 16 lanes and
pays its shuffles. That uniform-length case is the line worth
reproducing. The stencil rows were registered after the holdout and
are deterministic, so they need a fresh-input confirmation (other
stencils, other grid sizes, real matrices).

## Uniform-length rows on fresh inputs

Registered after the prefetch control and before measuring
([protocol](protocol.md#second-follow-up-uniform-length-rows-registered-2026-12-16-after-the-prefetch-control-before-measuring)):
rows of exactly 8, 13, 16 or 24 random distinct columns, new seeds
31337 and 65537, and the product rows of a 2D 9-point stencil (25
entries). Frozen candidate, clang, 9 rounds. Speedup against the
fastest registered reference ([uniform_clang.csv](uniform_clang.csv)),
then against extra scalar exact-length networks for 8 and 12 entries
([uniform_scalar_check_clang.csv](uniform_scalar_check_clang.csv)) and
an 8-lane x86-simd-sort network for rows of ≤8 (one seed, below):

| workload | keys | key/value pairs | strongest reference |
|---|---:|---:|---|
| F8 | 1.70, 1.77 (1.84 vs 8-lane network) | 3.36, 3.64 (2.54 vs 8-lane network) | vqsort with prefetch; x86-simd-sort 8-lane network |
| F13 | 2.08, 2.23 (2.28, 2.06 vs scalar checks) | 2.13, 2.24 | exact_scalar6_net_pf, vqsort_pf, grouped, scalar 8 |
| F16 | **0.97, 1.03** | 1.31, 1.34 | exact_scalar6_net_pf |
| F24 | 1.49, 1.66 | 1.36, 1.33 | vqsort_pf, xss_net_direct |
| L2D9 (25 entries) | 1.43 | 1.32 | xss_net_direct |

8-lane network check, F8 seed 31337: candidate 14.37 ms (keys) and
14.34 ms (pairs); `xss_net_ymm8` 26.49 and 36.45 ms; scalar 8-network
29.92 and 49.11 ms.

GCC 13 build of the same source, same seeds, with the 8-lane and
scalar-8 references in the main set ([uniform_gcc.csv](uniform_gcc.csv)):
F8 1.40, 1.41 (keys) and 1.89, 1.60 (pairs); F13 1.98, 1.94 and 2.07,
1.99; F16 1.51, 1.55 and 1.39, 1.51; F24 1.46, 1.50 and 1.51, 1.56;
U16 1.19, 1.22 and 1.58, 1.66. The references are compiler-sensitive:
with GCC the exact-length prefetching reference took 15.4–16.6 ms on
F16 against 10.2–11.9 ms with clang, so the clang ratios are the
conservative ones. F8 keys are 1.40× under GCC.

The pattern is sharper than "uniform length": the lane layout wins
when every row has the same length **and** that length leaves a
row-wise network with idle lanes or awkward widths (8 in a 16-lane
register, 13 in 16, 24 in 32). At exactly 16 entries a row fills one
register and the row-wise network is already efficient: no gain for
keys. Every output was verified.

**AVX2 check of the rule.** With the AVX2 port (8 lanes, no AVX-512
instructions in the binary), seed 31337, clang, 7 rounds
([avx2_fixed_clang.csv](avx2_fixed_clang.csv)): F8, which now exactly
fills an 8-lane register, gained only 1.11× (keys and pairs); F16
1.17× and 1.25×; F13 still 2.15× (keys) and 1.35× (pairs). The gain
follows the mismatch between row length and register width, as
predicted.


## Stronger references found after the holdout

Trying to falsify the result, two more references were built from
known techniques, after the registered holdout:

- `exact_scalarT_net`: rows queued by **exact** length (no length
  branch per row), rows of up to T entries sorted by a scalar
  branch-free (cmov) Batcher network of exactly that size, longer rows
  by x86-simd-sort's in-register network. T = 4, 6 and 8 were measured;
  T = 6 was best on development seed 1601
  ([challenge_dev_clang.csv](challenge_dev_clang.csv)).
- `grouped_net_ctrl` from the ablation.

On development seed 271 a plain scalar exact-length network was
already the fastest reference on P keys (11.64 ms against 9.70 for the
candidate). Already-sorted and reversed U16 rows were also checked
there: 1.50× and 1.74× for keys, 1.38× and 1.68× for pairs, with
insertion sort as the closest reference on sorted rows.

Then every holdout cell and the stencil product rows were re-run with
the full strengthened set (clang, 7 rounds, one invocation per cell,
[strong_refs_clang.csv](strong_refs_clang.csv)):

| workload | mode | seed | candidate | strongest reference | ref | speedup |
|---|---|---:|---:|---|---:|---:|
| U16 | keys | 7919 | 16.76 | exact_scalar6_net | 25.69 | **1.53** |
| U16 | keys | 104723 | 19.03 | grouped_net_ctrl | 26.90 | **1.41** |
| U16 | kv | 7919 | 23.86 | grouped_net_ctrl | 41.38 | **1.73** |
| U16 | kv | 104723 | 25.17 | grouped_net_ctrl | 42.48 | **1.69** |
| P | keys | 7919 | 10.81 | exact_scalar6_net | 12.04 | 1.11 |
| P | keys | 104723 | 10.07 | exact_scalar6_net | 11.01 | 1.09 |
| P | kv | 7919 | 14.41 | exact_scalar6_net | 21.43 | **1.49** |
| P | kv | 104723 | 14.72 | exact_scalar6_net | 20.62 | **1.40** |
| U32 | keys | 7919 | 18.33 | grouped_net_ctrl | 22.61 | 1.23 |
| U32 | keys | 104723 | 18.77 | grouped_net_ctrl | 23.13 | 1.23 |
| U32 | kv | 7919 | 26.65 | xss_net_direct | 34.06 | 1.28 |
| U32 | kv | 104723 | 27.23 | xss_net_direct | 34.52 | 1.27 |
| L2D_FT | keys | – | 9.87 | exact_scalar6_net | 23.49 | **2.38** |
| L2D_FT | kv | – | 13.16 | exact_scalar6_net | 29.20 | **2.22** |
| L2D_HASH | keys | – | 10.08 | exact_scalar6_net | 24.01 | **2.38** |
| L2D_HASH | kv | – | 15.12 | exact_scalar4_net | 30.25 | **2.00** |
| L3D_FT | keys | – | 17.81 | xss_net_direct | 29.69 | **1.67** |
| L3D_FT | kv | – | 34.22 | hybrid_ins8_net | 43.06 | 1.26 |
| L3D_HASH | keys | – | 18.80 | xss_net_direct | 30.91 | **1.64** |
| L3D_HASH | kv | – | 31.79 | xss_net_direct | 41.32 | 1.30 |

(Superseded in part by the prefetching control above.) Where the gain comes from, read across these tables: rows of 8–16
entries are the sweet spot, where a row-wise network wastes most of a
vector and a scalar network needs 19–63 compare-exchanges per row.
Rows of 2–6 entries are cheap for a scalar branch-free network, and
rows above 16 already fill vectors row-wise, so the lane layout gains
less at both ends. Pairs gain more than keys because the packed
64-bit lanes move the payload for free inside the network.

## Cold versus cache-resident rows (diagnostic)

The registered contract starts with the rows in main memory (1 GiB
eviction write before each call). Varying the number of U16 rows
(keys, seed 1601, clang, 15 rounds) against the better of
`exact_scalar6_net` and `grouped_net_ctrl`
([size_trend_u16_keys.txt](size_trend_u16_keys.txt)):

| rows | entries | flushed before each call | already in cache (no eviction) |
|---:|---:|---:|---:|
| 2^21 | 17.8 M | 1.45 | 1.46 |
| 2^19 | 4.5 M | 1.45 | 1.17 |
| 2^18 | 2.2 M | 1.46 | 1.16 |
| 2^17 | 1.1 M | 1.43 | 1.22 |
| 2^15 | 0.28 M | – | 1.25 |

When the rows come from DRAM the ratio is stable at 1.43–1.49×. When
they are already in cache it falls to 1.16–1.25×. At the full size
(71 MiB of keys) the cache does not hold them, so both columns agree
([warm_vs_flushed_u16_full.txt](warm_vs_flushed_u16_full.txt)). So
part of the gain comes from how the batched sorter overlaps memory
accesses (16 independent row loads per batch, then a long
memory-free network) rather than from fewer instructions alone. This
is an inferred explanation; no hardware counters were available in
the VM. For small, cache-resident matrices the gain is below 1.3×.

## Thread scaling (4 threads)

Rows are independent, so every method was run with 4 threads pinned
to the 4 vCPUs, each thread taking a contiguous block of rows with
an equal share of entries. Thread start and join are timed. Clang,
medians in ms; seed 7919 ([threads_clang.csv](threads_clang.csv),
also with 1 thread in the same file) and two repeats with 15 rounds
on seed 104723 ([threads4_repeat_clang.csv](threads4_repeat_clang.csv)):

| workload | mode | 1 thread speedup (same file) | 4 threads, seed 7919 | 4 threads, repeats on 104723 |
|---|---|---:|---:|---:|
| U16 | keys | 1.46 | 1.19 | 1.40, 1.19 |
| U16 | kv | 1.68 | 1.36 | 1.40, 1.39 |
| P | keys | 1.64 | 1.25 | 1.48, 1.18 |
| P | kv | 1.88 | 1.47 | 1.35, 1.51 |
| L2D_HASH | keys | 2.97 | 2.06 | 1.82, 2.11 |
| L2D_HASH | kv | 2.16 | 1.56 | 1.52, 1.52 |
| U32 | keys | 1.24 | 1.26 | |
| U32 | kv | 1.27 | 1.10 | |
| L3D_FT | keys | 1.62 | 1.39 | |
| L3D_FT | kv | 1.23 | 1.21 | |

With 4 threads the candidate scaled about 2.0-2.5× while the best
references scaled about 2.5×, and the 4-thread gain shrank to
1.10-2.11×. The single-thread U16 keys ratio against the grouped
control was 1.46 in this invocation, against 1.54 and 1.61 in the
ablation, so U16 keys sits right at 1.5×. A diagnostic on U16 keys
showed the 4-thread candidate stalls near 7-9 ms, 2.2-2.8× the
streaming floor, with AVX2 and AVX-512 builds alike; placing two
threads on vCPUs 0,1 or 0,2 changed little. The cause of the poorer
scaling is not identified (shared memory bandwidth of the VM is the
leading suspect). Single-thread is the registered contract.

## AVX2 port (diagnostic, development seed)

[`lanesort_avx2.hpp`](../../prototypes/agents/lane-batched-segments/lanesort_avx2.hpp)
uses 8 lanes and 16 registers, classes up to 16 entries (rows of
17–32 fall back to x86-simd-sort), sign-flipped compares and byte
blends for pairs. It passed the same 1.13 million-row edge-case test.
Built with `-march=x86-64-v3` and Highway restricted to static AVX2
targets (no AVX-512 instructions in the binary), seed 271, 5 rounds,
one thread ([avx2_dev271_clang.csv](avx2_dev271_clang.csv)):
U16 1.36× keys and 1.25× kv, P 1.38× and 1.28×, L2D_HASH 2.45× and
1.43×, U32 0.70× and 0.85× (half of U32 rows exceed 16 and fall back).
This is a development measurement, not a holdout; it is meant to let
an agent on an AVX2-only host (the Ryzen) reproduce the mechanism.

## Kill test with fixed row lengths (diagnostic)

Before the CSR version, 2^20–2^24 keys in rows of one fixed length
were sorted in place (development seed 271). In cache (2^20 keys,
clang), ns per row: L=8 keys 3.95 vs 16.38 (vqsort), L=16 keys 9.41
vs 16.47 (x86-simd-sort network called with the exact size), L=32 keys
19.28 vs 29.17, L=64 keys 59.2 vs 64.5. With 16 rows of 32 key/value
pairs the 64 needed registers spilled and the 32-bit lane variant lost
(49.8 vs 38.4 ns per row against the exact-size network); packing pairs into 64-bit lanes fixed it (32.5 ns,
1.18×). The gain shrinks with row length because a single long row
already fills vectors on its own; the mechanism targets rows of up to
about 32 entries.

## What failed or surprised

- Adding classes of 12 and 24 entries cut comparator work but made
  the sorter slower. Rows are queued at random among more classes,
  and the remaining per-row cost, not the network, dominates at these
  sizes.
- With branches on the row length, the first version lost 10–20% to
  mispredictions on uniform lengths. Branch-free queueing recovered it.
- R-MAT: only 18.9% of entries lie in rows of ≤32. The long rows go to
  `x86simdsortStatic::qsort`, which is slower than calling its
  networks directly for 33–64 entries, so the candidate lost 3–11%.

## Correctness

Every timed call was compared, outside the timer, with rows sorted by
insertion sort (keys and payloads). Zero mismatches across both
holdout runs, the ablation and development runs.
[`test_csr.cpp`](../../prototypes/agents/lane-batched-segments/test_csr.cpp)
also checked 1,134,152 random rows of 0–300 entries with keys over
the full uint32 range including 0, 0xFFFFFFFE and 0xFFFFFFFF, all
four candidate variants, both compilers: zero failures. Column
numbers are distinct within a row, as in CSR. With duplicate keys
the network is not stable, so payloads of equal keys may change
order.

## Limitations

- One host, a 4-vCPU cloud VM with run-to-run noise up to about 15%.
  Cross-host reproduction is required before calling this a finding.
- Synthetic rows (uniform columns) and R-MAT, plus sparse products of
  stencil matrices. No downloaded real matrix or graph: the data hosts
  were blocked from this environment.
- For cache-resident rows (U16 keys up to 4.5 M entries already in
  cache) the gain was only 1.16-1.25×.
- The registered contract is one thread. With 4 threads the gain
  fell to 1.10-2.11× (U16 1.19-1.40×, P 1.18-1.51×).
- The holdout used AVX-512. The AVX2 port was measured on a
  development seed only and is weaker (0.70-2.45×).
- The importance of this workload class for GOAL.md is a decision for
  the owner. The owner was notified on 2026-12-16.
- Tokens and cost: not captured.

## Next steps and recovery checkpoint

State at the end of the 2026-12-16 session (branch
`agent/claude/lane-batched-segments`, claim `lane-batched-segments`
kept open). `git push` was refused by the session's repository policy
for the whole session, so this branch may reach the repository only
from the bundle attached to the session report or a later session.

1. Reproduce the fixed-length result (F8, F13, F24 and the stencil
   products) on a second AVX-512 host; on an AVX2-only host use
   `lanesort_avx2.hpp` and expect smaller gains.
2. Find a real producer of fixed-length rows: SpGEMM of FEM or stencil
   matrices from SuiteSparse, k-nearest-neighbour graphs with fixed k,
   or rows padded to a fixed width. Keep `exact_scalar6_net_pf`,
   `xss_net_ymm8` (with a prefetch) and `vqsort_per_row_pf` as references.
3. Do not spend more time on random-length rows: with prefetching on
   both sides the lane layout is worth about 1.1-1.3×.

Commands: see the [prototype README](../../prototypes/agents/lane-batched-segments/README.md);
`./bench_csr F13 31337 0 9 "exact_scalar6_net_pf vqsort_per_row_pf xss_net_ymm8 lane_bf_pow2"`
reproduces one cell in about a minute.

## Reproduce

See the [prototype README](../../prototypes/agents/lane-batched-segments/README.md).
