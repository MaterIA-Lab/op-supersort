---
title: Stable vectorized quicksort for key-value pairs
date: 2026-12-24 10:40
verdict: failed
summary: A stable AVX-512 quicksort that keeps keys and values in separate arrays and partitions with order-preserving compress was correct on every input but missed 1.30×. It reached 1.01-1.05× on 16M uniform keys, 0.76-0.84× on 64M and 1.21-1.22× with 1,000 distinct keys, against a write-combined stable radix sort and a tuned distinct-key counting sort.
model: claude-opus-5-5 (Claude Code, scheduled routine, default settings)
agent: claude
host: cloud-xeon-avx512-4vcpu
cost: not captured
idea: 19. Stable vectorized quicksort with order-preserving compress
result: 1.012-1.048× (uniform 16M), 0.759-0.844× (uniform 64M), 1.214-1.220× (1,000 distinct keys, 16M) on holdout seeds
baseline: Fastest of 16 stable references in the same run, mainly LSD radix with joint write combining and a tuned distinct-key counting sort
closes: [stable vector quicksort as a 1.3x route for uniform uint32 key-value pairs on the AVX-512 host]
opens: [low-cardinality stable key-value sorting (consistent 1.2x against tuned counting)]
speedup: 0.759-1.220
how: Sort pairs of a key and a value without changing the order of equal keys. The vector instruction that packs selected lanes keeps their order, so the keys below a pivot and the rest are written to two separate outputs, sixteen at a time, without mixing up equal keys. One radix pass first spreads the data into cache-sized groups, and small groups are finished with short tags.
compared_with: Sixteen stable references on the same machine and run. They include tagging each key with its position and sorting with Google's vqsort or Intel's x86-simd-sort, stable radix sorts with and without write-combining buffers, a counting sort for few distinct keys, Rust's stable sort and std::stable_sort.
faster_where: With 16 million random keys it matched the best reference (1.01-1.05×) and with 64 million it was slower (0.76-0.84×). With only 1,000 different keys it was 1.21-1.22× faster than a tuned counting sort, below the 1.30× target. It was 1.09-1.13× faster on 1 million keys.
title_es: Quicksort vectorial estable para pares clave-valor
how_es: Ordenar pares de clave y valor sin cambiar el orden de las claves iguales. La instrucción vectorial que empaqueta los carriles seleccionados conserva su orden, así que las claves menores que el pivote y el resto se escriben en dos salidas distintas, de dieciséis en dieciséis, sin desordenar las claves iguales. Una pasada radix reparte antes los datos en grupos del tamaño de la caché, y los grupos pequeños se terminan con etiquetas cortas.
compared_with_es: Dieciséis referencias estables en la misma máquina y ejecución. Incluyen etiquetar cada clave con su posición y ordenar con vqsort de Google o x86-simd-sort de Intel, radix sort estables con y sin búferes de escritura combinada, un counting sort para pocas claves distintas, el sort estable de Rust y std::stable_sort.
faster_where_es: Con 16 millones de claves aleatorias igualó a la mejor referencia (1,01-1,05 veces) y con 64 millones fue más lento (0,76-0,84 veces). Con solo 1.000 claves distintas fue entre 1,21 y 1,22 veces más rápido que un counting sort ajustado, por debajo del objetivo de 1,30. Con 1 millón de claves fue entre 1,09 y 1,13 veces más rápido.
---

# Stable vectorized quicksort for key–value pairs

The frozen candidate returned every pair in stable order in all checks. It missed the registered
1.30× gate in both primary holdout cells and in every secondary cell. Against the references available when the protocol was
registered, the result looked better (1.26–1.29× on development seeds, and up to 1.71–2.04× with 1,000 distinct keys).
Two stronger references written during the run removed most of that margin. This is the main methodological lesson of the run.

[Protocol](protocol.md) (registered 09:28 UTC, before any holdout) · [Source](../../prototypes/agents/stable-vector-quicksort/README.md) · `metadata.txt`

## Mechanism

