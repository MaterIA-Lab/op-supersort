---
title: Testing Windows write tracking for sparse record payloads
date: 2026-11-30 17:16
verdict: failed
summary: Windows write watch identified all written pages and skipped about 83% of tail checks on sparse edits. The full write-and-sort epoch reached 0.410-0.456× against the best reference because first tracked stores were expensive.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 17. Use a write epoch to bound exact payload classification
result: 0.410-0.456× on four sparse 32 and 128 MiB cases
baseline: Fastest raw-pointer writer and stable in-place sorter per case, including ordinary memory with full template checks and read-only page tracking
closes: [Windows write-watch allocation for the registered sparse record epoch]
speedup: 0.410-0.456
how: Initialize each record with common payload lines, then let a caller edit the array. Ask Windows for the pages written by that caller. Compare actual tail bytes only on those pages before returning the complete stable order.
compared_with: Full template checks on ordinary memory, page protection that records the first write, and a separately reported writer that logs its own touched pages.
faster_where: In four sparse cases on the Ryzen, write watch selected about 17% of the tail lines for inspection and ran at 0.410-0.456× of the fastest same-contract reference. A separate 128 MiB probe took 23.512 ms for the first tracked stores and 0.435 ms for later stores.
title_es: Seguimiento de escrituras de Windows para ordenar registros repetidos
how_es: Inicializar los registros con fragmentos comunes y dejar que el escritor los modifique. Consultar qué páginas recibieron escrituras y comprobar solo sus fragmentos antes de devolver el orden estable completo.
compared_with_es: Comprobación completa en memoria ordinaria, protección de páginas que registra la primera escritura y un escritor que anota las páginas que modifica.
faster_where_es: En cuatro casos sintéticos de 32 y 128 MiB, el seguimiento de Windows seleccionó cerca del 17% de los fragmentos para comprobar y rindió entre 0,410 y 0,456 veces la mejor referencia. En la prueba aislada de 128 MiB, la primera escritura en cada página sumó 23,512 ms frente a 0,435 ms cuando las páginas ya estaban marcadas.
---

# Testing Windows write tracking for sparse record payloads

The sorter correctly limited tail checks to written pages and
returned the exact stable order. The full epoch ran at
**0.410–0.456×** of the fastest equivalent method on the four
development inputs. Neither store mode met the development gate.
[Registered protocol](protocol.md) · [Implementation and reproduction](../../prototypes/agents/write-watch-payload/README.md)

## Write and sort results

Every method begins with the same pre-touched array. A callback
writes a replacement to each tail line with independent probability
1/256. All methods sort by unsigned key at the original address.
Time includes tracking setup, the writer, page collection, exact
classification, tag sorting and materialization. Timings are
medians of five measured calls.

| Array | Seed | Pages written | Tail lines selected | Write watch, ms | Best raw-pointer reference, ms | Ratio | Logged writer, ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| 32 MiB | 1813063 | 1,411 / 8,192 | 17.22% | 12.568 | 5.151 | 0.410× | 5.135 |
| 32 MiB | 1930919 | 1,415 / 8,192 | 17.27% | 11.653 | 5.022 | 0.431× | 4.444 |
| 128 MiB | 1813063 | 5,710 / 32,768 | 17.43% | 48.403 | 21.360 | 0.441× | 20.433 |
| 128 MiB | 1930919 | 5,564 / 32,768 | 16.98% | 49.188 | 22.414 | 0.456× | 22.514 |

The fastest equivalent reference inspected all tail bytes in
ordinary memory and moved only exact exceptions. It used sparse
inverse scatter on three cases and sparse gather on one. The
page-protection reference took 18.062–20.994 ms at 32 MiB and
74.909–80.104 ms at 128 MiB. When the writer can log pages itself,
the speed relative to the full inspection reference was
0.996–1.130× on these cases and 1.208× when the writer made no edits.

At 128 MiB, selective inspection on tracked memory took
7.950–8.548 ms, and the full inspection references took
8.746–9.711 ms in their corresponding cases. The tracked output
stage took 28.182–28.809 ms. The ordinary output stage took
6.963–7.192 ms. With a callback that wrote one header per page in
addition to sparse tail edits, the tracked writer took 26.133 ms
and the tracked output stage took 6.426 ms. With a no-op callback,
the tracked output stage took 31.545 ms. These controls associate
the overhead with whether pages were already written before
materializing the sorted result.

## First tracked stores

The independent probe starts with committed and pre-touched pages.
It writes one word per page after flushing the relevant cache lines.
The tracked first-store pass follows a reset. The later-store pass
also follows a reset and a complete marking pass before timing.
The timed code is the same store loop and fence.
[Diagnostic protocol](fault-protocol.md) · [Raw probe](fault-probe.csv) · [Probe metadata](fault-probe-metadata.json)

| Region | Ordinary, ms | First tracked store, ms | Later tracked store, ms |
|---|---:|---:|---:|
| 32 MiB, 8,192 pages | 0.0955 | 4.9120 | 0.1263 |
| 128 MiB, 32,768 pages | 0.4089 | 23.5123 | 0.4351 |

The original overhead reproduced in the first tracked store pass.
The process page-fault counter had a median delta of zero for
each method and size. Across all 36 calls it recorded at most
two. The measurements locate the cost at the first tracked
write on this host and leave the kernel mechanism unresolved.
[Counter definition](https://learn.microsoft.com/en-us/windows/win32/psapi/process-memory-usage-information)

## Mechanism, verification and scope

- After an exclusive callback ends, a page absent from the
  write list still holds the initial template bytes in all its
  tail lines. A flagged page needs exact comparisons because
  any write can flag it, including a header write or a value
  that was later restored. Dirty-page rescanning has prior
  use in conservative garbage collection. [Win32 GetWriteWatch](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-getwritewatch) · [Conservative GC](https://hboehm.info/gc/gcdescr.html)
- The sorter verified every output byte in all 360 measured
  calls and 72 warm-ups, plus 300 guarded fixture calls.
  Every recorded page set matched the callback's actual
  writes in the main matrix. The independent probe verified
  all stored words in 30 measured calls and six warm-ups.
- Windows 11 build 26300, Ryzen 7 5800X, GCC 16.1.0, an
  exclusive thread pinned to logical CPU 8 and 4 KiB pages.
  Highway VQSort is revision
  `a3f6f68fcc368e5e3025ca25805eabda9d8a456f`.
- The caller supplies the initialized template state, and
  all methods receive reusable, pre-touched buffers. The
  page bitmap uses one byte per page and the write-watch
  query uses one pointer slot per page. The benchmark also
  provisions the previous sort's reusable scratch. Results
  cover this synthetic epoch and machine. External compute
  spend was zero. Model tokens and session cost were uncaptured.

[Raw sort timings](raw.csv.gz) · [Build metadata](metadata.json) · [Fixture log](verification.txt)
