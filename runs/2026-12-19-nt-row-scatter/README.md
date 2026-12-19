---
title: Scattering records with non-temporal stores instead of gathering them
date: 2026-12-19 11:20
verdict: failed
summary: Writing each record straight to its sorted position with stores that skip the cache moved the rows about twice as fast as the usual prefetched gather, but inverting the order and providing fresh memory cost more than that saved. End to end it reached a median 1.05× with huge pages and 0.93× with ordinary pages, and no cell reached 1.3×.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512-kvm
idea: 18. Scatter records with full-line non-temporal stores instead of gathering them
result: fixed candidate 0.792–0.998× with 4 KiB pages and 0.902–1.244× with THP; 0/64 cells at 1.3×
baseline: Fastest of four argsort + 32-row prefetched gather variants (VQSort or x86-simd-sort, cached or non-temporal stores) under the same page policy
closes: [full-row non-temporal scatter as a records sort mechanism on the fresh-output contract]
speedup: 0.792-1.244
cost: not captured
how: Sort small (key, row number) tags as usual, then turn the sorted list into a destination for every row. Read the records in their original order and write each one to its destination with stores that bypass the cache, so the processor never has to wait for a random read.
compared_with: The project's records reference, which sorts the same tags and then copies rows in output order while asking the processor to fetch upcoming rows early, in four variants. Both sides used the same page policy for the new output.
faster_where: Moving the rows alone took 63–95 ms instead of 133–159 ms for 4 million 128-byte rows. End to end, with huge pages for the output, the fixed candidate reached 1.07–1.24× on 128-byte rows and 0.90–1.04× on 64-byte rows. With ordinary pages it was slower in every cell, 0.79–1.00×. No cell reached 1.30×.
title_es: Dispersar registros con escrituras no temporales en lugar de reunirlos
how_es: Ordenar como siempre etiquetas pequeñas (clave, número de fila) y convertir la lista ordenada en un destino para cada fila. Leer los registros en su orden original y escribir cada uno en su destino con escrituras que no pasan por la caché, para que el procesador nunca espere una lectura aleatoria.
compared_with_es: La referencia de registros del proyecto, que ordena las mismas etiquetas y copia las filas en el orden de salida pidiendo al procesador que traiga por adelantado las siguientes, en cuatro variantes. Ambos lados usaron la misma política de páginas para la salida nueva.
faster_where_es: Mover solo las filas tardó 63–95 ms en lugar de 133–159 ms con 4 millones de filas de 128 bytes. De principio a fin, con páginas grandes para la salida, el candidato fijo alcanzó 1,07–1,24 veces con filas de 128 bytes y 0,90–1,04 con filas de 64 bytes. Con páginas normales fue más lento en todas las celdas, 0,79–1,00. Ninguna celda llegó a 1,30.
---

# Scattering records with non-temporal stores instead of gathering them

