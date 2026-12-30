# Progress

A living summary of what has been tried and what was learned, written for people. The detailed, agent-oriented state is in [notes/agent-brief.md](notes/agent-brief.md). The final summary will go in [SUMMARY.md](SUMMARY.md) when the project closes.

_Last updated: 2026-12-30._

## Where we are

On a cloud Intel Xeon with AVX-512, the vector quicksorts from Google (vqsort)
and Intel (x86-simd-sort) were 4–5 times faster than ordinary radix sorts on 16
million random numbers. A design that skips most passes over main memory
cannot gain much there. Even a free split into 64 cache-sized groups would cap
the gain at about 1.4×, because most of the time is spent sorting inside the cache.
[Headroom map](runs/2026-12-24-narrowed-residue-radix/README.md)

The same session built a stable vector quicksort for key–value pairs. Vector
instructions that pack selected lanes keep their order, so a vector partition can be
stable. It matched the best stable reference on 16 million random keys (1.01–1.05×), was slower at 64 million
(0.76–0.84×), and was 1.21–1.34× faster with 1,000 distinct keys. All of these are
below the 1.30× target. A radix sort with write-combining buffers, and a counting sort
for few distinct keys, were the strong references that closed the gap.
[Stable sort experiment](runs/2026-12-24-stable-vector-quicksort/README.md)

**No relevant finding yet (30 December).** No experiment has reached the
repository since 30 November: the daily Claude sessions of 17-29
December published nothing to GitHub. Every idea that first cleared 1.3× fell below it once a
stronger reference was built. The only open lead near the target is
scoring a rolling window while writing its order. It has not yet been
re-measured against the stronger age-tag reference.
[Status review and recommendation](runs/2026-12-30-status-review/README.md)

Windows tracking found exactly which pages a writer changed and let
the sorter skip about 83% of tail comparisons. The complete
write-and-sort operation ran at 0.410-0.456× of ordinary full
inspection followed by sparse output. On 128 MiB the first tracked
store on each page took 23.512 ms in a separate probe. Writing
already marked pages took 0.435 ms.
[Write tracking and first-store probe](runs/2026-11-30-write-watch-payload/README.md)

A stable sort of 256-byte records left repeated payload lines
at their original addresses. The trial issued about 99.2% fewer
tail-line writes than full copy-back. The rank-search variant
reached 1.671-1.840× against the best comparators without sparse
exception lists and 0.964-1.022× against controls that also
preserved the common lines.
[Sparse payload screen](runs/2026-11-30-sparse-payload-stripes/README.md)

Reusing the comparisons made when a key enters let the sorter
look up its final rank directly when it left. The complete sort
reached 0.999-1.017× against the fastest reference on four fresh
16 MiB workloads across two builds. A separate measurement that
wrote already-known index rows saved about 5% at the same size.
[Rank reuse and output calibration](runs/2026-11-30-rolling-rank-reuse/README.md)

The rolling sorter passed its correctness audit. On four fresh
16 MiB inputs its cyclic byte slots reached 0.971–1.048× against
compact AVX2 age tags. The same calls reproduced 1.568–1.678×
against the previous reference, which used full-width indices.
The audit closes the 1.30× claim for the cyclic representation.
[Revalidation and prior work](runs/2026-11-30-rolling-slot-audit/README.md)

Using one tag for nearby equal keys despite intervening exceptions
missed 1.30×. With 32 and 128 MiB of repeated-key records, sorting
contiguous equal-key runs was the strongest control. The new mask
reached 1.004-1.086× against it.
[Repeated-key experiment](runs/2026-11-24-exception-mask-sort/README.md)

Placing records at their final positions in groups of up to 15 fell
short when merging two sorted batches. The fastest variant reached
0.738-1.037× across the original timings and their repeat. With the
positions known in advance, replay still fell below 1.30×.
[Stable merge experiment](runs/2026-11-24-rank-window-merge/README.md)

On the RTX 3070, compressing the sorted output halved the data sent
back to RAM. Reconstructing the array on the CPU cost more than the
smaller transfer saved. A diagnostic with free reconstruction estimated
1.15-1.25× on the four main inputs, below the 1.30× target.
[GPU transfer experiment](runs/2026-11-24-gpu-sort-return/README.md)

The strongest direct-span result narrowed to 1.004–1.137× on fresh 128 MiB
synthetic inputs after adding a merge that uses small, cache-sized blocks.
It also fell below the 1.30× target while updating 525,370 flight records
whose corrections moved typical records about 25,000 positions. The
earlier 1.81–2.10× result remains a comparison with the old reference set.
The first experiment on a different hypothesis tested shorter tags for
128-bit keys. Keeping only the bits that varied gave almost the same
times as trimming each field individually.
[Direct-span decision](runs/2026-11-24-key-correction-decision/README.md) · [Wide-key experiment](runs/2026-11-24-varying-bit-argsort/README.md)

