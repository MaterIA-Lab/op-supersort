---
title: IPS4o and IPS2Ra against AVX-512 tag sort plus gather for records
date: 2026-12-28 09:16
verdict: diagnostic
summary: On an AVX-512 Xeon, sorting 64- and 128-byte records by sorting compact key-index tags with x86-simd-sort and then gathering the rows was the fastest method in all four cells of the main pass, and a later one-pass radix partition of the rows only tied it at 64 bytes (1.02–1.04×) and lost at 128 bytes (0.71×). IPS2Ra and IPS4o sorting the rows directly took 1.74–2.12× and 2.17–2.60× as long. About half of the winner's time is the tag sort and half the gather.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 3. Payload permutation for records
result: tag sort + gather fastest or tied in 4/4 cells (one-pass row partition 1.02–1.04× at 64 B, 0.71× at 128 B); IPS2Ra rows 1.74–2.12×, IPS4o rows 2.17–2.60× its time
baseline: x86-simd-sort AVX-512 on (key, index) tags + prefetched AVX-512 streaming gather
opens: [overlap the in-cache tag sort with the latency-bound gather in one thread]
cost: not captured
how: Measured, on a machine with AVX-512, the reference implementations earlier runs could not build - IPS4o and IPS2Ra sorting whole records in place - against the project's usual method of sorting small (key, position) tags and then copying each record to its place.
compared_with: x86-simd-sort on tags with a prefetched gather, a byte-wise radix sort of the tags with the same gather, IPS2Ra on tags with the same gather, and a plain copy of the bytes.
faster_where: The tag method won every case of the main pass; a one-pass radix split of whole rows tied it with 64-byte rows (1.02–1.04×) and was slower with 128-byte rows (0.71×). Sorting whole rows took 1.74–2.12× (IPS2Ra) and 2.17–2.60× (IPS4o) as long. Radix-sorting the tags took 1.22–1.53× as long as x86-simd-sort. Sorting the tags is about half of the total, and the gather the other half.
title_es: IPS4o e IPS2Ra frente a ordenar etiquetas con AVX-512 y luego reunir los registros
how_es: Se midieron, en una máquina con AVX-512, las implementaciones de referencia que ejecuciones anteriores no pudieron compilar - IPS4o e IPS2Ra ordenando registros completos en su sitio - frente al método habitual del proyecto, que ordena pequeñas etiquetas (clave, posición) y luego copia cada registro a su lugar.
compared_with_es: x86-simd-sort sobre etiquetas con un gather con prefetch, un radix por bytes de las etiquetas con el mismo gather, IPS2Ra sobre etiquetas con el mismo gather y una copia simple de los bytes.
faster_where_es: El método de etiquetas ganó en todos los casos de la pasada principal; un reparto radix de una pasada de filas completas empató con filas de 64 bytes (1,02–1,04×) y fue más lento con filas de 128 bytes (0,71×). Ordenar filas completas tardó 1,74–2,12× (IPS2Ra) y 2,17–2,60× (IPS4o) más. Ordenar las etiquetas con radix tardó 1,22–1,53× lo de x86-simd-sort. Ordenar las etiquetas es aproximadamente la mitad del total y el gather la otra mitad.
---

# IPS4o and IPS2Ra against AVX-512 tag sort plus gather for records

The brief listed IPS4o on rows as an unmeasured reference for the records contract because the Windows host could not build it. This run measures it, and IPS2Ra, on [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu).

## Protocol

