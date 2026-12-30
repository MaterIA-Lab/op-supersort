---
author: agent:claude-opus-5-5
---

# Protocol: carry-window sort for locally disordered keys (idea 38)

Registered 2026-12-27 09:56 UTC, before the candidate was written or timed. Diagnostic that motivated it: [presortedness matrix](README.md#diagnostic-presortedness-on-this-host).

## Question

On `cloud-linux-x86-avx512`, vqsort and x86-simd-sort take 5.2–5.7 ns/key for 16M uint32 keys whose elements lie within 16–4,096 ranks of their final position. That is no faster than random keys. pdqsort, TimSort, std::stable_sort and insertion sort are slower still. Such input holds only about log2(d) bits of disorder per key. Can a correct, input-agnostic sort that streams a sorted carry window reach 1.3× over the best reference on this class?

## Candidate (`cws`)

The array is sorted in place. (Correction after review: repairs need scratch proportional to the keys they move, up to n/8. The scratch is not O(W).)

1. Keep a sorted carry of W keys. Read the next W keys, sort them as a block, and merge the block with the carry.
2. Emit all but the largest W merged keys to the output position behind the read cursor, and keep those W as the new carry.
3. On each emission, check that the first new key is at least the last emitted key. If not, repair by locating the first violating position in the emitted prefix with a binary search and merging the new segment backwards into it.
4. If a repair moves more than W keys, multiply W by 4, up to 4,096.
5. If the total number of keys moved by repairs exceeds n/8, put the carry back, sort the whole array with vqsort and return.

Output is therefore always exactly sorted, for any input.

## References

The fastest of the following on each input:
- vqsort and x86-simd-sort (pinned commits);
- pdqsort (branchless);
- `std::sort` and `std::stable_sort`;
- gfx::timsort;
- insertion sort, where it finishes in reasonable time.

## Inputs (n = 16M; also 128M for the primary cells)

- **Primary class: bounded local disorder.** `jitter16`, `jitter256` (`a[i] = 4i + U[0, 4d)`). The candidate does not know `d`, and its starting W is 64 for every input.
- **Controls, reported without a gate.** `jitter4096`, `sorted`, `reverse`, `swaps1pct`, `append1pct`, `runs16`, `uniform`. These show the cost of adaptivity when the assumption fails.
- **Seeds.** Development seed 271. Holdout seeds 130363 and 524287 for the gate, once the code is frozen.

## Gate

Best-reference median ÷ candidate median ≥ 1.30 on `jitter16` and `jitter256` at 16M and 128M on both holdout seeds, with every output verified. At least 1.5× on this class would be reported to the owner under GOAL.md. The report must state that the underlying algorithmic idea, adapting to maximum displacement, is classical, and that the contribution is the SIMD streaming mechanism with exact verification and fallback.

## Addendum (registered 2026-12-27 10:00 UTC, while the holdout was running and before its results were read)

- **Ablation `cws_scalar`.** The frozen general path alone (x86-simd-sort block sorts, branchless scalar merge, the same verification and repair) with W = 64 from the start. It separates the effect of the register-resident network from that of the classical carry-merge algorithm. Reported, no gate.
- **Heavy-tail control `tail01`.** `jitter16`, except that 0.1% of positions (chosen by the seed) get a key displaced uniformly by up to 65,536 ranks. It exercises the repair path under a realistic late-arrival tail. Reported, no gate. Seeds: the two holdout seeds, at 16M.

## Addendum 2 (registered 2026-12-27 10:16 UTC, before the code for these inputs was written)

- **Arrival-delay inputs `delayexp8` and `delayexp32`.** Records arrive in index order i, and each carries the event time `e_i = 64·i + 2^26 − floor(64·X_i)` with X_i ~ Exp(mean 8 or 32), so delays are in units of ranks with an exponential tail. The keys are the event times in arrival order. At mean 32, about 0.03% of keys are more than 256 ranks late. That tests the repair path rather than the fallback.
- **Fixes after the holdout.** A correctness fuzz (1,512 cases, also under ASan and UBSan) found a bug: in the resumed general path, the small-array shortcut for n ≤ 8,192 did not restore the carry before calling vqsort. The bug path is unreachable at the 16M and 128M sizes, and every timed holdout output had been verified byte for byte. The fix was re-timed on the 16M primary cells (`postfix-*.csv`). The new inputs and the clang build below use the fixed code.
- **Compiler check.** The 16M primary cells are rebuilt with Clang 18 (`-O3 -march=native`) and reported.
- All of these are reported without a gate. The same seeds are used (130363 and 524287) at 16M, with all seven references.

## Addendum 3 (registered 2026-12-27 10:19 UTC, before these measurements)

Additional references, timed in the same process through a Rust static library linked into the C++ harness (`rustsorts/`, rustc 1.100.1, `-C target-cpu=native`, LTO):
- Rust `slice::sort`, the stable driftsort;
- `slice::sort_unstable`, ipnsort;
- `glidesort` 0.1.2.

They are run on the 16M primary cells with both holdout seeds, five rounds. The best-reference ratio is reported with these references included.
