---
title: Sorting 16 short rows at once across AVX-512 lanes
date: 2026-12-29 10:00
verdict: promising
summary: Putting one row in each SIMD lane and running a sorting network between registers sorted 128 MiB of short rows 1.59-2.38x faster than per-row x86-simd-sort for 64-bit rows of 8-32 keys and 1.70-1.83x for 32-bit rows of 32 keys, on fresh seeds with every output verified. Rows of 64 keys and mixed lengths of 1-64 gain much less (1.08-1.31x). One cloud host only, and vertical sorting networks are known as a building block.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512
cost: not captured
idea: 4. Batches of small sorts across SIMD lanes
result: 1.59-2.38x on 64-bit rows of 8-32 keys, 1.70-1.83x on 32-bit rows of 32 keys, 1.29-1.49x on key-value rows, 1.36-1.94x in cache, 36/48 registered cells pass
baseline: Fastest verified per-row reference per cell, including x86-simd-sort public qsort, its internal fixed-size networks with and without tuned software prefetch, VQSort, a scalar cmov network and std::sort
speedup: 1.08-2.38
opens: [second-host reproduction of batched lane sort, row lengths near 64, float keys]
how: Load 16 rows and transpose them so that each register holds the same position of all 16 rows. A fixed sorting network then compares whole registers with one minimum and one maximum instruction per step, sorting all 16 rows at once, and a second transpose writes them back. Prefetches for the next rows are spread through the network so memory reads overlap the work.
compared_with: Sorting each row separately with x86-simd-sort (the library NumPy uses on AVX-512), including its internal sorting networks sized for the row with tuned prefetching, Google's VQSort, a branch-free scalar network and std::sort, all on the same core and data.
faster_where: On 128 MiB from main memory with fresh seeds, 64-bit rows were 2.38x faster at 8 keys, 2.07-2.11x at 16 and 1.59x at 32. For 32-bit rows it was 1.70-1.83x at 32 keys, 1.27-1.40x at 16 and 1.24-1.31x at 64. Variable-length rows reached 1.44-1.48x for power-law lengths and 1.58-1.59x for 16-32 keys but only 1.08-1.10x for lengths uniform in 1-64. Rows of 16 or 32 keys with a separate value array were 1.37-1.49x and 1.29-1.32x faster.
title_es: Ordenar 16 filas cortas a la vez en los carriles AVX-512
how_es: Cargar 16 filas y trasponerlas para que cada registro contenga la misma posición de las 16 filas. Una red de ordenación fija compara registros enteros con una instrucción de mínimo y otra de máximo por paso, ordenando las 16 filas a la vez, y otra trasposición las escribe de vuelta. Las precargas de las filas siguientes se reparten dentro de la red para solapar la lectura de memoria con el cálculo.
compared_with_es: Ordenar cada fila por separado con x86-simd-sort (la biblioteca que usa NumPy con AVX-512), incluidas sus redes internas del tamaño de la fila con precarga ajustada, VQSort de Google, una red escalar sin saltos y std::sort, en el mismo núcleo y con los mismos datos.
faster_where_es: Con 128 MiB desde memoria principal y semillas nuevas, las filas de 64 bits fueron 2,38 veces más rápidas con 8 claves, 2,07-2,11 con 16 y 1,59 con 32. Con filas de 32 bits, 1,70-1,83 con 32 claves, 1,27-1,40 con 16 y 1,24-1,31 con 64. Las filas de longitud variable llegaron a 1,44-1,48 con longitudes de ley de potencias y 1,58-1,59 con 16-32 claves, pero solo a 1,08-1,10 con longitudes uniformes entre 1 y 64. Las filas de 16 o 32 claves con un vector de valores aparte fueron 1,37-1,49 y 1,29-1,32 veces más rápidas.
---

# Sorting 16 short rows at once across AVX-512 lanes

