---
author: agent:claude-opus-5-5
---

# Protocol: reference matrix and memory-pass headroom for mainstream sort classes

Registered 2026-12-21 about 09:08 UTC, before any sort timing on this host (a 65,536-element smoke test followed).

Registration times below are approximate (the agent did not log wall-clock time for each edit). The order is exact: each addendum was written before any timing of the methods it adds.

## Question

The project's lines since 2026-11-24 test narrow contracts (rolling argsort, key corrections, sparse payloads). GOAL.md names random keys, records sorted by key and large arrays as the important classes. Nobody has timed IPS⁴o or IPS²Ra here (the brief lists them as unmeasured), and no run says how far the best reference for a mainstream class sits above the cost of simply streaming the data through memory. This run measures that distance, to decide where a new mechanism could still find 1.3×.

## Classes (all in place, data in RAM before and after, uniform keys from SplitMix64)

| Class | Element | Sizes (log2 n) | Threads |
|---|---|---|---|
| u32 | `uint32_t` | 20 (4 MiB), 27 (512 MiB) | 1, 4 |
| u64 | `uint64_t` | 20 (8 MiB), 26 (512 MiB) | 1, 4 |
| kv | 16-byte `hwy::K64V64` (uint64 key + uint64 value), sorted by key, unstable | 19 (8 MiB), 25 (512 MiB) | 1, 4 |

Seeds: 1 (development smoke), then 20261221 and 9001 as the measured seeds. Reps: 1 warm-up, 5 measured (3 for the 512 MiB single-thread cells), method order rotated each rep. Each rep copies the input into a reused, pre-touched work array outside the timer.

## References

Single thread: `std::sort`, `pdqsort_branchless`, Highway VQSort (`a3f6f68`), IPS⁴o and IPS²Ra (GitHub HEAD 2026-11-30, `1ceaeda` and `dc3ddd5`), x86-simd-sort AVX-512 `qsort` (`6e059b1`, keys only), and a plain LSD radix sort (11-bit digits for u32, 8-bit for 64-bit keys) that is charged its copy back.
Four threads: IPS⁴o and IPS²Ra parallel, x86-simd-sort with its OpenMP tasks. VQSort has no parallel entry point.

## Floors

- `floor_rw`: one in-place read-modify-write pass over the array (the same number of threads).
- `floor_copy`: one `memcpy` of the array into a resident buffer, split across the threads.

Headroom is `best reference / floor_rw`, reported as pass-equivalents. A large out-of-cache sort needs at least about two passes (one partition plus a cache-resident base case) unless keys are compressed. If the best reference is within about 2.6 passes, a 1.3× mechanism would have to beat two passes, which is closed by arithmetic. Above that, the gap is compute, not memory traffic, and the classes with the largest gap are where a new mechanism should look.

## Verification

Every timed sort is checked outside the timer: non-decreasing keys and an equal multiset fingerprint (sum of a 64-bit hash of each element, including the value for kv).

## Host

`cloud-xeon-avx512-4c`, described in `notes/hardware.md`. Compiler GCC 13.3.0, `-O3 -march=native -fopenmp -pthread`. Transparent huge pages in `madvise` mode; the harness requests them for every array.

## Addendum A (registered 2026-12-21 about 09:17 UTC, after the first matrix, before timing these methods)

Added for the kv class, same sizes, seeds and threads: `tag_gather` (key prefix + row index in one uint64 tag, SIMD sort of tags, exact repair of prefix ties, prefetched gather of the 16-byte rows, copy back) and `xss_soa_kv` (split into key and value arrays, x86-simd-sort AVX-512 key-value quicksort, interleave back). Both are known constructions and count as references, not candidates. The tie repair was checked on keys drawn from 3, 1,000 and 100,000 distinct values.

## Addendum B (registered 2026-12-21 about 09:20 UTC, before timing it)

