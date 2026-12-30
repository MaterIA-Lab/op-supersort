---
title: Page-remapped merge from huge-page shared memory
date: 2026-12-19 10:20
verdict: promising
summary: Keeping the sorted input batches in shared memory backed by 2 MiB pages, and mapping those pages into the merged output, restored the page-remapping gain against the strongest fresh output. With about a third of the output mappable it reached 1.34–1.75× on four fresh synthetic cases and 1.38–1.47× on the registered ones, all verified, but only on one host, with a non-default kernel setting, and never against a buffer that already exists.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512-kvm
idea: 1f. Map 2 MiB pages from huge-page shared memory
result: edge overlap 1.339–1.754× on fresh seeds and 1.383–2.468× on the registered seeds against the best fresh output including huge pages
baseline: Fastest of scalar, galloping bulk, hybrid (4 KiB) and hybrid on a 2 MiB-aligned huge-page fresh output, same huge-page shared input for all
speedup: 1.339-1.754
opens: [real producer pipelines that keep sorted batches in huge-page shared memory]
cost: not captured
how: Two sorted batches of records are merged into one read-only array. Where a long stretch of the output comes from one batch and lines up with it on a 2 MiB boundary, the program does not copy it; it asks the operating system to show the batch's own 2 MiB memory pages at that place in the output. Only the rest is copied.
compared_with: The fastest way to merge into a new output: three merge loops with ordinary pages and the best of them with a new output on 2 MiB pages, which is much cheaper to provide on this machine. A merge into an already existing buffer is reported separately. All methods read the same inputs.
faster_where: When about a third of the output could be mapped (the edge-overlap layout), it took 1.34–1.75× less time than the best new-output merge on four fresh cases and 1.38–1.47× on the registered ones; with three quarters mappable, 2.47×. It was still slower than or equal to merging into an existing buffer (0.75–1.27×), slower on interleaved batches (0.77–0.92×) and about even on bursty ones (0.93–1.12×).
title_es: Mezcla con remapeo de páginas desde memoria compartida con páginas grandes
how_es: Se mezclan dos lotes ordenados de registros en un único array de solo lectura. Donde un tramo largo de la salida procede de un lote y coincide con él en una frontera de 2 MiB, el programa no lo copia: pide al sistema operativo que muestre en ese lugar de la salida las propias páginas de 2 MiB del lote. Solo se copia el resto.
compared_with_es: La forma más rápida de mezclar hacia una salida nueva: tres bucles de mezcla con páginas normales y el mejor de ellos con una salida nueva en páginas de 2 MiB, mucho más barata de obtener en esta máquina. La mezcla hacia un búfer ya existente se informa aparte. Todos los métodos leen las mismas entradas.
faster_where_es: Cuando se podía mapear un tercio de la salida (diseño con solapamiento en los extremos), tardó entre 1,34 y 1,75 veces menos que la mejor mezcla hacia salida nueva en cuatro casos nuevos y 1,38–1,47 en los registrados; con tres cuartos mapeables, 2,47 veces. Siguió siendo más lento o igual que mezclar en un búfer existente (0,75–1,27), más lento con lotes intercalados (0,77–0,92) y casi igual con lotes en ráfagas (0,93–1,12).
---

# Page-remapped merge from huge-page shared memory

