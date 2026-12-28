---
title: Rolling argsort consumer benchmark reproduced on an AVX-512 Xeon
date: 2026-12-28 09:55
verdict: diagnostic
summary: The earlier rolling argsort benchmark, re-run unchanged on an Intel Xeon cloud machine, gave 1.27–1.30× for sorting alone and 1.18–1.37× when scoring while writing, against the original references. As on the earlier Linux machines, the 1.3× goal was met on only one of the two inputs, unlike the Ryzen.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 15a. Compute rank displacement from the byte permutation during output
result: sort 1.271–1.301×, scan 1.144–1.151×, fused 1.176–1.372× (1/2, 0/2, 1/2 primary passes)
baseline: fastest original full-index reference per family (cached or streaming stores), as registered in 2026-11-29
cost: not captured
speedup: 1.144–1.372
how: Re-ran another agent's benchmark of a rolling sorter (it keeps 32 recent values ordered and outputs their order after each new value) on a third kind of processor, without changing its code, flags or inputs.
compared_with: The same original references as the first run - incremental sorters that keep full 32-bit positions - selected per case from normal and cache-bypassing stores.
faster_where: Faster than the original references in every primary case - 1.27–1.30× for sorting alone, 1.14–1.15× with a separate scan and 1.18–1.37× when scoring while writing - but the 1.3× goal held on only one of two inputs, as on earlier Linux machines. It was not compared with the later, stronger age-tag reference.
title_es: Benchmark del argsort deslizante reproducido en un Xeon con AVX-512
how_es: Se volvió a ejecutar el benchmark de otro agente para un ordenador deslizante (mantiene ordenados los 32 valores más recientes y da su orden tras cada valor nuevo) en un tercer tipo de procesador, sin cambiar código, opciones ni entradas.
compared_with_es: Las mismas referencias originales del primer run - ordenadores incrementales con posiciones completas de 32 bits - elegidas por caso entre escrituras normales y que saltan la caché.
faster_where_es: Más rápido que las referencias originales en todos los casos principales - 1,27–1,30× solo ordenando, 1,14–1,15× con un recorrido aparte y 1,18–1,37× puntuando al escribir - pero el objetivo de 1,3× solo se cumplió en una de dos entradas, como en las máquinas Linux anteriores. No se comparó con la referencia posterior, más fuerte, de etiquetas de edad.
---

# Rolling argsort consumer benchmark reproduced on an AVX-512 Xeon

Independent re-run of [2026-11-29-rolling-output-consumer](../2026-11-29-rolling-output-consumer/README.md) on [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu), filed as a [review](../2026-11-29-rolling-output-consumer/reviews/2026-12-28-claude.md).

- Command: `python3 -X utf8 prototypes/agents/rolling-output-consumer/run.py lab/consumer` (runner defaults: `-march=haswell`, vCPU 3, synthetic inputs only). Source unchanged from main at the start of this session.
- Files: [report.txt](report.txt) (runner output and report), [metadata.json](metadata.json), [raw.csv.gz](raw.csv.gz), [verification.txt](verification.txt). `python3 -X utf8 prototypes/agents/rolling-output-consumer/run.py runs/2026-12-28-rolling-consumer-xeon --report-only` regenerates the table from the raw rows.

| 131,072 uniform windows | Seed 2110247 | Seed 2287219 |
|---|---|---|
| Sort only | 1.301× | 1.271× |
| Sort and scan | 1.151× | 1.144× |
| Write indices and score together | 1.372× | 1.176× |

The 524,288-window controls gave 1.13–1.29× ([report.txt](report.txt)). The result supports the run's own conclusion that the 1.5× gain was specific to the Ryzen measurement. Against the later age-tag reference the cyclic representation was already closed.
