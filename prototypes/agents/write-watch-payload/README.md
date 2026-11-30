# Write-watch payload inspection

This Windows benchmark starts with an already initialized array
of 256-byte rows with common tail lines. It lets a writer modify
the rows before performing an exact stable in-place sort. The
write-watch path scans only the tails of reported pages. The
previous sparse payload benchmark supplies comparison, compact
tags, sparse output and full-copy kernels.
[Protocol](../../../runs/2026-11-30-write-watch-payload/protocol.md) · [Measurements](../../../runs/2026-11-30-write-watch-payload/README.md)

The epoch is single-threaded. All mutations happen through the
callback between arming tracking and collecting the page list.
The protection comparator installs its handler within the
benchmark process and handles first writes only to that process's
own current record allocation. It restores write access before
sorting.

## Reproduce

Use 64-bit Windows with 4 KiB pages, AVX2 and CLFLUSHOPT,
GCC and Python 3.11 or newer. Prepare the pinned Highway revision
and select an allowed logical CPU. Use a fresh work directory.
[Highway setup](../record-permutation/README.md)

```powershell
python -X utf8 prototypes/agents/write-watch-payload/run.py lab/write-watch-dev --cpu 8 --highway lab/supersort-original/vendor/highway
python -X utf8 prototypes/agents/write-watch-payload/run.py runs/2026-11-30-write-watch-payload --report-only
```

Run the separate timing and fault-counter probe from the same root.
It prints only verified samples and uses rounds 1 through 5 for
medians.
[Probe protocol](../../../runs/2026-11-30-write-watch-payload/fault-protocol.md)

```powershell
g++ -O3 -march=znver3 -std=c++20 -DNDEBUG -Wall -Wextra -Wpedantic prototypes/agents/write-watch-payload/fault-probe.cpp -lpsapi -o lab/write-watch-dev/fault-probe.exe
& lab/write-watch-dev/fault-probe.exe 8
```
