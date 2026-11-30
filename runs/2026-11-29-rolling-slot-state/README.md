---
title: Updating the sorted window in one vector of cyclic slots
date: 2026-11-29 22:37
verdict: promising
summary: Cyclic byte slots ran 1.495–1.617× as fast as the original full-index reference on four inputs. The follow-up audit missed 1.30× against compact age tags on every input.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 15. Keep the sorted window as reusable byte-sized slots
result: 1.495–1.617× on four width-32 holdouts against the original full-index reference
baseline: Fastest verified median of seven references, the index-only vector blend with streaming stores in every case
opens: [reusable width-32 AVX2 rolling argsort]
speedup: 1.495-1.617
how: Give the arriving sample the one-byte slot of the sample that leaves. Move that slot to its new place in the sorted order, then expand the slots into full input indices when writing the window.
compared_with: Seven methods that write the same complete, stable output. The strongest one maintains and moves the absolute indices using AVX2 and writes with streaming stores.
faster_where: For 131,072 windows of 32 keys, cyclic slots reached 1.495–1.617× against the original full-index reference. The age-tag audit reproduced the comparison and reached a maximum of 1.048× against age tags on its four primary inputs.
title_es: Actualizar el orden de la ventana con posiciones de un byte
how_es: El dato que entra reutiliza la posición de un byte del dato que sale. Se mueve esa posición a su nuevo lugar en el orden y se reconstruyen los índices completos al escribir la ventana.
compared_with_es: Siete métodos que escriben la misma salida completa y estable. El más rápido actualiza los índices completos con AVX2 y usa escrituras que evitan cargar la salida en caché.
faster_where_es: En 131.072 ventanas de 32 claves alcanzó 1,495–1,617 veces la velocidad de la referencia original de índices completos. La auditoría posterior reprodujo esa comparación y llegó a un máximo de 1,048 veces frente a las etiquetas de edad en sus cuatro pruebas principales.
---

# Updating the sorted window in one vector of cyclic slots

**Revalidation, 2026-11-30.** The stronger comparison against compact
AVX2 age tags put the cyclic implementation at 0.971–1.048× on four
fresh primary inputs. It passed the independent correctness checks.
This result closes the 1.30× claim under the project rules. [Audit](../2026-11-30-rolling-slot-audit/README.md)

The original streaming byte-slot variant took at most 77% of the
best full-index reference time in both development comparisons and
all four width-32 holdouts. The two real series also cleared 1.50×
against that reference. The reusable C++20 header reproduced that
comparison on the same two real series.
[Registered protocol](protocol.md) · [Prototype](../../prototypes/humans/rolling-slot-argsort/README.md)

## Primary timings

Each row covers every index of 131,072 overlapping windows, for
16 MiB of output. Timings are full-call medians from seven samples
after two warm-ups. The best previous reference was the index-only
AVX2 blend with streaming stores in every case. The same stable
order of all indices is required from both implementations.

| Stage and data | Seed or start row | Best reference, ms | Byte slots, ms | Speedup |
|---|---:|---:|---:|---:|
| Development, uniform | 621137 | 1.659 | 0.999 | 1.661× |
| Development, uniform | 932791 | 1.625 | 1.022 | 1.590× |
| Holdout, uniform | 1472113 | 1.660 | 1.111 | 1.495× |
| Holdout, uniform | 1847901 | 1.648 | 1.044 | 1.578× |
| Holdout, actual flight minutes | 131135 | 1.631 | 1.075 | 1.517× |
| Holdout, actual flight minutes | 262270 | 1.630 | 1.008 | 1.617× |

The real datasets use 131,103 rows each from a verified January 2024
BTS archive. Each sampled range is disjoint from the other range and
from the earlier rolling validation. Rows are ordered by reported
local scheduled departure time with ties in original file order.
This models a schedule table combining different local clocks.
[Input hashes](holdout-inputs.json) · [BTS elapsed-time fields](https://www.transtats.bts.gov/DL_SelectFields.aspx?QO_fu146_anzr=&gnoyr_VQ=FGJ)

## Controls and limits

With 16 possible keys, the 32-element streaming variant reached
1.625–1.660×. The width-64 variant used two 32-byte state vectors
and reached 1.175–1.359× on uniform inputs and 1.213–1.226× on the
16-key inputs. Only one of the two width-64 uniform cases cleared
the 77% limit. Cached stores for byte slots reached the target in
one of four width-32 holdouts.

The prepared-rank replay still reconstructs and emits every absolute
index. Its best holdout time was 1.000–1.057 ms, close to the full
variant's 1.008–1.111 ms. The full variant even led replay in some
comparisons. These are separate verified calls. Reading a prepared
rank byte changes the input loads and instruction schedule, so the
timings do not isolate the cost of finding the arriving rank.
[Development samples](development.csv.gz) · [Holdout samples](holdout.csv.gz)

The direct mechanism is to store each index modulo the width and
reuse the departing slot for the arrival. The returned index is
the window start plus the slot's distance from that start, modulo
the width. This keeps the order itself in one AVX2 register at
width 32 and leaves the widest data at the input and output. It
differs from running order sorters that maintain full sorted entries
and FIFO rank machines that update a rank per sample. The literature
review is scoped to the cited closest work. The measurements cover
one CPU, one thread, and the declared complete output format.
[Prior-work comparison](../../notes/ideas.md#15-keep-the-sorted-window-as-reusable-byte-sized-slots)

## Standalone header

The public API initializes the first window with the standard
library, checks lengths and overlapping buffers, and uses streaming
stores for aligned output. The timed public calls include those checks.
The same two real series were reused for this packaging check.

| Flight start row | Best reference, ms | Public API, ms | Speedup |
|---|---:|---:|---:|
| 131135 | 1.649 | 1.007 | 1.637× |
| 262270 | 1.645 | 1.036 | 1.588× |

The Windows build exposed a misaligned vector return in the standalone
version. The header now writes the vector through an explicitly aligned
reference. The corrected example ran at `-O0` and `-O3`. Both output
alignment paths passed the fixture suite and the two real inputs. The
unaligned path was verified for correctness and the throughput figures
here use 32-byte-aligned output. [Library samples](library-check.csv) · [Library verification](library-verification.txt) · [Build metadata](library-check-metadata.json)

## Verification and accounting

- All 924 measured calls and 264 warm-ups in the candidate screen
  matched a separate stable sort of every window. The executable
  also passed 1,320 fixture calls. The library check added 28 measured
  calls, eight warm-ups, two untimed unaligned real-data calls,
  110 fixture calls and three invalid-input checks. [Benchmark verification](verification.txt)
- AMD Ryzen 7 5800X, Windows 11 build 26300, one thread pinned to
  logical CPU 8, GCC 16.1.0 and pinned Highway VQSort. The full call
  includes initialization, rank calculation, reconstruction, output
  writes and fence. The buffer setup, cache flushes and oracle are
  outside timing. [Development build](development-metadata.json) · [Holdout build](holdout-metadata.json)
- The index permutation itself occupies 32 or 64 bytes. The first
  sort uses 256 or 512 bytes of tags and a byte copy of the permutation.
  The input occupies about 512 KiB and the output 16 or 32 MiB.
  The diagnostic additionally reads a 128 KiB array of prepared ranks.
  The standalone header allocates no heap memory. External paid compute
  spend was zero. Model tokens, reasoning setting and session cost
  were uncaptured.
