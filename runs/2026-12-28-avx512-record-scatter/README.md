---
title: Full-line streaming scatter for record materialization
date: 2026-12-28 09:11
verdict: failed
summary: Writing each record straight to its sorted position with full-line streaming stores was not faster than gathering records with prefetch on an AVX-512 Xeon. The best scatter took 0.80–0.99× the speed of the best gather on six fresh cells, because random full-line writes cost about as much DRAM time as random reads.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 18. Scatter full records to their ranks with posted line stores
result: 0.803–0.989× (0/6 cells reached 1.3×)
baseline: fastest of five prefetched gathers (cached or AVX-512 streaming stores, prefetch distance 16/32/64) per cell
closes: [full-line streaming or MOVDIR64B scatter as a replacement for prefetched gather]
cost: not captured
speedup: 0.803–0.989
how: After sorting the keys, the usual way to build sorted records fetches each record from a random place (a gather). This run tried the reverse - read records in their original order and write each one directly to its sorted position using stores that bypass the cache and need no prior read, hoping the processor would not have to wait for them.
compared_with: The fastest of five gathers with software prefetch, using normal or cache-bypassing stores, on the same machine and data, with every array flushed from cache before each timing.
faster_where: Slower in every case. 0.98–0.99× for 64-byte records, 0.80–0.81× for 128 MiB of 128-byte records and 0.90–0.95× at 1 GiB. A plain sequential copy of the same bytes was 1.6–2.2× faster than either, so the gap is real but random writes do not close it.
title_es: Dispersión de registros completos con escrituras en streaming
how_es: Tras ordenar las claves, lo habitual es construir los registros ordenados trayendo cada uno de una posición aleatoria (gather). Aquí se probó lo contrario - leer los registros en su orden original y escribir cada uno directamente en su posición final con escrituras que saltan la caché y no necesitan leer antes la línea.
compared_with_es: El más rápido de cinco gathers con prefetch por software, con escrituras normales o que saltan la caché, en la misma máquina y con los mismos datos, vaciando la caché antes de cada medición.
faster_where_es: Más lento en todos los casos. 0,98–0,99× con registros de 64 bytes, 0,80–0,81× con 128 MiB de registros de 128 bytes y 0,90–0,95× con 1 GiB. Una copia secuencial de los mismos bytes fue 1,6–2,2× más rápida que ambos, así que el margen existe pero las escrituras aleatorias no lo aprovechan.
---

# Full-line streaming scatter for record materialization

Idea 18 in [notes/ideas.md](../../notes/ideas.md). First run on the AVX-512 host [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu).

## Question

The [2026-11-12 diagnostic](../2026-11-12-record-permutation/README.md) found that gathering payload rows takes 51–68% of an indirect sort of 64- and 128-byte records. Prefetched gather still waits on random reads. Could reading rows sequentially and writing every full 64-byte line to its final rank with posted stores (AVX-512 non-temporal or `MOVDIR64B`) approach copy speed?

## Protocol (declared before the holdout runs)

- Contract: immutable source rows, a permutation `p` as an argsort returns it (`p[k]` = source of output `k`, from a stable sort of uniform uint32 keys), a reused pre-touched output buffer. Only materialization is timed; scatter methods also compute the inverse permutation `q[p[k]] = k` inside the timer.
- Cells: 2^20 × 128 B and 2^21 × 64 B (128 MiB each), plus 2^23 × 128 B (1 GiB, beyond the 504 MiB L3 the guest reports).
- Before every timing: `CLFLUSHOPT` over source, output, `p` and `q`, then `MFENCE`. One thread pinned to vCPU 2. One warm-up round and 7 measured rounds (5 at 1 GiB) with rotated method order. Every output row verified (embedded source id and full-row checksum) after every call.
- Development seed 11. Holdout seeds 2027 and 4049, run once after the protocol was fixed.
- Methods: gather with prefetch distance 16/32 and cached stores; gather with distance 16/32/64 and AVX-512 streaming stores; scatter with AVX-512 streaming stores, with `MOVDIR64B`, and with cached stores; sequential streaming copy as a headroom control.
- Gate: best scatter median ≥ 1.3× faster than best gather median in each holdout cell, otherwise close.

## Results

