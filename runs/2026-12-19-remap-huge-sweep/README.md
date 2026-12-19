---
title: How much of a merge must be mappable for huge-page remapping to win
date: 2026-12-19 10:35
verdict: promising
summary: Sweeping the width of the overlap between two sorted batches showed that mapping 2 MiB pages beats even merging into an already existing buffer once most of the output is mappable. With the second batch stored right after the first, it was 2.19–2.74× faster than the existing-buffer merge at 98% mapped and 1.77–2.10× at 93%, about even at 75% and slower at 50%. The result is synthetic, from one machine, and needs a non-default kernel setting.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512-kvm
idea: 1f. Map 2 MiB pages from huge-page shared memory
result: 1.773–2.306× against the best existing-buffer merge (4 KiB or THP) at 93–98% mapped on fresh seeds 2718281 and 3141592, and 1.79–2.11× with streaming-store references on seeds 8191 and 131071; 4.12–5.36× against the best fresh output
baseline: Hybrid merge into an existing, already touched buffer on 4 KiB or huge pages (strongest reference); also the fastest fresh-output merge including huge pages
speedup: 1.773-2.306
opens: [real batch pipelines with narrow overlap windows and producer-chosen placement]
cost: not captured
how: Two sorted record batches are kept next to each other in shared memory with 2 MiB pages. To build the merged read-only array, the program maps those pages into the output wherever the output equals one batch, and merges and copies only the narrow window where the two batches interleave.
compared_with: The best merge into a new output (three merge loops, ordinary and huge pages) and the best merge into an output buffer that already exists and is already in memory, on ordinary or huge pages. The same inputs for all methods.
faster_where: With the interleaved window at 1.6% of the rows (98% mappable) it took 2.19–2.74× less time than the best existing-buffer merge; at 6.25% (93% mappable) 1.77–2.10×; at 25% (75% mappable) 1.09–1.21×; at 50% (50% mappable) it was slower, 0.89–1.01×. Against new outputs it was 1.46–5.57× faster. With the original placement, where only the first batch lines up, it lost to the existing buffer everywhere (0.67–0.87×).
title_es: Cuánta parte de una mezcla debe poder mapearse para que el remapeo con páginas grandes gane
how_es: Dos lotes ordenados de registros se guardan uno junto al otro en memoria compartida con páginas de 2 MiB. Para construir el array mezclado de solo lectura, el programa mapea esas páginas en la salida allí donde la salida coincide con un lote, y solo mezcla y copia la ventana estrecha donde los dos lotes se intercalan.
compared_with_es: La mejor mezcla hacia una salida nueva (tres bucles de mezcla, con páginas normales y grandes) y la mejor mezcla hacia un búfer de salida que ya existe y ya está en memoria, con páginas normales o grandes. Las mismas entradas para todos los métodos.
faster_where_es: Con la ventana intercalada en el 1,6 % de las filas (98 % mapeable) tardó entre 2,19 y 2,74 veces menos que la mejor mezcla en un búfer existente; con el 6,25 % (93 % mapeable), 1,77–2,10; con el 25 % (75 %), 1,09–1,21; con el 50 % fue más lento, 0,89–1,01. Frente a salidas nuevas fue 1,46–5,57 veces más rápido. Con la colocación original, donde solo el primer lote queda alineado, perdió siempre frente al búfer existente (0,67–0,87).
---

# How much of a merge must be mappable for huge-page remapping to win

A diagnostic sweep around the [huge-page remap merge](../2026-12-19-remap-huge-shmem/README.md). It asks two questions: how the gain depends on the fraction of the output that can be mapped, and whether the mechanism can beat the strongest reference for this contract, a merge into a buffer that already exists in memory. The widths and placements were chosen before these runs; no threshold was registered, so the verdict follows the project's rule for a measured gain that needs more evidence.

## Setup

Harness [`bench_huge.cpp`](../../prototypes/agents/remap-thp-check/bench_huge.cpp) (SHA-256 prefix `e931a01748787b4c`), edge-overlap layout only, 2^22 records of 128 bytes (512 MiB output), one warm-up and five rounds, one thread on vCPU 3, all outputs compared byte for byte. Inputs in a huge-page `memfd` for every method (`shmem_enabled=advise`, set by this session).

