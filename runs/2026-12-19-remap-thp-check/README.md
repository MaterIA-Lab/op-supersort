---
title: Page-remapped merge against a huge-page fresh output
date: 2026-12-19 10:10
verdict: diagnostic
summary: Re-running the page-remapped merge on a Linux cloud VM reproduced its gains against an ordinary new output (1.29–1.32× when 37.5% of the output could be mapped, 2.83× at 75%). When the new output was simply put on huge memory pages, the 37.5% cases dropped to 0.76–0.93× and only layouts with at least 75% mapped pages stayed above 1.3×.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512-kvm
idea: 1. Virtual memory as a data-movement engine
result: edge overlap 0.759–0.926× (37.5% mapped) and 1.733× (75% mapped) against the best fresh output including huge pages
baseline: Fastest of scalar, galloping bulk and hybrid merges into a fresh output with 4 KiB pages, plus the hybrid merge into a fresh output on transparent huge pages
speedup: 0.759-1.733
cost: not captured
how: The candidate builds the merged output of two sorted record batches partly by mapping whole memory pages of the inputs into the output's address range instead of copying them, and copies only the rest. This run repeats that test on a different machine and adds one stronger reference.
compared_with: The original run's merges into a new output, plus the same merge into a new output that asks the operating system for 2 MiB pages, which makes providing fresh memory much cheaper on this machine. A merge into an already-existing buffer is reported separately.
faster_where: Against ordinary new outputs the gains reproduced (1.29–1.32× at 37.5% mapped, 2.83× at 75%, 4.6–6.0× for back-to-back batches). Against a new output on huge pages the 37.5% cases became slower (0.76–0.93×); 75% mapped still gave 1.73× and back-to-back batches 3.2–3.6×. Bursty and interleaved layouts lost in every comparison.
title_es: Mezcla con remapeo de páginas frente a una salida nueva con páginas grandes
how_es: El candidato construye la salida mezclada de dos lotes ordenados de registros mapeando páginas completas de las entradas en el rango de direcciones de la salida en lugar de copiarlas, y copia solo el resto. Esta prueba repite el experimento en otra máquina y añade una referencia más fuerte.
compared_with_es: Las mezclas del experimento original hacia una salida nueva, más la misma mezcla hacia una salida nueva que pide al sistema operativo páginas de 2 MiB, lo que abarata mucho la memoria nueva en esta máquina. La mezcla hacia un búfer ya existente se informa aparte.
faster_where_es: Frente a salidas nuevas normales las ganancias se reprodujeron (1,29–1,32 veces con el 37,5 % mapeado, 2,83 con el 75 %, 4,6–6,0 con lotes contiguos). Frente a una salida nueva con páginas grandes, los casos del 37,5 % pasaron a ser más lentos (0,76–0,93); con el 75 % mapeado siguió dando 1,73 veces y con lotes contiguos 3,2–3,6. Los diseños en ráfagas e intercalados perdieron en todas las comparaciones.
---

# Page-remapped merge against a huge-page fresh output

The [page-remapped merge candidate](../2026-11-12-page-remapped-merge-candidate/README.md) is the project's main `promising` line. It won against merges into a **fresh** output and lost to a merge into an existing buffer. On this Linux microVM the [AVX-512 baseline](../2026-12-19-avx512-host-baseline/README.md) found that providing fresh 4 KiB pages costs about as much as copying into them, and that `MADV_HUGEPAGE` halves that cost. This run asks whether the candidate's advantage over fresh outputs survives that one-line change to the reference. It is a reproduction and reference check, not a new candidate. The corresponding cross-review is [here](../2026-11-12-page-remapped-merge-candidate/reviews/2026-12-19-claude.md).

## Method

- Harness: the original `runs/2026-11-12-page-remapped-merge/bench.cpp` in `candidate` mode, copied to [prototypes/agents/remap-thp-check](../../prototypes/agents/remap-thp-check/README.md) with **one added reference**, `hybrid_thp`: the hybrid merge into a fresh output advised `MADV_HUGEPAGE` inside the timer. The diff is limited to that method (see the prototype README). Candidate, workload generation, verification, the `mprotect` to read-only and the first sequential scan inside the timer are unchanged.
- Workload: unchanged from the candidate protocol: 128-byte records with unique `uint64_t` keys, inputs in read-only `memfd` views, 2^20 and 2^22 records, adjacent, edge-overlap, bursty and interleaved layouts, seeds 104729 and 130363, one warm-up and five measured rounds with rotated order.
- Host: `cloud-xeon-avx512-kvm`, one thread pinned with `taskset -c 3`, GCC 13.3.0 `-O3 -march=native`. Anonymous THP `madvise`, shmem THP `never` (so the candidate maps 4 KiB shared pages). [metadata.txt](metadata.txt)
- Every output was checked byte for byte against the expected merge; all 576 calls passed.