Row-wise sorting of a matrix (`np.sort(a, axis=-1)`, `torch.sort(dim=-1)`, sorting every adjacency list of a graph or every k-NN result list) is usually done by calling a small-array sorter once per row. This run tests the opposite layout: transpose 16 rows (8 for 64-bit keys) so that each SIMD lane holds one row, and apply a sorting network *between* registers. [Registered protocol and addenda](protocol.md) · [Implementation](../../prototypes/agents/batched-lane-sort/README.md) · [Idea 4a](../../notes/ideas.md)

All numbers are medians of 7 measured calls after one warm-up, one thread on vCPU 2 of `cloud-xeon-avx512`, data flushed from cache before each call, every output compared with `std::sort` per row. Speedup = best reference median ÷ candidate median in the same process invocation set. Gate: candidate ≤ 0.77 × best reference. Seeds 104729 and 130363 were never used during development (seed 271).

## Fixed-length 32-bit rows (GCC 13.3, primary)

| Rows | Keys | n | Best reference | Ref ms | Candidate ms | Speedup | Pass |
|---|---|---:|---|---:|---:|---:|---|
| 128 MiB | uniform32 | 16 | xss-net + T1 prefetch | 11.93–11.98 | 8.57–8.59 | 1.39–1.39 | 2/2 |
| 128 MiB | uniform32 | 32 | xss-net + T0 prefetch | 18.78–18.82 | 10.40–10.62 | **1.77–1.81** | 2/2 |
| 128 MiB | uniform32 | 64 | xss-net + T0 prefetch | 18.19 | 13.90–13.98 | 1.30–1.31 | 2/2 |
| 128 MiB | 8-bit keys | 16 | xss-net + T1 prefetch | 11.98–12.08 | 8.54–8.62 | 1.40 | 2/2 |
| 128 MiB | 8-bit keys | 32 | xss-net + T0 prefetch | 18.73–18.76 | 10.25–10.26 | **1.83** | 2/2 |
| 128 MiB | 8-bit keys | 64 | xss-net + T0 prefetch | 18.18 | 14.08–14.17 | 1.28–1.29 | 0/2 |
| 32 MiB | uniform32 | 16 | xss-net + T1 prefetch | 2.99–3.00 | 2.28–2.36 | 1.27–1.31 | 1/2 |
| 32 MiB | uniform32 | 32 | xss-net + T0 prefetch | 4.67 | 2.73–2.74 | **1.71** | 2/2 |
| 32 MiB | uniform32 | 64 | xss-net + T0 prefetch | 4.53–4.54 | 3.50–3.65 | 1.24–1.30 | 0/2 |

13/18 pass. [Per-cell table](holdout_summary.csv) · [raw samples](holdout_gcc.raw.txt). A clang 18.1.3 build of the same source gave 1.696× on both seeds for the 128 MiB `n = 32` cell ([table](holdout_clang_n32_summary.csv)).

## Fixed-length 64-bit rows (packed `value << 32 | id`)

| n | Best reference | Ref ms | Candidate ms | Speedup | Pass |
|---:|---|---:|---:|---:|---|
| 8 | scalar cmov network + T0 prefetch | 22.04–22.09 | 9.26–9.29 | **2.38** | 2/2 |
| 16 | xss-net (no prefetch) | 18.12–18.38 | 8.60–8.88 | **2.07–2.11** | 2/2 |
| 32 | xss-net + T0 prefetch | 18.56–18.59 | 11.68–11.72 | **1.59** | 2/2 |

6/6 pass. [Table](holdout64_summary.csv) · [raw](holdout64.raw.txt)

## Variable-length 32-bit rows (CSR)

