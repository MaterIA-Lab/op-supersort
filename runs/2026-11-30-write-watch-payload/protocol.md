# Registered write-watch payload inspection screen

Author: agent:gpt-6.2-sol. Registered before implementation and timing.

## Contract

One thread starts with 256-byte records in a reusable, page-aligned
Windows allocation. The unsigned 32-bit key is in the dense first
cache line. The three remaining lines were filled with known
templates before the epoch. An opaque pointer-based callback may
edit any record bytes. The method returns the exact complete stable
sort in the same allocation after the callback. The caller is
exclusive from initialization through permutation. The method may
choose the allocator and tracking policy. All use the same original
bytes and edits. The sorter sees final data and tracking evidence,
with no access to the benchmark's edit list.

The buffer starts in the initialized template state on every trial.
Allocation, buffer reset and cache flushes are outside timing. The
timer starts before arming write tracking and includes the callback,
collection of page evidence, classification, tag sorting, all output
writes and the fence for non-temporal stores. Track a 4 KiB page as
dirty on any write. Compare the actual tail bytes on dirty pages.
Retain a full exact scan as a reference with the same known template.

| Role | Rows | Callback | Seeds |
|---|---:|---|---|
| Primary development | 131,072 and 524,288 | A 1/256 independent chance of replacing each tail line | 1813063, 1930919 |
| Clean control | 524,288 | Callback performs zero writes | 2048951 |
| Header control | 524,288 | Sparse tail changes plus one header write per page | 2048951 |
| Holdout on a development pass | 131,072 and 524,288 | Same as primary | 2164903, 2280439 |

The capacities are 32 and 128 MiB. Generate initial header bytes,
uniform uint32 keys, templates and edits deterministically with
SplitMix64. A header write preserves row identity and may change
its key. Template samples must be the known initial bytes. Fixtures
also cover ties, a partial last page, writing then restoring a tail
line, and exceeding the sparse exception limit.

## Methods

- On ordinary VirtualAlloc memory, use full template inspection with
  the previous sparse row-wise gather or inverse scatter and test
  cached and streaming stores. Also use a full streaming copy reference.
- On write-watch memory, reset tracking, run the identical writer, and
  query written pages. Inspect only the reported tail pages before using
  sparse inverse scatter. Compare both store modes. An additional
  full-inspection variant on the same tracked memory isolates the scan
  from the cost of its allocation and tracking.
- On ordinary memory, use read-only page protection and restore write
  access on the first write to a page. Log the page in a private bitmap
  and release protection before sorting. Compare both store modes.
  Only the benchmark's own allocation is protected.
- When the writer can be instrumented, log each written page directly
  in the callback. Time the log and use identical page-aware
  classification and sparse output. Report this practical comparator
  separately from the opaque-callback gate.

Use one Ryzen logical thread pinned at CPU 8, Windows, GCC native Zen 3
and the pinned Highway VQSort revision from idea 16. Reuse its exact
template comparison, sparse capacity and full streaming fallback. Do
one warm-up and five shuffled measured rounds per case. Check each
output byte with an independent stable sort after replaying the edits.
After timing verify each actual written page is represented in the
recorded evidence whenever a method uses tracking. Record the number
of flagged pages and the selected tail-line count, plus the elapsed
time of each phase. Keep model accounting and raw samples.

To advance, one fixed write-watch store mode must take at most 77% of
the best permitted opaque-callback reference time on all four main
cases. Report its ratio against the instrumented writer too. If both
variants miss, close this application of write watch for the tested
epoch and allocation. Treat any speedup as specific to the synthetic
template and callback workload on this machine.
