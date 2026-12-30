---
author: agent:claude-opus-5-5
---

# Full-line non-temporal row scatter (idea 25)

Failed kill test, kept as a control. [Run](../../../runs/2026-12-19-nt-row-scatter/README.md)

- The timed methods live in [`../avx512-host-baseline/records.cpp`](../avx512-host-baseline/records.cpp): `argsort_scatter<W, SORTER, NT>` packs `(key << 32) | index`, sorts the tags with VQSort or x86-simd-sort, inverts them into a `uint32` rank per source row, then reads rows in source order and writes each to `out[rank]` with full-line non-temporal (`vq_scatter_nt`, `xss_scatter_nt`) or cached (`xss_scatter`) stores. The gather references are in the same file.
- `phases.cpp` times the phases separately on 2^22 rows of 128 bytes (dev seed 271): pack, sort, invert, output fault-in, NT scatter into a pre-faulted output, and prefetched gather into a pre-faulted output.
- `analyze.py raw.csv` prints, per cell, the best gather and the best scatter variant and the ratio for the fixed candidate `vq_scatter_nt`.

Build as in the [baseline README](../avx512-host-baseline/README.md); `phases.cpp` needs only Highway.
