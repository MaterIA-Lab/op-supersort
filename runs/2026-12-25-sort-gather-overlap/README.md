---
title: Overlapping the record gather with the tag sort on one core
date: 2026-12-25 10:10
verdict: failed
summary: Interleaving row copies for 128-byte records with sorting work on the same core never hid any of the shorter phase. In 18 configurations the combined loop took 0–157% of the smaller phase longer than running the two phases back to back, so the idea is closed for one thread on this host.
model: claude-opus-5-5 (Claude Code, scheduled routine)
agent: claude
host: cloud-linux-xeon-avx512
idea: 21. Overlap the record gather with the compute-bound tag sort
result: hidden fraction of the smaller phase −1.57 to +0.01 (gate ≥0.25)
baseline: The same two phases run one after the other
closes: [single-thread interleaving of payload gather with tag sorting]
cost: not captured
how: Sorting records usually happens in two steps, sorting small key tags and then copying each record to its place. The first step keeps the processor busy and the second mostly waits for memory, so the idea was to mix them at fine grain on one core and let the processor do both at once.
compared_with: Doing the same two steps one after the other, with the same prefetching record copy using streaming stores.
faster_where: Never faster. Mixing them took as long as doing both in sequence or up to 4.9 ms longer on 1,048,576 records of 128 bytes, whether the sorting work was a library call every 64–256 records or a hand-written AVX-512 partition loop with one record copy every one to four vectors.
title_es: Solapar la copia de registros con la ordenación de etiquetas en un núcleo
how_es: Ordenar registros suele hacerse en dos pasos, ordenar etiquetas pequeñas con la clave y después copiar cada registro a su sitio. El primer paso mantiene ocupado al procesador y el segundo sobre todo espera a la memoria, así que la idea era mezclarlos a grano fino en un núcleo para que el procesador hiciera ambos a la vez.
compared_with_es: Hacer los mismos dos pasos uno detrás de otro, con la misma copia de registros con prefetch y escrituras directas a memoria.
faster_where_es: Nunca fue más rápido. Mezclarlos costó lo mismo que hacer ambos en secuencia o hasta 4,9 ms más con 1.048.576 registros de 128 bytes, tanto si el trabajo de ordenación era una llamada a la biblioteca cada 64–256 registros como un bucle de partición AVX-512 escrito a mano con una copia de registro cada uno a cuatro vectores.
---

# Overlapping the record gather with the tag sort on one core

[Idea 21](../../notes/ideas.md#21-overlap-the-record-gather-with-the-compute-bound-tag-sort). The [headroom run](../2026-12-25-avx512-core-headroom/README.md) showed that tag sorting is bound by in-core work on this host, while gathering 128-byte rows waits on DRAM. If the out-of-order core could overlap them, sort + gather would approach max(sort, gather) instead of their sum.

## Kill test (declared before measuring)

Gate: the interleaved loop must hide at least 25% of the smaller phase, `(t_gather + t_sort − t_combined) / min(t_gather, t_sort) ≥ 0.25`, on 1,048,576 rows of 128 bytes (128 MiB, uniform uint32 keys at offset 0, rows in a random permutation). No sorter changes: the sorting work is a stand-in with the same instruction mix, so a pass would only justify building a real fused sorter.

- [`killtest.cpp`](../../prototypes/agents/sort-gather-overlap/killtest.cpp): the gather (prefetch `PD` rows ahead, both lines, AVX-512 streaming stores) is cut into segments and alternated with `hwy::VQSort` calls on 256-tag chunks of an independent uint64 array (1, 4 or 8 million tags in total). Variants: prefetch distance, `T2` hint, chunks re-sorted in one resident 2 KiB buffer.
- [`finegrain.cpp`](../../prototypes/agents/sort-gather-overlap/finegrain.cpp): a hand-written AVX-512 out-of-place compress partition over a resident tag buffer (8 KiB, 16 KiB or 256 KiB) with one row copy every 1, 2 or 4 vectors, so the two streams are mixed within a few dozen instructions. 1, 2.4 or 4 partition vectors per row; 2.4 is the vector work of about 19 binary partition levels over uint64 tags.

Best of 5 rounds per phase; input and output flushed (CLFLUSHOPT) before each gather; pinned to CPU 2. Every gathered row was checked (key and payload byte) and every independently sorted chunk was checked. Development seed 104729, then the whole set again with seed 130363; the table uses the second set. Raw output: [results.txt](results.txt).

## Results (seed 130363)

| Interleaving | Sorting work | gather alone | sorting alone | interleaved | hidden fraction |
|---|---|---:|---:|---:|---:|
| VQSort call every 256 rows | 1 M tags | 20.25 ms | 3.03 ms | 24.39 ms | −0.36 |
| VQSort call every 64 rows | 4 M tags | 21.89 | 13.21 | 36.09 | −0.07 |
| VQSort call every 32 rows | 8 M tags | 22.64 | 31.02 | 57.13 | −0.15 |
| same, PD 64 + T2 hint | 4 M tags | 17.94 | 15.59 | 33.37 | +0.01 |
| same, resident 2 KiB chunk | 4 M tags | 22.16 | 13.04 | 36.96 | −0.13 |
| row every vector, PD 16/32/64 | 1 vec/row | 19.5–21.7 | 1.75–2.17 | 23.8–27.3 | −1.57 to −1.40 |
| row every 2 vectors, PD 16/32/64 | 2.4 vec/row | 19.4–20.1 | 4.06–4.68 | 27.4–28.5 | −1.09 to −0.79 |
| row every 4 vectors, PD 16/32/64 | 4 vec/row | 21.0–22.2 | 6.95–8.66 | 34.6–37.0 | −1.17 to −0.60 |
| row every 4 vectors, 8/16 KiB L1 buffer | 4 vec/row | 21.5 | 5.29–8.40 | 31.5–32.1 | −0.89 to −0.27 |

All 18 configurations missed the gate; none hid any of the smaller phase beyond noise.

## Why it fails

The gather is not an idle wait. With prefetching it keeps the core's outstanding-miss slots (line fill buffers and the L2 queue) and its store path busy: about 19–22 ns per 128-byte row, about 12–13 GB/s of combined read and write from one core. When a demand load in the gather misses, the reorder buffer fills behind it within a few rows of work, so sorting instructions placed after it in program order cannot run far ahead; and while sorting instructions occupy the front end, no new prefetches are issued and the memory pipeline drains. The partition's own stores (compress stores) also compete with the streaming stores. Keeping the partition buffer in L1 reduced the penalty but did not create overlap.

A second consequence for the record class on this host: the gather is the larger phase. Sorting 1 M uint64 tags in full takes about 8–10 ms ([headroom run](../2026-12-25-avx512-core-headroom/README.md)), against about 20 ms to gather 128-byte rows. Even perfect overlap would have been capped at about 1.4–1.5×.

## Limitations

- The sorting work is a stand-in (independent data), not a fused sorter. A pass would have needed a real implementation; a failure of the stand-in is enough to close the single-core form.
- Only streaming-store gathers were interleaved; a cached-store gather was not tried (it was slower than streaming stores in earlier record runs).
- Overlap across two cores (one sorting, one gathering finished ranges) is a different thread-count contract and is not covered; the earlier [SMT helper run](../2026-11-15-smt-gather-helper/README.md) found that two writers beat a helper on the Ryzen.