The first matrix showed that VQSort's out-of-cache partition levels run at about one in-place memory pass each. Control `msd_vqsort`: one histogram pass over the top bits, one scatter pass into a scratch array through 64-byte software write-combining buffers, then VQSort of each bucket while it fits in L2, and a copy back of each sorted bucket. Bucket bits are chosen from n alone so that an average bucket holds at most 256 Ki elements (1 MiB for u32, 2 MiB for u64/kv). At 4 threads every thread histograms and scatters its own contiguous chunk, then the buckets are sorted and copied back with dynamic scheduling. This is a combination of known techniques (MSD radix distribution with software write-combining, as in Satish et al. 2010 and Polychroniou and Ross 2014, followed by a SIMD base case). It is a **reference control**, not a finding under GOAL.md, whatever its speed. Classes: all registered cells, both seeds. If it beats the best existing reference by ≥1.3× somewhere, that cell's reference bar rises for every future candidate.

## Addendum C: kill test for local key narrowing (registered 2026-12-21 about 09:30 UTC, before writing or timing it)

**Mechanism (idea 28).** After quicksort partitioning has cut a bucket down to an L1/L2-sized block, the bucket's keys share a narrow range `[min, max]`. Re-derive a fresh order-preserving 32-bit tag per row: `((key - min) >> shift) << b | local_index`, with `b = ceil(log2(block))` and `shift` chosen so that `(max - min) >> shift` fits in `32 - b` bits. Sort the uint32 tags with a 16-lane SIMD sort, re-sort the rare runs whose key fields tie by full key, then gather rows from the block (L1/L2-resident) into the output. The global key width (64-bit keys, 16-byte key-value rows) no longer sets the lane width of the base levels.

**Kill test.** Cache-resident blocks of B = 4,096 and 16,384 rows whose keys are uniform in a random range of width 2^64 / 2^14 (the range a bucket of a uniform 64-bit input has after about 14 halving levels). Classes: u64 keys and 16-byte K64V64 rows. Each call sorts a block in place (copy from a pristine block outside the timer is not possible at this size, so each call copies the pristine block into the work block inside the timer for every method, and a copy-only control is reported and subtracted). 2,000 blocks per measurement across fresh ranges, seed 4242, median of 7. Reference: VQSort of the same block (and x86-simd-sort for u64, `xss_soa_kv` excluded because its split/merge passes are not a base case). Verification: every output block is checked sorted with an equal fingerprint.

**Decision.** Continue to a full pipeline only if the narrowed block sort is at least 2.0× as fast as VQSort on kv blocks (the base levels are about half of the full kv sort, so 2.0× there is needed for roughly 1.3× overall). Otherwise record the result and close the mechanism for the measured classes.

### Kill-test outcome and Addendum D (registered 2026-12-21 about 09:35 UTC, before timing these; the full-pipeline cells started at 09:38 UTC)

The block test (seed 4242) passed the kv gate: 5.75 against 16.91 ns/row at 4,096 rows including a 1.71 ns copy (3.76× after subtracting the copy), and 5.92 against 16.82 ns/row at 16,384 rows. For u64 the gain was 1.17× and 1.06×. The u64 line is closed here.

Two additions, both registered before timing:

1. **Block control `tag64`**: the same blocks sorted with the known global form of the trick, a uint64 tag `(key & ~mask) | index` without re-basing, VQSort of the uint64 tags, tie repair, gather. This separates the known tag technique from the new re-basing to 32-bit lanes. Same seed 4242, plus fresh seed 777.
2. **Full pipeline `msd_narrow`** for the kv class only (log2 n 19 and 25, 1 and 4 threads, seeds 20261221 and 9001, the same harness invocation as all references): the `msd_vqsort` distribution with bucket bits `min(12, max(1, log2 n - 13))` (about 8 Ki rows per bucket), then local narrowing per bucket. The gate is GOAL.md's: at most 77% of the time of the fastest reference in the same invocation, in every cell of a class. These seeds were used by the references, not by any development of this candidate. Any `tag64`-style global tags (`tag_gather`) stay in the reference set.

