---
title: Where the time goes when sorting random integers on an AVX-512 cloud host
date: 2026-12-25 09:40
verdict: diagnostic
summary: On a 4-vCPU AVX-512 Xeon microVM the fastest sorters (vqsort and x86-simd-sort) spend most of their time computing, not moving memory. At 512 MiB of uint32 keys, memory transfer accounts for well under half of the sort time, and with four threads a full copy of the data takes about one eighth of the time the four threads spend sorting their own slices.
model: claude-opus-5-5 (Claude Code, scheduled routine)
agent: claude
host: cloud-linux-xeon-avx512
idea: 18. Core-class headroom on AVX-512
result: vqsort / x86-simd-sort 4.8–5.9 ns per uint32 key and 9.6–12.1 ns per uint64 key at 256 MiB–1 GiB, against 2.0–4.5 ns per key for two full copies with fresh scratch
baseline: Two full copies through fresh scratch (memcpy_bound), and a resident one-copy bandwidth probe at 1, 2 and 4 threads
opens: [compute-bound wall for single-key random sorting on AVX-512 hosts]
cost: not captured
estimate: true
how: Time the fastest known sorters on random 32- and 64-bit integers at sizes from 4,096 keys to 1 GiB, and compare each time with how long it takes merely to copy the same data. If sorting took barely longer than copying, a new idea that saves memory traffic could pay off. If sorting takes several times longer, the work inside the processor is what has to shrink.
compared_with: vqsort (Google Highway), x86-simd-sort with AVX-512, IPS4o and IPS2Ra (sequential), std::sort, and three radix sorts written for this run, including one with write-combining staging buffers.
faster_where: Nothing here is a new sorter. Sorting 512 MiB of random 32-bit keys took 4.9–5.9 ns per key, while two full copies took 2.3 ns per key and one copy into memory already in use took 0.4 ns per key. With four threads, sorting each quarter separately took 1.3 ns per key against 0.16–0.18 ns per key for a four-thread copy. The radix sorts written here were 2.3–3.5 times slower than vqsort on this machine.
title_es: Dónde se va el tiempo al ordenar enteros aleatorios en un servidor en la nube con AVX-512
how_es: Medir los ordenadores más rápidos conocidos sobre enteros aleatorios de 32 y 64 bits, desde 4.096 claves hasta 1 GiB, y comparar cada tiempo con lo que cuesta simplemente copiar los mismos datos. Si ordenar costara poco más que copiar, una idea que ahorre tráfico de memoria podría compensar. Si cuesta varias veces más, lo que hay que reducir es el trabajo dentro del procesador.
compared_with_es: vqsort (Google Highway), x86-simd-sort con AVX-512, IPS4o e IPS2Ra secuenciales, std::sort y tres ordenaciones por radix escritas para esta prueba, una de ellas con búferes de combinación de escrituras.
faster_where_es: Aquí no hay un ordenador nuevo. Ordenar 512 MiB de claves aleatorias de 32 bits costó entre 4,9 y 5,9 ns por clave, mientras que dos copias completas costaron 2,3 ns por clave y una copia a memoria ya en uso 0,4 ns por clave. Con cuatro hilos, ordenar cada cuarto por separado costó 1,3 ns por clave frente a 0,16–0,18 ns por clave de una copia con cuatro hilos. Las ordenaciones por radix escritas aquí fueron entre 2,3 y 3,5 veces más lentas que vqsort en esta máquina.
---

# Where the time goes when sorting random integers on an AVX-512 host

**Question.** Every earlier run used either the AVX2 Ryzen or GitHub runners, and most recent lines chose narrow contracts (rolling windows, key corrections, sparse payloads). Before spending effort on another mechanism for the core class (random uint32 / uint64 keys, in place, one or four threads), this run asks how much of the best sorters' time is memory movement and how much is in-core work on a host with AVX-512. A mechanism that only reduces memory traffic cannot beat the references by 1.3× if memory is a small share of their time.

This is a `diagnostic` run: it measures bounds and references. No candidate is claimed.

## Host and build

