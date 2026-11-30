# Registered store calibration

Author: agent:gpt-6.2-sol. Registered after the first rank-reuse pass
and before implementing or measuring this diagnostic.

Time the existing width-32 age-tag emitter when rows are already known
to be in ascending input order. Each row writes 32 absolute indices.
The identical emitter also runs inside the ordinary age-tag sorter
on uniform uint32 keys with SplitMix64 seed 9628511. Benchmark both
using cached and streaming stores, at 1,024, 131,072 and 524,288
windows. The two tasks write the same number of bytes. The calibration
derives the ascending row from its start and a fixed byte permutation.
It is an output-path diagnostic for known rows rather than a sorter
for an arbitrary input.

Use native GCC Zen 3 flags on the same pinned Ryzen logical processor
8, with the same 64-byte alignment, explicit cache flushes, two
warm-ups and seven shuffled measured rounds. Include the streaming
fence and check every output index. Use a scalar row construction for
the known rows and a stable comparison sort for the random inputs.

Compare the fastest median age sorter with the fastest median known-row
emitter for each size. Report the 1.30× timing threshold and keep the
results outside the competitive rank-reuse gate. The comparison tests
the headroom of this particular writer for the given output buffers.