| Lengths | Rows | Best reference | Ref ms | Candidate ms | Speedup | Pass |
|---|---:|---|---:|---:|---:|---|
| Pareto α 1.5, min 4 (`deg`) | 2.97–2.98 M | xss-net, AVX2 below 9, prefetch | 55.32–55.38 | 37.51–38.39 | 1.44–1.48 | 2/2 |
| uniform 16–32 (`r16`) | 1.40 M | same | 32.36–32.47 | 20.40–20.60 | **1.58–1.59** | 2/2 |
| geometric mean 16 (`geo16`) | 2.10 M | same | 41.82–41.88 | 33.34–33.56 | 1.25 | 0/2 |
| uniform 1–64 (`u64`) | 1.03 M | same | 30.71 | 27.90–28.48 | 1.08–1.10 | 0/2 |

4/8 pass, matching the development predictions recorded in the protocol. [Table](holdout_var_summary.csv) · [raw](holdout_var.raw.txt)

## Cache-resident 32-bit rows (1 MiB, not flushed)

| n | Best reference | Ref ms | Candidate ms | Speedup | Pass |
|---:|---|---:|---:|---:|---|
| 16 | xss-net (no prefetch) | 0.084 | 0.057 | 1.48 | 2/2 |
| 32 | xss-net + T0 prefetch | 0.140 | 0.072–0.073 | **1.91–1.94** | 2/2 |
| 64 | xss-net + T0 prefetch | 0.135 | 0.099 | 1.36 | 2/2 |

6/6 pass. [Table](holdout_l2_summary.csv) · [raw](holdout_l2.raw.txt)

## Key-value rows (separate key and value arrays)

| n | Keys | Best reference | Ref ms | Candidate ms | Speedup | Pass |
|---:|---|---|---:|---:|---:|---|
| 16 | uniform32 | x86-simd-sort `kvsort_n_vec` + T0 prefetch | 15.91–15.94 | 10.91–11.59 | 1.37–1.46 | 2/2 |
| 16 | 8-bit | same | 15.93–15.98 | 10.74–10.92 | 1.46–1.49 | 2/2 |
| 32 | uniform32 | same | 15.72–15.80 | 11.94–12.23 | 1.29–1.32 | 1/2 |
| 32 | 8-bit | same | 15.69–15.70 | 11.85–11.94 | 1.32 | 2/2 |

7/8 pass. The candidate packs each pair into a 64-bit lane while loading and splits it while storing; the reference works on the two arrays directly, so the margin is smaller than for packed 64-bit rows. Packing into a scratch row for x86-simd-sort's 64-bit network was the slowest reference (25.7–33.8 ms on dev). [Table](holdout_kv_summary.csv) · [raw](holdout_kv.raw.txt)

## What explains the numbers

- **Instruction count.** In cache (1 MiB, dev seed) the candidate took 0.072 ms against 0.147 ms for the best x86-simd-sort network at `n = 32` (2.0×), 1.47× at 16 and 1.39× at 64. A comparator costs two instructions for 16 rows; the transposes add 64 shuffles per 256 keys each way. Per-row horizontal networks spend most of their instructions on in-register permutes and blends.
- **Memory overlap was the decisive engineering step.** Without software prefetch, or with all prefetches for the next group issued in a burst, the candidate was barely faster from DRAM (n = 64 even lost, 0.85×). Spreading one prefetch per cache line through the comparator list brought `n = 16` to 8.2–8.6 ms, slightly below a plain in-place read-modify-write sweep of the same 128 MiB without prefetch (8.6–9.0 ms). The references got the same treatment: each was measured with no prefetch and with four prefetch configurations, and the best was taken.
- **Where it is weak.** `n = 64` needs 64 live vectors for 32 registers, so the network spills to L1. A spill-free split (two 32-networks, a half-cleaner and two bitonic merges) was slower in both compilers. For 32-bit rows of ≤ 8 keys, x86-simd-sort's 8-lane AVX2 network beats the 16-lane batch (23.0 against 26.5 ms on dev constant length 8). Mixed lengths pay for masked loads, class bookkeeping and padding.
- **Length map (dev seed 271, constant row length through the variable-length path, 128 MiB, references limited to the two prefetched x86-simd-sort networks at T0 4 KiB).** Speedup 2.17× at 12 keys, 1.52× at 16, 2.02× at 20, 1.99× at 24, 1.71× at 28, 1.31× at 32, 1.73× at 40, 1.24× at 48, 1.06× at 56, 0.81× at 64 and 0.88× at 8 (AVX2 reference). Lengths that are not multiples of 16 force x86-simd-sort into masked, unaligned networks; the batch pays the same padding but amortizes it over 16 rows. [Raw](dev_by_length_seed271.txt)

