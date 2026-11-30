# Sparse payload stripes

Stable in-place sort of aligned 256-byte rows. The key is the first
unsigned 32-bit word. The three remaining 64-byte lines are compared
with exact templates selected from the original rows. The candidate
keeps every exceptional value in scratch until the destination ranks
are known, so a write never destroys a value that is still needed.
Original rows, including all payload bytes, occupy the same contiguous
array on return. A dense-input fallback uses a full-row gather.
[Protocol](../../../runs/2026-11-30-sparse-payload-stripes/protocol.md) · [Measurements](../../../runs/2026-11-30-sparse-payload-stripes/README.md)

The sparse search, gather and inverse-map methods share classification.
The search variant locates only the exceptional sources in the sorted
key/source tags. The other methods index the permutation or the sparse
rows directly. The benchmark also includes full gathers, a stable
radix tag sorter, exact equal-line cycle rotation and global projection.

## Reproduce

Use GCC, Python 3.11 or newer, and an x86-64 CPU with AVX2 and
CLFLUSHOPT. Prepare the pinned Highway revision, use an allowed
logical CPU and choose a new working directory.
[Highway setup](../record-permutation/README.md)

```powershell
python -X utf8 prototypes/agents/sparse-payload-stripes/run.py lab/sparse-payload-dev --cpu 8 --highway lab/supersort-original/vendor/highway
python -X utf8 prototypes/agents/sparse-payload-stripes/run.py runs/2026-11-30-sparse-payload-stripes --report-only
```

All runs check each output record. The archived CSV includes the
inspection, tag sorting and payload movement phases, and the count
of explicit destination tail-line stores where available.
