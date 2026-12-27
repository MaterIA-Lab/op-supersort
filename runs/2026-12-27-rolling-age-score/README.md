---
title: Compact age tags can score the window while writing it too
date: 2026-12-27 09:50
verdict: failed
summary: The promising 15a result, scoring each rolling window while writing its indices, does not hold up against a matched reference. Compact age tags hold the same 32 offset bytes and computed the same score in their emit step. With them the cyclic-slot method ran at 0.909–0.974× of the reference on three 16 MiB inputs. Its lead over the older full-index blend reproduced on a third host at 1.26–1.32×.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-linux-x86-avx512
idea: 15a. Compute rank displacement from the byte permutation during output
result: fused cyclic slots 0.909–0.974× against fused age tags on three 131,072-window inputs
baseline: fastest verified fused age-tag variant (two age schedules, cached and streaming stores)
closes: [fused rank-displacement scoring as a cyclic-slot advantage]
cost: not captured
speedup: 0.909-0.974
how: The earlier candidate keeps each sorted 32-key window as 32 small byte offsets and computes a score from them while writing the indices. The same bytes also exist in the simpler age-tag method, so this run adds the same score calculation to age tags and races the two.
compared_with: Compact age tags with the identical fused score, in both age-update schedules and with cached and streaming stores, plus the 12 methods of the original benchmark.
faster_where: The cyclic-slot method was slower than age tags in all three 16 MiB inputs (0.909–0.974×) and at 64 MiB (0.948×). It still beat the older full-index blend by 1.26–1.32× at 16 MiB, as on the earlier Linux runners.
title_es: Las etiquetas de edad compactas también pueden puntuar la ventana al escribirla
how_es: El candidato anterior guarda cada ventana ordenada de 32 claves como 32 bytes y calcula una puntuación con ellos mientras escribe los índices. Esos mismos bytes existen en el método más simple de etiquetas de edad, así que esta ejecución añade el mismo cálculo a las etiquetas de edad y compara ambos.
compared_with_es: Etiquetas de edad compactas con la misma puntuación integrada, en los dos esquemas de envejecimiento y con escritura normal y en streaming, más los 12 métodos de la prueba original.
faster_where_es: El método de ranuras cíclicas fue más lento que las etiquetas de edad en las tres entradas de 16 MiB (0,909–0,974×) y a 64 MiB (0,948×). Siguió superando a la mezcla anterior sobre índices completos por 1,26–1,32× a 16 MiB, como en las máquinas Linux anteriores.
---

# Compact age tags can score the window while writing it too

[Protocol](protocol.md), registered before the age-tag scoring was written. Source: [`prototypes/agents/rolling-age-score/bench.cpp`](../../prototypes/agents/rolling-age-score/bench.cpp). It is the [consumer benchmark](../../prototypes/agents/rolling-output-consumer/bench.cpp) unchanged, plus age-tag methods whose update kernel is copied verbatim from the [slot audit](../../prototypes/agents/rolling-slot-audit/bench.cpp). The score is `rank_twice_squares − 2·dot(ranks, offsets)` with `maddubs`/`madd`, the same instructions the fused slot method uses. Flags and archived source hashes are identical to the consumer run. Fixtures verified 840 calls on all 24 methods ([`verification.txt`](verification.txt)), and every timed call was verified against the oracle.

## Results (`cloud-linux-x86-avx512`, CPU 3, medians of 7 rounds after 2 warm-ups, ms)

For each family, the faster store variant and the faster age schedule are shown.

| Windows | Seed | Fused slots | Fused age tags | Slots speedup over age | Fused blend | Slots over blend |
|---|---|---|---|---|---|---|
| 131,072 | 2110247 | 2.035 (stream) | **1.849** (before, stream) | 0.909× | 2.596 | 1.276× |
| 131,072 | 2287219 | 2.057 (stream) | **2.004** (before, stream) | 0.974× | 2.587 | 1.258× |
| 131,072 | 524287 (fresh) | 1.898 (stream) | **1.758** (before, stream) | 0.926× | 2.506 | 1.320× |
| 524,288 | 2110247 | 8.070 (stream) | **7.646** (before, stream) | 0.948× | 10.448 | 1.295× |
| 1,024 | 2110247 | 0.014 | 0.015 | 1.02× | 0.026 | 1.80× |

The two other tasks at 131,072 windows, as slots speedup over age tags:
- Sort only: 1.199×, 0.966× and 1.018×. The first value comes from a fast slot median (1.505 ms against 1.67–1.87 on the other inputs). The audit found 0.971–1.048× on the Ryzen.
- Sort then scan: 1.039×, 1.045× and 1.016×.

All medians are in [`summary.txt`](summary.txt), and the raw rows are in [`raw/`](raw/).

## What it means

- **15a is not an advantage of cyclic slots.** The fused score needs only the window's 32 offsets in rank order. Compact age tags keep exactly those bytes, so they fuse the score at the same cost, and their emit step does not need the phase subtraction the cyclic slots use. In every primary input the age-tag variant won the fused task.
- **The cross-family result reproduces on a third host.** Against the older full-index blend, fused slots reached 1.258–1.320× at 16 MiB. That falls in the Linux range of the original run (1.228–1.272×) and below the Ryzen's 1.495–1.581×. The Ryzen-only clearance of 1.3× is still not reproduced off the Ryzen.
- With the audit, this closes the cyclic-slot line on both its output tasks. The reference to beat for any rolling argsort with byte statistics is compact age tags with the statistic fused into the emit step.

## Limitations

- One host (an AVX-512 Xeon VM running AVX2 code). The matched comparison has not been run on the Ryzen, where the original 1.5× was measured. The audit's Ryzen result for plain output (0.971–1.048×) makes a different outcome there unlikely, but it is not measured.
- Flight-duration replays were not run, because the fixtures are not on this host.

## Reproduce

```sh
python3 - <<'EOF'   # extract the frozen reference exactly as rolling-output-consumer/run.py does
from pathlib import Path
s = Path('prototypes/agents/rolling-window-validation/bench.cpp').read_text()
a = s.index("template <std::size_t Width>\nPositions index_positions")
b = s.index("template <std::size_t Width>\nconstexpr std::array validation_methods")
Path('lab/agescore/index-reference.inc').write_text(s[a:b])
EOF
g++ -O3 -march=haswell -mclflushopt -std=c++20 -DNDEBUG -I lab/agescore prototypes/agents/rolling-age-score/bench.cpp -o lab/agescore/bench
lab/agescore/bench --verify
lab/agescore/bench 131072 2110247 3 > raw-131072-2110247.csv
```
