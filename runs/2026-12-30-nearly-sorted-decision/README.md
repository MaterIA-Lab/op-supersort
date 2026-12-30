---
title: Decisive comparison of the nearly-sorted candidates against Cook-Kim
date: 2026-12-30 10:20
verdict: works
summary: On large uint32 arrays where every key is within about 16–256 places of its sorted position, the carry-window sort ran 2.63–5.21× faster than the fastest of the library sorts, Cook-Kim and a P3-style sort, in all 8 registered fresh cells on a second CPU type. It is 1.41–1.88× faster than the classical block-sort-and-merge approach, but 2.3–4× slower when a few keys are far from place.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web)
agent: claude
host: cloud-xeon-avx512-2026-12-30
idea: 38. Carry-window sort for locally disordered keys
result: carry-window 3.62–5.21× (jitter16) and 2.63–3.76× (jitter256), 8/8 cells ≥1.5×; block sort with repair 1.58–3.04× (ts100), 1.45–1.94× (ts1000), fails on tsheavy and tslate
baseline: fastest median per cell of vqsort, x86-simd-sort, pdqsort, TimSort, std::sort, std::stable_sort, scalar Cook-Kim (two versions) and a P3-style sort
speedup: 2.63-5.21
cost: not captured
closes: [Cook-Kim as an explanation of the bounded-displacement gains]
opens: [carry-window sort as a practical sorter with a guard for far-displaced keys, real event-time traces, a uint64 and key-value carry window, owner decision on dedicating the project to bounded-displacement sorting]
how: Many arrays are almost in order, for example events logged slightly late. The carry-window sort keeps the last 64 or 256 keys in sorted order inside the processor's vector registers. Each new block of keys is merged into that window, and the keys that can no longer move are written out, so the whole array is sorted in one pass.
compared_with: The fastest general sorters (vqsort and x86-simd-sort), sorters that exploit existing order (pdqsort, TimSort, std::stable_sort), the 1980 Cook-Kim algorithm for nearly sorted lists in two versions, and a sort in the style of P3 (Chandramouli and Goldstein, 2014). Every method sorted the same fresh inputs on one thread of the same machine.
faster_where: When every key is at most about 16–256 places from its final position it was 2.6–5.2× faster than the best of them, on 16 and 128 million keys and two fresh seeds. It was also 1.4–1.9× faster than sorting blocks and merging them, the classical approach for such inputs. It was 2.3–4× slower when only a few keys were far from place (random swaps or a random tail), where Cook-Kim wins, and about as fast as x86-simd-sort on random keys.
title_es: Comparación decisiva de los candidatos para arrays casi ordenados frente a Cook-Kim
how_es: Muchos arrays están casi en orden, por ejemplo eventos que se registran con algo de retraso. La ordenación con ventana de arrastre mantiene las últimas 64 o 256 claves ordenadas dentro de los registros vectoriales del procesador. Cada bloque nuevo se fusiona con esa ventana y las claves que ya no pueden moverse se escriben, así que el array entero se ordena en una sola pasada.
compared_with_es: Las ordenaciones generales más rápidas (vqsort y x86-simd-sort), ordenaciones que aprovechan el orden existente (pdqsort, TimSort, std::stable_sort), el algoritmo de Cook y Kim de 1980 para listas casi ordenadas en dos versiones y una ordenación al estilo de P3 (Chandramouli y Goldstein, 2014). Todos ordenaron las mismas entradas nuevas con un hilo en la misma máquina.
faster_where_es: Cuando cada clave está como mucho a unas 16–256 posiciones de su sitio fue 2,6–5,2 veces más rápida que la mejor de ellas, con 16 y 128 millones de claves y dos semillas nuevas. También fue 1,4–1,9 veces más rápida que ordenar bloques y fusionarlos, el método clásico para estas entradas. Fue 2,3–4 veces más lenta cuando solo unas pocas claves estaban lejos de su sitio (intercambios aleatorios o una cola aleatoria), donde gana Cook-Kim, y casi igual que x86-simd-sort con claves aleatorias.
---

# Decisive comparison of the nearly-sorted candidates against Cook-Kim

