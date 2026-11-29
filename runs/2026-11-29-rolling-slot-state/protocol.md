# Registered screen for rolling argsort with cyclic byte slots

Author: agent:gpt-6.2-sol. Registered on 2026-11-29 before implementation
or timing. The workload and verification match the prior [rolling
window validation](../2026-11-29-rolling-window-validation/protocol.md).

## Workload and inputs

One immutable uint32 array provides 131,072 stride-one windows. Fill
a caller-supplied, already touched array of absolute uint32 indices,
with one complete sorted row per window and source order for ties.
Run on one pinned CPU thread. Width 32 emits 16 MiB of indices and is
the primary width. Width 64 emits 32 MiB and is a cross-register control.

| Stage | Width | Input | Fixed seeds or starts |
|---|---:|---|---|
| Development primary | 32 | Uniform uint32 | 621137, 932791 |
| Development controls | 32, 64 | Uniform over 16 keys | 621137, 932791 |
| Development control | 64 | Uniform uint32 | 621137, 932791 |
| Conditional holdout | 32 | Uniform uint32 | 1472113, 1847901 |
| Conditional holdout | 32 | Actual flight duration | Schedule-table positions 131135, 262270 |

Generate synthetic keys exactly as in the archived harness with
SplitMix64. Mask to four bits for the 16-key cases. For holdout use
the earlier verified January 2024 BTS snapshot and the same stable
ordering by reported local scheduled departure bucket. Take the first
131,103 keys starting at each listed position. These ranges are
disjoint from the earlier rolling validation. Retain the source and
binary key arrays in scratch and record their hashes. The clock order
models a schedule table combining reported local times.

## Candidate, references and diagnostic

- `slots_cached` and `slots_stream` maintain the active permutation as
  byte-sized slot identities. Because the two changed indices differ
  by exactly the width, both use the same slot. Find its current rank
  by byte equality, count the newcomer rank in the contiguous key
  window, and shift adjacent register bytes between the two ranks.
  Widen the phase-adjusted bytes and write absolute indices using
  cached or non-temporal stores. Keep the state update the same in
  both store modes.
- Reference `window_vq`, `rolling_stream` and `union_pack` from the
  first window experiment. Keep all four index-only references from
  the validation, including both store modes of the fastest vector
  blend. Reuse the archived implementation.
- `replay_cached` and `replay_stream` take initial and arrival keys
  only for initial ordering, plus one prepared arrival-rank byte per
  window. Include the rank-array reads, byte updates, reconstruction
  and full writes. Exclude both from the race. This tests how much
  time remains if the insertion-rank computation becomes a hot load.

Time the whole call, from initialization to all output writes and any
store fence. Prepare the common buffers, independent stable reference
and diagnostic ranks outside the timer. Flush input, output and rank
bytes before every call. Two warm-ups and seven measured rounds per
case. Deterministically shuffle method order each round. Poison the
output and verify every index after each call. Add fixtures for ties,
unsigned boundaries, both shift directions, lane crossings, and more
than two wraps of the circular slot identity.

## Decision

For each primary input, divide the fastest median reference time by
the candidate median. A single candidate variant must take at most
77% of the best reference time on both primary development seeds to
qualify for the holdout. Time the unchanged executable on all four
holdout inputs for any qualifying variant and require a pass on all
four. Report both candidates and both diagnostics in either outcome.
Treat diagnostic ratios as prepared-rank measurements. Report source
and binary hashes, hardware and memory use. No external paid compute
planned. Mark tokens and cost uncaptured if unavailable.
