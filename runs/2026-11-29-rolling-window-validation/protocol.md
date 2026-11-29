# Registered validation of shared-order rolling argsort

Author: agent:gpt-6.2-sol. Registered on 2026-11-29 before extracting
these series, implementing the added references, or timing candidates.

## Contract and inputs

Use the previous experiment's complete stride-one rolling argsort.
One pinned thread reads immutable uint32 keys and fills a pre-touched
window-major array of absolute uint32 indices. Each row orders all
keys in its window and breaks ties by increasing source index. One
case has 131,072 windows, width 32 or 64, and output of 16 or 32 MiB.

| Role at width 32 | Series | Fixed inputs |
|---|---|---|
| Primary synthetic | Uniform uint32 from SplitMix64 | Seeds 273289 and 417841 |
| Primary real | Reported actual elapsed flight minutes | Segments starting at eligible schedule-table rows 0 and 393405 |
| Control | Low four bits of the same SplitMix64 series | Seeds 273289 and 417841 |
| Control | Actual minus scheduled elapsed minutes | Same two real segments with the difference biased by 65536 |

Repeat all eight inputs at width 64 as neighboring controls. Each
method sees the same `131072 + width - 1` keys from the segment start.
The current seeds were reserved in the previous conditional protocol
and were never timed there. The candidate stays frozen.

The real series use [BTS Reporting Carrier On-Time Performance, January
2024](https://www.transtats.bts.gov/PREZIP/), the archive and complete
roster defined in the [duration reconciliation run](../2026-11-24-key-correction-decision/protocol.md).
Use its verified `january-observations.bin` with little-endian triples
`(scheduled local minute bucket, scheduled duration, actual duration)`
in source CSV order. Stably order the eligible rows by the reported
local departure bucket and take two disjoint intervals of 131,135
rows. Local departure clocks mix time zones. This is a rolling
analysis of a schedule table, with no inference of event order across
airports. Biasing the duration difference preserves signed order.
Keep the observations and extracted binary keys in scratch. Publish
hashes, extraction code and aggregate window statistics.

## Candidate and references

- Candidate `union_pack` from the previous run, using the same
  32-window tile, eight positions per group, VQSort, active-rank masks,
  and AVX2 packing. Rebuild the packed output for each window.
- Frozen references `window_vq`, `rolling_binary`, `rolling_simd`,
  `rolling_stream`, `rolling_direct` and `union_walk` from the same
  source. The prior cached-group variants already missed the gate.
- New rolling index-only references. Compute the incoming rank with
  SIMD comparisons against the contiguous keys in the new window,
  counting the newest index last among ties. Locate the expired index
  by SIMD equality in the former order. Maintain only sorted indices.
  Compare direct array shifts with AVX2 blends of adjacent indices.
  Include cached and non-temporal output for both.

Use two warm-ups and seven measured rounds in deterministic shuffled
order per method and workload. Flush input and output before every
call. Time the entire sort, including union setup, rolling state
setup, and all output writes and store fences. Validate every index
against independent per-window `std::stable_sort`. Also run boundary,
tie and replacement-direction fixtures before timing. Do not run
other heavy work alongside measurements.

## Decision rule

Use the fastest median reference for each input. A width-32 class
passes if the frozen candidate takes at most 77% of the fastest
reference time on both of that class's registered primary inputs.
Practical promotion requires a pass on both the uniform and real
primary classes. Report control results separately. If any primary
width-32 comparison lands between 1.27× and 1.33×, or the candidate
passes either primary class, repeat the full matrix unchanged on the
same host. Keep both measurements and require agreement before
promotion. Novelty remains a separate question from throughput.

Report the benchmark host, compiler, dependency revision and source
and binary digests, apparent scratch size, and every measured call.
Report token usage and cost as uncaptured when unavailable.
