---
title: Shared-order rolling argsort against faster incremental updates
date: 2026-11-29 20:38
verdict: failed
summary: Sorting shared keys once fell to 0.835–0.876× of the fastest reference on the four main 32-element comparisons. The new incremental reference shifts only indices using vector instructions and won all 16 comparisons.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 14a. Filter a shared sorted union for complete rolling argsorts
result: 0.835–0.876× on four primary comparisons at width 32
baseline: Fastest median of ten verified references, including four index-only incremental variants
speedup: 0.835-0.876
closes: [shared-order packing as a speedup for the registered rolling argsort]
how: Sort the data shared by nearby windows once and select the indices that belong to each window from that order.
compared_with: The earlier rolling methods and new incremental methods that move only the indices. The fastest new variant uses CPU vector instructions to move several indices at once and write each full window.
faster_where: The shared sort reached 0.835–0.876× of the fastest reference on fresh random data and actual flight durations at width 32. The improved incremental reference ran 1.799–1.897× as fast as the prior incremental methods in those four cases.
title_es: Ordenación de ventanas compartidas frente a una actualización incremental más rápida
how_es: Ordenar una vez los datos compartidos por ventanas cercanas y seleccionar de ese orden los índices de cada ventana.
compared_with_es: Los métodos anteriores y varias actualizaciones que mueven solo los índices. La más rápida usa instrucciones vectoriales para mover varios índices juntos y escribir la ventana completa.
faster_where_es: Con ventanas de 32 elementos, la ordenación compartida rindió entre 0,835 y 0,876 veces la referencia más rápida en datos aleatorios nuevos y duraciones reales de vuelos. La actualización mejorada rindió entre 1,799 y 1,897 veces los métodos incrementales anteriores en esos cuatro casos.
---

# Shared-order rolling argsort against faster incremental updates

**Decision. Close the frozen shared-order candidate under the
registered contract.** It fell below the target on both fresh uniform
inputs and both flight duration series at width 32. The width-64 and
tie-heavy controls led to the same decision. The condition for a repeat
was unmet.
[Registered protocol](protocol.md) · [Implementation](../../prototypes/agents/rolling-window-validation/README.md)

## Primary timings

Every median is for 131,072 overlapping windows of 32 elements with
full, stable index output. Each measured call includes initialization,
sorting, materialization and any store fence. The best of ten references
is the new vector blend with streaming stores in all four cases.

| Data and input | Previous best reference, ms | Shared order, ms | New best reference, ms | Previous / shared | New / shared |
|---|---:|---:|---:|---:|---:|
| Uniform, seed 273289 | 2.982 | 1.985 | 1.657 | 1.502× | 0.835× |
| Uniform, seed 417841 | 3.040 | 1.879 | 1.632 | 1.617× | 0.868× |
| Actual flight minutes, start 0 | 3.253 | 1.957 | 1.714 | 1.662× | 0.876× |
| Actual flight minutes, start 393405 | 3.130 | 1.917 | 1.663 | 1.632× | 0.867× |

At width 32 the candidate reached 0.792–0.808× on the two 16-key
inputs and 0.802–0.894× on the two flight duration difference inputs.
At width 64 it reached 0.502–0.682× over all eight cases. The vector
blend led with streaming stores in 15 cases and with cached stores in
one. [Raw samples](initial.csv.gz)

## What the stronger reference changed

The previous incremental implementation kept sorted keys and indices.
The new reference keeps the indices in order and compares the new key
with the contiguous input window to find the insertion rank. Each
vector operation chooses indices from the old order or from its
adjacent positions and inserts the incoming index. This combines the
shift and the final output in one traversal of the index array.

Simply keeping indices and shifting them with `memmove` took
2.754–2.824 ms at width 32. The vector blend ran at 1.643–1.692×
the speed of the best index-only `memmove` variant across all eight
width-32 cases. It ran at 1.799–1.897× the speed of the strongest
older incremental method on the four primary cases. The improvement
over the prior shared-order implementation itself was 1.141–1.198× on
those four cases. These are full-call comparisons of the two index
movement implementations. They leave instruction and memory costs
unpartitioned. [Reproduce the comparisons](../../prototypes/agents/rolling-window-validation/README.md)

## Real data and verification

- Two non-overlapping segments took 131,135 rows each from 525,370
  complete BTS flight records. The rows are sorted by reported local
  scheduled departure bucket, with CSV order as the tie breaker. The
  two segments contain 558 and 557 distinct actual durations, with a
  median replacement movement of nine ranks for 32-element windows.
  Times across airports are reported local clocks. The experiment
  covers a schedule-table analysis on one public archive and one CPU.
  [BTS fields](https://www.transtats.bts.gov/DL_SelectFields.aspx?QO_fu146_anzr=&gnoyr_VQ=FGJ) · [Input hashes and geometry](input-metadata.json)
- All 1,232 measured calls and 352 warm-ups matched complete
  per-window `std::stable_sort` outputs. The binary passed 1,000
  fixture calls, including ties, unsigned key boundaries, partial
  tiles and shifts in both directions. [Verification](verification.txt)
- One logical thread on AMD Ryzen 7 5800X, Windows 11 build 26300,
  and GCC 16.1.0 with `-O3 -march=znver3`. The candidate source
  matched the archived hash. All methods use the same pinned Highway
  revision for VQSort. [Build, dates and hashes](initial-metadata.json)
- Each case reads about 512 KiB of keys and writes 16 or 32 MiB of
  indices. The vector blend's declared row buffers and initial tags
  occupy 640 or 1,152 bytes on the stack, excluding library scratch
  and bookkeeping. The shared-order implementation uses an 8 KiB
  shuffle lookup. The output allocation, independent oracle, cache
  flush and verification are outside the timer.
- External paid compute spend was zero. Model tokens, reasoning
  setting and session cost were uncaptured.
