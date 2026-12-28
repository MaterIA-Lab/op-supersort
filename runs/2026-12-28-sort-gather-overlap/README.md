---
title: Overlapping the in-cache tag sort with the record gather
date: 2026-12-28 09:17
verdict: failed
summary: Mixing sorting work into the loop that gathers records did not hide it well enough. With 64-byte rows about half of the sorting work was hidden; with 128-byte rows the mixed loop was slower than doing the two jobs one after the other. Even perfect hiding would give at most about 1.2× on the full record sort.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 19. Hide the in-cache tag sort inside the latency-bound gather
result: 51–61% of compute hidden at 64 B (dev seed), negative at 128 B; bound about 1.19–1.22× with perfect hiding
baseline: the same gather and compute loops run back to back
closes: [fusing the in-cache tag sort into the record gather loop]
cost: not captured
how: While a processor waits for records fetched from random memory locations, its arithmetic units sit idle. The idea was to interleave the sorting of the next group of small tags with the copying of records, so the waiting time is used for sorting.
compared_with: Running the record gather and an equal amount of in-cache sorting-network work one after the other, on the same machine and thread.
faster_where: With 64-byte records the mixed loop took 30.1–33.3 ms instead of 35.3–45.3 ms for the separate loops on the development input, hiding about half the sorting work. With 128-byte records it was slower (28.4 ms against 25.6 ms). Because sorting is the smaller of the two jobs, even perfect hiding could only reach about 1.2×, below the 1.3× goal.
title_es: Solapar la ordenación en caché de las etiquetas con el gather de registros
how_es: Mientras el procesador espera registros que vienen de posiciones aleatorias de memoria, sus unidades de cálculo están ociosas. La idea era intercalar la ordenación del siguiente grupo de etiquetas con la copia de registros para aprovechar esa espera.
compared_with_es: Ejecutar el gather de registros y la misma cantidad de trabajo de red de ordenación en caché uno tras otro, en la misma máquina y el mismo hilo.
faster_where_es: Con registros de 64 bytes el bucle mixto tardó 30,1–33,3 ms frente a 35,3–45,3 ms de los bucles separados en la entrada de desarrollo, ocultando cerca de la mitad del trabajo. Con registros de 128 bytes fue más lento (28,4 ms frente a 25,6 ms). Como ordenar es el trabajo más pequeño, ni ocultándolo por completo se superaría 1,2×.
---

# Overlapping the in-cache tag sort with the record gather

Idea 19 in [notes/ideas.md](../../notes/ideas.md), motivated by the phase split in the [record references run](../2026-12-28-avx512-record-references/README.md): tag sort and gather each take about half of the fastest record sort on this host.

## Kill test

[`overlap.cpp`](../../prototypes/agents/avx512-record-scatter/overlap.cpp), one thread pinned to vCPU 2, all arrays flushed with `CLFLUSHOPT` before each call, rotated order, every gathered row verified and the compute buffer checked sorted in 8-key blocks.

- `gather_dD`: prefetched gather (distance D) of 2^21 × 64 B or 2^20 × 128 B rows by an argsort permutation, AVX-512 streaming stores.
- `compute_uU`: U units per row of a branch-free 19-comparator AVX-512 network sorting 8 uint64 tags held in a 32 KiB L1 buffer.
- `fused_uU_dD`: one loop doing both per row.

Gate: the fused loop must hide most of the compute (time close to the larger phase), and the resulting full-sort bound must exceed 1.3×.

## Results (medians, ms; [raw.csv](raw.csv))

| Rows | Seed | Gather (best D) | Compute U=1 / 2 / 4 | Fused U=1 / 2 / 4 (D=16) |
|---|---|---|---|---|
| 64 B × 2^21 | 11 (dev) | 25.50 | 9.84 / 19.77 / 39.44 | 30.71 / 34.30 / 45.10 |
| 128 B × 2^20 | 2027 | 15.73 | 4.93 / 9.86 / 19.73 | 25.64 / 28.44 / 31.32 |

The dev-seed 64-byte output is quoted from the session log; that pass was not saved to `raw.csv`. A repeat at seed 2027 for 64 B was disturbed by another tenant (gather medians 39.5–44.4 ms with minima near 25.6 ms) and is kept in `raw.csv` but not interpreted.

- 64 B: the separate loops would take 35.3 / 45.3 / 65.0 ms; fused took 30.7 / 34.3 / 45.1 ms, hiding 45–61% of the compute.
- 128 B: separate 20.7 / 25.6 / 35.5 ms; fused 25.6 / 28.4 / 31.3 ms. Only the heaviest mix hid anything (12%); lighter mixes were slower than running the phases back to back. A likely cause is that the extra instructions between rows delay the issue of the second-line prefetch and the dependent loads, lowering the number of misses in flight.

## Bound

Even with perfect hiding the full sort takes `A + max(S, G)` instead of `A + S + G`, where `A` is the streaming pass that reads the keys and partitions tags, `S` the in-cache sort and `G` the gather. With the measured phase sizes (A ≈ 5–10 ms, S ≈ 4–8 ms for cache-sized buckets, estimated, G ≈ 16–27 ms) this is about 1.19–1.22× over a bucketed reference that already sorts tags in cache-sized pieces. The line cannot reach 1.3× on these records.

## Limitations

Synthetic compute in place of the real bucket sort; one host, one thread; the bound uses estimated bucket-sort times (not measured here).