The [4 KiB remap check](../2026-12-19-remap-thp-check/README.md) earlier today showed that the page-remapped merge loses its edge-overlap gain once the fresh-output reference uses transparent huge pages: the remap pays a minor fault per 4 KiB page on first read. This run tests the follow-up declared as [idea 1f](../../notes/ideas.md#1f-map-2-mib-pages-from-huge-page-shared-memory): keep the input batches in huge-page shared memory and map slice interiors with 2 MiB entries.

**Verdict: promising.** It passes the declared kill test and holds on fresh seeds, but on one host, on synthetic data, and it needs `shmem_enabled=advise`, which is not the default on this kernel.

## Mechanism

[`bench_huge.cpp`](../../prototypes/agents/remap-thp-check/bench_huge.cpp) extends the original harness (via the [4 KiB check copy](../../prototypes/agents/remap-thp-check/README.md)):

- **Input** (outside timing, same for every method): the `memfd` holding both runs is rounded up to a multiple of 2 MiB and its writable mapping is advised `MADV_HUGEPAGE` before the producer writes the records, so shared memory allocates 2 MiB pages. The layout of the runs inside the file is the original one (`second_offset = round_to_page(left × 128)`).
- **Output**: a 2 MiB-aligned anonymous reservation advised `MADV_HUGEPAGE` inside the timer, for both `remap_huge` and the `hybrid_thp` reference.
- **`remap_huge`**: walk the merge as before. For a slice whose file offset and output offset agree modulo 2 MiB and that contains at least one aligned 2 MiB block, `mmap(MAP_FIXED | MAP_SHARED)` the aligned interior from the `memfd`, advise it `MADV_HUGEPAGE`, and materialize the two edges with the original 4 KiB rule (map ≥ 64 KiB congruent stretches, copy the rest). Other slices use the original rule. Then `mprotect` read-only and the first scan, as before.
- **Evidence that 2 MiB entries are used** ([pmd-fresh.csv](pmd-fresh.csv), read outside the timer): in each 2^20-record edge-overlap call `ShmemPmdMapped` was 182,272 kB (the 128 MiB input mapping plus the 48 MiB mapped part of the output) and `AnonHugePages` 81,920 kB, exactly the copied 62.5% of the output.

The 4 KiB `remap`, the original references and the existing-buffer merge (`hybrid_reused`) were run in the same trials.

## Registered test

Declared in idea 1f while the first full run was executing (only a 32 Ki-record smoke had been seen). Original candidate protocol: 128-byte records, 2^20 and 2^22 records, adjacent, edge-overlap, bursty and interleaved layouts, one warm-up and five rounds with rotated order, one thread on vCPU 3, every output compared byte for byte. Gate: `remap_huge` at least 1.3× faster than the fastest fresh-output reference in the edge-overlap cases on both seeds at both sizes.

The registered seeds 104729 and 130363 had already been seen with the 4 KiB remap in the check run, which motivated this variant, so I added a **fresh confirmation** with seeds 7919 and 15485863 (an environment override, `SEEDS=7919,15485863`), not used before for any merge method.

## Results

Medians of the total time (assembly, protection and first scan), ms. "Best fresh" is the fastest of `scalar`, `bulk`, `hybrid` and `hybrid_thp`. Tables: [registered-medians.csv](registered-medians.csv), [fresh-medians.csv](fresh-medians.csv); raw: [registered.csv](registered.csv), [fresh.csv](fresh.csv).

| Seeds | Records | Layout | Seed | Mapped | Best fresh | Existing buffer | Remap 4 KiB | Remap 2 MiB | Best fresh ÷ remap 2 MiB | Existing ÷ remap 2 MiB |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| fresh | 2^20 | edge overlap | 7919 | 37.5% | 43.5 | 32.1 | 52.0 | 31.6 | **1.376×** | 1.016× |
| fresh | 2^20 | edge overlap | 15485863 | 37.5% | 39.1 | 28.4 | 44.7 | 29.2 | **1.339×** | 0.974× |
| fresh | 2^22 | edge overlap | 7919 | 37.5% | 252.0 | 111.6 | 287.3 | 143.6 | **1.754×** | 0.777× |
| fresh | 2^22 | edge overlap | 15485863 | 37.5% | 216.6 | 127.1 | 245.8 | 144.9 | **1.495×** | 0.877× |
| registered | 2^20 | edge overlap | 104729 | 37.5% | 42.7 | 30.9 | 51.2 | 30.8 | **1.384×** | 1.003× |
| registered | 2^20 | edge overlap | 130363 | 37.5% | 43.6 | 31.3 | 49.6 | 31.5 | **1.383×** | 0.993× |
| registered | 2^22 | edge overlap | 104729 | 75.0% | 204.6 | 105.6 | 105.3 | 82.9 | **2.468×** | 1.273× |
| registered | 2^22 | edge overlap | 130363 | 37.5% | 215.6 | 109.7 | 223.8 | 146.5 | **1.472×** | 0.748× |

- **Gate passed** on the registered seeds (1.383–2.468×) and held on the fresh seeds (1.339–1.754×). In all four fresh edge-overlap cells every one of the five `remap_huge` samples was faster than every `hybrid_thp` sample. The 1.754× cell has a slow reference (`hybrid_thp` 242.8–280.1 ms against 195.5–218.0 ms for the other seed), possibly huge-page availability; the other three fresh cells give 1.34–1.50×.
- **Other layouts:** adjacent (fully mapped) 4.46–6.19×; bursty (4–6% mapped) 0.93–1.12×; interleaved (nothing mapped) 0.77–0.92×, because the slice-by-slice copy is slower than a merge loop when slices are tiny.
- **Against an existing buffer** it is only at parity or slower when a third is mapped (0.75–1.02×); it wins clearly only when most of the output is mapped (1.27× at 75%, 2.6–3.4× adjacent).
- **4 KiB remap with the same huge-page input** reached 0.83–0.96× in the 37.5% edge cases, so the gain comes from the 2 MiB mappings, not from the input change.
- Every one of the 2 × 672 calls was verified.

## Scope and caveats

- **Contract**: the output is a new, read-only view assembled from two sorted batches the caller already holds in shared memory, and the first read is timed. It does not apply when the caller can reuse an existing output buffer, and it does not sort anything by itself; it is a merge/assembly of already sorted runs.
- **Setup requirements**: `shmem_enabled` was `never` on this kernel; this session set it to `advise` before both runs (all methods ran with the huge-page input). The producer must write its batches into a huge-page `memfd`, and the useful case needs slices congruent with the output modulo 2 MiB, which the original layout gives for the first run's prefix and, by chance, for the second run.
- **Synthetic data, one host, one session.** Needs a second host and a real pipeline whose batches mostly overlap only at the edges (the previous real-data screens found GH Archive pairs disjoint and flight pairs interleaved).
- The registered seeds were seen with the 4 KiB variant before this design, so the fresh seeds are the clean evidence.
- Not a major finding under GOAL.md: it is below 1.5× in three of the four fresh cells and the workload class is narrow.
- Tokens and cost: not captured.

## Reproduce

```sh
echo advise | sudo tee /sys/kernel/mm/transparent_hugepage/shmem_enabled
g++ -O3 -DNDEBUG -std=c++20 -march=native prototypes/agents/remap-thp-check/bench_huge.cpp -o remap_huge
taskset -c 3 ./remap_huge candidate > registered.csv
SEEDS=7919,15485863 PMD_DEBUG=1 taskset -c 3 ./remap_huge candidate > fresh.csv 2> pmd.txt
python prototypes/agents/remap-thp-check/analyze_huge.py fresh.csv
```

The registered run used `bench_huge.cpp` before the `SEEDS` and `PMD_DEBUG` additions, which change neither the methods nor the default seeds.
