---
title: Scoring the ordered window while writing its indices
date: 2026-11-29 23:02
verdict: promising
summary: Computing a rank-displacement score while emitting the indices reached 1.495–1.581× on the Ryzen at 16 MiB. Two Linux runners reproduced the direction of the gain at 1.228–1.272×.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 15a. Compute rank displacement from the byte permutation during output
result: Fused scoring reached 1.495–1.581× on the Ryzen and 1.228–1.272× on the two Linux runners on the primary synthetic inputs
baseline: Fastest verified reference per task and input, including an incremental AVX2 implementation that scores each row as it writes it
speedup: 1.228-1.581
how: Compute one rank-displacement score from the compact bytes while writing the complete sorted index order. Compare with reading all the indices after sorting and with an absolute-index method that also scores while it writes.
compared_with: The previous vector blend on full indices, with cached and streaming stores and with both scoring approaches.
faster_where: At 16 MiB on the Ryzen, the fused variant ran 1.495–1.581× as fast as the best reference on fresh random keys and 1.607–1.636× on the flight replays. The two synthetic Linux repeats ranged from 1.228× to 1.272× at that size.
title_es: Calcular la puntuación de una ventana mientras se escriben sus índices
how_es: Calcular cuánto se desplazan los datos respecto a su orden de llegada usando los bytes que ya están en el registro al escribir los índices completos.
compared_with_es: La actualización vectorial sobre índices completos, con ambas formas de escritura y con el cálculo separado o integrado.
faster_where_es: En el Ryzen, calcular la puntuación al escribir rindió 1,495–1,581 veces la referencia con datos nuevos y 1,607–1,636 veces en los vuelos. En las dos máquinas Linux rindió entre 1,228 y 1,272 veces a 16 MiB.
---

# Scoring the ordered window while writing its indices

Each call emits the entire stable index permutation of each
32-element window. In the consumer task it also emits one integer
per window, the sum of squared differences between ranks and arrival
positions. The byte representation can compute that statistic while
the offsets are still in a register. The strongest reference for the
fused comparison scores its full indices during output or reads
the completed matrix, whichever is faster for that case.
[Registered protocol](protocol.md) · [Source and reproduction](../../prototypes/agents/rolling-output-consumer/README.md)

## Primary comparisons

Each range covers two independent uniform inputs, 131,072 windows,
16 MiB of indices and one pinned thread. The winner in each family
was selected from cached and streaming stores for each case. The
Ryzen's streaming slot implementation cleared the 77% time limit
on both seeds in all three comparisons. Both Linux runners stayed
below 1.30× in all six comparisons at that size.

| Host | Sort only | Sort and read immediately | Write indices and score together |
|---|---:|---:|---:|
| Ryzen 7 5800X, Windows | 1.497–1.654× | 1.320–1.371× | 1.495–1.581× |
| EPYC 7763 VM, Linux | 1.216–1.233× | 1.174–1.182× | 1.228–1.238× |
| Xeon 6975P-C VM, Linux | 1.267–1.281× | 1.180–1.217× | 1.229–1.272× |

The Linux repeat ran the same matrix on a fresh runner. Both Linux
jobs used the same executable hash and GCC 13.3, while Windows
used GCC 16.1 with the same flags. The comparison with the Ryzen
changes CPU, virtualization, compiler and OS together.
[Linux run 1](https://github.com/MaterIA-Lab/op-supersort/actions/runs/46321242787) · [Linux run 2](https://github.com/MaterIA-Lab/op-supersort/actions/runs/46321543240)

## Flight-duration replays

Both previously evaluated BTS segments were replayed on Windows.
The separate scan advantage fell to 1.284–1.293×. Computing the
score while emitting the indices was 1.865–1.866× as fast as the
compact sort followed by a scan. It also beat the fastest reference
for the same two outputs on every paired repetition. The reported
ratio divides the two method medians. [Input hashes](windows/metadata.json) · [Archived flight selection](../2026-11-29-rolling-slot-state/holdout-inputs.json)

| Flight segment start | Compact sort and scan, ms | Compact fused, ms | Best reference with scores, ms | Fused speedup versus reference |
|---|---:|---:|---:|---:|
| 131135 | 1.902 | 1.019 | 1.638 | 1.607× |
| 262270 | 1.864 | 0.999 | 1.635 | 1.636× |

## Size and store controls

At 128 KiB, the fused ratio ranged from 1.083–1.167× on the Ryzen,
1.034–1.133× on the EPYC and 1.320–1.382× on the Xeon. At 64 MiB
it was 1.433–1.500×, 1.233–1.234× and 1.231–1.241×, respectively.
On the Ryzen the candidate's 128 KiB sort and scan paths favored
cached output. At 16 MiB the fused slot method favored streaming
output on all three hosts. The Linux separate scans favored cached output
on three of four primary inputs. The full matrix and samples are
available for each host. [Windows](windows/raw.csv.gz) · [EPYC](linux-1/raw.csv.gz) · [Xeon](linux-2/raw.csv.gz)

## Verification and accounting

- The three runs verified all 1,680 measured calls and 480 warm-ups.
  Each build passed 420 fixtures. The stable-sort oracle checked all
  indices and computed each score with the squared-difference
  formula. The timed call includes all outputs and the store fence.
  [Windows verification](windows/verification.txt) · [EPYC verification](linux-1/verification.txt) · [Xeon verification](linux-2/verification.txt)
- The output holds up to 64 MiB of indices and 2 MiB of scores.
  The largest input is slightly over 2 MiB. The expected indices
  and scores occupy separate buffers outside the timer. Input and
  output cache lines are explicitly flushed before each call.
  [Windows build](windows/metadata.json) · [EPYC build](linux-1/metadata.json) · [Xeon build](linux-2/metadata.json)
- This used one local measurement and two standard public GitHub
  runner jobs. External paid compute spend was zero. Model tokens
  and session cost were uncaptured. [Archived workflow](linux-workflow.yml)
