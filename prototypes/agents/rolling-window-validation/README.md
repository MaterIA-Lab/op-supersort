# Rolling window validation

This prototype returns every input index in the sorted order of each
stride-one window. The driver includes the unmodified implementation
from the previous experiment. It adds a way to maintain just the
sorted indices when a window slides. SIMD comparisons find the
expired index in the previous order and count how many new-window
keys precede the newest key. Equal keys retain source order.

The two incremental implementations shift the affected interval with
`memmove` or blend an adjacent index into each affected vector lane.
The blend writes the next index row and the final output together. Both
support ordinary and streaming stores. The shared-order candidate uses
the archived `union_pack` implementation and its pinned source hash.
[Protocol](../../../runs/2026-11-29-rolling-window-validation/protocol.md) · [Results](../../../runs/2026-11-29-rolling-window-validation/README.md)

## Reproduce

Use Windows, a CPU with AVX2 and CLFLUSHOPT, GCC 16.1, and Python 3.11
or later. Prepare the pinned Highway checkout and verified January
observations file using the prior experiment's instructions.
[Highway setup](../record-permutation/README.md) · [BTS extraction](../key-correction-decision/README.md)

```powershell
python -X utf8 prototypes/agents/rolling-window-validation/run.py lab/rolling-window-validation --highway lab/supersort-original/vendor/highway --observations lab/2026-11-24/key-correction-decision/january-observations.bin --cpu 8
python -X utf8 prototypes/agents/rolling-window-validation/run.py runs/2026-11-29-rolling-window-validation --report-only
```

The runner uses a new working directory, verifies the source dataset
hash, saves the generated key series locally and checks every output.
The reporting command recomputes the pairings and medians from the
archived samples without rebuilding or retiming.