Medians in ms ([raw.csv](raw.csv), [summary.csv](summary.csv), `python runs/2026-12-28-avx512-record-scatter/analyze.py runs/2026-12-28-avx512-record-scatter/raw.csv`):

| Rows | Seed | Best gather | Best scatter | Copy | Scatter speedup |
|---|---|---|---|---|---|
| 64 B × 2^21 | 2027 | 29.79 (NT, d16) | 30.30 (NT) | 13.22 | 0.983× |
| 64 B × 2^21 | 4049 | 31.13 (NT, d16) | 31.49 (MOVDIR64B) | 14.67 | 0.989× |
| 128 B × 2^20 | 2027 | 18.13 (NT, d16) | 22.42 (NT) | 14.54 | 0.809× |
| 128 B × 2^20 | 4049 | 28.68 (NT, d64) | 35.74 (NT) | 18.74 | 0.803× |
| 128 B × 2^23 | 2027 | 222.82 (NT, d16) | 235.90 (MOVDIR64B) | 118.93 | 0.945× |
| 128 B × 2^23 | 4049 | 254.62 (cached, d32) | 282.76 (MOVDIR64B) | 144.06 | 0.901× |

All 336 measured calls (and the warm-ups) were verified. Cached-store scatter was always the slowest method (1.3–1.8× the best gather), confirming that read-for-ownership on random lines is expensive; avoiding it only brings scatter level with gather.

## What it means

- Random full-line writes are not cheaper than prefetched random reads on this host. The DRAM cost of touching a random line (row activation, bank conflicts) appears on whichever side is random; posted stores remove core stalls but not that cost. The 1.6–2.2× gap to a sequential copy remains, but scatter does not reach it.
- `MOVDIR64B` and AVX-512 streaming stores performed the same within noise.
- The extra inverse-permutation pass is small but not free; even ignoring it would not reach 1.3×, since the 64-byte cells are at 0.98× with it.

## Addendum: a stronger gather (L2 prefetch)

A later pass on the same binary added gathers that prefetch into L2 (`_MM_HINT_T1` at distance 64, 128 or 256, optionally plus an L1 prefetch at distance 16 or 32), with the same flush, rotation and verification ([l2pf.csv](l2pf.csv), 5 rounds):

| Rows | Seed | Best L1-prefetch gather | Best L2-prefetch gather | Gain | Best scatter | Copy |
|---|---|---|---|---|---|---|
| 64 B × 2^21 | 2027 | 27.55 (d64) | 20.50 (T1 d64) | 1.34× | 29.04 | 12.04 |
| 64 B × 2^21 | 4049 | 31.76 (d16) | 22.07 (T2 d128 + T0 d16) | 1.44× | 35.34 | 15.11 |
| 128 B × 2^20 | 2027 | 17.23 (d32) | 15.70 (T1 d128) | 1.10× | 30.63 | 12.06 |
| 128 B × 2^20 | 4049 | 22.18 (d32) | 20.13 (T1 d256 + T0 d32) | 1.10× | 24.25 | 16.95 |

Prefetching into L2 lets more misses be in flight than the L1 fill buffers allow. With 64-byte rows the gather moves to 1.7× a copy instead of 2.4×. Against this reference the scatter ratio drops to 0.51–0.83×. The seed-4049 pass shows tenant interference (copy 15–17 ms instead of about 12 ms). Use the L2-prefetch gather as the record materialization reference on this host; it is a known prefetching technique, not a finding.

## Limitations

- The host is a shared cloud VM. Spread was large in some cells (seed 4049 at 128 MiB had minimums near 17 ms and medians near 29 ms for every method), so the medians of the two seeds differ. Ratios inside a cell were measured under the same conditions with rotated order, and both minima and medians show gather ahead in the 128-byte cells.
- One thread only. Multi-threaded scatter might behave differently with more outstanding writes; not tested.
- Only materialization was timed, not the full sort. A loss here rules out the full-sort candidate.

## Reproduce

```sh
g++ -O3 -march=native -std=c++20 prototypes/agents/avx512-record-scatter/bench.cpp -o bench
for seed in 2027 4049; do ./bench 128 1048576 $seed 7 holdout; ./bench 64 2097152 $seed 7 holdout; ./bench 128 8388608 $seed 5 holdout1g; done > raw.csv
```

[Metadata](metadata.txt) records `lscpu`, kernel, compiler and the source hash.