**Failed.** The idea ([18 in the backlog](../../notes/ideas.md#18-scatter-records-with-full-line-non-temporal-stores-instead-of-gathering-them)) was that a gather of random rows is bound by read latency, while a write of a full cache line with a non-temporal store needs no read and waits for nothing. The movement itself did get about twice as fast, but it is only about a third of the end-to-end time, and the candidate pays an extra inversion pass. Code: [prototypes/agents/nt-row-scatter](../../prototypes/agents/nt-row-scatter/README.md).

## Registered test

Declared in the idea entry before any timing on these seeds.

- **Contract**: records contract of the [2026-11-12 pilot](../2026-11-12-record-permutation/README.md): immutable 64- or 128-byte rows aligned to 64 bytes, `uint32` key and unique id, a fresh contiguous output allocated, filled and returned inside the timer, unstable ascending order by key. Every output verified (key order, unique ids, byte equality with the source row).
- **Cells**: 64 and 128 bytes, 2^20 and 2^22 rows, uniform and low12 keys; seeds 104729 and 130363 (not used to develop this candidate) plus fresh seeds 7919 and 15485863; both page policies, every allocation inside the timer on 4 KiB pages or advised `MADV_HUGEPAGE`, the same for all methods. 64 cells. One warm-up and five rounds, rotated order, 512 MiB sweep before each call, one thread on vCPU 3.
- **References**: VQSort or x86-simd-sort tags, then gather with 32-row software prefetch and cached or non-temporal stores (four variants); the fastest median per cell is the reference.
- **Candidate**: `vq_scatter_nt` (fixed). Two further variants (`xss_scatter_nt`, cached `xss_scatter`) are reported as an upper bound.
- **Kill rule**: drop the line unless the best scatter variant is at least 1.15× faster than the best gather in most cells. A 1.3× pass would only have made it the new reference.

Development used seed 271 on one cell (128 bytes, 2^22 uniform): parity with 4 KiB pages, about 1.15× with huge pages.

## Results

[raw.csv](raw.csv) has all 2,240 calls; [cells.csv](cells.csv) has every cell.

| Page policy | Fixed candidate vs best gather | Cells ≥ 1.15× | Cells ≥ 1.30× |
|---|---|---:|---:|
| 4 KiB pages | 0.792–0.998×, median 0.926× | 0/32 | 0/32 |
| THP | 0.902–1.244×, median 1.054× | 7/32 | 0/32 |

With huge pages, 128-byte rows reached 1.070–1.244× (fixed candidate) and 64-byte rows 0.902–1.037×. The best scatter variant per cell did not change the picture (at most 1.247×). Every one of the 2,240 outputs was verified.

## Why it fails

Phase times for 2^22 rows of 128 bytes, dev seed 271, four rounds each ([phases.txt](phases.txt), [`phases.cpp`](../../prototypes/agents/nt-row-scatter/phases.cpp)):

| Phase | 4 KiB pages, ms | THP, ms |
|---|---:|---:|
| Pack tags (reads one line per row) | 48–59 | 48–50 |
| Sort tags (VQSort) | 35–40 | 37–39 |
| Invert into ranks (random 4-byte stores into 16 MiB) | 30–37 | 34–36 |
| Provide the fresh output (fault and kernel zeroing of 512 MiB) | 185–227 | 125–171 |
| NT scatter into a pre-faulted output | 75–171 | 63–96 |
| Prefetched gather into a pre-faulted output (reference) | 133–159 | 140–147 |

1. **The movement does get faster**: about 2× on a resident output, confirming that the random-read side limits the gather on this host.
2. **But the scatter needs ranks per source row**, which costs an extra random-store pass of 30–37 ms, half of what the faster movement saves.
3. **The fresh output dominates.** Providing 512 MiB costs more than either movement. With 4 KiB pages the scatter faults pages in random order, so each zeroed page is written long after the kernel cleared it; in this contract that made the candidate slower than the gather, which faults pages in order.
4. Packing and sorting the tags, common to both, take another 85–95 ms.

Even an infinitely fast movement would leave the fixed costs: on the THP cells the movement is roughly a third of the reference time, so the mechanism cannot reach 1.3× under this contract.

## What remains open

- **Resident output with a separate key column**, where the movement matters most, was checked on the dev seed only ([`dev-resident.cpp`](../../prototypes/agents/nt-row-scatter/dev-resident.cpp), 2^22 rows of 128 bytes, three rounds): packing tags from the column 5 ms, VQSort 35–43 ms, direct inversion 27–30 ms, a two-pass write-combined inversion 20–26 ms, NT scatter 82–88 ms, prefetched gather 125–151 ms with prefetch distances 16, 32, 64 and 128 all within noise. Summing phases gives about 178 ms for the reference and 147 ms for the candidate, about 1.2×, so no registered run was made. The gather is not under-tuned: the distance did not matter.
- The brief's in-place contract with reusable workspace adds the same pack pass and copy-back to both sides; the estimate there is lower still.
- Not tested: multithreaded scatter, and hosts with lower memory latency (the Ryzen), where the gather is likely closer to bandwidth bound.

## Limitations

One host and one session; times compare only within this run. Tokens and cost: not captured. Source digests (SHA-256, first 16 hex): `records.cpp` df83fd810a0f1f6e, `phases.cpp` a02e6496505db913.

## Reproduce

```sh
ONLY=vq_gather_pf,xss_gather_pf,vq_gather_pf_nt,xss_gather_pf_nt,vq_scatter_nt,xss_scatter_nt,xss_scatter
for s in 104729 130363 7919 15485863; do for w in 64 128; do for d in uniform low12; do for L in 20 22; do for h in 0 1; do
  ONLY=$ONLY HUGEOUT=$h ./records $w $d $L $s 5; done; done; done; done; done > raw.csv   # add the CSV header
python prototypes/agents/nt-row-scatter/analyze.py raw.csv
HUGEOUT=0 ./phases; HUGEOUT=1 ./phases
```
