---
title: Tag partition fused into the key-extraction pass
date: 2026-12-28 09:51
verdict: failed
summary: Splitting the sort tags of 64- and 128-byte records into small buckets while reading the keys did not come for free. The fused read cost 6–7 ms more than a plain read, and sorting the small buckets afterwards cost as much as the time saved, so the total ranged from 11% slower to 4% faster than reading the keys and sorting all tags at once, far from the 1.3× goal.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 42. Partition record tags inside the bandwidth-bound key-extraction pass
result: 0.89–1.04× on the dev pass (extract + full sort vs fused extract/partition + bucket sorts)
baseline: tag extraction followed by one x86-simd-sort AVX-512 sort of all tags
closes: [radix partition of tags fused into key extraction as a free step]
cost: not captured
how: Sorting records starts by reading every record to collect small (key, position) tags. That read waits on memory, so the idea was to also split the tags into about 2,000 small groups by their top key bits during the same read, leaving only tiny groups to sort, which fit in the fastest cache.
compared_with: Reading the keys into tags and then sorting all tags at once with x86-simd-sort on AVX-512, on the same machine and data, with caches flushed before each step.
faster_where: Roughly even and far from the goal. With 64-byte records the fused way took 29.7–35.4 ms against 28.2–35.7 ms (0.95–1.04×, faster in two of three repetitions). With 128-byte records it took 19.8–22.9 ms against 19.4–20.7 ms (0.89–0.99×). The split added 6–7 ms to the read, and the small sorts, starting from memory, cost about three times their in-cache speed.
title_es: Reparto de etiquetas fusionado con la lectura de claves
how_es: Ordenar registros empieza leyendo cada registro para obtener pequeñas etiquetas (clave, posición). Esa lectura espera a la memoria, así que la idea era repartir además las etiquetas en unos 2.000 grupos pequeños por sus bits altos durante la misma lectura, dejando solo grupos diminutos que caben en la caché más rápida.
compared_with_es: Leer las claves en etiquetas y luego ordenar todas a la vez con x86-simd-sort en AVX-512, en la misma máquina y con los mismos datos, vaciando las cachés antes de cada paso.
faster_where_es: Más o menos igual y lejos del objetivo. Con registros de 64 bytes el método fusionado tardó 29,7–35,4 ms frente a 28,2–35,7 ms (0,95–1,04×, más rápido en dos de tres repeticiones). Con registros de 128 bytes tardó 19,8–22,9 ms frente a 19,4–20,7 ms (0,89–0,99×). El reparto añadió 6–7 ms a la lectura y las ordenaciones pequeñas, partiendo de memoria, costaron unas tres veces su velocidad en caché.
---

# Tag partition fused into the key-extraction pass

Idea 42 in [notes/ideas.md](../../notes/ideas.md). It follows the [record references](../2026-12-28-avx512-record-references/README.md) and [overlap test](../2026-12-28-sort-gather-overlap/README.md) on [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu).

## Kill test

[`fusedtags.cpp`](../../prototypes/agents/avx512-record-scatter/fusedtags.cpp): 2^21 × 64 B and 2^20 × 128 B rows with uniform uint32 keys, one thread on vCPU 2, `CLFLUSHOPT` on the rows and outputs before each step. Three measured repetitions after one warm-up, on one development input (no holdout: the gate is a cost comparison that the candidate already fails).

- Baseline: `extract` (write `key<<32 | i` for every row), then `fullsort` (x86-simd-sort AVX-512 on all tags).
- Candidate: `fused_extract_scatter` (same read, tag written through a 64-byte buffer per bucket into 2,048 fixed-capacity buckets by the top 11 key bits, streaming flush), then `bucket_sorts` (x86-simd-sort on each bucket).
- Correctness: the concatenated buckets are compared with the fully sorted tags in every repetition (`ok=1` in all). No bucket overflowed its 1,536-tag capacity.
- Gate: the candidate's two steps must be at most 77% of the baseline's.

## Results ([raw.txt](raw.txt), ms)

| Rows | Extract | Full sort | Baseline total | Fused extract + partition | Bucket sorts | Candidate total |
|---|---|---|---|---|---|---|
| 64 B | 11.07 / 14.94 / 14.37 | 17.09 / 20.79 / 18.31 | 28.2 / 35.7 / 32.7 | 20.01 / 25.39 / 21.63 | 9.66 / 9.96 / 9.77 | 29.7 / 35.4 / 31.4 |
| 128 B | 10.71 / 11.00 / 12.29 | 8.80 / 8.40 / 8.43 | 19.5 / 19.4 / 20.7 | 14.83 / 16.63 / 17.38 | 4.97 / 5.25 / 5.54 | 19.8 / 21.9 / 22.9 |

An earlier unsaved pass of the same binary gave the same picture: 27.6 ms baseline against 28.7 ms candidate at 64 B, and 20.4 against 21.6 ms at 128 B.

Ratios (baseline ÷ candidate): 0.949, 1.011, 1.041 at 64 B and 0.985, 0.887, 0.904 at 128 B.

## Why it fails

- The scatter is not hidden. Extraction is bandwidth-bound, but the bucket bookkeeping (load counter, store tag into its buffer, flush every 8 tags) adds 6–7 ms per 2^20–2^21 rows, about 3 ns per row, consistent with the scatter costs measured in the [key references](../2026-12-28-avx512-key-references/README.md#where-the-scatter-time-goes).
- The bucket sorts start cold: each 8 KiB bucket was streamed out to memory and must be read back, so 1,024-tag sorts ran at about 4.7 ns per tag against 1.55 ns warm.
- A full x86-simd-sort of 2^20–2^21 tags is cheap (8–21 ms), so there is little to remove.

## Limitations

One development input and three repetitions, with visible tenant noise in the 64 B rows. Uniform keys only; skewed keys would also overflow fixed-capacity buckets.
