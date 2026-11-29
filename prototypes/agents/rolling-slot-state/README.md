# Cyclic slot state benchmark

Each active index has a slot determined by its low bits. When the
input advances by one key, the incoming and expiring keys differ by
exactly the width and occupy the same slot. A vector comparison finds
the expired slot in sorted order. The arriving rank comes from the
keys in the new window. AVX2 moves the slot across that rank interval.
Before each row is written, subtract the window phase in byte lanes,
wrap within the width, widen, and add the window start.

The driver reuses pinned reference source from both earlier rolling
experiments. Its benchmark compares cached and non-temporal output.
The prepared-rank diagnostic also writes the complete indices.
[Protocol](../../../runs/2026-11-29-rolling-slot-state/protocol.md) · [Evidence](../../../runs/2026-11-29-rolling-slot-state/README.md)

## Reproduce

Use Windows, GCC 16.1, Python 3.11 or later, and an x86-64 CPU with
AVX2 and CLFLUSHOPT. Prepare the same pinned Highway checkout and
January BTS observations used by the archived experiments.
[Highway setup](../record-permutation/README.md) · [BTS extraction](../key-correction-decision/README.md)

```powershell
$work = 'lab/rolling-slot-state'
$highway = 'lab/supersort-original/vendor/highway'
$observations = 'lab/2026-11-24/key-correction-decision/january-observations.bin'
python -X utf8 prototypes/agents/rolling-slot-state/run.py $work --highway $highway --observations $observations --cpu 8
python -X utf8 prototypes/agents/rolling-slot-state/run.py runs/2026-11-29-rolling-slot-state --report-only
```

The runner leaves a generated `index-reference.inc` and the real
holdout files in the work directory. Use those inputs to check the
[standalone header](../../humans/rolling-slot-argsort/README.md).

```powershell
g++ -O3 -march=znver3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic -I $work -isystem $highway `
    prototypes/agents/rolling-slot-state/library-check.cpp "$highway/hwy/abort.cc" -o "$work/library-check.exe"
& "$work/library-check.exe" --verify
& "$work/library-check.exe" 8 "$work/flight_duration-131135.bin" "$work/flight_duration-262270.bin"
```