`cloud-linux-xeon-avx512` (see [hardware](../../notes/hardware.md)): Intel Xeon @ 2.10 GHz, family 6 model 207 (Emerald/Sapphire Rapids class), 4 vCPUs (1 thread per core), AVX-512 F/BW/VL/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16 and AMX, 48 KiB L1d and 2 MiB L2 per core, 260 MiB L3 reported, 15 GiB RAM, Firecracker-style KVM microVM (kernel `6.18.44-fc`), transparent huge pages in `madvise` mode. GCC 13.3.0, `-O3 -march=native -std=c++17 -pthread`, `-DNDEBUG` for the radix controls. Single-thread runs pinned with `taskset -c 2`.

References: Highway `a3f6f68fcc368e5e3025ca25805eabda9d8a456f` built with `HWY_COMPILE_ONLY_STATIC=1` (native AVX-512 target only), x86-simd-sort `6e059b14975df2e3c74260ec905167a1be5a34ca` (static AVX-512 path), IPS4o `1ceaeda624fb098b0be499a26412af1654cdc8e6`, IPS2Ra `dc3ddd51b9abaeb5bf97e8f41a4340c9d83929d6`. oneTBB is not installable here; a mutex-based stand-in for `tbb::concurrent_queue` lets both IPS libraries compile (only their parallel scheduler uses it; all runs here call the sequential entry points).

## Protocol

- Keys from SplitMix64 (`(T)splitmix(seed)`), uniform over the full type. Main matrix: seed 104729, N = 2^20, 2^24, 2^26 for uint32 and uint64, one warm-up round plus 5 measured rounds with the method order rotated. Size sweep: seed 130363, N = 2^12…2^22 (21 rounds) and 2^27 (3 rounds), vqsort, x86-simd-sort and the copy bound only.
- In-place ascending sort. Before each call the work array is refilled from the input and every line is flushed (CLFLUSHOPT + MFENCE). The timer covers the call, including any scratch allocation and first touch inside it.
- `memcpy_bound` allocates fresh scratch, copies the array there and back: the traffic of an ideal two-pass out-of-place algorithm, including page faults on new scratch. `memcpy_hugescratch` does the same with `MADV_HUGEPAGE` scratch.
- Every output compared byte for byte with `std::sort` of the same input (identity for the copy probes). All 210 + 126 + 50 timed calls verified.
- Two further probes, not flushed between calls: [`small.cpp`](../../prototypes/agents/avx512-core-headroom/small.cpp) sorts 2^18 keys as independent groups of 16…4,096 keys (best of 9), and [`mt.cpp`](../../prototypes/agents/avx512-core-headroom/mt.cpp) lets 1, 2 or 4 pinned threads each vqsort its own contiguous slice of a 512 MiB array, or copy its slice into a resident destination (best of 4).

Source and commands: [prototype folder](../../prototypes/agents/avx512-core-headroom/README.md). Raw samples: [core_matrix.csv](core_matrix.csv), [size_sweep.csv](size_sweep.csv), [radix_controls.csv](radix_controls.csv), [small_sorts.txt](small_sorts.txt), [mt_scaling.txt](mt_scaling.txt).

## Results

Medians in ns per key, single thread.

| Keys | N | vqsort | x86-simd-sort | IPS2Ra | IPS4o | LSD 11-bit | two copies, fresh scratch |
|---|---:|---:|---:|---:|---:|---:|---:|
| uint32 | 2^20 | 3.80 | 4.11 | 19.97 | 24.43 | 7.45 | 0.84 |
| uint32 | 2^24 | 4.79 | 4.11 | 19.85 | 21.56 | 14.24 | 1.96 |
| uint32 | 2^26 | 4.79 | 5.50 | 21.00 | 27.66 | 14.02 | 1.98 |
| uint32 | 2^27 (sweep) | 5.87 | 4.86 | – | – | – | 2.27 |
| uint64 | 2^20 | 8.01 | 7.91 | 20.16 | 26.36 | 16.77 | 1.72 |
| uint64 | 2^24 | 10.01 | 9.85 | 23.89 | 28.48 | 33.75 | 3.61 |
| uint64 | 2^26 | 9.64 | 9.79 | 21.80 | 30.27 | 30.74 | 4.09 |
| uint64 | 2^27 (sweep) | 12.12 | 10.95 | – | – | – | 4.50 |

Size sweep (uint32, flushed input): x86-simd-sort takes 2.52 ns/key at 4,096 keys, 2.90 at 65,536, 3.49 at 2^20, 3.56 at 2^22 and 4.86 at 2^27. The per-key cost grows by only about 2.3 ns/key over a 32,768× size range, and about 1.3 ns/key of that appears only once the array leaves the 260 MiB L3.