## Addendum E: attribution control and fresh holdout seeds (registered 2026-12-21 about 09:41 UTC, after the Addendum D cells, before timing these; cells started 09:42 UTC)

Addendum D gave `msd_narrow` 1.24–1.72× against the fastest reference in each kv cell (1.45–1.55× in the four 512 MiB cells). Two checks before any claim:

1. **Attribution control `msd_tag64`**: the identical distribution pass and bucket size, with each bucket sorted by the known uint64 prefix-index tag (no re-basing, 8 lanes per vector), the same tie repair and the same gather into the caller's array. If `msd_narrow` is not at least 1.15× faster than `msd_tag64` in the 512 MiB cells, the gain belongs to the known combination (MSD distribution + tag sort), not to the new mechanism, and that combination becomes the reference.
2. **Fresh seeds 31337 and 271828**, never used by any method in this run, kv log2 n 19 and 25, 1 and 4 threads, every reference plus both controls in the same invocation. Same reps and verification.

## Addendum F: aligned streaming distribution, and idea 28 re-tested on it (registered 2026-12-21 about 09:48 UTC, before writing or timing it; cells started 09:49 UTC)

The phase split showed the scalar distribution taking about 60% of `msd_tag64`/`msd_narrow` at 512 MiB on one thread. Each 64-byte flush landed at an arbitrary row offset, so it touched two cache lines and read them for ownership. Variant `_nt`: for each bucket slice, the first flush writes just enough rows to reach a 64-byte boundary, and every later full buffer goes out as one aligned 64-byte non-temporal store, with `sfence` before the bucket phase. Same bucket bits, the same per-bucket sorts, the same tie repair.

Cells: kv log2 n 19 and 25, 1 and 4 threads, fresh seeds 4141 and 5151 (never used before), every reference plus `msd_tag64`, `msd_narrow`, `msd_tag64_nt`, `msd_narrow_nt` in the same invocation.

Decisions, fixed in advance:
- The kv reference becomes the fastest of all non-rebasing methods (including `msd_tag64_nt`).
- Idea 28 is re-tested with the same gate: `msd_narrow_nt` must be at least 1.15× faster than `msd_tag64_nt` in the 512 MiB cells at both thread counts. If not, idea 28 stays closed for this class.

## Addendum G: scope of the kv reference on non-uniform keys (registered 2026-12-21 about 09:56 UTC, before timing; diagnostic only)

Not a candidate test. It shows where `msd_tag64_nt` should and should not be used as the reference. kv, log2 n = 24 (256 MiB), 1 and 4 threads, seed 6161, all methods. Key generators:
- `narrow32`: uniform in [0, 2^32) stored in 64-bit keys (top 32 bits zero; MSD by top bits puts every row in one bucket).
- `dup1000`: 1,000 distinct keys spread over the 64-bit range.
- `sorted`: uniform keys already in ascending order.
- `zipf`: key = splitmix(floor(1 / u^1.2)) with u uniform in (0,1], heavy repetition of small ranks.

## Addendum H: streaming distribution in front of VQSort for keys (registered 2026-12-21 about 10:00 UTC, before timing; reference calibration; cells started 10:01 UTC)

`msd_vqsort_nt`: `msd_vqsort` with the Addendum F aligned streaming flushes. Cells: u32 log2 27 and u64 log2 26, 1 and 4 threads, fresh seeds 7171 and 8181. Methods in the same invocation: VQSort, x86-simd-sort (and its OpenMP form), IPS²Ra, IPS⁴o parallel, `msd_vqsort` and `msd_vqsort_nt`. std::sort, pdqsort, sequential IPS⁴o and LSD radix are left out because they were 2.5–15× slower than VQSort on these cells in the matrix. If it beats x86-simd-sort OpenMP by ≥1.3× at 4 threads, the 4-thread key reference rises to it. It is a combination of known techniques and cannot be a finding.
