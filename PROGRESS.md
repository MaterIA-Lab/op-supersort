# Progress

A living summary of what has been tried and what was learned, written for people. The detailed, agent-oriented state is in [notes/agent-brief.md](notes/agent-brief.md). The final summary will go in [SUMMARY.md](SUMMARY.md) when the project closes.

_Last updated: 2026-12-28._

## Where we are

No relevant finding yet. The AVX-512 quicksorts, and all other library
sorts measured, do not take advantage of arrays that are sorted except
for a few keys moved far away. A 1980 method by Cook and Kim (set the
misplaced keys aside, sort them, merge them back) was 1.8–3.8× faster
than the best library on such arrays, and 2.1–4.2× with AVX-512. The
AVX-512 code itself added only about 1.1×, so this is not a new
mechanism, but it is a practical gap in today's libraries.
[Nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/README.md) ·
[Key references](runs/2026-12-28-avx512-key-references/README.md)

On the same machine the vectorized quicksorts beat radix and sample
sorts by 1.45–4.8× on random keys. Their cost per partition level is
already close to the hardware limit there. The first runs on a cloud Xeon with AVX-512
looked at the usual way to sort records: sort small (key, position)
tags, then fetch each record from its random source position. About
half of that time is the tag sort and half the fetch, which takes
2.4× as long as a plain copy for 64-byte records. Writing records to
their sorted places instead of fetching them was not faster
(0.80–0.99×), and mixing the two halves in one loop hid at most about
half of the sorting work. Well-known sorters that move whole records
(IPS4o, IPS2Ra) were 1.7–2.6× slower than the tag method on this
machine, and a one-pass split of whole rows only tied it.
[Scatter test](runs/2026-12-28-avx512-record-scatter/README.md) ·
[Record references](runs/2026-12-28-avx512-record-references/README.md) ·
[Overlap test](runs/2026-12-28-sort-gather-overlap/README.md)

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

- **Treating the AVX-512 version of Cook and Kim's method as new.** It was 2.1–4.2× faster than every library on arrays with 0.2–2% of keys displaced, but the plain scalar version was already 1.8–3.8× faster; vector code added 0.95–1.40×. [Nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/README.md)

- **Replacing vectorized quicksort levels with radix passes on the AVX-512 Xeon.** One scatter pass cost 3–4 ns per key there, while a quicksort level cost about 0.2 ns. Only 64-bit keys larger than the cache tied. [Key references](runs/2026-12-28-avx512-key-references/README.md)

- **Writing each record straight to its sorted place.** On the AVX-512 Xeon, reading records in order and writing every 64-byte line to its final position with cache-bypassing stores took as long as, or longer than, fetching records from random places with prefetch (0.80–0.99×). Random writes cost the memory about as much as random reads. [Scatter test](runs/2026-12-28-avx512-record-scatter/README.md)

- **Hiding the tag sort inside the record fetch.** Interleaving sorting work with the fetch loop hid about half of it with 64-byte records and made 128-byte records slower. Because sorting is the smaller half, even perfect hiding would give only about 1.2×. [Overlap test](runs/2026-12-28-sort-gather-overlap/README.md)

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

- Measure the authors' P3 sort (or a faithful port) on nearly sorted arrays before building anything on this gap, and decide with the owner whether a library-quality nearly-sorted sort is wanted as a practical deliverable even though its algorithm is old. [Nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/README.md)
- For records, the known methods all pay three to four full passes over memory while a copy pays one. A useful new idea must remove passes (for example the key-reading pass before the move), not only make the random fetch cheaper. [Record references](runs/2026-12-28-avx512-record-references/README.md)
- Keep both the sort-only and sort-plus-consumer comparisons when evaluating the width-32 mechanism on another machine. [Registered workloads](runs/2026-11-29-rolling-output-consumer/protocol.md)
- Use compact age tags with both store modes as references for full rolling argsort. [Age-tag audit](runs/2026-11-30-rolling-slot-audit/README.md)
- Screen mechanisms that save record movement. Use exact equal-key runs as the reference for repeated-key sorts, and branchless and SIMD streaming stores for cold two-way merges. [Idea backlog](notes/ideas.md) · [Repeated-key reference](prototypes/agents/exception-mask-sort/README.md) · [Merge reference](prototypes/agents/rank-window-merge/README.md)