## Results

Medians of the total time (assembly, read-only protection and first scan), ms. Ratios are reference ÷ candidate. All cases: [medians.csv](medians.csv); raw samples: [candidate.csv](candidate.csv).

| Records | Layout | Seed | Output mapped | Best fresh 4 KiB | Fresh THP | Existing buffer | Remap | vs 4 KiB | vs THP | vs existing |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2^20 | edge overlap | 104729 | 37.5% | 71.9 | 46.5 | 33.6 | 54.9 | 1.309× | 0.847× | 0.612× |
| 2^20 | edge overlap | 130363 | 37.5% | 71.3 | 42.1 | 32.4 | 55.5 | 1.286× | 0.759× | 0.585× |
| 2^22 | edge overlap | 104729 | 75.0% | 343.0 | 210.1 | 113.6 | 121.3 | 2.829× | 1.733× | 0.937× |
| 2^22 | edge overlap | 130363 | 37.5% | 307.1 | 216.0 | 106.7 | 233.2 | 1.317× | 0.926× | 0.458× |
| 2^20 | adjacent | 104729 | 100% | 66.7 | 46.2 | 32.7 | 14.6 | 4.566× | 3.160× | 2.236× |
| 2^22 | adjacent | 130363 | 100% | 320.2 | 194.4 | 96.2 | 54.0 | 5.932× | 3.602× | 1.783× |
| 2^22 | bursty | 104729 | 4.1% | 254.6 | 188.9 | 133.2 | 304.3 | 0.837× | 0.621× | 0.438× |
| 2^22 | interleaved | 104729 | 0% | 282.0 | 197.1 | 135.1 | 318.9 | 0.884× | 0.618× | 0.424× |

- **Reproduced against the original references.** The 37.5%-mapped edge cases gave 1.286–1.317× and the 75% case 2.829×, close to the published 1.33–1.36× and 2.67× on the Ryzen under WSL2.
- **Huge pages change the verdict for partial mapping.** The hybrid merge into a THP output ran 1.28–1.88× faster than into a 4 KiB output across all 16 cases, and the 37.5%-mapped edge cases fell to 0.759–0.926×. Only 75% mapped (1.733×) and the fully mapped adjacent control (3.16–3.60×) still clear 1.3× against the strongest fresh-output reference.
- Bursty and interleaved layouts map 0–5.5% of the output and lose against every reference (0.54–0.88×), as before.
- Against a merge into an existing buffer, the candidate wins only when everything is mapped (1.78–2.34×).

## What this means

The candidate saves the copy and the kernel's page zeroing for the pages it maps, but it pays a minor fault for every 4 KiB page of the mapping on first read. A reference on huge pages pays zeroing at a much lower per-byte cost and about 1/512 of the faults. Mapping must therefore cover most of the output, roughly ≥75% here, before it beats a fresh huge-page output. That narrows the line's next step: a real pipeline whose batches are mostly disjoint, not merely edge-overlapping. A candidate that maps from huge-page shared memory might recover the partial-overlap cases, but it needs producer batches aligned to 2 MiB and shmem THP enabled; it was not tried.

## Limitations

- One host; the shmem THP setting (`never`) was left as found. The original host (WSL2) was not re-measured, so this does not say whether huge pages would have changed the Ryzen numbers.
- The edge-overlap geometry varies by seed (37.5% or 75% mapped); only one case had 75%.
- Tokens and cost: not captured.

## Reproduce

```sh
g++ -O3 -DNDEBUG -std=c++20 -march=native prototypes/agents/remap-thp-check/bench.cpp -o remap
taskset -c 3 ./remap candidate > candidate.csv
python prototypes/agents/remap-thp-check/analyze.py candidate.csv
```