- `OVERLAP_DIV=d`: the interleaved middle covers count/d rows, centred (d = 64, 16, 4, 2; the original layout is d = 4).
- Placement: **original** (second run at the next 4 KiB boundary after the first, as in the 2026-11-12 harness) or **prepared** (`PREPARED=1`: second run immediately after the first in the same file, so its tail is congruent with the output modulo 2 MiB; this is the producer-side placement of idea 1c).
- References: `scalar`, `bulk`, `hybrid` (4 KiB fresh), `hybrid_thp` (2 MiB-aligned fresh output on THP), `hybrid_reused` (existing touched 4 KiB buffer) and, in the second sweep, `hybrid_reused_thp` (existing touched buffer on huge pages). Candidates `remap` (4 KiB) and `remap_huge`.
- Sweep 1: both placements, seeds 7919 and 15485863. Sweep 2: prepared placement only, fresh seeds 2718281 and 3141592, with `hybrid_reused_thp` added.

## Results

Medians of total time (assembly, `mprotect`, first scan). "Existing" is the faster of the existing-buffer merges available in that sweep. [medians-1.csv](medians-1.csv) · [medians-2.csv](medians-2.csv) · raw: [sweep 1](sweep-seeds-7919-15485863.csv), [sweep 2](sweep-prepared-seeds-2718281-3141592.csv)

Sweep 2, prepared placement, fresh seeds, existing buffer on 4 KiB or THP:

| Interleaved rows | Mapped | Seed | Best fresh, ms | Existing, ms | Remap 4 KiB, ms | Remap 2 MiB, ms | Fresh ÷ 2 MiB | Existing ÷ 2 MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1/64 | 98.4% | 2718281 | 214.5 | 95.2 | 42.8 | 41.3 | 5.19× | **2.31×** |
| 1/64 | 98.0% | 3141592 | 231.9 | 94.8 | 198.5 | 43.3 | 5.36× | **2.19×** |
| 1/16 | 93.4% | 2718281 | 224.0 | 92.2 | 207.1 | 52.0 | 4.31× | **1.77×** |
| 1/16 | 93.4% | 3141592 | 228.7 | 103.7 | 213.4 | 55.5 | 4.12× | **1.87×** |
| 1/4 | 74.6% | 2718281 | 243.2 | 103.9 | 235.0 | 95.1 | 2.56× | 1.09× |
| 1/4 | 74.6% | 3141592 | 229.1 | 93.4 | 220.5 | 82.4 | 2.78× | 1.14× |
| 1/2 | 49.6% | 2718281 | 236.7 | 123.2 | 257.6 | 139.0 | 1.70× | 0.89× |
| 1/2 | 50.0% | 3141592 | 204.5 | 118.7 | 183.1 | 131.3 | 1.56× | 0.90× |

Sweep 1 (existing buffer on 4 KiB only):

| Placement | Mapped | Fresh ÷ 2 MiB | Existing ÷ 2 MiB | Fresh ÷ 4 KiB remap |
|---|---|---:|---:|---:|
| prepared | 98.0% | 5.14–5.57× | 2.24–2.74× | 1.08–1.13× |
| prepared | 93.4% | 4.40× | 1.85–2.10× | 1.03–1.13× |
| prepared | 74.6% | 2.40–2.50× | 1.14–1.21× | 0.98–1.08× |
| prepared | 49.6% | 1.46–1.74× | 0.95–1.01× | 0.84–0.95× |
| original | 25–49% | 1.27–1.89× | 0.67–0.87× | 0.86–1.13× |

What the sweep shows:

- **Mapped fraction decides.** Each mapped 2 MiB page costs almost nothing; each copied byte costs about as much as in the references. Against an existing buffer the crossover is near 70% mapped; against a fresh huge-page output it is below 25%.
- **The 2 MiB mappings are essential.** The 4 KiB remap with the same inputs stayed between 0.84× and 1.17× of the best fresh output even at 98% mapped, because the first read takes one minor fault per 4 KiB page. One exception: seed 2718281 at 1/64 gave 42.8 ms for the 4 KiB remap, as fast as the 2 MiB one; A repeat with `PMD_DEBUG=1` explained it ([pmd-anomaly-check.txt](pmd-anomaly-check.txt), [anomaly-check.csv](anomaly-check.csv)): for that seed the 4 KiB remap created only two mappings, both starting 2 MiB-congruent, and the kernel mapped the existing huge shared-memory pages with 2 MiB entries anyway (`ShmemPmdMapped` 1,038,336 kB, identical to `remap_huge`; 4 KiB remap 39–50 ms). For seed 3141592 about 256 MB of the 4 KiB remap stayed on 4 KiB entries (782,336 kB) and it took 191–217 ms. This confirms that the gain comes from 2 MiB entries; `remap_huge` makes them deliberate by splitting slices at 2 MiB boundaries.
- **The existing buffer on huge pages** was 3–46% faster than on 4 KiB pages in seven of eight cells (and 1% slower in the eighth); using the faster of the two did not change the picture.
- With the original placement only the first run's prefix lines up, so less than half is mappable and the existing buffer wins.