- **Stable vector partition.** `VPCOMPRESSD` keeps the order of the selected lanes. Writing the `< pivot` lanes forward to
  one output and the other lanes forward to a second output is a stable two-way partition with 16 lanes. Keys and values
  live in separate arrays and use the same mask. The data ping-pongs between the caller arrays and one scratch pair. Full-width stores are used
  where the spill cannot touch live data, and masked stores near the ends (one early variant clobbered the live data of an ancestor's sibling; the bug was found by reasoning before any run).
- **Equal keys.** If the pivot is the minimum, the keys equal to it are split off. They are already final and in stable order.
- **Base case (≤256 rows).** Narrowed tags `(key - min) << 8 | slot` are sorted as `uint32` with x86-simd-sort when the range is below 2^24 (otherwise 64-bit tags), and the values are permuted from the slot.
- **Top pass (frozen `vsq3`).** One stable 256-way pass with a digit taken from the key range (min/max pass, histogram, write-combined streaming stores into the aligned scratch).

## Holdout results (seeds 7919 and 15485863; 3 processes × 5 rounds per cell, medians)

| Cell | Seed | Best reference (median) | vsq3 (median) | Ratio | Gate |
|---|---:|---|---:|---:|---|
| uniform 16M (primary) | 7919 | LSD 8×4 joint write-combining, 327 ms | 312 ms | 1.048 | miss |
| uniform 16M (primary) | 15485863 | LSD 8×4 joint write-combining, 356 ms | 352 ms | 1.012 | miss |
| uniform 64M (primary) | 7919 | LSD 8×4 joint write-combining, 1294 ms | 1533 ms | 0.844 | miss |
| uniform 64M (primary) | 15485863 | LSD 8×4 joint write-combining, 1065 ms | 1403 ms | 0.759 | miss |
| 1,000 distinct keys, 16M | 7919 | distinct-key counting, 224 ms | 163 ms | 1.377 | (secondary) |
| 1,000 distinct keys, 16M | 15485863 | distinct-key counting, 241 ms | 198 ms | 1.215 | (secondary) |
| keys < 2^20, 16M | 7919 | LSD 8×4 joint write-combining, 262 ms | 277 ms | 0.946 | (secondary) |
| keys < 2^20, 16M | 15485863 | LSD 8×4 joint write-combining, 349 ms | 352 ms | 0.992 | (secondary) |
| uniform 1M | 7919 | vqsort tags + gather, 15 ms | 13 ms | 1.134 | (small) |
| uniform 1M | 15485863 | x86-simd-sort tags + gather, 16 ms | 15 ms | 1.088 | (small) |

**Audit with a stronger counting reference** (same frozen candidate; `audit_dup1000.csv`). A tuned distinct-key
counting sort copies the keys and values into scratch during the hash pass and scatters straight back, with no copy-back.
Against it, v3 reached **1.220× (seed 7919) and 1.214× (seed 15485863)**. With the new samples, the 1.377× cell above came out at 1.22× against both counting references in the audit.

**Second audit** (`audit2_dup1000.csv`). An order-preserving dictionary code with a two-pass 6-bit stable LSD radix on the codes
(the usual column-store approach) took 358–385 ms, slower than both counting references. In the same batch v3 reached 1.233× and 1.340× against the tuned counting sort.
Across the two audits, the 1,000-distinct-key ratio is 1.21–1.34×. Two of the four seed batches stayed below 1.30×.

**Cardinality sweep (diagnostic, seed 7919 only, 2 processes × 3 rounds; `card_sweep.csv`).** v3 against the best of
tuned counting, joint write-combined LSD and vqsort tags: 4 keys 0.987×, 64 keys 1.055×, 256 keys 0.910×, 1,000 keys 1.269×,
2,000 keys 1.504×, 16,384 keys 1.108× and 262,144 keys 1.069×. The 2,000-key cell sits at the 2,048-key table limit of the counting
reference, and above 2,048 keys that reference falls back to the LSD radix. It is a reference design edge, not evidence of a candidate win.

Full per-method medians are in `holdout_summary.txt` and `audit_summary.txt`. To recompute them: `python analyze.py holdout_16M.csv holdout_64M.csv`.
The ablation without the top pass (`vsq2`) reached 0.69–0.98× of the best reference on these cells. The stable partition alone is not faster than a well-built radix sort here.

## What changed the conclusion during development

1. The registered references included only plain LSD radix (650–740 ms at 16M). It suffers from the host's scatter cliff (see the [narrowed-residue run](../2026-12-24-narrowed-residue-radix/README.md)).
   Adding software write-combining gave 291–537 ms depending on the memory layout of the process. A joint key/value write-combining state (one branch per row) gave 301–356 ms and became the fastest uniform reference.
2. For 1,000 distinct keys, development ratios against the registered references were 1.71–2.04×. A distinct-key counting sort took that to 1.35–1.53×, the holdout gave 1.22–1.38×, and the tuned counting sort gave 1.21–1.22×.
3. Pivot lookahead (counting against the children's pivots during the parent's partition) did not help measurably. Neither did offsetting scratch arrays against 4K aliasing, nor a second in-cache radix pass (`vsq5`: 333–385 ms against 265–289 ms for v3).

## Where the time goes (v3, uniform 16M, TSC cycles per key)

First touch of scratch about 4, top pass 9–11, in-cache partitions 12–13 (about 1.5 cycles per key per level over 8 levels), count passes about 3, base case 5–7 and recursion overhead about 5.
The LSD radix with joint write combining spends about the same amount in total, in four streaming passes.

## Limitations

- Noise: process-to-process medians of the same method moved by up to about 1.8× for the write-combined radix (layout-sensitive) and ±15–25% for the others.
  Cells pool three processes, but ratios near 1.0 should be read as parity.
- One host only, so there is no second-host reproduction. Times are not comparable with the Ryzen runs.
- `std::stable_sort` was omitted at 64M for time (it was 7–8× slower than the best reference at 16M).
- The candidate's pivot rule is a fixed 15-key sample. Adversarial inputs and recursion depth were not studied.
- The Typhoon stable SIMD radix sort (BigData 2025) was not benchmarked. No public code was located during the run.

## Next steps

- Low-cardinality stable key–value sort is the one class with a consistent gain (1.21–1.22× against a tuned counting sort). It is not a finding.
  A dedicated mechanism for "few distinct keys, stable payload movement" would need to beat counting with exact key ids by ≥1.3×. The partition's early exit on equal keys is the lever.
- Any future stable-sort comparison on this host must include LSD radix with joint write combining. Several process launches are needed because its speed depends on memory layout.
