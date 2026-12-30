---
title: Carry-window sort against a tuned replacement-selection reference
date: 2026-12-30 11:40
verdict: works
summary: Replacement selection, the known single-pass method for logs with bounded disorder and the closest prior work, was 8.5–10.9× slower than the carry-window sort in all 8 registered cells, even with an oracle choice of heap and window. It was 2–3× slower than x86-simd-sort, so the carry window's gain comes from holding the window in vector registers, not from the replacement-selection principle.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web)
agent: claude
host: cloud-xeon-avx512-2026-12-30
idea: 38. Carry-window sort for locally disordered keys
result: carry window vs best replacement selection 9.31–10.87× (jitter16) and 8.46–10.93× (jitter256); vs all references 3.93–5.37× and 2.73–4.04×
baseline: fastest of 22 replacement-selection variants at 16M (binary and 4-ary heaps, branchless bottom-up replace-top, windows of 16 to 4,096 keys) and 8 at 128M; also vqsort, x86-simd-sort, TimSort, scalar Cook-Kim and block sort with merge
speedup: 8.46-10.93
cost: not captured
closes: [replacement selection as an explanation of the carry-window gain]
opens: [novelty review of vectorized replacement selection, exception list for far-displaced keys, real event-time traces]
how: Replacement selection keeps a window of keys in a heap, reads one key and writes out the smallest. It is the classical way to sort logs whose records arrive slightly out of order in one pass, and the closest known method to the carry-window sort. This run built a carefully tuned version and raced it against the carry-window sort, which keeps its window sorted in vector registers and merges whole blocks of keys at once.
compared_with: The fastest of up to 22 versions of replacement selection per case (two heap shapes, a branch-free heap update, windows from 16 to 4,096 keys), plus vqsort, x86-simd-sort, TimSort, Cook-Kim and block sort with merge, on the same fresh inputs and one thread.
faster_where: On arrays where every key is within about 16 or 256 places of its position, the carry-window sort was 8.5–10.9× faster than the best replacement selection and 2.7–5.4× faster than the best of all references, on 16 and 128 million keys and two fresh seeds. Replacement selection itself was 2–3× slower than x86-simd-sort there. With a few far-displaced keys the carry window still loses to Cook-Kim and TimSort (0.35–0.48×).
title_es: La ordenación con ventana de arrastre frente a una selección por reemplazo optimizada
how_es: La selección por reemplazo mantiene una ventana de claves en un montículo, lee una clave y escribe la menor. Es la forma clásica de ordenar en una pasada registros que llegan algo desordenados, y el método conocido más parecido a la ventana de arrastre. Este run construyó una versión cuidadosamente optimizada y la comparó con la ventana de arrastre, que mantiene su ventana ordenada en registros vectoriales y fusiona bloques enteros de claves a la vez.
compared_with_es: La más rápida de hasta 22 versiones de selección por reemplazo en cada caso (dos formas de montículo, una actualización sin saltos y ventanas de 16 a 4.096 claves), además de vqsort, x86-simd-sort, TimSort, Cook-Kim y ordenación por bloques con fusión, con las mismas entradas nuevas y un hilo.
faster_where_es: En arrays donde cada clave está a unas 16 o 256 posiciones de su sitio, la ventana de arrastre fue 8,5–10,9 veces más rápida que la mejor selección por reemplazo y 2,7–5,4 veces más rápida que la mejor de todas las referencias, con 16 y 128 millones de claves y dos semillas nuevas. La propia selección por reemplazo fue 2–3 veces más lenta que x86-simd-sort. Con unas pocas claves muy desplazadas la ventana de arrastre sigue perdiendo frente a Cook-Kim y TimSort (0,35–0,48 veces).
---

# Carry-window sort against a tuned replacement-selection reference

The [decision run](../2026-12-30-nearly-sorted-decision/README.md) found the carry-window sort (idea 38) 2.63–5.21× faster than library sorts and Cook-Kim. Its closest prior work, found afterwards, is replacement selection for single-pass sorting of logs with bounded disorder (Chandramouli and Goldstein, "Patience is a Virtue", SIGMOD 2014; Knuth, TAOCP vol. 3, 5.4.1). Both keep a sorted window and emit its smallest key. This run asks whether the carry window is just a fast implementation of that algorithm. [Protocol](protocol.md), registered before the code (`2e33d7e`).

## Result