### Follow-up checks (after reporting to the owner)

- **Teardown** (outside the timer, sweep 2): `remap_huge` released its output in 0.2–0.7 ms; the references took 1.3–17 ms. Adding teardown to the total does not change any ratio by more than a few percent.
- **Smaller size, new seeds** (2^20 records, 128 MiB output, prepared placement, seeds 1299709 and 104723, existing buffer on 4 KiB or THP; [medians-3.csv](medians-3.csv), [raw](sweep-prepared-2p20-seeds-1299709-104723.csv)): existing ÷ 2 MiB remap 2.62–2.76× at 97.7% mapped, 2.19–2.36× at 92.2%, 1.39–1.41× at 73–75%, 0.90–0.93× at 48.4%. Fresh ÷ 2 MiB remap 1.57–4.32×. Same pattern as at 2^22.
- **Streaming-store references** (2^22, prepared, new seeds 8191 and 131071; [medians-4.csv](medians-4.csv), [raw](sweep-prepared-nt-refs-seeds-8191-131071.csv)): the hybrid merge with AVX-512 non-temporal bulk copies was added into an existing buffer (4 KiB and THP) and into a fresh THP output, since glibc `memcpy` may keep cached stores at these sizes. Non-temporal copies changed the existing-buffer merges by −9% to +10% and the fresh THP merge by up to −21%. Taking the fastest of all six references, the 2 MiB remap was 2.10–2.11× faster than the best existing buffer at 98% mapped, 1.79–1.83× at 93% and 1.05–1.14× at 75%; 1.98–4.68× faster than the best fresh output.
- **Repeat later in the session** (2^22, prepared, 1/64 and 1/16, new seeds 65537 and 524287, all references; [medians-5.csv](medians-5.csv)): 2.11–2.20× against the best existing buffer at 98% mapped and 1.65–1.82× at 93–94%.

## Scope and caveats

- **Workload class**: assembling a new read-only sorted view of two sorted batches of 128-byte records that overlap only in a narrow key window, when the producer has written the batches contiguously into huge-page shared memory and the inputs must stay intact. Relevant examples would be consecutive time-ordered batches with a few late records, or LSM-style runs whose key ranges barely overlap. No real data was tested; previous real-data screens found GH Archive pairs fully disjoint and flight batches thoroughly interleaved.
- **Prior art**: mapping pages instead of copying them is established (RUMA, Schuhknecht, Dittrich and Sharma, VLDB 2016, rewires 4 KiB or huge pages in user space, with huge pages via hugetlbfs; file-level reflink cloning follows the same idea on disk). What this run adds is a measurement against the strongest copying references, including huge-page outputs, with transparent huge pages in shared memory and merge slicing.
- **Requirements**: `shmem_enabled=advise` (the default on this kernel is `never`), producer-controlled placement, 2 MiB-congruent slices. One host and one session; times compare only within this run.
- The overlap widths, the placements and the stronger existing-buffer reference were chosen after seeing the [registered run](../2026-12-19-remap-huge-shmem/README.md), and no gate was declared, so this is a characterization. A preregistered test on a second host and on real batches is needed before any claim.
- Across five seed pairs and two sizes, every cell with at least 92% mapped output beat the best existing-buffer reference by at least 1.65×. All of this is still one host in one session.
- Tokens and cost: not captured.

## Reproduce

One command on a new host: `bash prototypes/agents/remap-thp-check/run_sweep.sh lab/remap-sweep 2718281,3141592 22`.

```sh
echo advise | sudo tee /sys/kernel/mm/transparent_hugepage/shmem_enabled
g++ -O3 -DNDEBUG -std=c++20 -march=native prototypes/agents/remap-thp-check/bench_huge.cpp -o remap_huge
for d in 64 16 4 2; do SWEEP=1 SEEDS=2718281,3141592 PREPARED=1 OVERLAP_DIV=$d taskset -c 3 ./remap_huge candidate; done
python prototypes/agents/remap-thp-check/analyze_sweep.py sweep.csv   # add prepared,overlap_div columns as in the run's CSVs
```