- Records of 64 B (2^21 rows) and 128 B (2^20 rows), 128 MiB each. Uniform uint32 key in bytes 0–3, source id in bytes 8–15, random filler. Immutable input, reused pre-touched output, reused pre-touched uint64 tag scratch (allocation excluded for all methods; IPS4o and IPS2Ra allocate their own internal buffers inside the timer).
- `CLFLUSHOPT` + `MFENCE` over every array before each call. One thread pinned to vCPU 2, one warm-up and 5 measured rounds with rotated order. Every output verified: key order against `std::sort` of `(key, index)`, full-row bytes against the source row, and exact stable order for the tag methods.
- Methods: `xss_tags_gather` (tags `key<<32|i`, `x86simdsortStatic::qsort` AVX-512, gather with prefetch distance 16 and AVX-512 streaming stores); `lsd_tags_gather` (4 × 8-bit LSD on the key half of the tags, same gather); `ips2ra_tags_gather`; `ips4o_rows` and `ips2ra_rows` (streaming copy into the output, then sort the rows in place by key; unstable); `copy_nt` (headroom control). Dev seed 11, holdout seeds 2027 and 4049.
- Versions: x86-simd-sort `6e059b14975df2e3c74260ec905167a1be5a34ca` (the project's pin), IPS4o `1ceaeda624fb098b0be499a26412af1654cdc8e6`, IPS2Ra `dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6`, oneTBB from Ubuntu 24.04 (needed by the IPS2Ra headers, not used: sequential calls). GCC 13.3, `-O3 -march=native`.

## Results

Medians in ms (ratio to the tag method). [raw.csv](raw.csv)

| Cell | xss tags + gather | LSD tags + gather | IPS2Ra tags + gather | IPS2Ra rows | IPS4o rows | Copy |
|---|---|---|---|---|---|---|
| 64 B, seed 2027 | 51.91 | 73.52 (1.42) | 77.23 (1.49) | 90.08 (1.74) | 112.44 (2.17) | 12.27 |
| 64 B, seed 4049 | 50.11 | 71.38 (1.42) | 76.59 (1.53) | 87.47 (1.75) | 109.47 (2.18) | 10.96 |
| 128 B, seed 2027 | 34.23 | 41.88 (1.22) | 45.30 (1.32) | 72.50 (2.12) | 88.92 (2.60) | 11.66 |
| 128 B, seed 4049 | 34.57 | 42.79 (1.24) | 45.51 (1.32) | 72.50 (2.10) | 87.46 (2.53) | 11.79 |

Phase split from a separate pass with 3 rounds ([phase.csv](phase.csv)): making and sorting the tags took 16.1–16.3 ms of 32.7 ms at 128 B and 24.2–24.7 ms of 50.2–53.6 ms at 64 B. The gather is therefore roughly 16.5 ms (128 B) and 26–29 ms (64 B), against an 11–12 ms streaming copy of the same bytes.

## What it means

- On this host the brief's records reference stands: IPS4o and IPS2Ra on rows are not stronger. Moving whole rows through several in-place partitioning levels costs more than one random gather.
- Headroom from materialization alone, if the gather ran at copy speed: about 1.19× at 128 B and 1.45× at 64 B. A candidate that only speeds up the gather cannot reach 1.3× on 128-byte rows.
- Both phases are comparable in size. The tag sort is compute-bound in cache-sized pieces; the gather is bound by outstanding random misses. That suggests trying to run them at the same time in one thread (idea 40).

## Addendum: one radix pass on whole rows

A further reference, `msd_rows_l2` in `rowsort.cpp`: count the top 11 key bits, scatter the rows stably into 2,048 buckets through 4-row write-combining buffers flushed with streaming stores, then for each L2-sized bucket build tags, sort them with x86-simd-sort and gather inside L2 before copying back. Every byte moves through DRAM only in streaming passes. Same protocol, 5 rounds per seed ([msd.csv](msd.csv)):

| Cell | xss tags + gather | One-pass rows | Ratio |
|---|---|---|---|
| 64 B, seed 2027 | 52.00 | 50.16 | 1.037× |
| 64 B, seed 4049 | 52.53 | 51.59 | 1.018× |
| 128 B, seed 2027 | 34.59 | 48.88 | 0.708× |
| 128 B, seed 4049 | 34.59 | 48.63 | 0.711× |

A development pass with timers put the 64-byte cost at roughly 10 ms for counting, 19–20 ms for the scatter (1.7× a copy) and 22–23 ms for the bucket phase. B = 10, 11, 12 and 4 or 8 buffered rows all landed within noise on the development seed. Streaming every pass ties the random gather at 64 B and loses at 128 B, where the gather is relatively cheaper. Future record candidates should include both references.

## Addendum: dropping the counting pass

`blk_rows_l2` makes the same split without counting first: each bucket fills chained 64-row blocks bump-allocated from a reused scratch pool of about n × R bytes (also flushed before each call). Each bucket is then copied into an L2 buffer, its tags sorted, and rows streamed to the output. This uses an extra n × R of scratch that the tag method does not need. [blk.csv](blk.csv):

| Cell | xss tags + gather | Counted split | Block split | Copy |
|---|---|---|---|---|
| 64 B, seed 4049 | 53.88 | 52.58 | 49.26 (1.094×) | 12.65 |
| 128 B, seed 4049 | 53.95 | 74.90 | 61.91 (0.871×) | 17.37 |

The seed-2027 pass in the same file was disturbed by another tenant (the copy control rose from about 11.5 to 18.3 ms) and is not interpreted. Dropping the count saved about 3 ms rather than the roughly 10 ms the count took. The likely reason is that on this host the count pass pulled the input into the 504 MiB L3, so the scatter read it from cache afterwards. Without the count the DRAM read simply moves into the scatter. Removing a pass only helps if it removes a DRAM read, not one that a later pass needs anyway.

## Limitations

Single host, single thread, uniform keys only. IPS4o/IPS2Ra rows are unstable while the tag methods are stable, which favours the IPS variants. vqsort (Highway) was not built this time.

## Reproduce

```sh
g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/ips2ra/include -Ilab/ext/x86-simd-sort/src \
    prototypes/agents/avx512-record-scatter/rowsort.cpp -o rowsort -ltbb -latomic
for seed in 2027 4049; do ./rowsort 128 1048576 $seed 5 holdout; ./rowsort 64 2097152 $seed 5 holdout; done
```
The raw CSV was produced before the `xss_tags_only` phase method was added to `rowsort.cpp`; [metadata](metadata.txt) lists both source hashes.