## All experiments

Generated from the run logs by `scripts/build_progress.py`. Newest first.

<!-- RUNS:START -->
44 runs: 5 promising, 27 failed, 9 diagnostic, 3 setup.

| Date | Run | Verdict | Result | What we learned |
|---|---|---|---|---|
| 2026-12-28 11:12 | [AVX-512 extraction of out-of-order keys for nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/) | ❌ failed | AVX-512 part 0.949–1.402× over scalar Cook-Kim (3/16 cells ≥1.3×); 2.13–4.24× over the best library sort (16/16) | For arrays that are sorted except for a few keys moved to random places, pulling out the misplaced keys, sorting them and merging them back was 2.1–4.2× faster than the best of eight library sorts, including the AVX-512 quicksorts. Almost all of that gain comes from a 1980 algorithm by Cook and Kim. Its plain scalar version was already 1.8–3.8× faster than the libraries, and the new AVX-512 part added only 0.95–1.40×, below the 1.3× goal in 13 of 16 cells. |
| 2026-12-28 09:55 | [Rolling argsort consumer benchmark reproduced on an AVX-512 Xeon](runs/2026-12-28-rolling-consumer-xeon/) | 🔎 diagnostic | sort 1.271–1.301×, scan 1.144–1.151×, fused 1.176–1.372× (1/2, 0/2, 1/2 primary passes) | The earlier rolling argsort benchmark, re-run unchanged on an Intel Xeon cloud machine, gave 1.27–1.30× for sorting alone and 1.18–1.37× when scoring while writing, against the original references. As on the earlier Linux machines, the 1.3× goal was met on only one of the two inputs, unlike the Ryzen. |
| 2026-12-28 09:51 | [Tag partition fused into the key-extraction pass](runs/2026-12-28-fused-tag-partition/) | ❌ failed | 0.89–1.04× on the dev pass (extract + full sort vs fused extract/partition + bucket sorts) | Splitting the sort tags of 64- and 128-byte records into small buckets while reading the keys did not come for free. The fused read cost 6–7 ms more than a plain read, and sorting the small buckets afterwards cost as much as the time saved, so the total ranged from 11% slower to 4% faster than reading the keys and sorting all tags at once, far from the 1.3× goal. |
| 2026-12-28 09:38 | [Key-only sorting references on an AVX-512 Xeon](runs/2026-12-28-avx512-key-references/) | 🔎 diagnostic | x86-simd-sort or vqsort fastest in 7/8 cells; one-pass MSD + x86-simd-sort ties at 2^26 uint64 | On a cloud Xeon with AVX-512, the vectorized quicksorts x86-simd-sort and vqsort were the fastest way to sort large arrays of random 32- and 64-bit numbers in seven of eight cells. Radix and sample sorts took 1.45–4.8× as long because every scattered store costs 3–4 ns per key on this machine. Only for 64-bit keys beyond the cache did a one-pass radix split followed by in-cache vectorized sorting catch up (1.00–1.19×). |
| 2026-12-28 09:17 | [Overlapping the in-cache tag sort with the record gather](runs/2026-12-28-sort-gather-overlap/) | ❌ failed | 51–61% of compute hidden at 64 B (dev seed), negative at 128 B; bound about 1.19–1.22× with perfect hiding | Mixing sorting work into the loop that gathers records did not hide it well enough. With 64-byte rows about half of the sorting work was hidden; with 128-byte rows the mixed loop was slower than doing the two jobs one after the other. Even perfect hiding would give at most about 1.2× on the full record sort. |
| 2026-12-28 09:16 | [IPS4o and IPS2Ra against AVX-512 tag sort plus gather for records](runs/2026-12-28-avx512-record-references/) | 🔎 diagnostic | tag sort + gather fastest or tied in 4/4 cells (one-pass row partition 1.02–1.04× at 64 B, 0.71× at 128 B); IPS2Ra rows 1.74–2.12×, IPS4o rows 2.17–2.60× its time | On an AVX-512 Xeon, sorting 64- and 128-byte records by sorting compact key-index tags with x86-simd-sort and then gathering the rows was the fastest method in all four cells of the main pass, and a later one-pass radix partition of the rows only tied it at 64 bytes (1.02–1.04×) and lost at 128 bytes (0.71×). IPS2Ra and IPS4o sorting the rows directly took 1.74–2.12× and 2.17–2.60× as long. About half of the winner's time is the tag sort and half the gather. |
| 2026-12-28 09:11 | [Full-line streaming scatter for record materialization](runs/2026-12-28-avx512-record-scatter/) | ❌ failed | 0.803–0.989× (0/6 cells reached 1.3×) | Writing each record straight to its sorted position with full-line streaming stores was not faster than gathering records with prefetch on an AVX-512 Xeon. The best scatter took 0.80–0.99× the speed of the best gather on six fresh cells, because random full-line writes cost about as much DRAM time as random reads. |
| 2026-12-16 15:00 | [Coordination for agents working in parallel](runs/2026-12-16-parallel-agents/) | ⚙️ setup | — | Added claims, cross-reviews and a merge driver so that several AI agents (for example Claude and Codex) can run experiments at the same time without repeating work or causing merge conflicts in the shared progress files. |
| 2026-11-30 17:16 | [Testing Windows write tracking for sparse record payloads](runs/2026-11-30-write-watch-payload/) | ❌ failed | 0.410-0.456× on four sparse 32 and 128 MiB cases | Windows write watch identified all written pages and skipped about 83% of tail checks on sparse edits. The full write-and-sort epoch reached 0.410-0.456× against the best reference because first tracked stores were expensive. |
| 2026-11-30 15:30 | [Leaving common payload lines in place during a stable record sort](runs/2026-11-30-sparse-payload-stripes/) | ❌ failed | 0.964-1.022× against the best reference in four sparse 32 and 128 MiB cases | Searching sorted tags only for exceptional lines reached 0.964-1.022× against the best sparse placement controls. The prototype reached 1.671-1.840× against the best references without sparse exception handling. |
| 2026-11-30 14:12 | [Reusing arrival comparisons to find the departing rank](runs/2026-11-30-rolling-rank-reuse/) | ❌ failed | 0.999-1.017× on four fresh 16 MiB inputs across both builds | Live inversion counts reached 0.999-1.017× against the best reference on four fresh 16 MiB inputs across two builds. Writing known ordered rows reached 1.054× against an ordinary age-tag sort in a separate 16 MiB diagnostic. |
| 2026-11-30 00:50 | [Auditing cyclic byte slots against a compact age-tag reference](runs/2026-11-30-rolling-slot-audit/) | ❌ failed | 0.971–1.048× on all four native primary inputs, with zero passes | Stable rolling argsort passed all output checks. Cyclic slots reached 0.971–1.048× on four fresh primary inputs against compact AVX2 age tags and missed the 1.30× target on all four. |
| 2026-11-29 23:02 | [Scoring the ordered window while writing its indices](runs/2026-11-29-rolling-output-consumer/) | 🟡 promising | Fused scoring reached 1.495–1.581× on the Ryzen and 1.228–1.272× on the two Linux runners on the primary synthetic inputs | Computing a rank-displacement score while emitting the indices reached 1.495–1.581× on the Ryzen at 16 MiB. Two Linux runners reproduced the direction of the gain at 1.228–1.272×. |
| 2026-11-29 22:37 | [Updating the sorted window in one vector of cyclic slots](runs/2026-11-29-rolling-slot-state/) | 🟡 promising | 1.495–1.617× on four width-32 holdouts against the original full-index reference | Cyclic byte slots ran 1.495–1.617× as fast as the original full-index reference on four inputs. The follow-up audit missed 1.30× against compact age tags on every input. |
| 2026-11-29 20:38 | [Shared-order rolling argsort against faster incremental updates](runs/2026-11-29-rolling-window-validation/) | ❌ failed | 0.835–0.876× on four primary comparisons at width 32 | Sorting shared keys once fell to 0.835–0.876× of the fastest reference on the four main 32-element comparisons. The new incremental reference shifts only indices using vector instructions and won all 16 comparisons. |
| 2026-11-27 13:55 | [Reusing packed rank groups across sliding windows](runs/2026-11-27-rolling-rank-chunks/) | ❌ failed | 0.647–0.950× on primary inputs across two passes | Keeping already packed indices between adjacent windows was slower than packing them again, even though only one or two groups changed. The fastest cached variant ran at 0.647–0.950× the speed of the best reference on the main inputs. |
| 2026-11-24 16:16 | [Sorting repeated keys together across exception gaps](runs/2026-11-24-exception-mask-sort/) | ❌ failed | 1.004-1.086× on four primary comparisons | A mask grouped nearby equal keys despite interruptions, but the fixed blocks produced more tags than exact runs on the four main inputs. The full sort reached 1.004-1.086× against the run-based reference. |
| 2026-11-24 15:58 | [Placing records directly at their merge ranks](runs/2026-11-24-rank-window-merge/) | ❌ failed | 0.738-1.037× across the original and repeated primary comparisons | Comparing keys in short groups and placing records at their final ranks missed the 1.30× target in both timing runs. Replaying the same copies with the positions already known reached at most 1.280×. |
| 2026-11-24 12:24 | [Compressing GPU-sorted keys for the trip back to RAM](runs/2026-11-24-gpu-sort-return/) | ❌ failed | 0.348-0.579× on four primary comparisons | The encoded return sent about half the bytes, and CPU reconstruction more than offset the transfer savings. Copying full keys won all six cases on the RTX 3070. |
| 2026-11-24 00:48 | [Packing varying bits of wide keys into 64-bit sort tags](runs/2026-11-24-varying-bit-argsort/) | ❌ failed | 0.989–1.016× across four primary comparisons | Packing only varying bits gave nearly identical timings to trimming each field separately. It reached 0.989–1.016× against the fastest reference on four modeled composite-key inputs. |
| 2026-11-24 00:25 | [Direct span moves against cache-buffered merging](runs/2026-11-24-key-correction-decision/) | ❌ failed | 1.004–1.137× on the 128 MiB synthetic check and 0.848–1.210× on the primary flight comparisons | A cache-buffered merge reduced the 128 MiB synthetic speedup to 1.004–1.137×. The prototype missed 1.30× in all 48 comparisons using real flight durations, so the project moves to another hypothesis. |
| 2026-11-23 23:27 | [Refreshing Blitz ratings from Lichess games](runs/2026-11-23-lichess-rating-replay/) | ❌ failed | 0.827–0.881× median reference time divided by direct-span time. 0 of 48 comparisons passed. | On 24 batches of real Blitz ratings for 19,982 accounts, direct span moves took 13–21% longer in the typical comparison. DeltaSort was the fastest reference in 45 of 48 comparisons. |
| 2026-11-23 01:39 | [Updating a chess ranking with monthly FIDE ratings](runs/2026-11-23-fide-rating-updates/) | ❌ failed | 1.178-1.230× against Rust's unstable full sort on the June to July 2024 transition | The frozen direct-span prototype reordered 464,388 FIDE rating records 1.18-1.23× as fast as Rust's unstable full sort, the fastest reference. All 252 calls were correct. Neither cache condition reached the 1.30× target. |
| 2026-11-23 01:11 | [Flight departure time corrections](runs/2026-11-23-flight-key-corrections/) | ❌ failed | 0.761-0.775× median speedup, with 0/28 days passing in either cache regime | The direct-span prototype took 29-31% longer than the fastest reference in the median day of a 28-day replay. The sample contained 32,735 flights. DeltaSort was the fastest reference in 50 of 56 day and cache combinations. |
| 2026-11-23 00:47 | [Direct span moves after key corrections](runs/2026-11-23-key-correction-spans/) | 🟡 promising | 1.810–2.102× across four registered holdout cells and 1.944–2.029× in the supplemental comparison | Applying a small batch of key corrections to a sorted array ran 1.81–2.10× as fast as the fastest measured reference on fresh 128 and 256 MiB cases. The prototype wrote about half as many unchanged rows. DeltaSort was faster when corrections stayed close to their original ranks. |
| 2026-11-22 22:26 | [Sparse saved-row cuts for in-place record permutation](runs/2026-11-22-checkpoint-cycles/) | ❌ failed | 0.908-0.931x across two primary seeds | Interleaved paths reduced the full sort from 126-129 ms with ordinary cycles to 52-53 ms, but streaming gather plus copy-back still won at 48-49 ms. Both primary inputs missed the speed target. |
| 2026-11-22 22:09 | [Stable sorting through bitplane membership masks](runs/2026-11-22-bitplane-sort/) | ❌ failed | 0.163-0.175x across two primary seeds | Keeping the sort in bit masks took 5.71-6.15 times the direct AVX2 network's time on random byte keys. All 240 timed calls were correct, but neither primary seed approached the speed target. |
| 2026-11-16 15:15 | [Producing two batches and their merged view on Linux](runs/2026-11-16-linux-producer-placement/) | ❌ failed | 1.231–1.280× on the eight holdout cases, with 0/8 meeting the 77% time limit | Adjusted page placement was 1.231–1.280× as fast as the best direct writer across eight fresh edge-overlap cases on two Linux runners. Every case missed the 1.30× target, and building the two batches took 80–84% of the remapping time. |
| 2026-11-16 13:34 | [Placing both batches for page reuse during a stable merge](runs/2026-11-16-producer-page-placement/) | ❌ failed | 0.412–0.543× against the fastest direct method | With 2% overlap, independent placement doubled reusable coverage from 49% to about 98%. The Windows implementation took 1.84–2.43 times as long as the best direct reference when producing both batches and the merged result. |
| 2026-11-16 13:02 | [Page reuse when real flight batches overlap](runs/2026-11-16-flight-overlap/) | 🔎 diagnostic | 0 eligible pages in 36 heavily interleaved pairs | The 36 monthly airport pairs had more than 99% of rows in the shared time interval. Even the longest single-source stretch was shorter than one page. Selecting each input's alignment nearly doubled median reusable coverage for lightly overlapping weekly batches. |
| 2026-11-15 15:26 | [Helper-thread prefetch for scattered records](runs/2026-11-15-smt-gather-helper/) | ❌ failed | 0.564–0.629× against the fastest split gather | The best helper took 180–182 ms on two threads of one core. Giving each thread half the output took 102–114 ms for the same 256 MiB permutation. |
| 2026-11-15 15:16 | [Bandwidth screen for three-byte sorting keys](runs/2026-11-15-compressed-key-bandwidth/) | 🔎 diagnostic | 1.086–1.178× estimated across four primary cases | With eight workers, a transfer-only estimate including conversion reached 1.086–1.178×. All four primary cases missed the 1.30× gate before any sorting work was charged. |
| 2026-11-14 16:11 | [Page reuse in completed taxi-trip batches](runs/2026-11-14-taxi-page-coverage/) | 🔎 diagnostic | 1/12 weekly pairs overlapped and 0/12 put at least 5% of rows in the overlap | Only one of twelve weekly pairs overlapped in pickup time. Four rows of that pair fell inside the overlap, and choosing the output offset did not increase its page reuse. |
| 2026-11-14 15:57 | [Stable rank inversion for four-record groups](runs/2026-11-14-four-row-ranks/) | ❌ failed | 0.731–0.952× across two primary seeds | Computing ranks and inverting them in AVX2 registers took 5–37% longer than the fastest direct SIMD reference on the primary batches. The extra work still cost time in the cache-resident control. |
| 2026-11-14 15:45 | [Windows page remapping and first read](runs/2026-11-14-page-remap/) | ❌ failed | 0.394–0.453× across two primary seeds | For 64 KiB blocks, Windows remapping and a first read took 2.21–2.54× the time of streaming copy and a first read. The first access to the new virtual addresses dominated even when larger blocks made the remap calls fast. |
| 2026-11-14 15:37 | [Record permutation by source band](runs/2026-11-14-record-permutation/) | ❌ failed | 0.814× across two primary seeds | Grouping reads by source band took about 23% longer on the primary batch. Preparing the groups and moving rows together took longer than reading ahead in the original layout. |
| 2026-11-12 18:34 | [Page remapping on GH Archive batch sizes](runs/2026-11-12-gharchive-disjoint-merge/) | 🟡 promising | 1.431–7.252× fresh (7/8 ≥1.5×); 2/8 resident ≥1.5× | On eight disjoint pairs with batch sizes and order derived from GH Archive, remapping beat every fresh-output reference. It beat the resident-buffer references in the two cases where almost all pages could be mapped. Real overlapping arrivals remain untested. |
| 2026-11-12 18:25 | [GH Archive page coverage](runs/2026-11-12-gharchive-page-coverage/) | 🔎 diagnostic | 8/8 pairs passed 37.5% coverage; 0/8 had timestamp overlap | All eight registered archive pairs had disjoint event-time ranges. Between 48.25% and nearly 100% of the modeled bytes can be remapped, so these inputs measure assembly of preordered ranges and leave overlap untested. |
| 2026-11-12 17:33 | [Page-remapped merge candidate](runs/2026-11-12-page-remapped-merge-candidate/) | 🟡 promising | 1.326–2.668× on edge-overlap runs (2/4 cases ≥1.3×, 0/4 ≥1.5× on both seeds) | Mapping aligned input pages into the output beat the best fresh-output merge of two sorted runs of 128-byte records by 1.33–1.36×, and by 2.67× when 75% of the output was mapped. It lost to a merge into an already-touched buffer (0.36–0.74×) and regressed on bursty and interleaved runs (0.82–0.86×). Synthetic data only. |
| 2026-11-12 17:21 | [Page-remapped merge pilot](runs/2026-11-12-page-remapped-merge/) | 🔎 diagnostic | 1.52–1.59× estimated for edge overlap; at most 1.08× for bursty runs | Mapping pages instead of copying them pays off from 64 KiB extents upwards (4 KiB extents lose). In a merge only page-aligned slices qualify, which was 37.5% of the output when two runs overlap at the edges and 3–7% for bursty runs. |
| 2026-11-12 16:48 | [Blocked record permutation probe](runs/2026-11-12-blocked-permutation/) | ❌ failed | 0.542–0.648× (0/8 cases ≥1.3×) | Rewriting and sorting descriptors and then moving the records in cache-sized tiles took 1.67–2.14× as long as the original gather phase. The probe measured those costs together. Gather with software prefetch won all 48 paired repetitions. |
| 2026-11-12 16:06 | [Record permutation headroom pilot](runs/2026-11-12-record-permutation/) | 🔎 diagnostic | 1.29–1.40× estimated headroom; 5/8 cases ≥1.3× on both seeds | Gathering the payload takes 51–68% of an indirect sort of 64- and 128-byte records, so a permutation as cheap as a sequential copy would give about 1.3–1.4×. Enough room to try a candidate, with little margin. |
| 2026-11-12 15:37 | [Viability review and repository reset](runs/2026-11-12-repo-reset/) | ⚙️ setup | — | Judged the original goal (25% faster in 90% of a large benchmark matrix) very unlikely to be reached, replaced it with an open search for new mechanisms and archived the prior research. |
| 2026-11-12 14:57 | [Continuity smoke test](runs/2026-11-12-smoke/) | ⚙️ setup | — | The prior local runner still compiles and runs on Windows with GCC 16.1 and sorts 1,000 uint32 keys correctly. Not an evaluation of the goal. |
<!-- RUNS:END -->
