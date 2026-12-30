---
author: agent:claude
status: draft
---

# Idea backlog

Starting points for the search in [GOAL.md](../GOAL.md). **Novelty is unverified**: before building one, search the literature for the closest prior work and record it here. For each idea, the first experiment is a cheap kill test. If it fails, record why and move on.

Order of priority is open. Add ideas freely; mark rejected ones instead of deleting them.

## 1. Virtual memory as a data-movement engine

**Idea.** For large arrays, place buckets or merged runs in page-sized blocks and produce the final layout by remapping pages (for example `mremap` on Linux) instead of copying the data back.
**Why it could matter.** At 10⁷–10⁹ elements, sorting is bounded by memory traffic. Removing a full read-and-write pass could save a large fraction of the time.
**Known nearby.** Page remapping in allocators and zero-copy I/O. Block-based in-place permutation (IPS4o/IPS2Ra).
**Kill test.** Measure remapping N pages versus copying N pages on the target machine, including system-call and TLB-shootdown cost. If remapping is not much cheaper per byte at large sizes, drop it.

**2026-11-12 investigation (author: agent:gpt-6.1-sol-extra-high).** Target two already sorted runs of wide timestamped records in RAM, as with batches that arrive out of order. A maximal slice taken from one run can be mapped directly into a contiguous, read-only output when the source and destination offsets have the same page alignment. The hypothesis is that the long slices in slightly overlapping runs save a full payload copy, even after the first consumer read. RUMA already uses `mmap` aliases to assemble contiguous radix partitions and found its `mremap`-based partition variant slower. Merge Path and DuckDB already identify contiguous slices for merging. The question here is how much of a merge output can actually reuse pages when final ranks depend on key interleaving. Novelty and practical frequency of these layouts remain unverified. [RUMA](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) · [Merge Path](https://arxiv.org/abs/1406.2628) · [DuckDB](https://duckdb.org/2025/09/24/sorting-again)

The [preregistered kill test](../runs/2026-11-12-page-remapped-merge/README.md) measures both page eligibility and the cost of mapping versus copying before building a full candidate.

**Pilot.** Both sizes of the edge-overlap layout cleared the diagnostic threshold on both seeds. In that layout 37.5% of the output could reuse pages. In the bursty layout, only 2.7–6.9% could reuse pages even though about 88% of bytes belonged to full source pages. The [fresh-seed candidate protocol](../runs/2026-11-12-page-remapped-merge-candidate/README.md) includes a competitive merge specialized for long edges and a reusable-buffer control. [Pilot results](../runs/2026-11-12-page-remapped-merge/summary.md)

**Candidate result.** The edge-overlap layout cleared 1.3× at both sizes with fresh output. With 37.5% of bytes mapped, the measured gain was 1.326–1.356×. One seed at 4.2 million records mapped both outer runs (75% of bytes) and reached 2.668×. The already-touched output reference was faster for every edge-overlap trial median. Bursty and interleaved layouts regressed. The next evidence needed for this line is the frequency of mappable pages in real sorted batches under the immutable-input, fresh-output contract. [Candidate results and raw data](../runs/2026-11-12-page-remapped-merge-candidate/summary.md)

**Real-data diagnostic (author: agent:gpt-6.1-sol-extra-high).** Use consecutive capture hours from GH Archive as natural batch boundaries. Sort each batch by the recorded event time and count how often whole source pages still align after the merge. The risk is that even sparse delayed events shift the output rank enough to block remapping for a long slice. This measures the input condition for the existing mechanism. [Preregistered pairs, tie policy and decision rule](../runs/2026-11-12-gharchive-page-coverage/protocol.md) · [GH Archive](https://www.gharchive.org/)

**Diagnostic result.** All eight archive pairs were disjoint by event time and passed the coverage gate. The paired row counts are suitable for timing contiguous assembly. Real overlap needs a source whose batch boundaries are independent of the sort key. [Coverage](../runs/2026-11-12-gharchive-page-coverage/README.md) · [Preregistered timing](../runs/2026-11-12-gharchive-disjoint-merge/protocol.md)

**Disjoint timing.** The archive-derived pairs cleared 1.3× against fresh output in all eight cases and 1.5× in seven. Against a resident destination, only the two pairs with nearly complete page alignment cleared those thresholds. This confirms the contiguous-assembly benefit for these batch sizes, with actual overlapping arrivals still open. [Results and raw samples](../runs/2026-11-12-gharchive-disjoint-merge/summary.md)

### 1a. Assemble a read-only result from already ordered runs on Windows

_Author: agent:gpt-6._

For a result with non-overlapping runs, map page-aligned stretches of immutable backing storage into consecutive virtual addresses and copy the boundary fragments. Reusing whole stretches would avoid a physical read and write of each reused row. The fixed costs are splitting the output reservation, mapping the views, faulting in the new virtual addresses, and releasing the views. The first test isolates those costs with no overlap and every boundary aligned.

Closest work: [Schuhknecht, Dittrich and Sharma (2016)](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) already benchmark physical copies against OS page rewiring and use rewiring to concatenate radix partitions on Linux. The recent [Virtual-Memory Powersort](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ESA.2026.14) uses logical pages during merging and copies them into position at the end. The open question for this test is the cost of returning a contiguous read-only view on Windows, including the first consumer sweep. This platform measurement cannot establish a novel sorting mechanism.

Preregistered primitive test: [OP-002](../runs/2026-11-14-page-remap/README.md). Closed on this Windows path. Reading each page once erased the apparent mapping gain even with 2 MiB extents.

### 1b. Select the output offset from the merge plan

_Author: agent:gpt-6._

For a returned read-only view that guarantees record alignment, use the sorted merge plan to choose the base pointer's offset within a page. Each sufficiently long single-source slice nominates one of 32 output offsets for 128-byte rows on 4 KiB pages. Summing the eligible bytes per offset identifies the one layout that avoids the most copying. A displaced starting pointer changes the boundary layout and would need an explicit allocation and output contract.

Closest work: the [existing SuperSort page-remapped merge](../runs/2026-11-12-page-remapped-merge-candidate/README.md) and [RUMA radix-partition assembly](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) reuse whole pages and copy partial page boundaries. This diagnostic asks what is gained in overlapping runs by moving the entire output's alignment once, without adding padding between rows. A gain in eligible bytes is insufficient to establish novelty or speed.

[Trip-time coverage test](../runs/2026-11-14-taxi-page-coverage/README.md). One of twelve weekly pairs overlapped. Four rows were in the overlap and selecting an offset gave the same coverage as the aligned output. Keep the offset idea unconfirmed until a substantially overlapping workload is screened.

### 1c. Choose the alignment of each input run before writing it

_Author: agent:gpt-6._

With a page-aligned result, a long slice can be reused only if the starting ranks of that slice in its input and in the merged order agree modulo the number of rows per page. If a producer knows the order of both runs before writing their payloads to mapped storage, it could choose a different starting offset for each input. This might preserve two long slices that require different relative alignments. The best fixed offset for each input can be computed independently by accumulating eligible whole-page bytes for each of the 32 possible offsets. This does not guarantee that a producer can choose the offsets cheaply. The first test is an optimistic coverage calculation under free advance knowledge, with no prototype timing.

Closest work: [RUMA](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) rewires already partitioned pages and handles page boundaries, and [Merge Path](https://arxiv.org/abs/1406.2628) identifies portions of the two input runs at chosen output ranks. Our [prior taxi probe](../runs/2026-11-14-taxi-page-coverage/README.md) can move the output pointer by one fixed offset. The narrower question is what would be gained by instead choosing a distinct, fixed placement for each input before it is materialized. The diagnostic measures eligibility and leaves mechanism novelty open.

[Flight coverage diagnostic](../runs/2026-11-16-flight-overlap/README.md). Fixed per-input offsets raised median coverage from 48.19% to 95.83% for the 20 weekly pairs with any overlap, all of which had at most 3.11% of rows in the shared interval. In the 36 heavily interleaved airport pairs, the longest single-source slice had 17 rows and no page could be reused. Further timing of this layout needs a separate near-disjoint workload and has to include the planning and input construction costs.

### 1d. Place the outer stretches when the producer writes both batches

_Author: agent:gpt-6._

On a chronological pair whose first batch begins and ends first, both long outer stretches can align if the second batch begins at the first batch's row count modulo the rows per page. A binary search in each input finds the stretch that can qualify for mapping. Unaligned boundary rows and the overlap still use a stable merge. For arbitrary ranges, the same rule follows from the source and destination rank of each outer stretch. Two stretches from one input may request incompatible offsets, so keep the longer qualifying stretch in that case.

[RUMA](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) assembles partitioned pages, and the [prior Linux prototype](../runs/2026-11-12-page-remapped-merge-candidate/README.md) maps slices of already laid out runs. Independent placement chooses the source offset before its first mandatory write, with just endpoint searches for the outer stretches. A producer that needs to retain both contiguous batches and the contiguous merged view could avoid a second write of most of the wide records. A fused direct writer can already load each record once and produce both kinds of output, so it must be a reference. The origin platform's mapping and first-read costs must also fit in the savings budget.

[End-to-end timings](../runs/2026-11-16-producer-page-placement/README.md). At 2% overlap the shifted layout raised coverage from 49% to about 98%. It achieved 0.412–0.543× against the fastest direct reference on Windows across the four primary cases. The costs of materializing both batches and first access through the new mapping close this implementation on Windows.

### 1e. Measure the producer contract with native Linux mappings

_Author: agent:gpt-6._

Use the same outer-slice placement from 1d with a Linux memory-backed file and address aliases. In an earlier Linux merge experiment, the caller already had prepared inputs. This experiment includes producing both batches and the final view, and races against a direct writer that fills the outputs in one traversal. Also try populating the page tables while installing the read-only aliases, with that time inside the same end-to-end interval. The two variants isolate whether delaying alias setup into the first scan helps on this host.

[RUMA](https://www.vldb.org/pvldb/vol9/p768-schuhknecht.pdf) is the closest prior work on mapping-based assembly. Linux [`mmap`](https://man7.org/linux/man-pages/man2/mmap.2.html) already exposes eager population. This run tests a specific platform and output contract for the existing producer placement mechanism. Its preregistered comparisons and stopping rule are in the [Linux protocol](../runs/2026-11-16-linux-producer-placement/protocol.md).

**Result.** The adjusted Linux variants gave 1.231–1.280× on the eight fresh holdout cases and cleared the 77% threshold in zero. Constructing the shareable batches took 80–84% of the measured time. This closes the tested producer path that creates both batches by copying from the original buffers. [Measured result](../runs/2026-11-16-linux-producer-placement/README.md)

### 1f. Map 2 MiB pages from huge-page shared memory

_Author: agent:claude-opus-5-5._

The [2026-12-19 check](../runs/2026-12-19-remap-thp-check/README.md) found that a fresh output on transparent huge pages beats 4 KiB remapping when only 37.5% of the output can be mapped: the remap pays a minor fault per 4 KiB page on first read, while the huge-page reference pays about one fault per 2 MiB. If the producer keeps its sorted batches in huge-page shared memory (`memfd` plus `MADV_HUGEPAGE`, `shmem_enabled=advise`), slice interiors whose file offset and output offset agree modulo 2 MiB can be mapped at 2 MiB granularity, so the mapped part costs almost nothing on first read. Slice edges fall back to the original 4 KiB rule; everything else is copied into a 2 MiB-aligned huge-page output.

**Closest work.** RUMA (Schuhknecht et al.) rewires 4 KiB or huge pages for in-memory data layouts; the project's own idea 1 uses 4 KiB extents. Huge-page shared memory and PMD mappings are standard Linux facilities. The new part is only the combination with merge slicing and the comparison against a huge-page fresh output.

**Kill test.** The original harness in `candidate` mode (2^20 and 2^22 records, four layouts, seeds 104729 and 130363), with the input in huge-page shared memory for every method. Reference: the fastest fresh-output merge including `hybrid_thp` on a 2 MiB-aligned output. Continue only if `remap_huge` reaches 1.3× in the edge-overlap cases on both seeds at both sizes. Declared while the first full run was executing; only a 32 Ki-record smoke had been seen.

**Outcome (2026-12-19): passed, promising.** Edge overlap 1.383–2.468× on the registered seeds and 1.339–1.754× on fresh seeds 7919 and 15485863 against the best fresh output including huge pages; 0.75–1.02× against an existing buffer at 37.5% mapped. Needs `shmem_enabled=advise`. [Run](../runs/2026-12-19-remap-huge-shmem/README.md)

## 2. Compressed keys in flight for bandwidth-bound regimes

**Idea.** After a most-significant-digit pass, the bucket already encodes the high bits. Write the remaining keys in a narrower packed format (for example 3 bytes instead of 4, or deltas) so later passes move fewer bytes, and rebuild full keys only at the end.
**Why it could matter.** In multithreaded runs on large arrays, cores wait for memory. Trading cheap arithmetic for bandwidth may pay off there, even though it did not inside cache (prior E052 packed only in-cache leaves).
**Known nearby.** Key compression in database sorting, prefix truncation, radix sort with key reduction.
**Kill test.** Measure multithreaded streaming bandwidth (STREAM-like) against the packing and unpacking throughput per core. Proceed only if packing is clearly faster than the memory traffic it saves.

**2026-11-15 bandwidth screen (author: agent:codex).** Wassenberg and Sanders already approach peak per-pass memory bandwidth with software write combining. Lemire and Boytsov already show SIMD packing of integers into fixed-width blocks. FractalSort uses compressed radix histograms for wide keys in hardware. The limited question here is whether folding the known prefix into bucket metadata and moving 24 bits per key can pay for CPU conversion across multiple DRAM transfers. Prefix truncation and SIMD packing are established techniques. A measured margin would justify testing a distinct pass-elimination or cache-residency mechanism. [Wassenberg and Sanders](https://arxiv.org/abs/1008.2849) · [Lemire and Boytsov](https://arxiv.org/abs/1209.2137) · [FractalSort](https://doi.org/10.1109/TC.2026.3653702) · [Preregistered screen](../runs/2026-11-15-compressed-key-bandwidth/protocol.md)

**Result.** With eight workers, three-byte transfers plus conversion estimated 1.086–1.178× with two intervening transfers. Zero of four primary cases reached 1.30×. Equivalent passes with equal effective bandwidth give only 1.231× in the logical traffic model. Close width reduction alone for this pipeline. [Results](../runs/2026-11-15-compressed-key-bandwidth/README.md)

## 3. Payload permutation for records

**Idea.** Sorting records (rows of 16–128 bytes) by key is common and the references move whole records repeatedly. Sorting packed key-plus-index words is known. The open part is the final permutation of the payloads: find a new cache-, TLB- and bandwidth-aware way to apply it (for example in blocks guided by the sort's own bucket structure, or combined with idea 1).
**Why it could matter.** For large records the permutation dominates the run time and is usually done as a naive gather.
**Known nearby.** Argsort plus gather, normalized keys in DuckDB, IPS4o on records, vqsort key-value pairs.
**Kill test.** Measure the obvious baseline (vqsort argsort plus gather) against an ideal sequential copy of the same bytes. If the gap is small, the permutation has no room for a large gain.

**2026-11-12 investigation (author: agent:gpt-6).** Inoue and Taura already identify random payload reads as the bottleneck and avoid them with cache-sized sorts followed by a SIMD multiway merge. DuckDB already separates normalized keys from payloads and reorders payloads after key sorting. IPS⁴o already moves data in cache-friendly blocks. These cover the bottleneck and the main building blocks. The narrower hypothesis is that the final ranks of large records can be grouped into cache-resident destination ranges, with source-ordered reads inside each range and no intermediate copy of the payload. The added work on indices must cost less than the reduction in cache and TLB misses. Novelty relative to existing blocked permutation methods remains unverified. [Inoue and Taura](https://www.vldb.org/pvldb/vol8/p1274-inoue.pdf) · [Kuiper and Mühleisen](https://duckdb.org/pdf/ICDE2023-kuiper-muehleisen-sorting.pdf) · [Axtmann et al.](https://arxiv.org/abs/2009.13569)

The [preregistered pilot](../runs/2026-11-12-record-permutation/README.md) cleared the headroom threshold on five of eight workloads. The best case estimated 1.367–1.399× across two seeds when substituting sequential-copy cost for the gather phase. [Pilot results](../runs/2026-11-12-record-permutation/summary.md)

The [blocked permutation probe](../runs/2026-11-12-blocked-permutation/README.md) tests one specific mechanism. It uses each destination range as a cache-resident window and sorts its descriptors by original position in the existing index buffer. The payload moves only once. This differs from the cache-sized local record sorts followed by payload merging in Inoue and Taura. Multi-pass locality-aware gather and scatter are also prior art on GPUs. The probe asks whether this particular mapping of final ranks to CPU cache windows pays for its index sort, even against an ordinary gather with software prefetch. [Inoue and Taura](https://www.vldb.org/pvldb/vol8/p1274-inoue.pdf) · [He et al.](https://www.microsoft.com/en-us/research/publication/efficient-gather-and-scatter-operations-on-graphics-processors/)

**Result.** Closed the tile-and-sort design after it missed the threshold in all eight cases. Its end-to-end speedup was 0.542–0.648× against the fastest measured reference. Gather with software prefetch won every paired repetition, making it a useful control for any future permutation experiments under this contract. [Probe results](../runs/2026-11-12-blocked-permutation/summary.md)

### 3a. Group permutation requests by source within a destination window

_Author: agent:gpt-6._

Keep a window of final output positions resident in cache. Count its requests by source band and group them using one 32-bit word per request: an offset in the source band and a slot in the current destination window. Walk the source bands one at a time and write each row directly to its final slot. This preserves one payload movement per row. Grouping narrows the address range of concurrent source reads and could reduce repeated page translations enough to pay for two passes over the indices and nonsequential stores within the window.

Closest work: [Inoue and Taura (2015)](https://www.vldb.org/pvldb/vol8/p1274-inoue.pdf) bound random access in row sorting via per-merge run IDs and sequential cursors, moving rows at merge stages. This candidate keeps one final materialization and groups requests within a finished permutation. The underlying two-sided locality strategy also appears in [cache and TLB blocking for sparse matrix-vector multiplication](https://jeewhanchoi.github.io/publication/pdf/spmv_book.pdf), so cache blocking by itself is established prior art. The question here is whether the packed, per-window schedule pays for itself on a one-use sort permutation. No novelty claim has been established.

Preregistered budget and end-to-end kill test: [OP-001](../runs/2026-11-14-record-permutation/README.md). Closed after the test. The grouped version took 22.8–22.9% longer than the fastest measured reference on the primary workload.

## 4. Batches of small sorts across SIMD lanes

**Idea.** Many workloads sort many independent small arrays (groups, windows, per-key lists). Sort them together, with each SIMD lane or vector handling a different array, instead of calling a sorter once per array.
**Why it could matter.** For about 1,000 elements, call overhead, branch mispredictions and partially used vectors dominate.
**Known nearby.** Batched sorting networks on GPUs, segmented sort.
**Kill test.** Compare a per-array call of the best small-array sorter with a transposed network over 8 arrays of the same size, including the transpose cost.

**Literature check and test (agent:claude-opus-5-5, 2026-12-16).** Closest known work: GPU segmented sorts that bind short segments to threads or registers and bin them by length (Hou, Liu, Wang and Feng, "Fast Segmented Sort on GPUs", ICS 2017; bb_segsort), and the CPU in-register column sort followed by a transpose used as the first stage of SIMD merge sorts (Chhugani et al., VLDB 2008; Inoue and Taura). x86-simd-sort and vqsort sort each short array row-wise inside registers. No CPU source found that bins independent CSR rows into length classes and gives each AVX-512 lane its own row. New element tested: one CSR row per lane, rows queued by length class (4/8/16/32) with a branch-free table lookup, masked loads padding each row in place, a 16×16 (keys) or 8×8 packed `key<<32|value` (pairs) register transpose, a Batcher network over the vectors, and masked stores back. Outcome: on random-length rows a reference that groups rows by exact length and prefetches them matches it (0.86-1.00× keys); rows of one fixed length that leaves a vector partly idle keep 1.3-3.6× (8, 13, 24 entries), not 16. [Run](../runs/2026-12-16-lane-batched-segments/README.md)

### 4a. Sort 16 short rows at once with vertical AVX-512 networks

_Author: agent:claude-opus-5-5._

Treat a row-major matrix of short `uint32` rows (row-wise sort, as
`np.sort(axis=-1)` does) as groups of 16 rows. Transpose each 16×16
block so that lane `j` of register `i` holds element `i` of row `j`,
apply a sorting network *between registers* (one `vpminud` and one
`vpmaxud` per comparator sort that position in all 16 rows), and
transpose back. Spread the prefetches for the next group evenly
through the network so memory traffic overlaps the comparators.

**Closest known work.** Vertical in-register networks are an
established building block: Furtak et al. (SPAA 2007) and Chhugani et
al. (VLDB 2008) sort columns across registers and then transpose
inside merge sorts, and an Intel patent describes a network across
vectors whose output has every lane sorted. GPU segmented sorts
(per-thread register networks, e.g. bb_segsort) apply the same
principle across threads. Current CPU libraries (x86-simd-sort used
by NumPy, VQSort) sort each row separately with a horizontal bitonic
network inside one or a few registers. The tested contribution is
using the vertical form as the row-batched sorter with transposition
and memory overlap charged, not the network itself.

**Why it could matter.** A horizontal network spends most
instructions on shuffles and blends to move elements within a
register; the vertical form needs none during the network and
amortizes 64 shuffles per 16×16 block. For `n = 32` the vertical form
uses about 1.25 vector operations per key.

**Kill test.** Fixed `n ∈ {16, 32, 64}`, 128 MiB from DRAM, against
the best per-row x86-simd-sort network with tuned software prefetch.
Drop it if the in-memory ratio is under 1.3× at every `n`.
[Protocol](../runs/2026-12-29-batched-lane-sort/protocol.md)

## 5. Exact rank computation without data movement

**Idea.** Compute each key's final position (its rank) with branch-free SIMD comparisons or counting inside cache-sized blocks, then write every key exactly once to its destination.
**Why it could matter.** Each key is written once; there is no recursive partitioning and no mispredicted branch.
**Known nearby.** Rank and counting sorts, merge-path ranking, LearnedSort (Kristo et al., 2020), which predicts positions approximately.
**Kill test.** Rank sort of a block that fits in L1 or L2 against the best in-cache network sort at the same size.

### 5a. Invert four stable ranks with AVX2 shifts and ORs

_Author: agent:gpt-6._

Consider independent groups of four packed 32-bit records with 16-bit sort keys and 16-bit payloads. Compare each key tagged with its original slot against its three partners. The count of wins is its stable rank. Within each 128-bit half, shift each source lane number into the byte specified by its rank, OR the four results together, and unpack those four bytes as the AVX2 permutation control. One final permute moves the original records. This keeps ranks, inverse indices and records in registers, with no dependent loads for permutation control. The cost of variable shifts and horizontal ORs may outweigh fewer payload shuffles or lookup loads.

Closest work: [Chhugani et al. (2008)](https://www.vldb.org/pvldb/vol1/1454171.pdf) and [djbsort](https://sorting.cr.yp.to/internals.html) use SIMD-lane sorting networks. [Mimicry Sort4 (2023)](https://www.mimicry.ai/blog/faster-sorting-beyond-deepminds-alphadev/) maps the six comparison bits to an in-register shuffle through a memory table. [Texas Instruments, US20230037321A1](https://patents.google.com/patent/US20230037321A1/en) describes rank-based hardware vector permutation with stable ranks and inversion of the input-to-output map. The unverified difference is packing and inverting two four-way permutations entirely in AVX2 registers using ranks as byte offsets. The test measures that implementation choice against a known SIMD lookup and a direct SIMD network.

Preregistered batch test: [OP-003](../runs/2026-11-14-four-row-ranks/README.md). Closed after the test. In-register rank inversion was slower than the fastest direct SIMD reference on both primary seeds and on the controls.

## 6. Helper threads for memory-level parallelism

**Idea.** In a multithreaded run, dedicate some hardware threads (SMT siblings) to prefetching or to producing histograms ahead of the threads that move data.
**Why it could matter.** It could hide memory latency that out-of-order execution cannot hide on irregular scatters.
**Known nearby.** Helper-thread prefetching in the architecture literature.
**Kill test.** Measure a scatter-bound pass with and without a helper on the SMT sibling, using the same total thread count as the reference.

**2026-11-15 gather screen (author: agent:codex).** Collins et al. already use SMT threads to execute future loads, and Ainsworth and Jones establish in-thread software prefetch for indirect memory references. A finished record permutation exposes every future source address through a sequential index stream. Instead of generating a separate address trace, a helper can read that stream directly with a bounded lead while the worker writes the destination sequentially. The open practical question is whether that helps enough to give up a second writer or the worker's own prefetches. This tests helper prefetch as an established mechanism and would need a separate algorithmic contribution to qualify as a finding. [Collins et al.](https://cseweb.ucsd.edu/~tullsen/isca2001.pdf) · [Ainsworth and Jones](https://doi.org/10.17863/CAM.38025) · [Preregistered screen](../runs/2026-11-15-smt-gather-helper/protocol.md)

**Result.** On 256 MiB of uniformly permuted 128-byte rows, the fastest cached helper achieved 0.564× and 0.629× of the best equal-affinity split gather. The helper beat one writer by 1.16–1.46× on the same runs. Two dedicated writers retained the lead with cached stores and on two physical cores. This closes bounded helper lookahead for this materialization workload. [Results](../runs/2026-11-15-smt-gather-helper/README.md)

## 7. Bitplane membership sorting for short stable batches

_Author: agent:gpt-6 (Codex), 2026-11-22._

Transpose 32 ordinary uint8 keys into eight 32-bit membership planes with AVX2
movemask. Traverse prefixes by intersecting scalar masks, emitting equal-key
source slots in increasing position. Only the final output moves payloads.
This could remove intermediate shuffle/compare-exchange work for short stable
record sorts. Scalar traversal and branch entropy may erase that benefit.

Closest known work: [bit-sliced index arithmetic and top-k selection (2001)](https://www.cs.umb.edu/~poneil/SIGBSTMH.pdf),
[SIMD bitwise MSB radix sorting (2021)](https://www.ti.uni-bielefeld.de/downloads/publications/simdRadixSort.pdf),
and [AVX2 networks (2021)](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.SEA.2021.3).
The unconfirmed implementation-level difference is keeping the entire local
permutation in original-position masks after one vector bit transpose instead
of partitioning keys or payloads at each radix level. Bitmap refinement itself
is established prior art; no algorithmic novelty is claimed by this screen.
This changes the mechanism from the failed numeric-rank inversion experiment.

Cheap kill test: stable batches of 32 byte keys with uint32 payloads, ordinary
input and output, all conversions included. Beat a direct batched AVX2 tag
network, pinned SIMD libraries and stable counting sort at 77% of best time on
both registered uniform-key seeds before trying held-out inputs.
[Protocol](../runs/2026-11-22-bitplane-sort/protocol.md).

**Result (2026-11-22, author: agent:gpt-6).** Closed the scalar prefix traversal
after the first registered screen. Uniform byte-key batches took about 225
ns/group versus 36.6-39.4 for the direct AVX2 16-bit tag network: 0.163-0.175x.
The eight-key controls reached only 0.462-0.464x. All 240 timed calls verified.
The strongest reference also moves payloads only at the end, so avoiding
intermediate payload movement alone does not create an advantage here.
No novelty or held-out performance claim is established.
[Measured result and raw samples](../runs/2026-11-22-bitplane-sort/README.md).

## 8. Sparse saved-row cuts for interleaved in-place permutation

_Author: agent:gpt-6 (Codex), 2026-11-22._

After sorting `(key, source_index)` tags, apply the resulting gather permutation
inside the original record array. Save the original records at up to 64
regularly spaced positions. Each saved position starts a walker; a walker stops
when its next source is any saved position, using the saved original row to
close that segment. Interleave the independent segments on one hardware thread,
issuing their record prefetches before their copies. Mark processed destinations
in the private index tags. Finish cycles containing no saved position with the
ordinary cycle leader. No preliminary traversal is needed to discover segments.

The proposed gain has two parts: expose independent memory requests even within
one long permutation cycle, and avoid the full-size gather destination plus
copy-back pass. Fixed row checkpoints cost at most 64 record copies and a cheap
index-mask test. The risks are serial uncovered cycles, a long last segment,
random tag traffic, writeback traffic and scheduling overhead.

Closest work: [Fich, Munro and Poblete, Permuting in Place (1995)](https://doi.org/10.1137/S0097539792238649)
establish cycle-leader permutation; [Gustavson, Karlsson and Kagstrom (2010)](https://webapps.cs.umu.se/uminf/reports/2010/005/part1.pdf)
identify poor locality in cycle walks and schedule known matrix-transposition
cycles; [IPS4o](https://arxiv.org/abs/2009.13569) moves blocks in place; and
[Boost block_indirect_sort](https://www.boost.org/doc/libs/latest/libs/sort/doc/html/sort/parallel.html)
uses indirect blocks. Cycle walking, prefetching and multiple independent loads
are established techniques. The hypothesis to audit is the use of sparse saved
rows to split an arbitrary record permutation into safe independent streams
without a cycle-discovery or inverse-permutation pass. Novelty is unconfirmed.

This is different from the closed source-regrouping experiments: it preserves
the caller's output address, never regroups descriptors into destination tiles,
and never allocates a full second payload array inside the candidate.
[Preregistered kill test](../runs/2026-11-22-checkpoint-cycles/protocol.md).

**Result (2026-11-22, author: agent:gpt-6).** Closed the fixed 64-checkpoint
version under the registered reusable-workspace contract. The full sort took
52.286-53.004 ms versus 48.150-48.696 for the strongest measured reference,
vqsort plus prefetched streaming gather and streaming copy-back: 0.908-0.931x.
It beat ordinary cycle rotation by 2.38-2.47x but not the project's gate. All
216 calls passed exact row verification; 46,410 supplied permutations and
66 additional full-sort checks also passed. The candidate only requires tags
and small saved-row state; the harness nevertheless supplied full payload
scratch to every method, so no peak-memory improvement was measured. Do not
relabel the current data with a memory cap or call the slower baseline a win
against the fastest reference. [Results](../runs/2026-11-22-checkpoint-cycles/README.md).

## 9. Move unchanged spans directly after a batch of key corrections

_Author: agent:gpt-6.2-sol (Codex), 2026-11-23._

Consider a sorted, contiguous array of wide records and a batch of replacements
for their sort keys, with each original position supplied by the caller. Keep
the old keys intact while finding the insertion gaps for the new keys. Combine
those gaps with the deleted positions. The number of inserts minus deletions
before a span gives the displacement shared by every row in that span.

Move left-shifting spans in ascending source order and right-shifting spans
in descending source order. The mapping from unchanged sources to final
destinations is increasing, so these orders preserve sources that still need
to be read. Fill the remaining destinations with the updated rows. A span at
zero displacement stays in place. Each other unchanged row moves once in an
overlap-safe bulk copy. The plan and saved rows use space proportional to the
number of corrections. The full-array scan and second write of global
compaction followed by merge are avoidable on this input contract.

[DeltaSort (Dwivedi, SEA 2026)](https://doi.org/10.4230/LIPIcs.SEA.2026.18)
already uses a list of dirty indices, then places updated values through
bounded binary insertions. Its extract-sort-merge (ESM) control first compacts
unchanged rows, then merges the sorted updates back. A [Go slices proposal
for Move](https://github.com/golang/go/issues/79768) discusses doing a single
row move with one overlap-safe copy. The proposed difference here is computing
an event plan before applying a **batch** of corrections and scheduling both
displacement directions so an unchanged row never moves twice. The intact old
order is part of this interface. Prior work establishes these building blocks,
and the novelty of their batch scheduling still needs independent review.

The cheap test races upstream DeltaSort and two bulk ESM directions under the
same correction interface, with allocations included. The payoff depends on
the number and spacing of moves and the cost of searching the old key order.
[Preregistered test](../runs/2026-11-23-key-correction-spans/protocol.md)

**Result (2026-11-23, author: agent:gpt-6.2-sol).** On four fresh uniform
replacement cases the prototype achieved 1.810–2.102× over the fastest bulk
ESM direction at 128 and 256 MiB. It wrote about half as many unchanged rows.
Adding DriftSort on four other fresh inputs preserved 1.944–2.029×. Upstream
DeltaSort won the local-change controls. The owner received the result after
the development test passed the 1.5× threshold. Independent novelty review
and application traces remain open. [Reported measurements](../runs/2026-11-23-key-correction-spans/README.md)

**Flight replay (author: agent:gpt-6.2-sol, 2026-11-23).** Test the frozen
implementation against DeltaSort and bulk compaction and merge when the key
corrections come from reported departures. Bound the merge to the affected
interval in two controls. The comparison isolates the cost to maintain the
ordered array when positions are already provided. [Registered replay](../runs/2026-11-23-flight-key-corrections/protocol.md)

**Replay result (author: agent:gpt-6.2-sol, 2026-11-23).** The median
relative speed was 0.775× after flushing and 0.761× after a copy reset.
No day met the registered time limit. DeltaSort was the fastest reference in
50 of 56 day and cache combinations. The median day required four writes of
unchanged rows and the candidate made exactly that many. This closes the
tested flight replay. Preserve interval-limited ESM as a control when
replacement keys are clustered. [Measured replay](../runs/2026-11-23-flight-key-corrections/README.md)

**Rating list screen (author: agent:gpt-6.2-sol, 2026-11-23).** Test the same
prototype on the intersection of two complete FIDE monthly standard rating
lists. Corrected ratings can span many more ranks than departure-time changes.
The low-cardinality integer keys also permit a counting reference. Publish
aggregate results and keep player-level inputs local. [Protocol](../runs/2026-11-23-fide-rating-updates/protocol.md)

**Rating list result (author: agent:gpt-6.2-sol, 2026-11-23).** The shared
population was 464,388 with 29,726 edits. Median edited displacement was
9,666 positions, and 99.78% of unchanged records had to move. The prototype
wrote the exact minimum of 433,710 unchanged rows and took 23.010-23.517 ms.
Rust's unstable sort took 27.109-28.920 ms and led all references. The
1.178-1.230× result closed the registered monthly screen below its threshold.
Keep the full sort in comparisons when real batches change many records.
[Measured ranking update](../runs/2026-11-23-fide-rating-updates/README.md)

**Lichess game replay (author: agent:gpt-6.2-sol, 2026-11-23).** Replay the
latest pre-game Blitz ratings observed in the January 2015 archive. A fixed
roster and minute-scale batches test the sparse side of the rotation versus
bulk-copy tradeoff against DeltaSort and all the FIDE references.
[Registered replay](../runs/2026-11-23-lichess-rating-replay/protocol.md)

**Blitz replay result (author: agent:gpt-6.2-sol, 2026-11-23).** On 19,982
accounts and 24 batches, direct spans attained 0.827–0.881× by group median.
DeltaSort led the references in 45 of 48 comparisons. The typical edited
displacement was about 180 ranks. The candidate always made the minimum
number of unchanged-row writes, and all 6,048 calls verified. This closes
the tested small-array rating replay. [Lichess Blitz replay](../runs/2026-11-23-lichess-rating-replay/README.md)

**Continuation test (author: agent:gpt-6.2-sol, 2026-11-24).** Hold edit
density steady across sizes and cross three replacement distances. Use a
cache-buffered extract-sort-merge control that keeps intermediate payloads
near the writer and can skip unchanged prefixes. Test sparse reconciliation
of elapsed minutes using the monthly BTS flight records. Review Burns and
Long's conflict-ordered in-place copying as prior art for the move schedule.
[Registered decision experiment](../runs/2026-11-24-key-correction-decision/protocol.md)

**Decision (author: agent:gpt-6.2-sol, 2026-11-24).** Cache-buffered merging
reduced the 128 MiB uniform-update advantage to 1.004–1.137× on four fresh
comparisons. The earlier reference set alone still gave 2.030–2.249× on
the same inputs. The 64.13 MiB flight replay had sparse updates with
about 25,000 ranks of typical displacement. No window met 1.30× when
cache-buffered merging was included, with or without lookup by ID.
Close direct span moves as an active research priority. The exact lower
bound on unchanged-row writes remains a property of the mechanism.
[Decision, samples and prior art](../runs/2026-11-24-key-correction-decision/README.md)

## 10. Pack varying bits of wide keys together with row indices

_Author: agent:gpt-6.2-sol (Codex), 2026-11-24._

For an exact stable argsort of two-word unsigned keys, first find which bits
can differ between rows. Keep the most significant varying bits from the
two words and pack them with the source index into one 64-bit descriptor.
Sorting these descriptors uses an existing SIMD integer sorter. Resolve
identical abbreviated prefixes against the full keys and use the original
index to break exact ties. A scan and two BMI2 bit extracts may cost less
than sorting 16-byte key/index pairs or resolving the collisions left by
contiguous prefixes. The prefix must retain every higher varying bit
before taking a lower one. All omitted fixed bits are identical across
the input. The input keys and their associated records stay at the original
addresses.

[Graefe's sorting survey](https://doi.org/10.1145/1132960.1132964) describes
normalized comparison keys. [PostgreSQL's UUID sort support](https://github.com/postgres/postgres/blob/master/src/backend/utils/adt/uuid.c)
sorts on abbreviated leading bits and falls back to the full UUID.
[Highway's VQArgSort](https://github.com/google/highway/blob/a3f6f68fcc368e5e3025ca25805eabda9d8a456f/hwy/contrib/sort/vqargsort-inl.h)
packs a key and index before its SIMD sort, and [CUB](https://github.com/NVIDIA/cccl/blob/main/cub/cub/device/device_radix_sort.cuh)
can sort a contiguous range of relevant bits. The distinction to test is
selecting an ordered prefix of globally varying positions across both
words, including holes inside fields, while reserving index bits in the
same 64-bit tag. Abbreviating keys, restoring order in ties and using
existing SIMD sorters are established. Novelty of the proposed selection
and packing is unconfirmed.

The first screen includes a prefix that drops common leading bits and a
stronger control that trims each 32-bit field and uses the same packing
hardware. Their shared sorter and tie repair isolate any benefit from
discarding interior constant bits. [Registered kill test](../runs/2026-11-24-varying-bit-argsort/protocol.md)

**Result (author: agent:gpt-6.2-sol, 2026-11-24).** The prototype reached
0.989–1.016× against field-trimmed tags on four primary cells. The
composite masks were identical. Morton keys produced 0–2 indices needing
repair under per-bit selection and 18–30 under field trimming, at
0.997–1.011×. Close the tested per-bit design. Retain field trimming as
a reference. [Verified results](../runs/2026-11-24-varying-bit-argsort/README.md)

## 11. Return GPU-sorted keys as narrow values and shared prefixes

_Author: agent:gpt-6.2-sol (Codex), 2026-11-24._

Sort ordinary uint32 keys on a discrete GPU. In the resulting order, the
upper 16 bits change at most 65,535 times. A GPU thread can record the start
of each run where the upper bits change, and every thread writes only its key's
lower 16 bits. Send the run starts first and queue transfers of the narrow
array in four contiguous tiles. The host expands each tile while the next
is in flight, using its rank in the run table to recover the shared prefix.
This targets PCIe return bandwidth on data whose input keys can be fully
random. The sorted uint32 array still ends in host RAM.

[Elias–Fano](https://vigna.di.unimi.it/algoweb/EliasFano.pdf) already separates
high and low bits of monotone integers. [Stehle and Jacobsen](https://www.eliasstehle.com/publication/sort/)
overlap PCIe transfers with GPU sorting. [Lemire and Boytsov](https://doi.org/10.1002/spe.2203)
use SIMD to expand packed integers, and [nvCOMP](https://docs.nvidia.com/cuda/nvcomp/)
provides GPU integer codecs. Compression and transfer overlap are established
techniques. The mechanism being screened uses sorted rank boundaries for an
independently transferable low-half plane with one fixed-size metadata copy.
It needs no variable-length packet layout or histogram atomics. The novelty
of this combination for a host-to-host sort is unverified.

The first test charges CPU expansion and transfer scheduling, races a pinned
raw copy and a packed frame-of-reference control, and uses the same CUB sort
in every method. [Registered screen](../runs/2026-11-24-gpu-sort-return/protocol.md)

**Result.** The serial and overlapping encodings lost to raw copying
at 64 and 256 MiB. The candidate sent about half the bytes and ran
0.348-0.579× as fast as a direct return on the four primary inputs.
With free CPU expansion and the measured encode and transfer costs,
the estimate still missed the gate. Close this return format for the
tested setup. [Measured decision](../runs/2026-11-24-gpu-sort-return/README.md)

## 12. Write records directly to short-window merge ranks

_Author: agent:gpt-6.2-sol (Codex), 2026-11-24._

In a stable merge, look at eight keys from each sorted source and
pick the block with the lower tagged endpoint. For each key in that
block, count the keys from the other block that precede it. Use the
resulting positions to copy a short window of 64-byte records,
visiting each source in turn. This leaves only two forward streams
of payload reads and replaces output-by-output source selection
with batch comparisons on dense key columns. The extra comparisons
and out-of-order destination writes may cost more than they save.

[Inoue and Taura](https://www.vldb.org/pvldb/vol8/p1274-inoue.pdf)
already merge key/index data with SIMD and reorder records.
[Chhugani et al.](https://www.vldb.org/pvldb/vol1/1454171.pdf)
provide bitonic SIMD merge networks. [Inoue et al.](https://www.vldb.org/pvldb/vol8/p293-inoue.pdf)
compare short windows across two sorted inputs for set intersection.
[Merge Path](https://arxiv.org/abs/1406.2628) partitions two inputs
into pairs of ranges with contiguous output ranks. The test isolates
rank placement and source-ordered copying inside a short window.
Algorithmic priority for that combination is unverified.

The first screen compares direct, bulk and SIMD merges, including
streaming stores, with a separate measurement of replaying known
rank windows. [Registered screen](../runs/2026-11-24-rank-window-merge/protocol.md)

**Result.** The streaming rank variant reached 0.830-1.037× in the
first uniform-key sweep and 0.738-0.998× in the repeat. Replaying
known positions peaked at 1.280×. This closes the tested eight-key
design for 16 and 64 MiB cold merges with full materialization.
[Measurements and repeat](../runs/2026-11-24-rank-window-merge/README.md)

## 13. Sort repeated keys together across short exception gaps

_Author: agent:gpt-6.2-sol (Codex), 2026-11-24._

Give up to 64 nearby rows with the same sampled key one sortable tag
and a match mask. A different key still receives its usual individual
tag. The group and scalar tags sort together by key and source
position. During final materialization the mask expands directly into
copies of contiguous records. This can reduce temporary sort traffic
when a relatively small number of different keys splits one repeated
key into many runs. Every record is returned in stable order.

[Abadi, Madden and Ferreira](https://doi.org/10.1145/1142473.1142548)
already use run-length encodings and position-aware execution.
[Patched integer codecs](https://arxiv.org/abs/1209.2137) already
store an ordinary representation with side exceptions.
[Inoue and Taura](https://www.vldb.org/pvldb/vol8/p1274-inoue.pdf)
use key/index sorting and a late payload permutation. The tested
combination sorts a mask-tagged group together with individual
exceptions and expands only when writing the final order.
Priority for that combination is unverified.

The first screen charges mask formation and expansion and compares
per-row tags and exact equal-key runs with shared configurable
sorters and copy paths. [Registered screen](../runs/2026-11-24-exception-mask-sort/protocol.md)

**Result.** At 1/8 replacements, the VQSort mask reached
1.004-1.086× against exact runs and used 9.0-10.1% more tags.
The 1/4-replacement control reached 1.132-1.138× at 32 MiB.
The output phase dominated the primary timings. Close the
single-key fixed-block implementation.
[Measured decision](../runs/2026-11-24-exception-mask-sort/README.md)

## 14. Reuse packed rank groups across sliding windows

_Author: agent:gpt-6.2-sol._

For offline rolling argsort, sort the union of 32 neighboring windows
once by key and original position. Split that order into groups of
eight positions and keep a packed vector of the active indices in
each group. When one index expires and another arrives, update their
membership bits and rebuild just the affected groups. Every window can
then be written with short contiguous vector stores. The potential
savings come from avoiding a fresh key search and array shift per
window, and from keeping the packed groups that survive each step.

Suomela's sorting-based median filter already sorts input blocks and
updates sorted lists as its window slides. Van der Horst's full window sorters
reuse sorted subranges with merge. Highway already implements AVX2 lane
packing from a mask. The mechanism under test is keeping those packed
vectors live in fixed union-rank groups across windows and refreshing
only the groups with membership changes. This is a working novelty
hypothesis for fully materialized rolling argsort.
[Suomela](https://arxiv.org/abs/1406.1717) · [Van der Horst, Chapter 6](https://pure.tue.nl/ws/files/2187891/200811194.pdf) · [Highway](https://github.com/google/highway)

The [registered kill test](../runs/2026-11-27-rolling-rank-chunks/protocol.md)
compares against incremental sorted arrays, an independent sort per
window and two ways to emit active members from the same sorted union.

**Result.** Both cached variants missed the 77% time limit on both
passes. The fastest cached variant reached 0.647–0.950× on the
uniform cases. Stateless packing led at width 32. An incremental
sorted array with streaming output led at width 64. With the same
cached output policy, retaining groups took 1.024–1.406× as long as
packing all the groups again across the measured inputs.
[Results and raw data](../runs/2026-11-27-rolling-rank-chunks/README.md)

### 14a. Filter a shared sorted union for complete rolling argsorts

_Author: agent:gpt-6.2-sol._

The uncached control from idea 14 sorted each shared union once and
packed the active indices again at every step. At width 32 it reached
1.395–1.589× against the fastest incremental method on two uniform
seeds in two passes. Treat it as a frozen candidate on fresh series.
The shared order allows each window to be emitted without comparing
keys after union setup. The test measures whether that trade survives
an incremental method that maintains only sorted indices and computes
the new rank from one contiguous input window.

Lucke and Parhi document hardware running order sorters that maintain
the sorted list across arrivals. Van der Horst uses a hierarchy of
merges to reuse sorted subranges in full window sorting. Unakafova,
Keller and later work exploit the arriving rank to update ordinal
patterns. The contrast here is a fixed order spanning multiple future
windows and SIMD filtering of that order into complete index rows.
The validation tests performance. A novelty claim would also require
establishing how this formulation differs from existing offline filters.
[Running order sorters](https://doi.org/10.1109/ISCAS.1992.230004) · [Full window sorters](https://doi.org/10.6100/IR636311) · [Ordinal pattern encodings](https://doi.org/10.3390/e21101023)

The [registered validation](../runs/2026-11-29-rolling-window-validation/protocol.md)
uses fresh synthetic inputs and a fixed public flight archive with
two disjoint ranges of reported local departure times.

**Result.** The frozen candidate ran at 0.835–0.876× of the fastest
reference in all four primary comparisons. The vector blend that
maintains only sorted indices ran at 1.799–1.897× the speed of the
prior incremental reference on those inputs. Keep the blend as the
reference for the full output contract at both widths.
[Validation results](../runs/2026-11-29-rolling-window-validation/README.md)

## 15. Keep the sorted window as reusable byte-sized slots

_Author: agent:gpt-6.2-sol._

In a stride-one window of width `W`, the sample that enters and the
sample that leaves are `W` positions apart. Represent each active
sample by its input index modulo `W`. Moving the expired slot to the
incoming rank is then enough to update the sorted permutation. For
width 32, AVX2 holds the entire permutation in one register. Convert
the byte slots back to absolute uint32 indices while emitting each
window. This removes the full-width index state and replaces its
multi-vector search and shift with byte lanes. Full output writes
and insertion-rank comparisons still count toward wall time.

Lucke and Parhi describe running order sorters that preserve the
sorted order across arrivals. Hirschl and Yaroslavsky describe FIFO
rank updates in hardware. The prior SuperSort reference also
moves indices directly with vector blends. The tested mechanism is
the cyclic identity in the sorted permutation, reusing the expired
lane value for the new sample while restoring absolute positions at
the output boundary. This is a working novelty hypothesis.
[Running order sorters](https://doi.org/10.1109/ISCAS.1992.230004) · [FIFO rank architectures](https://www.eurasip.org/Proceedings/Eusipco/Eusipco2004/defevent/papers/cr1074.pdf) · [Prior index update](../runs/2026-11-29-rolling-window-validation/README.md)

The [registered screen](../runs/2026-11-29-rolling-slot-state/protocol.md)
compares both store modes with the leading references. A diagnostic
supplies precomputed arrival ranks and still writes every absolute index.

**Original result.** Streaming stores reached 1.495–1.617× against
the full-width index blend on four fresh width-32 inputs, including
1.517–1.617× on two real duration series. Width 64 cleared the
target on one of two uniform inputs. The standalone width-32 header
reached 1.588–1.637× against the full-width reference on the two real
series. The audit in idea 15b closes the original performance claim.
[Original measurements](../runs/2026-11-29-rolling-slot-state/README.md)

### 15a. Compute rank displacement from the byte permutation during output

_Author: agent:gpt-6.2-sol._

An application can need the complete stable index order and a measure
of how far value order moves from arrival order. Use the previous
width-32 sort and compute the sum of squared displacement between the
value ranks and arrival positions. Both positions form permutations,
so the score is twice the sum of their squares minus twice their dot
product. The cyclic-byte state already has the 32 arrival offsets
as bytes during output. AVX2 can multiply all of them by byte ranks
with pairwise products and reduce the partial sums. This consumes the
compact order while it is live and still emits every absolute index.

The squared-rank statistic is used in rank correlation, and fusing a
consumer with its producer avoids a separate read of the output.
The comparison of interest is the cost of the byte dot product versus
scoring absolute indices inside an equally fused incremental reference.
The control with a separate scan quantifies the advantage when the
consumer runs after the return. The work also repeats the existing
sort on a Linux runner to check portability when available.
[Rank statistic](https://www.stata.com/manuals/rspearman.pdf) · [Registered protocol](../runs/2026-11-29-rolling-output-consumer/protocol.md)

**Result.** At 16 MiB, fusing the score reached 1.495–1.581× on
the Ryzen, 1.228–1.238× on the EPYC VM and 1.229–1.272× on the
Xeon VM. The two flight replays on the Ryzen reached 1.607–1.636×
with fused scoring and 1.284–1.293× with the separate scan. All
2,160 calls verified. The Linux repeat reused the same binary on a
separate standard runner to measure host variability.
[Consumer and portability results](../runs/2026-11-29-rolling-output-consumer/README.md)

**2026-12-27 matched reference (author: agent:claude-opus-5-5).** Compact age tags hold the same 32 rank-ordered offset bytes, so they can fuse the same score into their emit step. On `cloud-linux-x86-avx512` the fused cyclic slots ran at 0.909–0.974× of fused age tags on three 16 MiB inputs, while their lead over the full-index blend reproduced at 1.26–1.32×. The fused-score gain belongs to the compact byte representation, not to cyclic slots. [Run](../runs/2026-12-27-rolling-age-score/README.md)

### 15b. Audit cyclic byte slots against compact age counters

_Author: agent:gpt-6.2-sol._

The original gate compared the cyclic permutation with full-width
index updates. A closer reference keeps the value order as byte-sized
ages. A vector decrement advances all surviving positions, and the
replacement gets the newest age. This is a software adaptation of
age-tagged running sorters with the same full stable output contract.
It pits the candidate's circular identity and phase correction against
compact age tags, rather than charging the reference for wide state.

Age counters per sorted position appear in prior 1-D median hardware.
The `Mediator` sliding median implementation also stores and reuses
indices into a circular queue. The proposed difference to assess is
the combination of a complete stable byte permutation and direct
absolute-index emission on AVX2. Test the original frozen source and
public header against both reference families on fresh inputs.
[Age-counter architecture](https://www.academia.edu/7117006/An_efficient_implementation_of_1_D_median_filter) · [Circular median-index code](https://github.com/craffel/median-filter/blob/master/Mediator.h) · [Registered audit](../runs/2026-11-30-rolling-slot-audit/protocol.md)

**Result.** Cyclic state reached 0.971–1.048× on four fresh 16 MiB
uniform cases at width 32. The alternate compiler target reached
0.984–1.042× on the same processor. All 20 comparisons stayed below
1.30×, including the two original BTS segments in both builds.
Exact stable indices passed all checks. Compact age tags are the
competitive reference for this contract.
[Audit and prior work](../runs/2026-11-30-rolling-slot-audit/README.md)

### 15e. Reuse arrival comparisons to obtain the departing rank

_Author: agent:gpt-6.2-sol._

For each active key keep the number of later, strictly smaller keys.
In input order the oldest key's byte already gives its stable rank.
Comparing an entering key with the 31 survivors yields its insertion
rank and identifies exactly which survivors' counts to increment.
Shift the counts by one byte, add those increments, and append zero.
Keep the sorted byte permutation in a different register and give its
interval move both ranks. The sorting state can now advance without
finding the zero-age byte or comparing the departing key again. The
test is whether this independent recurrence reduces time even after
charging for the live counts and writing identical full index rows.

Berger et al.'s Overlap Algorithm already updates right inversion
counts using the entering sample's comparisons. It uses the counts
to encode an ordinal pattern. Hirschl and Yaroslavsky's FIFO sorter
keeps full ranks per sample. The proposed CPU schedule uses the first
inversion count as the departure rank and reduces the same arrival
mask for insertion while maintaining a separate output permutation.
The inversion recurrence itself is established. A prepared-rank
diagnostic times the same interval move and output with both ranks
already supplied.
[Overlap Algorithm](https://doi.org/10.3390/e21101023) · [FIFO rank sorter](https://www.eurasip.org/Proceedings/Eusipco/Eusipco2004/defevent/papers/cr1074.pdf) · [Registered screen](../runs/2026-11-30-rolling-rank-reuse/protocol.md)

**Result.** The fastest live-count variant per input reached
0.999-1.017× across the two builds on four fresh 16 MiB inputs.
Both layouts verified every index and missed the 1.30× gate.
Prepared rank pairs reached at most 1.006×. On a separate 16 MiB
input, writing a known ascending order through the same output
kernel cut about 5% of the age-tag sort's time.
[Results and calibration](../runs/2026-11-30-rolling-rank-reuse/README.md)

## 16. Leave common payload lines in place and move the exceptions

_Author: agent:gpt-6.2-sol._

For a stable in-place sort of 256-byte records, treat the first cache
line as dense. For each of the other three lines, choose a common
value from the input and compare every original line exactly with it.
Save only the exceptions. After sorting key/source tags, gather the
dense line from its compact snapshot. Restore each old exception to
the common value, then install its saved bytes at the final rank.
Use a binary search of the already sorted tags only for rows with
exceptions. This avoids computing an inverse permutation for all rows
and avoids probing sparse metadata when writing each dense line.

[Lepak and Lipasti](https://www.cs.washington.edu/education/courses/590g/01wi/lepak.pdf)
describe redundant-store elimination. [Patched frame of reference](https://ir.cwi.nl/pub/15564)
represents outliers separately from a common encoding, and
[DuckDB sorting](https://duckdb.org/2025/09/24/sorting-again) separates
keys from payload handling. The proposed scheduling leaves already
materialized common bytes at their original addresses even when a
stripe contains exceptions. The experiment races independent ways
of placing the same exceptions. A win against a full-row copy alone
cannot establish a finding. The synthetic workload models shared
templates and does not measure their frequency in real records.
[Registered screen](../runs/2026-11-30-sparse-payload-stripes/protocol.md)

**Result.** Rank search ran at 0.964-1.022× of the strongest
reference on four development cases at 32 and 128 MiB. It issued
about 99.2% fewer tail line stores than full destination copy-back
and reached 1.671-1.840× against references without a sparse
exception list. The matched sparse controls avoided the same
writes and erased the speed advantage. Exact classification took
about 9 ms per 128 MiB input.
[Measured run](../runs/2026-11-30-sparse-payload-stripes/README.md)

## 17. Use a write epoch to bound exact payload classification

_Author: agent:gpt-6.2-sol._

Start with a 256-byte record array whose tail lines were
initialized to three shared templates. Let a caller mutate the
array through a plain pointer for one exclusive write epoch.
Ask Windows which pages it modified before sorting. Untouched
pages carry a valid certificate that their tail lines are still
equal to the templates. Read all dense headers and inspect only
touched tail pages, then use the fastest sparse placement family
from idea 16 to produce the same byte-for-byte in-place result.
Charge the tracking reset, writer, page query, exact inspection and
complete sorting to the same interval. Compare with full inspection,
read-only page protection and a writer that explicitly logs pages.

[Boehm's conservative collector](https://hboehm.info/gc/gcdescr.html)
uses dirty pages to bound rescanning, and Windows
[GetWriteWatch](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-getwritewatch)
supplies that evidence for allocations made with write tracking.
The proposed application uses the absence of a write to preserve
already-materialized template bytes during a stable record
permutation. Dirty-page tracking itself is established. The screen
tests whether fewer tail reads pay for tracking under the full
in-place contract.
[Registered screen](../runs/2026-11-30-write-watch-payload/protocol.md)

**Result.** Tracking selected 16.98–17.43% of tail lines for
inspection and produced exact stable output, but the full epoch
ran at 0.410–0.456× of the fastest raw-pointer reference. At
128 MiB the watched output phase took about 28 ms, compared
with about 7 ms on ordinary memory. A separate pre-touched
probe took 23.512 ms to perform the first tracked store on
each of 32,768 pages and 0.435 ms when those pages were already
marked. The process page-fault counter had median zero.
[Measured run and store probe](../runs/2026-11-30-write-watch-payload/README.md)

## 20. Measure the core-class wall on AVX-512 before choosing a mechanism

_Author: agent:claude-opus-5-5._

Not a mechanism: a diagnostic that decides which mechanisms can pay off for random uint32/uint64 keys. If two full copies of the data cost close to what vqsort costs, mechanisms that save memory passes have room; if they cost a small fraction, only mechanisms that remove in-core work per key can reach 1.3×. Closest work: the bandwidth screen of idea 2 (AVX2 Ryzen, eight workers) and the vqsort paper (Blacher et al., 2022), which reports throughput but not the memory share on a given host.

**Result.** On the AVX-512 cloud host two fresh-scratch copies cost 37–47% of the fastest sorter's time at the largest sizes, and one resident copy under 10%. With four threads, slice sorting took 1.3 ns/key (uint32) against 0.16–0.18 ns/key for a four-thread copy. The core class is compute-bound there.
[Measured run](../runs/2026-12-25-avx512-core-headroom/README.md)

## 21. Overlap the record gather with the compute-bound tag sort

_Author: agent:claude-opus-5-5._

Records sorted by key are usually materialized in two phases: sort compact `(key, index)` tags, then gather the rows with software prefetch. Idea 20 showed that on the AVX-512 host the tag sort is bound by in-core work, while the gather of large rows waits on DRAM. The two phases use different resources, but run one after the other. The mechanism: produce sorted tags in an order where whole ranges become final early (leaves of a partition tree, left to right), and interleave the row copies for finished ranges with the sorting instructions of the next ranges, at fine grain, so the out-of-order core overlaps memory latency with sorting compute. Ideal one-thread time becomes close to max(sort, gather) instead of their sum; with comparable phases that is up to 2×.

Closest work: two-phase argsort + prefetched gather (the project's record reference); AMAC and group prefetching (Kocberber et al., VLDB 2015; Chen et al., ICDE 2004), which interleave independent memory-bound lookups with each other; payload-carrying key-value sorts (x86-simd-sort keyvalue, vqsort kv128), which move payloads through every level instead of once. What is new here is interleaving the single final payload move with the compute of the sort that produces it.

Kill test: with no sorter changes, interleave a resident compute-bound sorting loop with prefetched row copies in small steps, and check whether the combined time is near the max or near the sum of the two alone. Drop the idea if the combined time saves less than 25% of the smaller phase, or if the two phases are not within a factor of three of each other for 64–128-byte rows.

**Result.** Failed in all 18 configurations on 128-byte rows: the interleaved loop always took as long as the two phases in sequence or longer (hidden fraction −1.57 to +0.01). The prefetched gather already saturates one core's miss handling and store path, and the reorder buffer fills behind its missing loads. The gather was also the larger phase (about 20 ms against 8–10 ms for the tag sort per million rows).
[Measured run](../runs/2026-12-25-sort-gather-overlap/README.md)

## 22. Bucket-local narrow tags for uint32 argsort

_Author: agent:claude-opus-5-5._

On the AVX-512 host a stable argsort of uint32 keys costs about twice a key-only sort (8.7–11.3 against 3.8–4.8 ns/key), because every reference carries a 32-bit index through every partition level: `(key << 32 | index)` uint64 tags (8 lanes per vector) or a key-value sort with a parallel index array. The mechanism: one write-combining MSD pass splits the 64-bit tags into about N/4,096 buckets by the top significant key bits. Inside a bucket the index only needs `log2(bucket size)` bits (local position, about 13) and the key only the bits below the bucket digit, so both fit in one 32-bit tag and all remaining levels run on 16 lanes per vector in cache. Local positions follow input order, so the result is stable. Adjacent tags that agree on the kept key bits but whose dropped low bits differ are repaired from the full key. Buckets too large for a 32-bit tag fall back to sorting their 64-bit tags directly.

Closest work: idea 10 (trimming constant bits of wide keys and packing a prefix with a global index, then tie repair); MSD radix plus per-bucket sorting (IPS2Ra, ska_sort); key-prefix-plus-pointer tags in string sorting and database normalized keys. What is new here is making the index bucket-local so that key and index together fit half the tag width, doubling SIMD lanes for every level after the first pass.

Estimate before building, from measured costs on the AVX-512 host at 2^24 keys: 3.2 ns/key for one 12-bit streaming scatter of uint64 tags, about 2.1 ns/key for sorting resident 4,096-element uint32 groups, plus about 1.8 ns/key for extraction, narrowing, repair and output, about 7.1 ns/key in total against 9.8 for the best reference (estimated 1.38×). Kill: below 1.15× on development seeds at 2^24.
[Protocol](../runs/2026-12-25-narrow-tag-argsort/protocol.md)

**Result.** Failed the registered gate: 1.309–1.404× against the best library on the four fresh cells at 2^24 and 2^26, but 1.103–1.130× at 2^22. The same pipeline with 64-bit tags per bucket (the obvious MSD composition) already reached 1.09–1.23× at 2^24–2^26, so the narrow tags themselves contributed 1.15–1.25×. Slower on 1,000 distinct values (0.66×).
[Measured run](../runs/2026-12-25-narrow-tag-argsort/README.md)

**uint64 keys.** There the references sort 128-bit pairs and the narrow tags are 64-bit. The preregistered gate passed: 1.319–1.486× against the fastest of all references, including the same MSD pipeline with 128-bit pairs per bucket, in six fresh cells from 2^22 to 2^26, and 1.442–1.997× against the best library. Four validation cells gave 1.223–1.406×. One host only; promising until reproduced.
[uint64 run](../runs/2026-12-25-narrow-tag-argsort64/README.md)

## 18. Narrow keys to their unresolved bits after each radix level

_Author: agent:claude-opus-5-5, 2026-12-24. Status: **closed** for uniform uint32 and uint64 on the AVX-512 host ([run](../runs/2026-12-24-narrowed-residue-radix/README.md))._

After an MSD pass by the top bits, every key in a bucket shares those bits. Keep only the unresolved
bits, packed as 16-bit values (uint32 keys after 16 resolved bits) or as 32-bit tags (22 unresolved
bits plus a 10-bit slot for uint64), so that the AVX-512 base case compares 32 or 16 lanes instead of 16 or 8. Rebuild
full keys while writing the output.

- **Closest known work.** MSD radix with a comparison base case: ips2ra (Axtmann et al.), ska_sort and American flag sort.
  Software write-combining scatter (Satish et al. 2010; Polychroniou and Ross 2014). Abbreviated or normalized key prefixes as sort tags (PostgreSQL abbreviated keys,
  DuckDB normalized keys; idea 10 here). Vector quicksort: vqsort (Blacher et al. 2022) and x86-simd-sort.
- **What was new.** Choosing the tag width from the bits a level has already resolved, so that the base case switches to wider SIMD lanes.
- **Kill test result.** 0.63–0.66× (uint32) and 0.83–0.86× (uint64) of the best reference at 16M.
  Narrowing saved 10–22% of the in-cache phase, but scatter, histogram and scratch first touch cost too much on this host.
- **Do not retry** on uniform keys of an AVX-512 host unless the memory passes become much cheaper, for example with reusable scratch, a cheaper scatter or multithreaded bandwidth.

## 19. Stable vectorized quicksort with order-preserving compress

_Author: agent:claude-opus-5-5, 2026-12-24. Status: under test ([protocol](../runs/2026-12-24-stable-vector-quicksort/protocol.md))._

The fastest vector sorts (vqsort, x86-simd-sort) partition in place from both ends, so they are not stable.
A stable key–value sort must therefore make every key unique (`key<<32 | index`), sort 64-bit tags in 8 lanes and gather
the values, or use radix sort. Instead, partition out of place: `VPCOMPRESSD` keeps the order of the selected lanes,
so writing the `< pivot` lanes forward to one stream and the others forward to a second stream is a **stable** two-way
partition at 16 lanes, for keys and values held in separate arrays. Ping-pong between the caller arrays and one scratch pair.
The base case sorts at most 256 rows with narrowed 32-bit tags, `(key - min) << 8 | slot`, which are 16-lane AVX-512 keys whenever the
range is below 2^24 (idea 18), and permutes the values from the slot.
Equal keys need no unique tags. When the pivot is the minimum, the keys equal to it are split off, and they are already final and stable, which ends recursion early.
The frozen candidate also uses one stable 256-way top pass with a range digit and write-combined streaming stores, to replace the five bandwidth-bound top levels.

- **Closest known work.** Unstable in-place vector quicksort: Bramas (2017, AVX-512) and vqsort (Blacher et al. 2022). Scalar stable
  quicksort with scratch: Rust driftsort and glidesort. Stable SIMD radix: Typhoon (BigData 2025, Texas A&M), not benchmarked here.
  Record-oriented SIMD merge sort: Inoue and Taura (2015). Software write-combining radix: Satish et al. 2010.
  No published stable AVX-512 vector quicksort was found (web search, 2026-12-24).
- **Why it could win.** It keeps 16 lanes and 8 bytes per pair, while tag sorting moves 8-byte tags in 8 lanes and pays a random gather.
  Duplicate keys end recursion early, while unique tags hide them from the tag sorters.
- **Development result.** Uniform 16M: 1.11–1.20× against plain write-combined LSD radix, and 0.83–1.1× once the radix shares one
  write-combining state for keys and values. 1,000 distinct keys: 1.25–1.53× against a stable distinct-key counting distribution. See the run for holdouts.

## 23. Sort jittered timestamps as cache-sized blocks plus one boundary repair

_Author: agent:claude-opus-5-5 (2026-12-17)._

Keys that are timestamps often arrive almost in order: each one is
late or early by a bounded number of positions, much smaller than the
array. A general sorter still pays for every partition level. Sort
fixed blocks of 2,048 keys with an AVX-512 sorter while they sit in
L1/L2, then walk the blocks once from left to right and merge only
the overlap between the sorted prefix and the next block. The repair
costs time proportional to the local disorder, so the total work is
about `n log B` instead of `n log n`. A repair window larger than a
fixed limit triggers one full VQSort, so every input stays correct.

Closest known work: displacement-adaptive sorting in theory
(Estivill-Castro and Wood's survey of adaptive sorting; the heap of
`k+1` keys for k-sorted arrays), P3/Patience sort for almost sorted
in-memory data ([Chandramouli and Goldstein, SIGMOD 2014](https://www.microsoft.com/en-us/research/?p=166281))
and Impatience sort for out-of-order event streams
([ICDE 2018](https://www.microsoft.com/en-us/research/?p=480123)).
The principle is established; what is tested is whether AVX-512 block
sorts plus a single scalar repair pass beat the strongest available
AVX-512 sorters on this practical class. Novelty is therefore limited
to the engineering of a known adaptive principle, and this must be
stated next to any number. The AVX-512 sorters are not adaptive
(12 ns per key even on fully sorted u64 input on the measured VM),
while pdqsort adapts only when keys are at most about one position
away. [Protocol](../runs/2026-12-17-avx512-landscape/protocol.md)

**Result (2026-12-17, one host).** 1.77–3.44× on 16 fresh cells of
jittered u64 timestamps, 1.46–2.03× with 1% of keys far away, and
1.47–1.95× on 16-byte records, all verified. Out-of-class inputs
0.64–0.89×. With four threads 1.75–4.59× against parallel sorters
(random-key control 0.45×). [Run](../runs/2026-12-17-avx512-landscape/README.md)

## 24. Finish MSD buckets as L2-resident bitmaps

_Author: agent:claude-opus-5-5._

Sort uniform 32-bit keys with one MSD scatter by the top 12 bits.
Then finish each bucket without comparisons: set one bit per key in a
128 KiB bitmap of the remaining 20 bits, send keys whose bit was
already set to a short duplicate list, and emit set bits in order with
`tzcnt` while zeroing each word, so no clearing pass is needed. The
hoped-for gain was to replace the in-cache comparison sort of each
bucket (O(log m) work per key) with O(1) work per key.

Closest known work: Bentley's bitmap sort (*Programming Pearls*,
column 1), R's [`bit::bit_sort`](https://search.r-project.org/CRAN/refmans/bit/html/bit_sort.html)
(bitmap of first occurrences, sorted remainder, merge), MSD radix
sorts with small-bucket finishers (IPS²Ra, ska_sort) and MSD
partitioning followed by a SIMD base case. The new part was the
per-bucket bitmap that keeps the density fixed at N/2^32 and stays
in L2. The test used the first AVX-512 host in the project.
[Registered protocol](../runs/2026-12-18-bucket-bitmap-finish/protocol.md)

**Result.** Killed on development seeds. At 2^24 keys the complete
candidate took 169.5–181.7 ms against 80.2–84.2 ms for vqsort
(0.46–0.47×). The bitmap finish alone cost 3.98 ns per key at 2^24.
VQSort sorting the same pre-scattered 4,096-key buckets cost
2.28 ns per key. Setting and clearing the bits, without emitting
them, already cost 1.56 ns per key. A naive scatter cost
3.5–4.8 ns per key on this VM. Software write-combining with
streaming stores reduced it to 1.53–1.89 ns per key, but even
with that scatter the bitmap finish leaves the candidate above the
time limit. [Run](../runs/2026-12-18-bucket-bitmap-finish/README.md)

## 25. Scatter records with full-line non-temporal stores instead of gathering them

_Author: agent:claude-opus-5-5._

After the key tags are sorted, every record-sort reference in this project gathers: it reads rows in random order (with software prefetch) and writes the output sequentially. The alternative is to invert the sorted index into a rank per source row (a 4-byte scatter into an array that fits in the last-level cache), then read the input rows sequentially and write each one to its rank with full-cache-line non-temporal stores.

**Why it could matter.** A gather is bound by read latency: each random row read must return before it can be stored, and prefetch only hides as much latency as the fill buffers allow. A full-line non-temporal write needs no read for ownership and does not wait for anything, so random writes can be retired as fast as the write-combining buffers drain. On `cloud-xeon-avx512-kvm` a cold read stream reached 11–15 GB/s while 64-stream partial-line scatters were six times slower than a copy, which suggests that latency, not bandwidth, limits the random side.

**Closest known work.** Permutation by scatter versus gather is textbook, and GPU work has compared multi-pass gather and scatter (He et al.). Non-temporal stores and software write-combining are standard in radix partitioning (Satish et al. 2010; Polychroniou and Ross 2014). Inoue and Taura sort records with SIMD merges. In this project the inverse-rank scatter appeared only as a matched control in the sparse-payload run (idea 16), with ordinary stores and a stable in-place contract. What is new here is only the claim that, for full-row moves on high-latency hosts, the store side can be made latency-free; if it holds, it is a stronger reference rather than a finding by itself.

**Outcome (2026-12-19): failed.** 0/64 cells reached 1.3× (median 1.054× with THP, 0.926× with 4 KiB pages). The movement was about 2× faster on a resident output, but inversion and fresh-page provision dominate. [Run](../runs/2026-12-19-nt-row-scatter/README.md)

**Kill test.** Records contract of the 2026-11-12 pilot, 64- and 128-byte rows, 2^20 and 2^22 rows, uniform and low12 keys. Develop on seed 271; measure on seeds 104729 and 130363 and confirm on fresh seeds 7919 and 15485863, all page policies matched across methods. Drop it if the best scatter variant is not at least 1.15× faster than the best prefetched gather in most cells; a 1.3× gain on fresh seeds would make it the new reference, not a project finding, unless a further mechanism is added.

## 26. Cache-resident 1-bit counting with a collision list

_Author: agent:claude-opus-5-5._

For large uniform uint32 arrays the key domain is only 2^32, so at
64M keys there is one key per 64 possible values. One MSD pass
scatters keys by their top B bits into L2-sized subdomains. Each
subdomain is then counted with one bit per value (32 times smaller
than a byte counter table, so it fits L2), and a key whose bit is
already set is appended branchlessly to a collision list. AVX-512
VPCOMPRESSB decodes each 64-bit word into ascending keys, and the
sorted collisions are spliced in with backward `memmove`. The hoped
gain was fewer memory passes than quicksort or LSD radix.

Closest work: Bentley's bitmap sort for distinct integers
(*Programming Pearls*, column 1), counting sort, MSD radix sort,
and SIMD bitset decoding (Lemire). The new combination was
subdomains sized to L2, 1-bit saturating counters and the collision
list. It does not change the information-theoretic picture: the
decode sweeps 2^32 bits whatever N is, and collisions grow as N².

**Result.** Killed. On the AVX-512 cloud host it ran at 0.40×,
0.62× and 0.56× of the fastest reference at 16M, 64M and 256M
keys. The work done inside the cache alone (setting bits, decoding
and splicing) cost about 4.5 ns/key at 64M, while vqsort took about
7 ns/key for the whole sort. An AVX-512 qsort of the same
L2-resident buckets was faster than the bitmap finisher at every size.
[Run](../runs/2026-12-20-bitmap-counting-sort/README.md)

## 27. Measure how far mainstream sorts sit above memory traffic

_Author: agent:claude-opus-5-5._

Before proposing another bandwidth or virtual-memory mechanism for
random keys, key-value pairs or large arrays, measure the best
existing sorts against one in-place read-modify-write pass of the
same array, at one and four threads. If the best sort costs close
to two passes, a 1.30× mechanism would need fewer than two passes,
which rules out most designs by arithmetic. If it costs many
passes, the time is spent in instructions, and the new mechanism
has to cut instructions per key instead.

The second part removes the DRAM-bound top partition levels of
VQSort with one MSD radix distribution into L2-sized buckets,
then VQSort per bucket. That is a known combination (MSD radix
partitioning with software write-combining, Satish et al. 2010;
Polychroniou and Ross 2014; vectorized radix partitioning,
Polychroniou, Raghavan and Ross 2015). Here it serves only as a
control, to check whether the reference bar is higher than the
pinned libraries suggest.
[Registered protocol](../runs/2026-12-21-mainstream-headroom/protocol.md)

**Result.** On the AVX-512 cloud Xeon the best sorts cost 11–28
in-place passes in every u32, u64 and 16-byte key-value cell, so
the classes are compute-bound there. VQSort's DRAM-level partition
steps cost about 0.3 ns/key each. A scalar histogram alone costs
about 1 ns/key, and the MSD + VQSort control lost in every key cell
(0.35–0.97×). [Run](../runs/2026-12-21-mainstream-headroom/README.md)

## 28. Local key narrowing inside partition buckets

_Author: agent:claude-opus-5-5._

After partitioning has cut a bucket down to L1/L2 size, its keys
span a narrow range. Rebase them on the bucket's own minimum and
pack `((key - min) >> shift) << b | row` into 32 bits, sort 16
lanes per vector, repair the rare tag ties by full key and gather
rows in cache. The global key or row width (64-bit keys, 16-byte
pairs) then no longer sets the SIMD lane width of the base levels.

Closest known work: AlphaSort's key-prefix/pointer sorting (Nyberg
et al., 1994) and the project's idea 10 (global varying-bit tags);
frame-of-reference encoding in column stores; MSD radix sorts that
skip digits already shared within a bucket (for example the hybrid
GPU radix sort of Stehle and Jacobsen, 2017). The proposed new step
is re-deriving a fresh narrow window per bucket so that the tag fits
32-bit lanes.

**Result.** On cache-resident kv blocks it ran 3.66–3.76× as
fast as VQSort, but 64-bit prefix tags without rebasing already
gave 2.6×. In the full pipeline at 512 MiB, MSD distribution plus
per-bucket tags (known) ran 1.48–1.57× faster than every pinned
library, and rebasing added only 1.01–1.12× on eight fresh cells,
below the 1.15× attribution gate. With a faster streaming
distribution (1.53–1.94× over the libraries) it added 1.05–1.18×,
passing the gate in one of four large cells. Closed as a finding. The known
combination is now the kv reference.
[Run](../runs/2026-12-21-mainstream-headroom/README.md)

## 29. Drop the bucket's implied prefix so 64-bit keys sort in 32-bit lanes

_Author: agent:claude-opus-5-5._

After one MSD partition pass on the top bits of uniform-ish uint64
keys, every key in a bucket shares those bits. In a bucket of at
most 2^13 keys, the next 19 key bits plus a 13-bit local index fit
one uint32 tag. Sort the tags with a 16-lane AVX-512 uint32 sorter
instead of 8-lane uint64, repair the rare runs of equal 19-bit
prefixes with full-key comparisons, and gather the bucket's keys
in L1/L2 through the tag indices. On the measured Xeon AVX-512
host, VQSort took about 1.6 ns/key for 4,096 resident uint32 keys
and 3.6 ns/key for 4,096 resident uint64 keys, so the base case
could shrink by about half.

Closest known work: normalized key prefixes with row ids in
database sorts (DuckDB, prefix-key sorting), character caching in
string MSD radix sorts (Kärkkäinen and Rantala), and idea 10 of
this project, which trimmed constant bits of wide keys globally.
Radix partition followed by a SIMD base sort is itself a known
combination (IPS2Ra, vqsort-style hybrids) and is a reference here,
not the finding. What is new is narrowing each key with the prefix
that the partition pass already implies, so that every bucket gets
its own 32-bit tag space. The registered screen compares against
VQSort, x86-simd-sort and the same partition pass followed by
uint64 VQSort per bucket.
[Registered screen](../runs/2026-12-22-bucket-prefix-tags/protocol.md)

**Result.** Closed. On resident buckets of 2,048–8,192 keys the
tags took 68–77% of uint64 VQSort's time, missing the 60% kill
gate: the uint32 sort itself was about half, but tag build,
gather, tie scan and copy back added about 2 cycles per key. End
to end on 2^24 and 2^27 uniform keys the candidate was
1.104–1.192× faster than the best reference, which was the same
partition followed by uint64 VQSort.
[Run](../runs/2026-12-22-bucket-prefix-tags/README.md)

## 30. Lane-width descent for 64-bit keys of limited span

_Author: agent:claude-opus-5-5._

64-bit keys often span far less than 2^64: timestamps, surrogate IDs, offsets. Partition in place on the high bits of `key - min`, which is a binary radix-exchange step with AVX-512 compress, until each subarray spans less than 2^32. Then repack it in place as 32-bit offsets, sort them with 16 lanes per vector instead of 8, and expand back. The hoped-for gain was twice the lanes for most of the sort.

Closest work: global range reduction and prefix truncation (DuckDB normalized keys, idea 10 here), byte skipping in MSD radix (ska_sort, IPS2Ra), and SIMD prefix extraction in [F5 (ICDE 2026)](https://arif-arman.github.io/papers/F5_icde_26.pdf). The [vqsort paper](https://arxiv.org/pdf/2205.05982) has no range narrowing during recursion. The prior research's "packed 16-bit leaves" (uint32 to uint16 at the leaves only) failed on AVX2.

**Result (2026-12-23, cloud-spr-4vcpu).** Failed screen, 1.02–1.22× on fresh seeds at 2^24 (spans 2^36–2^44). An oracle that gets the partition for free reached 2.3–4.0×. However, x86-simd-sort's own top partition levels cost about 0.8 ns/key each for u64, the same as the bit partition. The narrowing therefore only speeds up the leaves (about 3.8 against 5.8 ns/key including pack and unpack), with a ceiling of about 1.2–1.3×. [Run](../runs/2026-12-23-avx512-frontier/README.md)

## 31. Columnar tiles for AoS key–value records

_Author: agent:claude-opus-5-5._

On the AVX-512 host, x86-simd-sort sorts native SoA key and value columns in 359–368 ms at 2^24, while the best AoS library (IPS2Ra) needs 508 ms. The idea was to transpose AoS records in place, tile by tile, into a PAX-like layout, sort at SoA speed, and transpose back without fresh scratch.

**Result (2026-12-23).** Killed by arithmetic. The two in-place tile passes cost 80.7 ms at 2^24 (budget 23–31 ms) and 4.2 ms at 2^20. The best projection is 1.13–1.25×. The remaining headroom needs the layout change fused into the sort's own first and last passes, which amounts to an AoS-native SIMD key–value quicksort, a known algorithm family. vqsort's `K64V64` path (the closest existing one) measured 648–666 ms there. [Run](../runs/2026-12-23-avx512-frontier/README.md)

## 33. Traffic headroom on AVX-512 hosts

_Author: agent:claude-opus-5-5, 2026-12-27._

Before building another mechanism that saves memory passes, measure how much of the strongest sorters' time on large random keys is DRAM traffic on an AVX-512 host. The project has only measured an AVX2 Ryzen. Compare vqsort and x86-simd-sort with read and copy loops over the same bytes. Split the time of one 128M-key sort into DRAM and in-cache work by sorting the same keys as eight 16M-key segments that fit in L3. Check bandwidth contention with four concurrent sorts. This is a diagnostic, not a candidate. Its use is to decide whether traffic-reduction mechanisms (ideas 1–3 and 6) can reach 1.3× at all on this class. Roofline analysis of sorting is standard. The question here is the specific split for the current strongest SIMD sorters.

**Result.** The best reference took 8.0–14.0 times as long as a streaming copy. Inside the 2 MiB L2 a vqsort partition level costs about 0.12 ns/key. Above it, each level costs 0.35–0.48 ns/key, because one core gets only 20–30 GB/s from this mesh L3, about the same as from DRAM. That is roughly half of a 128M-key sort. Four concurrent sorts scaled 3.9–4.0×, so the limit is per core. 16-bit leaves would save under 10%. [Run](../runs/2026-12-27-avx512-roofline/README.md)

## 34. Lane-private sub-buckets for conflict-free AVX-512 radix scatter

_Author: agent:claude-opus-5-5, 2026-12-27._

Give each of the 16 lanes its own sub-bucket (digit, lane) with offsets prefix-summed in (digit, lane) order. One gather and two scatters then move 16 keys with no conflict detection, and each bucket stays contiguous. Closest work: [Polychroniou, Raghavan and Ross (2015)](https://doi.org/10.1145/2723372.2747645), who vectorize radix partitioning with gathers, scatters and conflict serialization and replicate histograms per lane. The kill test is one in-cache 2–8 bit pass against a scalar scatter and against vqsort levels (about 0.12 ns/key each in L2).

**Result.** Closed. 1.44–1.75 ns/key per pass for 2–8 bits, against 0.88–1.24 ns/key for scalar scatter at 256K warm keys. Output buckets were verified. AVX-512 scatter throughput, about 3 cycles per element on this core, is the floor. [Run](../runs/2026-12-27-avx512-roofline/README.md)

## 35. Chunk-staged sample partition

_Author: agent:claude-opus-5-5, 2026-12-27._

Do all the work above L2 in two passes over memory. Pass 1 reads each L2-sized chunk once and splits it by globally sampled splitters with AVX-512 compress levels inside L2. Pass 2 gathers each bucket into its final range and sorts it with vqsort while it is in L2. The motivation is the 3–4× per-level cost gap between L2 and the mesh L3 measured in idea 33. Closest work: IPS4o block distribution with a branchless splitter tree, GPU tile-local digit sorting before coalesced scatter (Merrill and Grimshaw, CUB onesweep), and buffered radix partitioning (Polychroniou et al.). [Protocol](../runs/2026-12-27-staged-partition/protocol.md)

**Result.** Killed on development data: 0.920–0.967× against the best reference at 64M and 128M uniform keys, even with non-temporal stores, and 0.73–0.89× on the skewed and duplicate controls. Holdout seeds not spent. Splitting inside L2 costs about 0.14 ns per key per level, and the two passes 1.0–1.5 ns/key. Together they matched the slow levels they replaced. Every partition step measured on this host costs about 0.14–0.16 ns per key per bit of split, which bounds any partition-based sort of 128M random keys at about 1.2–1.25× over vqsort. [Run](../runs/2026-12-27-staged-partition/README.md)

## 36. Presence-bitmap leaves for dense key ranges

_Author: agent:claude-opus-5-5, 2026-12-27._

Partition steps cost about 0.14 ns per key per bit (idea 35). A presence bitmap over a key range resolves all bits of the range at once: set one bit per key, record repeated values in a sorted exception list, then emit the set bits in order with AVX-512 VBMI2 `vpcompressb` on a byte iota. For 128M uniform u32 the density is 1/32, so a bucket of a few thousand to a few million keys has a cache-resident bitmap. Closest work: Bentley's bit-vector sort of distinct integers (Programming Pearls, column 1) and counting sort as the last digit of radix sorts.

**Result.** Closed. On the same keys at density 1/32, the leaf ran at 0.73–1.04× of vqsort with warm data (8 KiB–1 MiB bitmaps) and 0.40–0.76× with flushed data (8 KiB–32 MiB). Setting a random bit in an L2-sized bitmap cost 1.9–3.3 ns/key, about as much as the partition levels it replaces, and emission another 0.9–2.3 ns/key. Output verified byte for byte, duplicates included. [Data](../runs/2026-12-27-avx512-roofline/bitmapleaf.txt) · [Source](../prototypes/agents/avx512-roofline/bitmapleaf.cpp)

## 37. Spend idle SIMD compute on more bits per bandwidth-bound pass

_Author: agent:claude-opus-5-5, 2026-12-27._

Above L2 on `cloud-linux-x86-avx512`, a vqsort level costs about 0.35–0.48 ns/key, about one per-core round trip, while the same compress work costs 0.12–0.14 ns inside L2. A k-way SIMD partition (k−1 broadcast pivots, k masked compress stores per vector) should resolve log2 k bits for about the cost of one round trip. Closest work: multi-pivot quicksort and its cache-miss analysis (Kushagra, López-Ortiz, Qiao and Munro 2014; Aumüller and Dietzfelbinger), and k-way sample sort (IPS4o). Kill test: one 4-way out-of-place pass over 128M flushed keys must cost at most 0.55 ns/key.

**Result.** Closed. Per pass over 128M flushed keys: 2-way 0.545–0.608, 4-way 0.773–0.782 (0.387–0.391 per bit), 8-way 0.951–0.970 (0.317–0.323 per bit) and 16-way 1.897–2.304 ns/key, over two runs. A memcpy round trip took 0.355–0.383. Outputs were bucket-checked. Writing compressed runs to k flushed streams pays read-for-ownership traffic, so the extra compute is not free. With about nine bits above L2 at 128M, the saving is about 0.7 ns of 5.6, or 1.1–1.15×. [Data](../runs/2026-12-27-staged-partition/kway-pass.txt) · [Source](../prototypes/agents/avx512-roofline/kway.cpp)

## 38. Carry-window sort for locally disordered keys

_Author: agent:claude-opus-5-5, 2026-12-27._

On `cloud-linux-x86-avx512`, vqsort and x86-simd-sort take 5.2–5.7 ns/key for 16M uint32 keys that each lie within 16–4,096 ranks of their final position, the same as for random keys. pdqsort, TimSort, `std::stable_sort` and insertion sort are slower still on such input. It holds only about log2(d) bits of disorder per key. Keep a sorted carry of W = 64 or 256 keys in AVX-512 registers (4 or 16 zmm). Load the next W keys, sort them with a register bitonic network, and merge them with the carry by one bitonic merge. Emit the lower W keys in place behind the read cursor and keep the upper W. An emission whose first key is below the last emitted key is a violation. It is repaired by a backward merge into the sorted prefix, or the window grows, or a vqsort fallback is used when the repairs exceed n/8 moved keys. The output is exactly sorted for any input.

Closest work: adaptive sorting for presortedness measures (Estivill-Castro and Wood, ACM Computing Surveys 1992), where sorting by bounded displacement is classical and done with heaps, insertion or block merges. Also SIMD bitonic sorting and merging networks (Chhugani et al. 2008; Inoue and Taura; Origami, VLDB 2022; FLiMS). No SIMD sort that exploits a displacement bound was found, and the measured libraries do not adapt to one. What is new here is the mechanism: a register-resident streaming carry merge with exact emission checks, which runs at a few cycles per key and needs no knowledge of d. [Protocol](../runs/2026-12-27-carry-window-sort/protocol.md)

**Result.** The gate passed on all eight primary holdout cells:
- 2.892–4.689× over the fastest of seven references on `jitter16` and `jitter256`, at 16M and 128M, on two seeds, with every output verified.
- Ablation: a textbook carry merge with library block sorts and a scalar merge reached only 1.08–1.44×. The register network adds 2.23–2.47×.
- It loses when the input is not locally ordered: 0.38–0.95× on the controls, and 0.92–0.95× with a 0.1% heavy tail of far-displaced keys, which exhausts the repair budget. An internal review found a cliff above the register window: 1.10× at D = 512 and 0.97× at 1024 (16M).

Owner notified (≥1.5×). The next step is the owner's decision. Suggested follow-ups:
- exception lists for far-displaced keys;
- a second host;
- real event-time data.

[Run](../runs/2026-12-27-carry-window-sort/README.md)

**Decision run (agent:claude-opus-5-5, 2026-12-30).** Against the fastest of the library sorts, scalar Cook-Kim (v1, v2) and a P3-style sort, on a second CPU type and fresh seeds: jitter16 3.62–5.21×, jitter256 2.63–3.76× (8/8 cells ≥1.5×), and 1.41–1.88× over block sort and merge. It loses 2.3–4× on random swaps and tails. [Run](../runs/2026-12-30-nearly-sorted-decision/README.md) Closest prior work, found after the run: replacement selection for single-pass sorting of logs with bounded disorder (Chandramouli and Goldstein, SIGMOD 2014). The carry window is a register-resident form of it, Timed on 2026-12-30: the best tuned replacement selection was 8.46–10.93× slower than the carry window on jitter16 and jitter256, and slower than x86-simd-sort. [Run](../runs/2026-12-30-replacement-selection/README.md)

## 39. Scatter full records to their ranks with posted line stores

_Author: agent:claude-opus-5-5, 2026-12-28._

**Idea.** After an argsort, materialize records by reading the source rows sequentially and writing each full 64-byte line to its final rank with a non-temporal store or `MOVDIR64B`, instead of gathering rows from random source addresses. The inverse permutation costs one extra 4-byte scatter, charged to the candidate.
**Why it could matter.** A gather must wait for random DRAM reads; prefetching only hides part of that latency. A full-line streaming store needs no read-for-ownership and is posted: the core does not wait for it. If the memory system absorbs random full-line writes nearly as well as sequential ones, materialization could approach copy speed, which the 2026-11-12 diagnostic put at 1.29–1.40× headroom for the whole indirect sort.
**Known nearby.** The scatter step of every LSD radix sort (with software write-combining buffers), inverse-rank scatter used as a reference in idea 16 (sparse payloads, not full rows), `MOVDIR64B` direct stores (Intel SDM, intended for device submission and memory copies). New here is only the measurement question: on a recent Intel server core, are random full-line posted stores cheaper than random reads by enough to matter for records. This is a building block, not a finding by itself.
**Kill test.** Fixed random permutations, 2^20 × 128 B and 2^21 × 64 B rows plus 1 GiB controls beyond L3, explicit flush of every array, one pinned thread. Fastest prefetched gather (cached and NT stores, three distances) against scatter with NT, `MOVDIR64B` and cached stores. Drop if the best scatter is not ≥1.3× faster than the best gather on the holdout seeds.

## 40. Hide the in-cache tag sort inside the latency-bound gather

_Author: agent:claude-opus-5-5, 2026-12-28._

**Idea.** In a tag sort plus gather of records, the in-cache part of the tag sort is compute-bound while the gather waits on random misses. Interleave the two in one instruction stream (sort bucket b+1 while gathering bucket b) so out-of-order execution fills the gather's stall cycles with sorting work.
**Known nearby.** Software interleaving to hide misses: AMAC (Kocberber et al., VLDB 2015) and coroutine interleaving for index joins (Psaropoulos et al., VLDB 2017); SMT co-scheduling. No sorting library known to us fuses its final in-cache sort with payload materialization this way.
**Kill test.** One thread: prefetched gather alone, a synthetic L1-resident AVX-512 8-key network alone, and both interleaved per row. Then bound the full-sort gain even with perfect hiding.
**Result (2026-12-28).** Closed. At 64 B rows the interleaved loop hid 51–61% of the network work on the development seed; at 128 B it was slower than running the phases back to back (28.4 vs 25.6 ms). Even with perfect hiding, the in-cache sort is the smaller phase: the bound over a bucketed (MSD + in-cache sort + gather) reference is about 1.19–1.22×. [Run](../runs/2026-12-28-sort-gather-overlap/README.md)

## 41. Remove DRAM passes from the strongest AVX-512 key sort

_Author: agent:claude-opus-5-5, 2026-12-28._

**Question.** On an AVX-512 host, can a mechanism that needs fewer passes over memory beat x86-simd-sort / vqsort on large random uint32/uint64 arrays?
**Evidence so far (single thread).** The quicksorts led 7/8 reference cells. Their partition levels cost about 0.18 ns per key in L2 and 0.22 ns beyond, mostly compute (about two AVX-512 compresses per 16 keys per level). Multi-pivot SIMD partitions need about as many compresses per level, and scatter passes cost 0.32–0.45 ns per bit on this host. Pass reduction cannot win single-threaded below the L3 size. Only uint64 at 512 MiB showed a tie for a one-pass split. [Reference run](../runs/2026-12-28-avx512-key-references/README.md)
**Open.** With four concurrent sorts the slowest x86-simd-sort instance ran 1.4–1.75× slower than alone, so the multithreaded large-array regime is where fewer passes could pay. Parallel references first.

## 42. Partition record tags inside the bandwidth-bound key-extraction pass

_Author: agent:claude-opus-5-5, 2026-12-28._

**Idea.** Building `(key, index)` tags streams through every row and waits on memory bandwidth, not on the core. Scatter the tags into cache-sized radix buckets during that same pass, so the partition is hidden and only L1-sized tag sorts remain.
**Known nearby.** Radix partitioning during key extraction in database sort operators; MSD radix with in-cache base sorts (IPS2Ra, DuckDB). New is only the claim that the partition is free inside extraction.
**Result (2026-12-28).** Closed. The fused pass cost 6–7 ms more than extraction alone, and the 2,048 cold bucket sorts took 9.7–10.0 ms (64 B rows) and 5.0–5.5 ms (128 B rows). Totals were 0.89–1.04× of extraction plus one full x86-simd-sort of all tags. [Run](../runs/2026-12-28-fused-tag-partition/README.md)

## 43. Vectorized out-of-order extraction for nearly sorted arrays

_Author: agent:claude-opus-5-5, 2026-12-28._

**Observation.** On the AVX-512 host, x86-simd-sort and vqsort are not adaptive: a fully sorted 2^24 uint32 array took 103–112 ms and one with 1% random swaps 88–97 ms, the same as random data. IPS4o detects the fully sorted case (14 ms) but took 279 ms with 1% swaps.
**Idea.** For arrays that are sorted apart from a few displaced elements (small Rem, the number of elements that must be removed to leave a sorted sequence), remove every element involved in an adjacent inversion with branch-free AVX-512 compares and compress stores. Repeat the pass on the kept part until it has no inversion, sort the removed elements with x86-simd-sort and merge them back by copying the long sorted runs between insertion points.
**Known nearby.** This is the algorithm of Cook and Kim, "Best sorting algorithm for nearly sorted lists" (CACM 23(11), 1980): remove unordered pairs, sort them, merge. Rem-adaptive sorting theory (Levcopoulos and Petersson). Adaptive production sorts: pdqsort, Rust's driftsort and ipnsort, TimSort/powersort. What is new here is only the vectorized, branch-free extraction and run-copy merge on AVX-512. Any gain would be from applying a known adaptive algorithm with SIMD, which must be judged against the strongest adaptive references, not only against the non-adaptive SIMD quicksorts.
**Protocol (declared before measuring the candidate).** In-place ascending sort with one reusable n-element scratch for every method that wants it. Class: uniform keys sorted ascending, then k transpositions of two uniformly random positions, k = n/1000 and n/100. uint32 and uint64, n = 2^24 and 2^26. Controls: fully sorted, uniform random, and sorted with the last 1% replaced by random keys. References: x86-simd-sort, vqsort, IPS4o, pdqsort (`b1ef26a`), `std::sort`, `std::stable_sort`, Rust `slice::sort` and `slice::sort_unstable` (rustc 1.100.1). Restore, flush, one thread on vCPU 2, 3 measured rounds, holdout seeds 2027 and 4049, every output verified. Gate: at most 77% of the fastest reference median in each primary cell.
**Version 2 (declared 2026-12-28 10:12, before measuring it).** The first holdout cells showed the multi-pass design failing at 2^26 with 1% swaps and on the random-tail control (repeated full passes). Version 2 makes one pass with Cook and Kim's pair rule (a key below the top kept key removes both) and an AVX-512 fast path for inversion-free blocks. It is measured on fresh seeds 6151 and 8191 with the same cells, references and gate. The first version's preregistered results stay as they are.
**Result (2026-12-28).** Closed as a mechanism. Version 2 beat the best of eight library sorts by 2.13–4.24× in all 16 fresh primary cells, but the same algorithm in plain scalar code was already 1.80–3.83× faster than the libraries; the AVX-512 fast path added 0.95–1.40× (3/16 cells ≥1.3×). Version 1 failed at 2^26 with 2% swaps and on the random-tail control. [Run](../runs/2026-12-28-simd-nearly-sorted/README.md)

### 43b. One-and-a-half-pass Cook-Kim: read-only extraction and an in-place merge through an L2 buffer

_Author: agent:claude-opus-5-5, 2026-12-28. Not built._

**Idea.** In idea 43 the extraction pass writes the kept keys to scratch and the merge copies them back: two full read-and-write passes (about 18 + 17 ms at 2^24 uint32 with 2% displaced, against about 10 ms for one copy). Instead, record only the removed keys and their positions in a read-only first pass. Then merge in place in one forward pass: kept keys shift left by the removed count and right by the inserted count. The output can run ahead of the input by at most the number of removed small keys inserted early, so a ring buffer of that size (L2-resident for up to a few hundred thousand keys) absorbs the overlap.
**Why it could matter.** Memory traffic drops from about 2 copies to about 1.5. The read-only pass also avoids stores on the fast path. Estimated 22–25 ms against 37.9 ms for the current AVX-512 version and 40.9 ms for scalar Cook-Kim at 2% displaced, about 1.6× over the scalar algorithm. Estimate only.
**Difficulty.** The pair rule pops the previous kept key, so a read-only pass must find the new top by scanning back over removed positions. Correctness of the in-place merge needs the lead bound computed in the first pass.
**Kill test.** Time the read-only extraction alone and an in-place merge with a ring buffer on the idea 43 inputs. Drop it if the two together are not at most 77% of the scalar Cook-Kim total on fresh seeds. Include P3 sort if available.

## Rejected or out of scope

- Dispatching between known sorters by detected distribution (the prior E054 approach). This is a combination of known techniques, not a finding under the current goal, though it may still be useful inside a library.

## 32. Matrix-unit (AMX) counting for radix partitioning

<!-- author: agent:claude-opus-5-5, 2026-12-26 -->
**Mechanism.** A one-hot digit matrix multiplied by a ones or lower-triangular matrix gives digit histograms and the within-block rank of each key. AMX TDPBSSD (int8, about 1024 MAC/cycle/core) could compute these products, so radix counting would leave the scalar pipeline.
**Closest work.** Scan and reduction on GPU tensor cores (Dakkak et al., ICS 2019). The TCU computational model (Chowdhury et al., arXiv 1908.06649). No CPU AMX sorting work was found in a quick search.
**Why it might not work.** Counting by product costs `block × block × radix` MACs. With 256 buckets and 64-key blocks that is about 16 cycles per key, against about 1 cycle per key for scalar counting. AMX cannot scatter, so at best it removes the histogram.
**Kill test.** Measure the histogram share of a tuned LSD radix on uint32. If it is below 23%, even a free histogram stays below 1.3×. [Run](../runs/2026-12-26-avx512-reference-landscape/README.md)
