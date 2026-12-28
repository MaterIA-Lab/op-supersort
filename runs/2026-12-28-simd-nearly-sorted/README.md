---
title: AVX-512 extraction of out-of-order keys for nearly sorted arrays
date: 2026-12-28 11:12
verdict: failed
summary: For arrays that are sorted except for a few keys moved to random places, pulling out the misplaced keys, sorting them and merging them back was 2.1–4.2× faster than the best of eight library sorts, including the AVX-512 quicksorts. Almost all of that gain comes from a 1980 algorithm by Cook and Kim. Its plain scalar version was already 1.8–3.8× faster than the libraries, and the new AVX-512 part added only 0.95–1.40×, below the 1.3× goal in 13 of 16 cells.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 22. Vectorized out-of-order extraction for nearly sorted arrays
result: AVX-512 part 0.949–1.402× over scalar Cook-Kim (3/16 cells ≥1.3×); 2.13–4.24× over the best library sort (16/16)
baseline: scalar Cook-Kim with the same side sort and merge; also x86-simd-sort, vqsort, IPS4o, pdqsort, std::sort, std::stable_sort, Rust sort and sort_unstable
closes: [AVX-512 fast path for Cook-Kim extraction as a new mechanism, multi-pass local-inversion removal (version 1)]
opens: [library-quality Cook-Kim style sort for nearly sorted arrays as a practical deliverable, comparison with the authors' P3 sort]
cost: not captured
speedup: 0.949–1.402
how: When an array is already sorted except for a few keys that were moved far away, it is wasteful to sort everything again. One pass moves aside every key that breaks the order (and the key it collides with), the small pile of moved keys is sorted, and the two sorted sequences are merged by copying long stretches. The new part was doing the pass with AVX-512 - checking 8 or 16 keys at a time and copying whole blocks when they are in order.
compared_with: Eight library sorts (x86-simd-sort, vqsort, IPS4o, pdqsort, the C++ standard sorts and Rust's two sorts), and, to isolate the new part, the same algorithm written with ordinary scalar code.
faster_where: On 64 MiB to 512 MiB arrays with 0.2% or 2% of keys displaced, the AVX-512 version was 2.1–4.2× faster than the best library sort in all 16 fresh cases, and 1.30–2.51× faster on arrays with a random 1% tail. But the plain scalar version of the same 1980 algorithm was already 1.8–3.8× faster than the libraries; the AVX-512 code added only 0.95–1.40× on top. On fully random input it cost 3–25% more than the best quicksort because it gives up after a partial pass.
title_es: Extracción con AVX-512 de claves desordenadas en arrays casi ordenados
how_es: Cuando un array ya está ordenado salvo unas pocas claves movidas lejos, ordenarlo todo de nuevo es un desperdicio. Una pasada aparta cada clave que rompe el orden (y la clave con la que choca), se ordena el pequeño montón apartado y se mezclan las dos secuencias copiando tramos largos. La parte nueva era hacer esa pasada con AVX-512 - comprobando 8 o 16 claves a la vez y copiando bloques completos cuando están en orden.
compared_with_es: Ocho ordenadores de bibliotecas (x86-simd-sort, vqsort, IPS4o, pdqsort, los ordenadores estándar de C++ y los dos de Rust) y, para aislar la parte nueva, el mismo algoritmo escrito con código escalar normal.
faster_where_es: En arrays de 64 MiB a 512 MiB con el 0,2% o el 2% de las claves desplazadas, la versión AVX-512 fue 2,1–4,2× más rápida que el mejor ordenador de biblioteca en los 16 casos nuevos, y 1,3–2,5× en arrays con un 1% final aleatorio. Pero la versión escalar del mismo algoritmo de 1980 ya era 1,8–3,8× más rápida que las bibliotecas; el código AVX-512 solo añadió 0,95–1,40×. Con entradas totalmente aleatorias costó un 3–25% más que el mejor quicksort porque abandona tras una pasada parcial.
---

# AVX-512 extraction of out-of-order keys for nearly sorted arrays

Idea 22 in [notes/ideas.md](../../notes/ideas.md), on [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu). Code: [`nsort.cpp`](../../prototypes/agents/simd-nearly-sorted/nsort.cpp) and the Rust wrapper in [`rustsort/`](../../prototypes/agents/simd-nearly-sorted/rustsort/src/lib.rs).

## Why

The [key references](../2026-12-28-avx512-key-references/README.md) showed that x86-simd-sort and vqsort are not adaptive. A sorted 2^24 uint32 array cost them 103–112 ms, and one with 1% random swaps 88–97 ms, about the cost of random data. IPS4o caught the fully sorted case (14 ms) but not the swapped one (279 ms). Arrays that are sorted apart from a few far-displaced keys are common in practice: corrected or late records, appended batches, previously sorted data with edits.

## Prior work

- Cook and Kim, "Best sorting algorithm for nearly sorted lists", CACM 23(11), 1980: remove unordered pairs, sort them, merge. [ACM](https://cacmb4.acm.org/magazines/1980/11/10966-best-sorting-algorithm-for-nearly-sorted-lists)
- Chandramouli and Goldstein, "Patience is a virtue: revisiting merge and sort on modern processors", SIGMOD 2014 (P3 sort): architecture-aware patience sort reported 3–4× faster than Timsort with 5% of the data far out of place. [Microsoft Research](https://www.microsoft.com/en-us/research/?p=166281) · [summary](https://blog.acolyer.org/2014/10/16/patience-is-a-virtue/)
- Rem-adaptive sorting theory and production adaptive sorts (pdqsort, Rust's driftsort and ipnsort, Timsort and powersort).

The algorithm is not new. The claim tested here is whether an AVX-512 implementation adds a large architectural gain.

## Protocol

Declared in [notes/ideas.md](../../notes/ideas.md#22-vectorized-out-of-order-extraction-for-nearly-sorted-arrays) before measuring the candidate. In-place ascending sort; every method may use one reused n-element scratch, and the candidate also uses an n/8 side buffer (both pre-touched; IPS4o, `std::stable_sort` and Rust allocate internally inside the timer). Inputs: uniform keys sorted ascending, then k transpositions of two uniformly random positions (`swaps1000`: k = n/1000, about 0.2% of keys displaced; `swaps100`: k = n/100, about 2%). uint32 and uint64, n = 2^24 and 2^26. Controls: `sorted`, `random`, `tail100` (sorted with the last 1% replaced by random keys). Input restored from a pristine copy and every array flushed with `CLFLUSHOPT` before each call; one thread on vCPU 2; one warm-up and 3 measured rounds with rotated order; every output compared with `std::sort`. Gate: candidate at most 77% of the fastest reference median per primary cell.

- **Version 1** (`cookkim_simd`): repeated AVX-512 passes that remove every key in an adjacent inversion until the kept part is sorted. Seeds 2027 and 4049.
- **Version 2** (`cookkim_v2`), declared after version 1's results and measured on fresh seeds 6151 and 8191: one pass with Cook and Kim's pair rule. An inversion-free vector block that starts at or above the top kept key is appended with one store; other blocks use the scalar rule. Then x86-simd-sort on the removed keys and a run-copy merge. Both fall back to x86-simd-sort when more than n/8 keys are removed.
- **Ablation** (added after version 2's results, same fresh seeds, primary cells): `cookkim_v2_scalar` (identical algorithm, no vector code) and `p3_style`, a P3-like reference written here from the paper's description.

Correctness: 60,000 randomized small arrays per version and width (light to heavy swaps, heavy duplicates, reversed stretches, overflow fallbacks) plus every benchmark call. A merge bug in version 1 (the galloping search skipped kept keys) was caught by verification on the development seed and fixed before any holdout timing.

## Results

### Version 1 (seeds 2027, 4049)

| Input | Width | n | Seed | Fastest reference | ms | Candidate ms | Speedup | Gate |
|---|---|---|---|---|---|---|---|---|
| swaps1000 | u32 | 2^24 | 2027 | xss_avx512 | 122.29 | 65.72 | 1.861× | pass |
| swaps1000 | u32 | 2^24 | 4049 | xss_avx512 | 88.60 | 42.22 | 2.098× | pass |
| swaps1000 | u32 | 2^26 | 2027 | xss_avx512 | 438.40 | 218.50 | 2.006× | pass |
| swaps1000 | u32 | 2^26 | 4049 | xss_avx512 | 455.66 | 226.07 | 2.016× | pass |
| swaps1000 | u64 | 2^24 | 2027 | pdqsort | 131.79 | 73.28 | 1.798× | pass |
| swaps1000 | u64 | 2^24 | 4049 | pdqsort | 125.33 | 77.01 | 1.627× | pass |
| swaps1000 | u64 | 2^26 | 2027 | pdqsort | 618.50 | 307.78 | 2.010× | pass |
| swaps1000 | u64 | 2^26 | 4049 | pdqsort | 668.05 | 297.59 | 2.245× | pass |
| swaps100 | u32 | 2^24 | 2027 | xss_avx512 | 84.33 | 61.14 | 1.379× | pass |
| swaps100 | u32 | 2^24 | 4049 | xss_avx512 | 89.62 | 70.31 | 1.275× | fail |
| swaps100 | u32 | 2^26 | 2027 | xss_avx512 | 370.25 | 407.34 | 0.909× | fail |
| swaps100 | u32 | 2^26 | 4049 | xss_avx512 | 370.13 | 398.34 | 0.929× | fail |
| swaps100 | u64 | 2^24 | 2027 | xss_avx512 | 160.12 | 102.57 | 1.561× | pass |
| swaps100 | u64 | 2^24 | 4049 | vqsort_static | 199.12 | 142.00 | 1.402× | pass |
| swaps100 | u64 | 2^26 | 2027 | xss_avx512 | 745.49 | 724.38 | 1.029× | fail |
| swaps100 | u64 | 2^26 | 4049 | xss_avx512 | 736.72 | 690.45 | 1.067× | fail |
| tail100 | u32 | 2^24 | 2027 | rust_sort | 69.80 | 206.86 | 0.337× | fail |
| tail100 | u32 | 2^24 | 4049 | rust_sort | 66.43 | 178.32 | 0.373× | fail |
| tail100 | u32 | 2^26 | 2027 | rust_sort | 256.69 | 825.01 | 0.311× | fail |
| tail100 | u32 | 2^26 | 4049 | rust_sort | 341.37 | 1349.95 | 0.253× | fail |
| tail100 | u64 | 2^24 | 2027 | rust_sort | 70.04 | 471.39 | 0.149× | fail |
| tail100 | u64 | 2^24 | 4049 | rust_sort | 85.81 | 862.13 | 0.100× | fail |
| tail100 | u64 | 2^26 | 2027 | rust_sort | 275.94 | 2047.38 | 0.135× | fail |
| tail100 | u64 | 2^26 | 4049 | rust_sort | 340.01 | 2163.88 | 0.157× | fail |
| sorted | u32 | 2^24 | 2027 | ips4o | 13.41 | 4.52 | 2.966× | pass |
| sorted | u32 | 2^24 | 4049 | rust_sort_unstable | 14.69 | 6.40 | 2.295× | pass |
| sorted | u32 | 2^26 | 2027 | rust_sort_unstable | 53.47 | 17.98 | 2.974× | pass |
| sorted | u32 | 2^26 | 4049 | rust_sort_unstable | 56.60 | 23.03 | 2.458× | pass |
| sorted | u64 | 2^24 | 2027 | rust_sort_unstable | 11.66 | 8.39 | 1.389× | pass |
| sorted | u64 | 2^24 | 4049 | rust_sort_unstable | 12.82 | 9.32 | 1.375× | pass |
| sorted | u64 | 2^26 | 2027 | rust_sort_unstable | 57.26 | 44.37 | 1.290× | fail |
| sorted | u64 | 2^26 | 4049 | rust_sort_unstable | 48.91 | 35.13 | 1.392× | pass |
| random | u32 | 2^24 | 2027 | vqsort_static | 83.30 | 102.20 | 0.815× | fail |
| random | u32 | 2^24 | 4049 | vqsort_static | 76.03 | 80.41 | 0.946× | fail |
| random | u32 | 2^26 | 2027 | xss_avx512 | 432.19 | 483.74 | 0.893× | fail |
| random | u32 | 2^26 | 4049 | vqsort_static | 391.25 | 416.71 | 0.939× | fail |
| random | u64 | 2^24 | 2027 | vqsort_static | 163.42 | 167.93 | 0.973× | fail |
| random | u64 | 2^24 | 4049 | vqsort_static | 173.97 | 178.96 | 0.972× | fail |
| random | u64 | 2^26 | 2027 | xss_avx512 | 784.93 | 767.83 | 1.022× | fail |
| random | u64 | 2^26 | 4049 | xss_avx512 | 772.14 | 841.10 | 0.918× | fail |

### Version 2 (fresh seeds 6151, 8191)

| Input | Width | n | Seed | Fastest reference | ms | Candidate ms | Speedup | Gate |
|---|---|---|---|---|---|---|---|---|
| swaps1000 | u32 | 2^24 | 6151 | xss_avx512 | 80.22 | 20.54 | 3.906× | pass |
| swaps1000 | u32 | 2^24 | 8191 | xss_avx512 | 100.18 | 28.36 | 3.532× | pass |
| swaps1000 | u32 | 2^26 | 6151 | xss_avx512 | 419.46 | 98.85 | 4.243× | pass |
| swaps1000 | u32 | 2^26 | 8191 | xss_avx512 | 526.90 | 133.69 | 3.941× | pass |
| swaps1000 | u64 | 2^24 | 6151 | pdqsort | 201.55 | 52.45 | 3.843× | pass |
| swaps1000 | u64 | 2^24 | 8191 | pdqsort | 138.29 | 39.22 | 3.526× | pass |
| swaps1000 | u64 | 2^26 | 6151 | pdqsort | 691.74 | 245.39 | 2.819× | pass |
| swaps1000 | u64 | 2^26 | 8191 | pdqsort | 698.46 | 190.10 | 3.674× | pass |
| swaps100 | u32 | 2^24 | 6151 | xss_avx512 | 80.17 | 37.19 | 2.156× | pass |
| swaps100 | u32 | 2^24 | 8191 | xss_avx512 | 78.71 | 36.97 | 2.129× | pass |
| swaps100 | u32 | 2^26 | 6151 | xss_avx512 | 363.14 | 147.64 | 2.460× | pass |
| swaps100 | u32 | 2^26 | 8191 | xss_avx512 | 430.96 | 169.42 | 2.544× | pass |
| swaps100 | u64 | 2^24 | 6151 | xss_avx512 | 176.51 | 52.93 | 3.335× | pass |
| swaps100 | u64 | 2^24 | 8191 | xss_avx512 | 218.17 | 73.66 | 2.962× | pass |
| swaps100 | u64 | 2^26 | 6151 | xss_avx512 | 1039.36 | 315.89 | 3.290× | pass |
| swaps100 | u64 | 2^26 | 8191 | xss_avx512 | 1163.97 | 323.52 | 3.598× | pass |
| tail100 | u32 | 2^24 | 6151 | rust_sort | 66.30 | 26.38 | 2.513× | pass |
| tail100 | u32 | 2^24 | 8191 | rust_sort | 66.23 | 27.75 | 2.386× | pass |
| tail100 | u32 | 2^26 | 6151 | rust_sort | 279.76 | 125.33 | 2.232× | pass |
| tail100 | u32 | 2^26 | 8191 | rust_sort | 321.03 | 181.85 | 1.765× | pass |
| tail100 | u64 | 2^24 | 6151 | rust_sort | 75.61 | 55.12 | 1.372× | pass |
| tail100 | u64 | 2^24 | 8191 | rust_sort | 79.12 | 60.89 | 1.299× | pass |
| tail100 | u64 | 2^26 | 6151 | rust_sort | 309.98 | 225.61 | 1.374× | pass |
| tail100 | u64 | 2^26 | 8191 | rust_sort | 288.87 | 206.92 | 1.396× | pass |
| sorted | u32 | 2^24 | 6151 | rust_sort_unstable | 13.86 | 4.34 | 3.192× | pass |
| sorted | u32 | 2^24 | 8191 | rust_sort_unstable | 12.96 | 4.56 | 2.839× | pass |
| sorted | u32 | 2^26 | 6151 | ips4o | 56.54 | 19.29 | 2.931× | pass |
| sorted | u32 | 2^26 | 8191 | rust_sort_unstable | 56.14 | 18.27 | 3.073× | pass |
| sorted | u64 | 2^24 | 6151 | rust_sort_unstable | 19.32 | 13.56 | 1.424× | pass |
| sorted | u64 | 2^24 | 8191 | ips4o | 12.45 | 9.36 | 1.330× | pass |
| sorted | u64 | 2^26 | 6151 | rust_sort_unstable | 56.28 | 38.24 | 1.472× | pass |
| sorted | u64 | 2^26 | 8191 | rust_sort_unstable | 51.50 | 34.68 | 1.485× | pass |
| random | u32 | 2^24 | 6151 | xss_avx512 | 93.07 | 111.86 | 0.832× | fail |
| random | u32 | 2^24 | 8191 | xss_avx512 | 76.08 | 84.59 | 0.899× | fail |
| random | u32 | 2^26 | 6151 | vqsort_static | 366.14 | 487.04 | 0.752× | fail |
| random | u32 | 2^26 | 8191 | xss_avx512 | 391.23 | 427.67 | 0.915× | fail |
| random | u64 | 2^24 | 6151 | vqsort_static | 219.48 | 235.20 | 0.933× | fail |
| random | u64 | 2^24 | 8191 | xss_avx512 | 156.04 | 169.28 | 0.922× | fail |
| random | u64 | 2^26 | 6151 | vqsort_static | 808.40 | 784.99 | 1.030× | fail |
| random | u64 | 2^26 | 8191 | vqsort_static | 762.69 | 834.43 | 0.914× | fail |
Raw rows: [v1-holdout.csv](v1-holdout.csv), [v2-holdout.csv](v2-holdout.csv); summaries [v1-summary.csv](v1-summary.csv), [v2-summary.csv](v2-summary.csv) from `python runs/2026-12-28-simd-nearly-sorted/analyze.py <csv> [cookkim_simd|cookkim_v2]`. All 400 + 440 medians verified: 2,520 measured calls in the two matrices, plus 288 in the ablation, and every warm-up.

### Ablation: what the AVX-512 code adds

Medians in ms on the primary cells with the fresh seeds ([ablation.csv](ablation.csv), [ablation-summary.csv](ablation-summary.csv)):

| Input | Width | n | Seed | xss | pdqsort | Rust sort | P3-style | Cook-Kim scalar | Cook-Kim AVX-512 | AVX-512 ÷ scalar | Scalar vs best library |
|---|---|---|---|---|---|---|---|---|---|---|---|
| swaps100 | u32 | 2^24 | 6151 | 77.1 | 161.8 | 338.5 | 522.3 | 40.33 | 37.03 | 1.089× | 1.911× |
| swaps100 | u32 | 2^24 | 8191 | 78.3 | 162.5 | 362.9 | 560.5 | 42.18 | 38.22 | 1.103× | 1.856× |
| swaps100 | u32 | 2^26 | 6151 | 394.5 | 837.3 | 1922.1 | 2629.7 | 219.41 | 165.42 | 1.326× | 1.798× |
| swaps100 | u32 | 2^26 | 8191 | 396.7 | 758.9 | 1827.4 | 2580.8 | 175.79 | 166.61 | 1.055× | 2.257× |
| swaps100 | u64 | 2^24 | 6151 | 181.7 | 203.0 | 503.6 | 892.8 | 56.01 | 52.40 | 1.069× | 3.244× |
| swaps100 | u64 | 2^24 | 8191 | 175.6 | 211.0 | 504.8 | 941.9 | 57.65 | 54.84 | 1.051× | 3.045× |
| swaps100 | u64 | 2^26 | 6151 | 848.6 | 1020.1 | 2354.2 | 4099.9 | 263.35 | 227.71 | 1.157× | 3.222× |
| swaps100 | u64 | 2^26 | 8191 | 891.6 | 1177.2 | 2611.6 | 3766.4 | 283.10 | 258.65 | 1.095× | 3.150× |
| swaps1000 | u32 | 2^24 | 6151 | 78.5 | 93.7 | 366.2 | 406.2 | 28.24 | 20.45 | 1.381× | 2.779× |
| swaps1000 | u32 | 2^24 | 8191 | 83.3 | 98.2 | 358.1 | 450.4 | 30.12 | 21.48 | 1.402× | 2.766× |
| swaps1000 | u32 | 2^26 | 6151 | 460.1 | 516.0 | 1644.2 | 2169.8 | 120.68 | 97.39 | 1.239× | 3.813× |
| swaps1000 | u32 | 2^26 | 8191 | 465.9 | 493.6 | 1772.0 | 2071.7 | 121.57 | 98.85 | 1.230× | 3.832× |
| swaps1000 | u64 | 2^24 | 6151 | 224.0 | 171.4 | 635.5 | 748.6 | 60.77 | 58.37 | 1.041× | 2.821× |
| swaps1000 | u64 | 2^24 | 8191 | 212.7 | 164.0 | 546.3 | 716.3 | 53.91 | 48.95 | 1.101× | 3.042× |
| swaps1000 | u64 | 2^26 | 6151 | 843.2 | 632.1 | 2153.3 | 3296.9 | 171.08 | 154.03 | 1.111× | 3.695× |
| swaps1000 | u64 | 2^26 | 8191 | 860.8 | 671.1 | 2529.7 | 3315.0 | 181.99 | 191.74 | 0.949× | 3.687× |

The scalar version of the same algorithm beat the best library sort by 1.80–3.83×. The AVX-512 fast path added 0.949–1.402× on top of it, reaching 1.3× only for uint32 with 0.2% swaps at 2^24 (1.38×, 1.40×) and in one 2^26 cell (1.33×, with a slow scalar sample). Against the scalar algorithm as the reference, the candidate fails the gate in 13 of 16 cells.

### Where the time goes

One development pass per configuration, 2^24 keys, seed 6151, third repetition after flushing ([phases.txt](phases.txt), [`phases.cpp`](../../prototypes/agents/simd-nearly-sorted/phases.cpp)):

| Input | Version | Extract | Side sort (removed keys) | Merge | Total |
|---|---|---|---|---|---|
| u32, 2% displaced | AVX-512 | 18.18 | 2.25 (3.93% of keys) | 17.49 | 37.92 |
| u32, 2% displaced | scalar | 21.39 | 2.22 | 17.25 | 40.86 |
| u32, 0.2% displaced | AVX-512 | 9.40 | 0.18 (0.40%) | 11.14 | 20.73 |
| u32, 0.2% displaced | scalar | 19.36 | 0.20 | 12.94 | 32.50 |
| u64, 2% displaced | AVX-512 | 25.72 | 4.50 | 28.69 | 58.92 |
| u64, 2% displaced | scalar | 37.92 | 7.52 | 38.21 | 83.65 |

Extraction and merge are each a full read-and-write pass (a copy of the same 64 MiB takes about 10–11 ms here). With 2% displaced the vector fast path saves only 3 ms of extraction, and the merge, which the vector code does not touch, is half the time. A mechanism that removes one of the two passes (idea 22b) could be what the hardware adds; this run did not build it.

## What it means

- **No new mechanism here.** The large gain over the libraries is Cook and Kim's 1980 algorithm. The AVX-512 part contributes about 1.1× typically, plausibly because, with 2% of keys displaced, roughly a third of 16-key blocks (estimated from the displacement density, not counted) still take the scalar path, and the merge and side sort cost the same in both versions.
- **A real practical gap.** None of the eight production sorts measured here exploits a few far-displaced keys. They were 1.8–3.8× slower than a simple scalar Cook-Kim pass and 2.1–4.2× slower than the AVX-512 version on 64–512 MiB arrays. Run-adaptive sorts (Rust `sort`) help only when the disorder is a contiguous tail.
- **Version 1 was wrong in design.** Repeating local-inversion removal over the whole array failed at 2^26 with 2% swaps (0.91–1.07×) and collapsed on the random tail (0.10–0.37×). The pair rule's single pass fixed both.
- **Costs.** On random input the candidate gives up after filling the n/8 side buffer and then runs x86-simd-sort, costing 0.75–1.03× of the best quicksort. It needs n + n/8 extra elements.

## Limitations

- The P3-style reference is my reading of the paper, not the authors' code (which is not public), and it is clearly much slower than their reported results (0.4–4.1 s here). P3 sort remains the most relevant unmeasured reference.
- One shared cloud host, 3 rounds per cell, synthetic displacement model (uniform transpositions and a random tail). Real nearly sorted data (late events, corrections) has other structure, including local jitter that this method handles poorly (each local inversion removes two keys).
- Only keys; no payloads or records.

## Reproduce

See [the prototype README](../../prototypes/agents/simd-nearly-sorted/README.md). Version 2 matrix: `for seed in 6151 8191; for bits in 32 64; for n in 16777216 67108864; for d in swaps1000 swaps100 sorted random tail100: V2=1 DIST=$d ./nsort $bits $n $seed 3 holdout-v2`; ablation: the same loops over the two swap inputs with `V2ABL=1` and tag `ablation`.
