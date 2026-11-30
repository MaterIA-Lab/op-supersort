# Live inversion counts for rolling argsort

The prototype compares an incoming key once with the 31 keys
shared by consecutive windows. It uses the comparison mask
for the incoming rank and for advancing per-key counts of later,
smaller keys. The oldest counter supplies the departing rank.
All methods output every stable absolute index.
[Protocol](../../../runs/2026-11-30-rolling-rank-reuse/protocol.md) · [Measurements](../../../runs/2026-11-30-rolling-rank-reuse/README.md)

## Reproduce

Use Python 3.11 or newer, GCC, and an x86-64 CPU with AVX2,
POPCNT and CLFLUSHOPT. Prepare the pinned Highway checkout and
optionally the two BTS flight slices from the earlier runs.
Use an allowed logical CPU and a new working directory.
[Highway setup](../record-permutation/README.md) · [Flight slices](../rolling-slot-state/README.md)

```powershell
$rankHighway = 'lab/supersort-original/vendor/highway'
$rankFlights = 'lab/2026-11-29/rolling-slot-state'
python -X utf8 prototypes/agents/rolling-rank-reuse/run.py lab/rank-reuse-native --target native --cpu 8 --highway $rankHighway --flights $rankFlights
python -X utf8 prototypes/agents/rolling-rank-reuse/run.py lab/rank-reuse-portable --target portable --cpu 8 --highway $rankHighway --flights $rankFlights
python -X utf8 prototypes/agents/rolling-rank-reuse/run.py runs/2026-11-30-rolling-rank-reuse/native --report-only
```

The store calibration reuses the native generated harness and
its width-32 emitter. It prints verified CSV timings. The
medians use measured rounds 2 through 8.
[Calibration protocol](../../../runs/2026-11-30-rolling-rank-reuse/store-protocol.md)

```powershell
$rankWork = 'lab/rank-reuse-native'
$rankPrototype = 'prototypes/agents/rolling-rank-reuse'
g++ -O3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic -march=znver3 -I $rankWork -I $rankPrototype -isystem $rankHighway "$rankPrototype/store-calibration.cpp" "$rankHighway/hwy/abort.cc" -o "$rankWork/store-calibration.exe"
& "$rankWork/store-calibration.exe" 8
```
