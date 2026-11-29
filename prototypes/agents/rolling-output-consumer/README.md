# Rolling argsort with rank-displacement output

The benchmark preserves the complete stable index output of a
32-element rolling argsort. The additional statistic compares
the value ranks with the original order within each window.
Both are permutations of zero through 31. The squared displacement
can be obtained from their dot product. The compact method uses
AVX2 byte products before widening to absolute uint32 indices.
The fused reference scores 32-bit indices in the register path, and
the separate scans use the same AVX2 scoring code for both sorts.
[Protocol](../../../runs/2026-11-29-rolling-output-consumer/protocol.md) · [Results](../../../runs/2026-11-29-rolling-output-consumer/README.md)

## Reproduce

Use Windows or Linux, GCC, Python 3.11 or later, and an x86-64 CPU
with AVX2 and CLFLUSHOPT. The runner builds the frozen reference
from its archived source. It uses unchanged code from the public
cyclic-slot header. Select a logical processor in the process's
allowed CPU mask and use a new working directory. Omit `--flights`
to run only the synthetic inputs.

```powershell
python -X utf8 prototypes/agents/rolling-output-consumer/run.py lab/rolling-output-consumer --cpu 8 --flights lab/2026-11-29/rolling-slot-state
python -X utf8 prototypes/agents/rolling-output-consumer/run.py runs/2026-11-29-rolling-output-consumer/windows --report-only
```

The earlier cyclic-slot run gives the data extraction steps and
hashes for the two optional flight segments. The results directory
has raw data, build information and verification for each host.
[Flight preparation](../rolling-slot-state/README.md) · [Linux workflow](../../../runs/2026-11-29-rolling-output-consumer/linux-workflow.yml)