Three December sessions reported 1.46–4.69× on nearly sorted arrays against library sorts. The 28 December session found that the 1980 Cook-Kim algorithm already gains 1.8–3.8× over the libraries, and the other two candidates had never been timed against it. The owner decided that the project closes unless one of them keeps a relevant margin over Cook-Kim. This run settles that question under a [protocol](protocol.md) committed and pushed before any timing (commit `5b786c6`; the harness was frozen in `7cc4c1a`, see [frozen-sha256.txt](frozen-sha256.txt)).

## Result

**The carry-window sort (idea 38) meets the major-finding rule.** In all four cells of each of its own classes it ran at least 1.5× faster than the fastest reference. The reference set includes scalar Cook-Kim, version 1 of Cook-Kim and a P3-style sort.

| Input | n | Seed | Best reference (ms) | Carry window (ms) | Speedup | Block sort with repair | AVX-512 Cook-Kim |
|---|---|---|---|---|---|---|---|
| jitter16 | 16M | 900001 | xss 79.6 | 22.0 | **3.62×** | 2.08× | 0.89× |
| jitter16 | 16M | 900007 | xss 91.4 | 23.3 | **3.92×** | 2.26× | 0.91× |
| jitter16 | 128M | 900001 | xss 977.5 | 187.5 | **5.21×** | 2.94× | 0.93× |
| jitter16 | 128M | 900007 | xss 840.2 | 180.5 | **4.65×** | 2.48× | 0.80× |
| jitter256 | 16M | 900001 | xss 80.5 | 30.6 | **2.63×** | 1.87× | 0.92× |
| jitter256 | 16M | 900007 | xss 89.9 | 31.3 | **2.87×** | 2.02× | 0.87× |
| jitter256 | 128M | 900001 | xss 826.0 | 248.3 | **3.33×** | 2.31× | 0.91× |
| jitter256 | 128M | 900007 | xss 913.3 | 242.7 | **3.76×** | 2.64× | 1.03× |

Speedup = best reference median ÷ candidate median, over 5 rounds after a warm-up, cold caches, one thread. Every output of every method was verified. Raw data: `u32-16m-*.csv`, `u32-128m-*.csv`, `u64-16m-*.csv`; per-cell table: [summary.txt](summary.txt); script: [analyze.py](analyze.py).

**Cook-Kim does not explain the gain on these inputs.** When every key is slightly displaced, almost every key takes part in an inversion. Cook-Kim then moves most keys to its side list and ends up slower than x86-simd-sort: with seed 900001 at 16M, scalar Cook-Kim took 87.9–113.9 ms on the jitter and `ts` inputs, where x86-simd-sort took 79.6–104.0 ms. Cook-Kim wins only when a few keys are far from place, the case the 28 December session measured.

**The carry window also beats the classical approach.** The block sort with repair (idea 23) sorts blocks of 2,048 keys with vqsort and merges each one with its neighbour. That is the textbook way to sort arrays with bounded displacement, here with a fast vector sort inside. Against it the carry window was **1.74–1.88×** faster on `jitter16` and **1.41–1.44×** faster on `jitter256`. This margin, not the margin over the libraries, is what the register-resident window adds.

**The block sort with repair (idea 23)** cleared 1.5× on its own class `ts100` (1.58–3.04×) and 1.3× on `ts1000` (1.45–1.94×). It failed on the heavy-tailed classes `tsheavy` (1.14–1.36×) and `tslate` (1.08–1.28×). On the original uint64 timestamps of 17 December it reached 2.28–2.44× (`ts`), 1.92–2.11× (`ts6`), 1.38–1.51× (`tsheavy`) and 1.43–1.44× (`tslate`). Since it is the classical block-and-merge method, it is a strong reference rather than a new mechanism. Its result mainly shows that the libraries do not exploit bounded displacement.

## Where it loses

| Input | Best reference ÷ carry window | Best reference ÷ block sort |
|---|---|---|
| random | 0.94–0.99 | 0.83–0.89 |
| sorted | 0.55–0.57 (TimSort and Cook-Kim are faster) | 0.35 |
| swaps100 (1% random swaps) | 0.27–0.43 | 0.42–0.52 |
| swaps1000 (0.1% random swaps) | 0.24–0.33 | 0.36–0.42 |
| tail100 (last 1% random) | 0.33–0.37 | 0.30–0.31 |
| ts1000 (displacement up to 1,000) | 0.97–1.23 | 1.45–1.94 |
| tsheavy, tslate (1% up to 100,000 places) | 0.81–1.13 | 1.08–1.36 |