## Diagnostics (development seed only, not evidence)

- **Four threads** (`THREADS=4`, rows split into contiguous slices, threads on vCPUs 0–3): `n = 32` 4.95–5.64 ms for the candidate against 8.63 ms for the best reference (≈1.5–1.7×), `n = 16` 1.27–1.37×, `n = 64` 1.15–1.27×. The vCPU topology (SMT or not) is not exposed by the VM.
- **NumPy 2.5.3** (dispatching `AVX512_SPR`) `b.sort(axis=-1)` on warm data took 24.1 ms for 128 MiB of 32-key uint32 rows and 22.6 ms for 16-key uint64 rows (different harness, no flush, context only).

- **Inside a large-array sort (dev, not registered).** As the base case of a naive two-level MSD radix sort of 32M uniform keys, the lane sort saved 12 ms (266 → 254 ms), but both lost to plain x86-simd-sort (144 ms) because the scatter passes dominate. A gain there would come from radix engineering, not from this mechanism. [Protocol addendum 4](protocol.md)

## Novelty and limits

- Vertical in-register networks are known (Furtak et al. SPAA 2007; Chhugani et al. VLDB 2008, who sort columns and transpose inside merge sort; an Intel patent describes a network across vectors that leaves every lane sorted). GPU segmented sorts use the same principle across threads. What this run measures is that, on a CPU, using the vertical form as the row-batched sorter, with the transposes and DRAM traffic charged, beats the per-row horizontal networks of current libraries by 1.6–2.4× for 64-bit rows of 8–32 keys and 1.7–1.8× for 32-bit rows of 32 keys. The owner should judge whether this counts as a new mechanism under GOAL.md.
- One host, one cloud VM, one day. No second-host reproduction yet. AVX-512 is required.
- Unsigned keys only, no `float` NaN semantics. Key-value rows only with 32-bit values and unstable tie order (ties come out ordered by value). Fixed-length results assume a contiguous row-major matrix.
- Major-finding report: the 1.59–2.38× 64-bit cells and the 1.70–1.83× `n = 32` cells exceed 1.5×. The GitHub issue required by AGENTS.md could not be opened from this session (no GitHub credentials, see below); the owner was notified directly by the scheduled-task notification instead.

## Reproduction

```sh
cd prototypes/agents/batched-lane-sort
python3 gen_networks.py
# build bench, bench_var, bench64 as in the prototype README (GCC 13.3, -O3 -march=native)
./run_holdout.sh ./bench out.txt && python3 analyze.py out.txt
./run_holdout_var.sh ./bench_var outv.txt && python3 analyze_var.py outv.txt
./run_holdout64.sh ./bench64 out64.txt && python3 analyze64.py out64.txt
./run_holdout_kv.sh ./bench_kv outkv.txt && python3 analyze_kv.py outkv.txt
```

Binary hashes: [binary_sha256.txt](binary_sha256.txt). Development on seed 271 also touched the machine with a short compile while the first holdout invocation of `holdout_gcc` was running; that invocation is part of the first seed's 128 MiB `n = 16` cells.

## Session blocker

The routine's container could not push to `MaterIA-Lab/op-supersort` (the git proxy reported the repository is not among the session's authorized sources, and `GH_TOKEN` was invalid). This run was committed locally on `agent/claude/batched-lane-sort`; whether it reached GitHub depends on the owner restoring access.