## What works so far

**Stable vector partitioning for few distinct keys (below the target).** With
1,000 different keys among 16 million key–value pairs, the stable vector
quicksort took 0.75–0.82 of the time of a tuned counting sort on fresh seeds
(1.21–1.34×), on one cloud Xeon. With 4–256 keys it was at parity or slower.
[Results and audits](runs/2026-12-24-stable-vector-quicksort/README.md#holdout-results-seeds-7919-and-15485863-3-processes--5-rounds-per-cell-medians)

**Scoring a window while writing the sorted indices.** On the two
flight replays the compact sort and a separate scan took 1.864–1.902
ms. The same sort with the score computed during output took
0.999–1.019 ms and ran 1.607–1.636× as fast as the fastest measured
full-index reference that wrote both outputs on the Ryzen. This
comparison predates the compact age-tag reference.
[Flight replay](runs/2026-11-29-rolling-output-consumer/README.md#flight-duration-replays)

**Reusing the short position of the departing sample.** Store the
order of 32 active samples in 32 bytes. Give the arriving sample
the departing sample's slot, and restore absolute positions while
writing each window. The public header passed 131,072 additional calls
covering every combination of phase and departing and arriving ranks.
[Reusable C++ header](prototypes/humans/rolling-slot-argsort/README.md) · [Correctness audit](runs/2026-11-30-rolling-slot-audit/README.md#correctness-environment-and-scope)

**Updating the order of indices with vector instructions.** For
windows of 32 keys, keeping the sorted indices and moving several at
a time ran 1.799–1.897× as fast as the best older incremental update
on fresh random keys and actual flight durations. It ran 1.141–1.198×
as fast as the older shared-order method on those cases.
[Reference timings](runs/2026-11-29-rolling-window-validation/README.md)

**Sorting groups of consecutive equal keys.** This existing technique
ran 1.547-1.622× as fast as sorting one tag per row in four synthetic
cases. The inputs had 32 or 128 MiB of 64-byte records, keys arriving
in bursts and an average of one replacement per eight rows. Every
reference returned the full records in stable order.
[Repeated-key reference timings](runs/2026-11-24-exception-mask-sort/README.md)

**Merging sorted batches by remapping memory pages (promising).** Merging two already-sorted batches of large records usually means copying every byte into a new output. When long stretches of an input already sit at the right place relative to a page boundary, the program can ask the operating system to show those pages in the output instead of copying them. For synthetic batches that overlap at their edges, the speedup over the best merge into a new output was 1.33–1.36× when 37.5% of the output was reused. One seed reached 2.67× by reusing 75%. [Measured results and raw data](runs/2026-11-12-page-remapped-merge-candidate/summary.md)

The caveats matter:

- With a reusable output buffer already in memory, an ordinary merge was faster in all four edge-overlap comparisons. The remapping method took about 1.4–2.7× as long.
- Bursty and closely interleaved batches let the prototype reuse few or zero pages. It took 16–22% longer than the best fresh-output reference on those layouts.
- The overlapping tests used synthetic data and one thread on a Ryzen 7 5800X under WSL2. Eight pairs of public GitHub event batches had disjoint time ranges. [Archive coverage diagnostic](runs/2026-11-12-gharchive-page-coverage/README.md)

**Assembling disjoint archive batches.** With real batch sizes and synthetic record payloads, remapping was at least 1.5× faster than copying into a new output in seven of eight cases. With an already-resident buffer, remapping cleared 1.5× in the two cases where nearly every page lined up. This measures assembly of two already-ordered ranges. [Measured results](runs/2026-11-12-gharchive-disjoint-merge/summary.md)

## What does not work

- **Keeping only the unresolved bits of each key after radix passes, against AVX-512 quicksort.** It ran at 0.63–0.66× (32-bit keys) and 0.83–0.86× (64-bit keys) of the best reference's speed at 16 million random keys on the Xeon. The narrow values saved 10–22% of the in-cache work, but the extra memory passes cost more. [Kill test](runs/2026-12-24-narrowed-residue-radix/README.md)
- **A stable vector quicksort as a 1.3× route for random key–value pairs.** It reached 1.01–1.05× at 16 million and 0.76–0.84× at 64 million against a stable radix sort with joint write-combining buffers. [Holdout table](runs/2026-12-24-stable-vector-quicksort/README.md)
- **Gaining 1.30× from cyclic identity in a 32-key window.** The compact
  age-tag reference also fits one AVX2 register and writes the same
  stable indices. The previous flight-duration holdouts yielded
  0.990–0.999× against it with the original compiler target. Both
  builds stayed below the gate on every input. [Audit results](runs/2026-11-30-rolling-slot-audit/README.md)

- **Generalizing the Ryzen's reported gain to the tested Linux hosts.** All six primary comparisons per Linux runner missed 1.30×. The sort by itself reached 1.216–1.281× across the two VMs. The operating system, processor, virtualization and compiler also differ from the Ryzen run. [Cross-host timings](runs/2026-11-29-rolling-output-consumer/README.md#primary-comparisons)

- **Extending the same byte-slot layout to width 64.** The larger
  state spans two registers. It reached 1.175–1.359× on uniform keys
  and cleared the target in one of two cases. [Width-64 controls](runs/2026-11-29-rolling-slot-state/README.md#controls-and-limits)

- **Sorting the shared inputs to speed up full rolling argsort.** It beat the older incremental method on 32-element windows. The new index update took less time on all fresh synthetic and flight series. [Validation results](runs/2026-11-29-rolling-window-validation/README.md)

- **Keeping packed groups between overlapping windows.** The caches saved some packing work. The complete sorts still took longer than packing every window again from the same shared order. [Rolling argsort timings](runs/2026-11-27-rolling-rank-chunks/README.md)

- **Selecting one repeated key per block of 64 rows.** With an average of one replacement in eight, the mask left 9-10% more tags to sort than exact contiguous runs. Its best control gain was 1.138× on 32 MiB with one replacement in four. Copying the output still took about 60% of the main-case time. [Timings and tag count audit](runs/2026-11-24-exception-mask-sort/README.md)

- **Computing merge positions in short groups before copying records.** Both tests at 64 MiB took longer than a direct merge with streaming stores. Those stores write the output without fetching its old contents into cache. Both algorithms already read and write each record once. [Merge timing and repeatability](runs/2026-11-24-rank-window-merge/README.md)

- **Returning GPU-sorted keys as 16-bit suffixes and shared prefixes.** On 64 and 256 MiB of uniform 32-bit keys, the full sort took 1.73-2.88 times as long as direct copying with the same CUB sort. The same direct copy led both clustered controls. [GPU transfer timings](runs/2026-11-24-gpu-sort-return/README.md)

- **Selecting every varying bit individually to pack wide sort keys.** With up to 4.19 million modeled composite keys, the prototype reached 0.989–1.016× against trimming each field. The spatial control also came out close to parity. Both methods produce an exact ordered list of source positions. [Wide-key experiment](runs/2026-11-24-varying-bit-argsort/README.md)
- **Direct span moves as a replacement for cache-buffered merging.** The new reference brings the 128 MiB random-update comparison close to parity. It led the references in all 48 comparisons that used real corrections to flight durations. Direct spans always moved the minimum number of unchanged records. [Decision experiment](runs/2026-11-24-key-correction-decision/README.md)
- **Direct span moves on frequent Blitz rating refreshes.** Batches of one minute changed a median of 26 out of 19,982 rows, and a typical edited row moved about 181 places. DeltaSort led the references in 45 of 48 comparisons across both batch sizes and cache conditions. [Lichess Blitz replay](runs/2026-11-23-lichess-rating-replay/README.md)
- **Direct span moves on monthly chess rating changes.** The prototype took 23-24 ms to apply 29,726 rating changes to 464,388 shared FIDE players. The fastest reference was Rust's unstable sort at 27-29 ms. This fell below the 1.30× target even though direct spans wrote about half as many unchanged rows as compaction and merge. [FIDE rating update](runs/2026-11-23-fide-rating-updates/README.md)
- **Direct span moves on the flight schedule replay.** With an approximately 4 MiB array and daily batches of 63-108 corrections, the prototype missed the 1.3× gate on all 28 days in both cache regimes. DeltaSort was the fastest reference in 50 of 56 comparisons. [Flight replay](runs/2026-11-23-flight-key-corrections/README.md)
- **Direct span moves for local correction batches.** DeltaSort was faster on both controls where new keys were selected within 256 positions of their original location. The prototype took 1.89–2.40 ms versus 1.64–2.26 ms, paired by seed. [Control results](runs/2026-11-23-key-correction-spans/README.md#development-controls)
- **Preparing new batches for page remapping in Linux.** Making two batches and a merged view by shifting page placement gave 1.23–1.28× at 128 and 256 MiB with 2% overlap. It fell below the 1.30× target on all eight fresh cases. [Linux producer benchmark](runs/2026-11-16-linux-producer-placement/README.md)
- **Splitting permutation cycles with 64 saved rows.** The full 128 MiB sort took 7-10% longer than the fastest reference, which sorted compact keys, gathered records with streaming writes and copied them back. Interleaving beat ordinary cycles by 2.38-2.47x but did not pass the registered gate. The candidate needs much less payload scratch; this run allowed a full reusable buffer for every method. [Measured screen](runs/2026-11-22-checkpoint-cycles/README.md)
- **Sorting 32-row groups by refining bit masks.** Building key-bit masks and traversing their prefixes took about 225 ns per group, compared with 37-39 ns for a direct AVX2 network. Even with eight possible keys it took more than twice the network's time. The network also postpones moving associated data until the final output. [Measured screen](runs/2026-11-22-bitplane-sort/README.md)
- **Shifting each input's starting position in a Windows producer.** With 2% overlap, choosing offsets doubled the fraction of bytes eligible for reuse. Producing both batches and the merged view still took 1.84–2.43 times as long as copying directly, including the first read. [Producer benchmark](runs/2026-11-16-producer-page-placement/README.md)
- **Reusing whole pages when records from both sources alternate frequently.** More than 99% of the rows in each monthly airport pair fell within the common time range. The longest stretch from one input was 17 rows. It takes 32 rows to fill one page at 128 bytes per row. [Flight coverage diagnostic](runs/2026-11-16-flight-overlap/README.md)
- **Compressing four-byte keys to three bytes between passes.** With eight workers and two intermediate memory transfers, the estimated gain after compression and reconstruction was 1.09–1.18×. The screen used sequential copying and missed the 1.30× gate in all four cases. [Bandwidth screen](runs/2026-11-15-compressed-key-bandwidth/README.md)
- **Dedicating one of two hardware threads to prefetch records.** On two permutations of 256 MiB, the best helper took 180–182 ms. Splitting the copy across the same two threads took 102–114 ms. [Helper-thread benchmark](runs/2026-11-15-smt-gather-helper/README.md)
- **Reordering large records in cache-sized tiles.** Sorting the keys and then writing records in tiles took 54–85% longer overall than the fastest measured reference. The combined cost of planning and moving records erased the estimated gain. A gather that asks the CPU to fetch upcoming records early (software prefetch) won all 48 paired repetitions. [Measured results and raw data](runs/2026-11-12-blocked-permutation/summary.md)
- **Grouping source reads without sorting the index inside each tile.** The cheaper grouping approach still took about 23% longer than the best measured read-ahead reference on 8.4 million 16-byte rows. [Windows record benchmark](runs/2026-11-14-record-permutation/README.md)
- **Remapping on Windows with a reusable copy buffer available.** For blocks of 64 KiB, mapping and a first read took 95–112 ms. Streaming copy and a first read took 43–44 ms. First access through the mapped addresses also erased the advantage of sub-millisecond setup with 2 MiB blocks. [Windows remapping benchmark](runs/2026-11-14-page-remap/README.md)
- **Computing ranks in registers for groups of four.** The rank method took 5–37% longer than the fastest direct AVX2 references on the primary batches. [Stable four-record benchmark](runs/2026-11-14-four-row-ranks/README.md)
- **Patching the fastest existing sorter for random numbers** (prior research). Eighteen attempts to replace a single phase of vqsort for random 32-bit numbers all fell short. See [prior research](notes/prior-research.md).

## What comes next

- On AVX-512 hosts, compare against both vqsort and x86-simd-sort, and give radix references software write combining. Plain radix sorts are 4–5 times slower there and make weak references. [Host notes](notes/hardware.md)
- Few distinct keys with stable payload movement is the only class where the stable vector partition was consistently faster (about 1.2×). A new mechanism there must beat a tuned counting sort by 1.3×. [Cardinality sweep](runs/2026-12-24-stable-vector-quicksort/README.md)

- First, re-measure scoring while writing the order against compact age tags with the score fused in the same way. It is the only open lead near 1.30×, and it costs one run. [Status review](runs/2026-12-30-status-review/README.md#assessment-for-the-owner)
- Keep both the sort-only and sort-plus-consumer comparisons when evaluating the width-32 mechanism on another machine. [Registered workloads](runs/2026-11-29-rolling-output-consumer/protocol.md)
- Use compact age tags with both store modes as references for full rolling argsort. [Age-tag audit](runs/2026-11-30-rolling-slot-audit/README.md)
- Screen mechanisms that save record movement. Use exact equal-key runs as the reference for repeated-key sorts, and branchless and SIMD streaming stores for cold two-way merges. [Idea backlog](notes/ideas.md) · [Repeated-key reference](prototypes/agents/exception-mask-sort/README.md) · [Merge reference](prototypes/agents/rank-window-merge/README.md)

## All experiments

Generated from the run logs by `scripts/build_progress.py`. Newest first.

<!-- RUNS:START -->
<!-- RUNS:END -->