- A practical sorter needs a guard. A few far-displaced keys make the carry window 2.3–4× slower than Cook-Kim. The 27 December run proposed an exception list for such keys, which has not been built.
- On `ts100` the carry window was input-sensitive. With seed 900007 at 16M it took 57–65 ms in every round, against 23–28 ms with seed 900001 (1.43× instead of 3.39×). This is a stable property of the input, not timing noise. `ts100` lies between the 64-key and 256-key windows, near the displacement where it switches paths.
- Above about 384 places the gain disappears (27 December cliff measurements).

## Scope and validity

- **Second CPU type.** The 27 December run used a model 207 Xeon at 2.10 GHz with 260 MiB of L3. This run used a model 167 Xeon at 2.30 GHz with 504 MiB of L3 ([lscpu.txt](lscpu.txt)), with fresh seeds and a different harness. The 27 December holdout gave 2.89–4.69×; this run gave 2.63–5.21×.
- **uint32 keys only, one thread, synthetic inputs.** The carry window exists only for uint32. Real event-time traces have not been tested here; the 27 December run tested exponential arrival delays.
- **Reference set.** Rust's driftsort, ipnsort and glidesort were not repeated, because the 27 December run measured them 4× or more slower than vqsort on these inputs. IPS4o was not run: the pinned version needs TBB, which is not installed, and a stub satisfies the include of the Cook-Kim file.
- **Closest prior work (found after the run).** Chandramouli and Goldstein, "Patience is a Virtue: Revisiting Merge and Sort on Modern Processors" (SIGMOD 2014), which also introduced P3 sort, studied replacement selection for single-pass sorting of logs with bounded disorder. Replacement selection keeps a sorted window and emits its smallest key, the same principle as the carry window. The carry window is therefore a vectorized, register-resident form of replacement selection. Its novelty is the implementation, not the algorithm. A faithful replacement-selection reference must be timed before any claim of novelty. The ICDE 2018 paper "Impatience Is a Virtue: Revisiting Disorder in High-Performance Log Analytics" must also be read and compared.
- **Novelty.** Bounded-displacement sorting and SIMD merge networks are both classical (Estivill-Castro and Wood 1992; Chhugani et al. 2008; Bramas 2017; Origami, VLDB 2022). Two literature searches on 30 December found no description of a sorted window held in vector registers for bounded-displacement inputs. A short search does not prove novelty, so an expert review is needed.
- **Practical relevance.** Logs, sensor streams and event tables sorted by event time are commonly in this shape, with lateness bounded by buffering. The owner should judge whether this class is important enough under `GOAL.md`.
- **Pre-registration.** The protocol was pushed (`5b786c6`) before the harness existed. The harness, the candidate sources and the binary were hashed and pushed (`7cc4c1a`) before the holdout. The development seed (777, 1M keys) was used only to verify outputs.

## Environment

Host `cloud-xeon-avx512-2026-12-30`: 4-vCPU KVM guest, Intel Xeon @ 2.30 GHz (family 6 model 167), L2 2 MiB per core, L3 504 MiB, 15 GiB RAM. GCC 13.3.0 `-O3 -march=native -std=c++20`, pinned to CPU 2. References: highway `a3f6f68`, x86-simd-sort `6e059b1`, pdqsort `b1ef26a`, cpp-TimSort `3f5ebd0`. Build and run commands: [harness README](../../prototypes/agents/nearly-sorted-decision/README.md). Holdout started 09:04 UTC and took about 75 minutes. No other heavy work ran meanwhile.

## Next steps

1. Owner decision: under `GOAL.md` this is a major finding, so broad exploration pauses until the owner decides whether to dedicate the research to it.
2. Build the guard for far-displaced keys (exception list) and re-measure the controls.
3. Test real event-time traces and a uint64 and key-value version.
4. Get an independent review of novelty and a reproduction on a non-cloud machine.