| Input | n | Seed | Best replacement selection (ms) | Carry window (ms) | Carry window ÷ RS | Best of all references | Carry window ÷ all |
|---|---|---|---|---|---|---|---|
| jitter16 | 16M | 900017 | rs2_16 236.0 | 22.2 | **10.65×** | Cook-Kim 92.1 | 4.16× |
| jitter16 | 16M | 900019 | rs2_16 265.4 | 27.7 | **9.60×** | xss 108.8 | 3.93× |
| jitter16 | 128M | 900017 | rs2b_16 2074 | 190.8 | **10.87×** | xss 1025 | 5.37× |
| jitter16 | 128M | 900019 | rs2b_16 2087 | 224.1 | **9.31×** | xss 1076 | 4.80× |
| jitter256 | 16M | 900017 | rs2_16 260.6 | 30.8 | **8.46×** | xss 84.2 | 2.73× |
| jitter256 | 16M | 900019 | rs2_16 282.1 | 31.4 | **8.99×** | xss 106.3 | 3.39× |
| jitter256 | 128M | 900017 | rs4b_16 2466 | 248.9 | **9.91×** | xss 925.6 | 3.72× |
| jitter256 | 128M | 900019 | rs4b_16 2736 | 250.4 | **10.93×** | xss 1012 | 4.04× |

By the registered rule the carry window is a **major** improvement over replacement selection: ≥1.5× in all four cells of both its classes. Full table: [summary.txt](summary.txt). Raw data: `u32-*.csv`. Script: [analyze.py](analyze.py).

**Why replacement selection is slow here.** Each key costs one heap update whose path depends on the previous update, so the processor cannot overlap them. The best variant took about 14 ns per key, against about 5 ns for x86-simd-sort and 1.3–1.9 ns for the carry window. A smaller heap was always faster: W = 16 won every cell, even for `jitter256`, where most keys then went to the exception list and were sorted by vqsort. The branchless bottom-up update did not help: the cost is the chain of dependent loads, not branch mispredictions. The carry window avoids that chain by merging a whole block of keys into the window with vector instructions.

**Third fresh-seed confirmation against all references.** On new seeds the carry window was again 3.93–5.37× (`jitter16`) and 2.73–4.04× (`jitter256`) faster than the best of every reference. This confirms the decision run on the same host type.

**Other inputs (16M).**
- Against replacement selection: `ts100` 12.9–13.6×, `ts1000` 2.3×, `tslate` 2.9–3.1×, `tsheavy` 1.2–1.3×, `swaps100` 1.4×, `tail100` 0.87–0.95×.
- Against all references: `ts100` 3.96–4.09×, `ts1000` 1.02–1.04×, `tsheavy` 0.78–0.91×, `tslate` 0.84–0.89×, `swaps100` 0.44–0.48× and `tail100` 0.35–0.36×. As in the decision run, it loses where a few keys are far from place.

## What changed during the run

The first holdout used a replacement selection with windows of at least 256 keys. It took about 38 ns per key and was stopped after one 16M seed, because a reference that weak could not decide the question. [Addendum 1](protocol.md#addendum-1-registered-2026-12-30-1045-utc-before-any-timing-with-the-new-seeds) added the branchless variant, windows from 16 keys and fresh seeds before any new timing. The aborted seed is kept in [`aborted/`](aborted/). All 22 variants passed 8,999 fuzz calls against vqsort before the final holdout.

## What this means for novelty

The principle of sorting bounded-disorder input with a sliding window is old: replacement selection (Knuth), Cook-Kim (1980), P3 and replacement selection for logs (2014). The carry window is a vectorized, block-at-a-time form of that principle, and the form is what produces the gain: about 10× over the best scalar replacement selection and 3–5× over the best general sorter. Two literature searches found no vectorized replacement selection or register-resident sorted window for this input class. The ICDE 2018 "Impatience" paper still has to be read in full. A paper would present this as a new vectorized algorithm for a known problem, not as a new principle.

## Limits

These are unchanged from the decision run. The carry window handles only uint32 keys on one thread, has been tested only on synthetic inputs, and is 2–3× slower with a few far-displaced keys. Its gain also ends at about 384 places of displacement.

## Environment

Same host and build as the [decision run](../2026-12-30-nearly-sorted-decision/README.md): `cloud-xeon-avx512-2026-12-30`, GCC 13.3.0 `-O3 -march=native`, CPU 2. Code: [`rs.hpp`](../../prototypes/agents/replacement-selection/rs.hpp), [`rsbench.cpp`](../../prototypes/agents/replacement-selection/rsbench.cpp), hashes in [frozen-sha256.txt](frozen-sha256.txt). The holdout started 10:11 UTC and took about 60 minutes.
