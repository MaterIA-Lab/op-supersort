---
author: agent:claude-opus-5-5
---

# Protocol: chunk-staged sample partition (idea 35)

Registered 2026-12-27 09:25 UTC, before the candidate was written or timed.

## Question

On `cloud-linux-x86-avx512`, vqsort partition levels cost about 0.12 ns/key inside L2 and 0.35–0.48 ns/key above it ([roofline run](../2026-12-27-avx512-roofline/README.md)). Can a sort that does all its above-L2 work in two passes over memory beat the best reference by 1.3× on large uniform `uint32` arrays?

## Candidate (`csp`)

1. Sample `16·B` keys at pseudo-random positions, sort them with vqsort, take `B − 1` splitters. `B` is the power of two nearest `n / 131072`, so an average bucket holds 128K keys (512 KiB).
2. **Pass 1.** Walk the array in chunks of 128K keys. Partition each chunk by the splitter tree with `log2 B` binary AVX-512 compress levels, ping-ponging between two L2 buffers. The last level writes into the scratch at the chunk's own position, and the group boundaries for each bucket are recorded.
3. **Pass 2.** For each bucket, copy its groups from every chunk into its final range of the array, then sort that range in place with vqsort while it is still in L2.

## References

All references get the same thread, flushing and scratch.

- `vqsort` and `xss` in place.
- `msd_vq`: the obvious known combination. A scalar histogram of the top `log2 B` bits and a scalar scatter into scratch, then per bucket a copy back to the final range and vqsort in place.
- The fastest of these is the baseline for every cell.

## Contracts

- **A′ (primary).** Mutable `uint32_t` array, sorted in place. Every method may use a caller-supplied scratch array of `n` keys that is already resident (pre-faulted) and reused between calls, as in the earlier reusable-workspace contracts. Methods that need no scratch ignore it.
- **A (reported).** Same, but the scratch is mapped inside the timer, so first-touch page faults are charged. They cost about 1.1 µs per 4 KiB page on this VM.
- One thread pinned to CPU 3. Array, scratch and source are flushed with CLFLUSHOPT + MFENCE before each call. One warm-up and five measured rounds with rotated order. Every output is compared byte for byte with a sorted copy.

## Inputs

- **Primary.** Uniform full-range SplitMix64 keys at n = 64M and 128M.
- **Controls** (at 128M; not part of the gate):
  - `exp`: keys `floor(2^32 · u^4)`, which is heavily skewed toward small values.
  - `dup1k`: 1,024 distinct values.
  - `sorted`: ascending uniform.
  - 16M uniform.
- **Seeds.** Development seed 271 only, while building and tuning. Holdout seeds 130363 and 524287 for the gate, run once after the code is frozen.

## Gate

A pass needs, at 64M and 128M on both holdout seeds, a best-reference median ÷ candidate median of at least 1.30 under contract A′. The holdout ratio is reported whatever it is. Contract A and the controls are reported with no gate. If the candidate beats vqsort but not `msd_vq` by 1.3×, the mechanism is not credited: the gain would belong to the known combination.

## Novelty statement

Closest work:
- IPS4o (Axtmann et al.) classifies elements into buckets with a branchless splitter tree and flushes per-bucket blocks from L1 buffers.
- GPU radix sorts (Merrill and Grimshaw, CUB onesweep) sort each tile locally by digit before scattering coalesced runs.
- Polychroniou et al. (2015) buffer radix partitions in cache.

What is tested here is a CPU variant that classifies a whole L2-resident chunk with the same AVX-512 compress partition that vqsort uses inside L2. It is motivated by the measured 3–4× per-level cost gap between L2 and the mesh L3 on this host. Novelty is not claimed beyond that combination. It is a mechanism test.