Resident batches of small groups (no flush): 256-key groups cost 0.83 ns/key (vqsort) and 0.89 (x86-simd-sort); 4,096-key groups 2.0–2.2 ns/key.

Four threads, each sorting its own quarter of a 512 MiB array (upper bound on what any parallel sort can achieve for the sorting part, since it skips partitioning):

| Keys | Threads | vqsort on own slice | copy into resident destination |
|---|---:|---:|---:|
| uint32, 2^27 | 1 | 4.83–5.61 | 0.37–0.41 |
| uint32, 2^27 | 4 | 1.28–1.30 | 0.16–0.18 |
| uint64, 2^26 | 1 | 10.60–10.88 | 0.72–0.79 |
| uint64, 2^26 | 4 | 2.51–2.54 | 0.32–0.33 |

(Ranges are the two separate executions of `mt`.) vqsort scales 3.7–4.3× from one to four threads; the copy scales only 2.1–2.3×, but stays 7–8× cheaper than the sorting.

Radix controls at uint32 2^24 / uint64 2^22 (seed 104729): naive LSD 8-bit 15.75 / 29.10 ns/key, LSD 11-bit 14.67 / 27.74, LSD 11-bit with huge-page scratch 15.98 / 19.94, write-combining LSD 8-bit with streaming stores 11.06 / 30.90 and with cached stores 23.09 / 45.53, against vqsort 4.78 / 8.98. Huge pages for the scratch or for the work array did not change the uint32 radix time, so TLB reach is not what limits the scatter here.

## What this shows

1. **On this host the core class is compute-bound.** At the largest single-thread size, two complete out-of-place copies (the memory traffic of an ideal two-pass sort, page faults included) take 39–47% of the fastest sorter's time for uint32 and 37–41% for uint64; one copy into memory already in use takes under 10%. Any mechanism whose only gain is fewer memory passes is capped well below 1.3× against vqsort and x86-simd-sort for random keys here: even removing *all* traffic beyond one resident copy leaves the in-core work.
2. **Four threads do not change that.** Slice sorting scales almost linearly while a four-thread copy is still 7–8× cheaper. Memory-traffic ideas (idea 2, compressed keys in flight; idea 1, page remapping) have little leverage on this class at four threads either. This differs from the Ryzen measurements behind idea 2, which assumed eight workers with DRAM as the bottleneck; the share is host-dependent.
3. **The strongest references for random integers on AVX-512 are vqsort and x86-simd-sort**, within about ±15% of each other (the leader changes with size and run). IPS2Ra and IPS4o sequential are 4–6× slower here; this matches the anomaly noted in [prior research](../../notes/prior-research.md) and was not investigated further. The radix sorts written for this run are 2.3–3.5× slower than vqsort; their scatter passes cost 2.5–4 ns per key per pass even in cache. They are simple implementations, so this is not a statement about the best possible radix sort on this host, but it means a radix design would need roughly a 3× better scatter before it could compete.
4. **Where the in-core time goes.** A 256-key group costs about 0.85 ns/key; each further factor of two in size costs about 0.2 ns/key while data fit in cache. Beating the references by 1.3× on random keys at 2^27 means about 3.7 ns/key for uint32, i.e. removing about 1.1 ns/key of in-core work while keeping memory cost the same.

## Limitations

- One microVM host; timings vary by about ±15% between rounds (noisy neighbour effects are possible). Medians of 3–5 rounds; the conclusions rest on ratios of 2× or more, not on small differences.
- The L3 reported by the VM (260 MiB) is shared with other tenants; arrays of 256 MiB are only partly DRAM-resident.
- The radix and write-combining controls are simple implementations written in this session; they are not tuned references.
- IPS4o/IPS2Ra were compiled against a stand-in TBB queue. The sequential paths do not use it, but their slowness was not profiled.

## Next steps

- Treat memory-traffic-only mechanisms as capped for random integer keys on this host class unless a run shows a host where the copy share is above 60%.
- Look for mechanisms that remove in-core work per key: fewer partition levels per key, wider effective lanes, or work skipped because of the contract (payloads, stability, output format).
- Measure the same ratios on the Ryzen with AVX2, to see whether the share of memory differs enough there to keep memory-traffic lines open.
