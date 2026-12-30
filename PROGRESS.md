# Progress

A living summary of what has been tried and what was learned, written for people. The detailed, agent-oriented state is in [notes/agent-brief.md](notes/agent-brief.md). The final summary will go in [SUMMARY.md](SUMMARY.md) when the project closes.

_Last updated: 2026-12-30._

## Where we are

**First result over the 1.3× target, on one machine, still unconfirmed.**
Returning the sorted order of random 64-bit numbers (argsort) was
1.32-1.49× faster than every method we measured, in all six
preregistered fresh cases from 4 to 64 million keys, on one cloud
machine with AVX-512. The usual approach sorts 128-bit (number,
position) pairs. The new layout splits the data into small ranges first, so that
inside each range the position and the remaining bits of the number
fit together in 64 bits and vector instructions handle twice as
many per step. Four extra fresh cases gave 1.22-1.41×, so one of ten
fell short. It is slower on data with very few distinct values. It
must be reproduced on a second machine before it counts.
[uint64 argsort results](runs/2026-12-25-narrow-tag-argsort64/README.md)

On a cloud machine with AVX-512, the fastest existing sorters for
random 32- and 64-bit numbers spend most of their time computing,
not waiting for memory. Two full copies of the data took 37-47% of
their time at the largest sizes, and with four threads a copy took
about one eighth of the sorting time. Ideas that only save memory
traffic therefore cannot reach the 1.3× target for this class on
this kind of machine; a new mechanism has to remove work inside the
processor. No relevant finding yet.
[AVX-512 headroom measurements](runs/2026-12-25-avx512-core-headroom/README.md)

Returning the sorted order of 32-bit numbers (argsort) costs about
twice as much as sorting the numbers themselves, because every
known method carries a 32-bit position through all the work. A new
layout keeps positions local to small ranges so that number and
position share one 32-bit value. On fresh data it was 1.31-1.40×
faster than the best library at 16 and 64 million keys but only
1.10-1.13× at 4 million, so it missed its registered target. Most
of the large-array gain came from a known first splitting pass; the
new layout itself added 1.15-1.25×.
[Narrow-tag argsort](runs/2026-12-25-narrow-tag-argsort/README.md)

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

**Short sparse rows, one per vector lane (2026-12-16, one host).**
Sorting many short rows at once, each in its own lane of a 512-bit
register, first looked 1.4–2.1× faster than sorting row by row. A
stronger reference built from known techniques (rows grouped by exact
length and prefetched from memory before sorting) matched it on rows of
random length. A clear gain remains where all rows have one length that
leaves part of a vector register idle: 1.84–3.64× with 8 entries per
row, 2.06–2.37× with 13 (including rows from multiplying 2D stencil
matrices), 1.28–1.66× with 24–25, and none for keys at exactly 16. It
needs a second machine and real matrices. The owner was notified of the first result and of the
correction.
[Lane-batched row sort](runs/2026-12-16-lane-batched-segments/README.md)

**New candidate (2026-12-17, needs a second machine and real data).**
Timestamps usually arrive almost in order. Sorting them as small
blocks that fit in the fastest cache, then fixing only the few keys
near each block boundary, was 1.77–3.44× faster than the fastest
existing sorter on 16 fresh cells of 16 and 64 million jittered
64-bit timestamps, 1.46–2.03× when 1% of the keys were up to
100,000 positions out of place, and 1.47–1.95× for 16-byte records
sorted by timestamp. With all four cores it ran 1.75–4.59× as fast
as the best parallel sorters. All outputs were verified. It meets
the 1.5× reporting level on most cells, but the idea of exploiting
nearly sorted input is well known, the large-scale data are synthetic (one small
real flight table gave only 1.10–1.22×), and only one cloud machine
was measured; inputs that are not nearly sorted
cost 0.45–0.89×. The owner has been notified.
[Timestamp block sort](runs/2026-12-17-avx512-landscape/README.md)

The project's first AVX-512 machine (a 4-vCPU cloud VM) was used to
test plain random 32-bit keys again. A new way to finish radix buckets
marked each key in a small bit table and read the marks back in
order. It sorted correctly but took about twice as long as Google's
vqsort (0.46–0.47×). On this machine every method that copies keys
to a second buffer pays twice before it sorts anything: about 24 ms
to obtain 64 MiB of fresh memory, and a copy back. The best known
partition-then-sort design reached only 0.63–0.70×. In-place SIMD
quicksorts (vqsort, x86-simd-sort) were 3–4× faster than every radix
sort tried. For random keys on such machines, a new idea must work in
place.
[Bitmap finishing and headroom](runs/2026-12-18-bucket-bitmap-finish/README.md)

The project's references were measured for the first time on a
machine with 512-bit vector instructions (an Intel Xeon cloud VM).
The two vectorized quicksorts won all 32 key-sorting cells. For
records, sorting a small index and then copying rows stayed
1.29–1.93× faster than IPS⁴o sorting whole rows, which closes a gap
the references had. On this Linux VM, giving the fresh output huge
memory pages made that same reference 1.10–1.54× faster, so page
policy must be the same for every method in future comparisons.
No candidate was tested.
[AVX-512 baseline](runs/2026-12-19-avx512-host-baseline/README.md)

The same effect narrows the main promising line. Re-running the
page-remapped merge there reproduced its 1.29–1.32× gain over an
ordinary new output when about a third of the output could be mapped,
but against a new output on huge pages those cases became slower
(0.76–0.93×). Mapping still won clearly when at least three quarters
of the output could be mapped (1.73×).
[Remap check](runs/2026-12-19-remap-thp-check/README.md)

Keeping the input batches in shared memory with 2 MiB pages, and
mapping those large pages into the output, brought the gain back:
1.34–1.75× against the best new output, including huge pages, on four
fresh synthetic cases where about a third of the output could be
mapped. This is one machine, synthetic data and a non-default kernel
setting, and it still does not beat merging into a buffer that already
exists.
[Huge-page remap](runs/2026-12-19-remap-huge-shmem/README.md)

When the producer stores the second batch right after the first and
the batches interleave in only a narrow window, almost the whole
output can be mapped. Then the method beat even merging into an
existing buffer: 2.2–2.3× at 98% mappable and 1.8–1.9× at 93% on
fresh synthetic inputs, about even at 75% and slower at 50%. This
crosses the project's reporting threshold on a narrow synthetic class
and was reported to the owner; it needs a second machine and real
batches before it counts.
[Mapped-fraction sweep](runs/2026-12-19-remap-huge-sweep/README.md)

The first runs on a machine with AVX-512 (a 4-core Intel cloud VM)
tested plain 32-bit keys. Counting each key with one bit in a table
that fits in the L2 cache was correct but ran at 0.40–0.62× of the
best AVX-512 sorters. One pass of splitting by the top bits followed
by an in-cache AVX-512 sort reached only 1.01–1.11×, because sorting
inside the cache already takes about half of the time. With four
threads, Intel's x86-simd-sort was the fastest library, 2.3–3.5×
ahead of IPS4o and IPS2Ra. A simple parallel design built from known
parts reached 1.04–1.33× against it. That sets the bar for any new
four-thread idea on this machine.
[Bitmap test](runs/2026-12-20-bitmap-counting-sort/README.md) · [Single-thread headroom](runs/2026-12-20-msd-wc-headroom/README.md) · [Four-thread references](runs/2026-12-20-parallel-partition-reference/README.md)

On a cloud Intel Xeon with AVX-512, the fastest existing sorts for
random 32-bit keys, 64-bit keys and 16-byte key-value pairs took
11–28 times as long as one pass over the array in memory. Their time
goes to instructions rather than memory traffic. For key-value
pairs, a combination of known techniques (spread the pairs into
small buckets by their top key bits, then sort short key labels in
each bucket) ran 1.48–1.94× faster than every library tested at
512 MiB. The new idea of the run, rebasing each bucket's keys so the
labels fit 32 bits, added only 1–18% on top and was closed. The
combination is now the reference that future key-value ideas must beat.
[Reference matrix and key-value results](runs/2026-12-21-mainstream-headroom/README.md)

The first run on a machine with AVX-512 (a cloud Xeon) tested a way
to sort 64-bit numbers at the speed of 32-bit ones: split them by
their top bits first, then drop those shared bits inside each
group. It was 1.10–1.19× faster than the best competitor on 16 and
128 million random keys, short of the 1.30× goal. On that machine,
splitting by the top bits and then running Google's VQSort on each
group was already 1.08–1.27× faster than VQSort alone, so future
comparisons there must include that combination. With four threads
on the same machine, the best sorts still took 5–8× longer than
simply copying the data, so there the time goes into computation
rather than memory traffic.
[Bucket-prefix tags](runs/2026-12-22-bucket-prefix-tags/README.md) · [Four-thread references](runs/2026-12-22-avx512-parallel-refs/README.md)

On a new kind of machine, an Intel cloud server with 512-bit vector instructions, the vectorized quicksorts x86-simd-sort and vqsort were the fastest for plain integer keys in every measured case. Radix sorts were 3–5× slower there. With 4 threads, the parallel build of x86-simd-sort was 2.5–2.9× faster than the parallel sample and radix sorts. Two new ideas were screened on this machine and missed the 1.30× bar. Sorting 64-bit keys that lie in a narrow band as 32-bit numbers reached 1.02–1.22×. Rearranging two-field records into columns could reach at most about 1.25×.
[AVX-512 frontier and screens](runs/2026-12-23-avx512-frontier/README.md)

On the project's first machine with 512-bit vector instructions, the strongest existing sorters set a much higher bar than assumed. With 4 threads, x86-simd-sort using OpenMP sorted 16 million random 32-bit keys in about 31 ms, against about 100 ms for the parallel IPS2Ra previously treated as the reference. Even one thread of vqsort (80–89 ms) beat the 4-thread IPS2Ra there. The run also ruled out using the processor's matrix unit for radix counting: counting is only about 11% of radix-sort time. No relevant finding yet.
[AVX-512 reference landscape](runs/2026-12-26-avx512-reference-landscape/README.md)

**2026-12-27: possible major finding, reported to the owner.** Many real arrays are almost in order: each value is only a few places from where it belongs, as with timestamps that arrive slightly out of order. The fastest sorting libraries ignore this and spend as long as on random data. A new method keeps a small sorted window of 64 or 256 values inside the processor's vector registers and merges each new block into it. On 16 and 128 million keys that were each within about 16 or 256 places of their final position, it sorted 2.9–4.7 times faster than the best of seven reference sorters on two fresh seeds, with every output exactly sorted. It is slower when the data is not locally ordered, when values sit more than about 400 places from their position, or when 0.1% of values are very far from their place, and it has only been measured on one cloud machine with synthetic data. Broad exploration is paused until the owner decides how to proceed. [Carry-window sort](runs/2026-12-27-carry-window-sort/README.md)

**2026-12-27, first runs on an AVX-512 machine** (a 4-vCPU cloud Xeon VM; all earlier timings came from an AVX2 Ryzen). The fastest libraries for large random 32- and 64-bit keys, vqsort and x86-simd-sort, took 8–14 times as long as simply copying the data once. Inside the 2 MiB per-core L2 cache, each partitioning step costs about 0.12 ns per key. Above it, each step costs 0.35–0.48 ns, because one core reads and writes the large shared L3 cache no faster than main memory (20–30 GB/s). That is about half the time of a 128M-key sort. [Roofline and reference matrix](runs/2026-12-27-avx512-roofline/README.md)

A sort built to do all of that out-of-L2 work in just two passes (split L2-sized chunks by sampled boundaries, then sort each bucket in L2) ran at 0.92–0.97× of the best library on development data and was stopped before the holdout. Every way of splitting keys measured on this machine costs about 0.14–0.16 ns per key for each bit of the key it resolves. This bounds partition-based sorting of 128M random keys at about 1.2–1.25× over vqsort here. A presence-bitmap leaf and a conflict-free vector scatter were also slower than the parts they would replace. [Staged partition](runs/2026-12-27-staged-partition/README.md)

With four threads, the fastest sort on this machine was Intel's x86-simd-sort with its OpenMP option, at about three times single-threaded vqsort. The widely used parallel sorts IPS4o, IPS2Ra, GNU parallel mode and std::execution::par did not beat one thread of vqsort. [Four-thread references](runs/2026-12-27-parallel-references/README.md)

The promising rolling-window result (scoring each window while writing its indices) was re-tested against the simpler age-tag method given the same scoring. The cyclic-slot method ran at 0.91–0.97× of it. Its lead over the older full-index method reproduced on this third machine at 1.26–1.32×. [Matched comparison](runs/2026-12-27-rolling-age-score/README.md)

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

Sorting many short rows at once, one row per SIMD lane, beat per-row
calls of the AVX-512 library NumPy uses. On 128 MiB from main memory
with fresh seeds and every output checked, 64-bit rows were 2.38×
faster at 8 keys, 2.07–2.11× at 16 and 1.59× at 32; 32-bit rows of 32
keys were 1.70–1.83×, and rows with a separate value array 1.29–1.49×. Rows of 64 keys and mixed lengths of 1–64 gained
only 1.08–1.31×. This is one cloud host (Claude, 2026-12-29) and the
vertical network itself is a known building block, so a second-host
reproduction and the owner's judgement on novelty are pending.
[Batched lane sort](runs/2026-12-29-batched-lane-sort/README.md)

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

- **Argsort of 64-bit keys with narrow per-range tags** (one cloud AVX-512 machine, one thread, random keys, 4–64 million). 1.32–1.49× against the fastest measured method in six registered fresh cases, 1.22–1.41× in four more; 1.44–2.00× against the fastest library. Slower (0.70×) with 1,000 distinct values. Not yet reproduced on a second machine. [Results](runs/2026-12-25-narrow-tag-argsort64/README.md)

**Stable vector partitioning for few distinct keys (below the target).** With
1,000 different keys among 16 million key–value pairs, the stable vector
quicksort took 0.75–0.82 of the time of a tuned counting sort on fresh seeds
(1.21–1.34×), on one cloud Xeon. With 4–256 keys it was at parity or slower.
[Results and audits](runs/2026-12-24-stable-vector-quicksort/README.md#holdout-results-seeds-7919-and-15485863-3-processes--5-rounds-per-cell-medians)

**Sorting uniform-length short rows, one row per vector lane
(promising, one host).** Sparse-matrix rows are short lists of column
numbers that producers emit unsorted. Put 16 rows of the same length
in the 16 lanes of a 512-bit register and sort them with the same
min/max instructions. With every row of the same length it ran
1.84–3.64× as fast as the strongest reference found at 8 entries,
2.06–2.37× at 13 (random rows and 2D stencil products) and 1.28–1.66×
at 24–25, one thread on a cloud Xeon with AVX-512. At exactly 16
entries, where one row fills one register, keys gained nothing. On rows of random length the
strongest reference, which groups rows by exact length and prefetches
them, matched it (0.86–1.00× for column numbers, 1.19–1.33× with
values).
[Results and ablation](runs/2026-12-16-lane-batched-segments/README.md)

**Sorting nearly ordered timestamps block by block (promising, one host).**
Sort blocks of 2,048 keys with an AVX-512 sorter while they sit in
cache, repair each block boundary once, and set aside the rare keys
that are far from their place. On a cloud Xeon this ran 2.12–3.44×
as fast as the best existing sorter with timestamps jittered by about
100 or 1,000 positions, and 1.46–2.03× with 1% of keys up to 100,000
positions away. For 16-byte records sorted by timestamp it ran
1.47–1.95× as fast. It stops helping once typical displacement
exceeds about twice the block size. Synthetic data, one machine.
[Measured results](runs/2026-12-17-avx512-landscape/README.md)

**Merging into a new output by mapping 2 MiB pages of the inputs.** On the cloud VM, with both sorted batches in huge-page shared memory, mapping aligned stretches instead of copying them was 1.34–1.75× faster than the best merge into a new output (including one on huge pages) when about a third of the output could be mapped, and 2.47× at three quarters. Caveats: synthetic batches, one machine, the kernel's shared-memory huge pages had to be switched on, and merging into an already existing buffer was as fast or faster (0.75–1.02×). [Huge-page remap](runs/2026-12-19-remap-huge-shmem/README.md)

- **Carry-window sort for nearly ordered keys** (one AVX-512 machine, synthetic data). 2.89–4.69× over the fastest of seven reference sorters when every key is within about 16–256 places of its final position. The classical idea of exploiting bounded displacement, written as ordinary code, gave only 1.08–1.44×. Keeping the window sorted in vector registers produces the rest. [Run](runs/2026-12-27-carry-window-sort/README.md)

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

- **Copying records while the processor is still sorting their keys, on one core.** Sorting keeps the processor busy and copying waits for memory, so mixing them looked free. In practice the copy already uses the core's memory machinery to the limit, and mixing the two always took at least as long as doing them one after the other. [Overlap kill test](runs/2026-12-25-sort-gather-overlap/README.md)

- **Keeping only the unresolved bits of each key after radix passes, against AVX-512 quicksort.** It ran at 0.63–0.66× (32-bit keys) and 0.83–0.86× (64-bit keys) of the best reference's speed at 16 million random keys on the Xeon. The narrow values saved 10–22% of the in-cache work, but the extra memory passes cost more. [Kill test](runs/2026-12-24-narrowed-residue-radix/README.md)
- **A stable vector quicksort as a 1.3× route for random key–value pairs.** It reached 1.01–1.05× at 16 million and 0.76–0.84× at 64 million against a stable radix sort with joint write-combining buffers. [Holdout table](runs/2026-12-24-stable-vector-quicksort/README.md)

- **Writing records straight to their sorted positions with cache-bypassing stores.** Moving the rows got about twice as fast as reading them in sorted order, but working out every row's destination and providing fresh memory cost more than that saved. The best case was 1.24× and the median 1.05× with huge pages, and it lost everywhere with ordinary pages. [Scatter experiment](runs/2026-12-19-nt-row-scatter/README.md)

- **Counting 32-bit keys with one bit per possible value.** Even with
  the table sized to the L2 cache, reading it back costs the same at
  any array size, and repeated values grow with the square of the size.
  The best case was 0.62× of vqsort at 64M keys on the AVX-512 VM. [Bitmap test](runs/2026-12-20-bitmap-counting-sort/README.md)
- **Saving passes over memory for random 32-bit keys on one core.** On
  the AVX-512 VM the in-cache sort is about half of the time, so one
  partition pass plus an in-cache sort reached at most 1.11×. [Headroom](runs/2026-12-20-msd-wc-headroom/README.md)

- **Rebasing keys inside small buckets to shorten sort labels.** On fresh 16-byte key-value inputs it was 1–18% faster than the same bucket method with ordinary 64-bit labels. It reached the 15% needed to credit the new step in only one of eight large cases. Spreading the pairs into buckets took most of the time. [Key-value results](runs/2026-12-21-mainstream-headroom/README.md#3-idea-28-rebase-keys-inside-each-bucket-the-candidate)

- **Sorting 64-bit keys as 32-bit tags inside each bucket.** Halving the key width made the in-bucket sort itself about twice as fast, but building tags, fetching the keys back and fixing rare ties ate most of the saving: the bucket sort took 68–77% of the 64-bit time, and the full sort gained only 1.10–1.19× over the strongest reference. [Run](runs/2026-12-22-bucket-prefix-tags/README.md)

- **Narrowing 64-bit keys to 32-bit lanes partway through the sort (AVX-512 host).** Reaching a narrow enough range needs as many splitting passes as the narrowing saves, so the gain stayed at 1.02–1.22×. [Run](runs/2026-12-23-avx512-frontier/README.md)
- **Transposing key–value records into columns in place before sorting.** The two transposition passes cost as much as copying the data twice, which caps the gain near 1.13–1.25×. [Run](runs/2026-12-23-avx512-frontier/README.md)

- **Doing all out-of-L2 partitioning of large random keys in two passes** (AVX-512 machine). Splitting each L2-sized chunk with vector instructions cost as much as the slow passes it removed. 0.92–0.97× against vqsort and x86-simd-sort at 64M and 128M keys. [Staged partition](runs/2026-12-27-staged-partition/README.md)
- **Cheaper low bits through 16-bit leaves, vector scatter or bitmaps** (AVX-512 machine). Narrowing to 16 bits would save under 10% overall. A conflict-free AVX-512 scatter was slower than a scalar scatter (1.44–1.75 against 0.88–1.24 ns/key per pass). A presence bitmap reached at best parity with vqsort on the same keys. [Roofline run](runs/2026-12-27-avx512-roofline/README.md)
- **Cyclic slots as the reason for the fused-score gain.** Compact age tags computing the same score while writing ran faster, with cyclic slots at 0.909–0.974× of them on three 16 MiB inputs. [Matched comparison](runs/2026-12-27-rolling-age-score/README.md)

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

- Reproduce the 64-bit narrow-tag argsort on a second machine, ideally another AVX-512 one, and make it robust to repeated keys. [Narrow-tag argsort](runs/2026-12-25-narrow-tag-argsort/README.md)
- For random keys on AVX-512 machines, look for ideas that remove processor work per key rather than memory passes. [Headroom measurements](runs/2026-12-25-avx512-core-headroom/README.md)

- On AVX-512 hosts, compare against both vqsort and x86-simd-sort, and give radix references software write combining. Plain radix sorts are 4–5 times slower there and make weak references. [Host notes](notes/hardware.md)
- Few distinct keys with stable payload movement is the only class where the stable vector partition was consistently faster (about 1.2×). A new mechanism there must beat a tuned counting sort by 1.3×. [Cardinality sweep](runs/2026-12-24-stable-vector-quicksort/README.md)

- First, re-measure scoring while writing the order against compact age tags with the score fused in the same way. It is the only open lead near 1.30×, and it costs one run. [Status review](runs/2026-12-30-status-review/README.md#assessment-for-the-owner)

- Confirm the uniform-length lane sort on fresh stencil and real SpGEMM rows and on a second AVX-512 host; always include exact-length grouping with prefetch as the reference. [Run](runs/2026-12-16-lane-batched-segments/README.md)

- Reproduce the timestamp block sort on a second machine and on real arrival-order event logs before treating it as confirmed. [Timestamp block sort](runs/2026-12-17-avx512-landscape/README.md#next-steps)

- Reproduce the huge-page remap merge on a second host and look for a real producer whose sorted batches overlap mostly at their edges. [Huge-page remap](runs/2026-12-19-remap-huge-shmem/README.md)
- On Linux hosts, use the same page policy (ordinary or huge pages) for the candidate and every reference, and report both when the output is freshly allocated. [Allocation effect](runs/2026-12-19-avx512-host-baseline/README.md#3-what-this-changes-for-later-runs)

- For four threads on AVX-512, measure the next stronger reference: block buckets without a counting pass (as in IPS4o) with SIMD classification and an AVX-512 finisher. New four-thread ideas must beat x86-simd-sort's OpenMP mode and the counted pipeline. [Four-thread references](runs/2026-12-20-parallel-partition-reference/README.md)

- Reproduce the key-value bucket-and-label method on a second machine, especially one without AVX-512, and time it next to every future key-value idea. Look for ideas that cut the instructions spent per key once data is in cache, which took most of the time in every case measured on the cloud machine. [Key-value reference and limits](runs/2026-12-21-mainstream-headroom/README.md#5-addendum-g-where-the-kv-reference-applies)

- On AVX-512 machines, sorting small groups already in cache costs more than moving the data (about 1.6 ns per 32-bit key and 3.6 ns per 64-bit key for 4,096 keys, against well under 1 ns per key for a pass over memory). New ideas for large random arrays should target that in-cache step, and must race a split-by-top-bits plus VQSort combination. [Measurements](runs/2026-12-22-bucket-prefix-tags/README.md#why-try-it)

- On Intel AVX-512 machines, records of a key plus a value are the case where libraries leave the most room. Sorting the same data as separate key and value columns was about 1.4× faster than the best library on the interleaved records. A new idea there must beat IPS2Ra and the bucket-then-tag-sort composite. [Frontier run](runs/2026-12-23-avx512-frontier/README.md)

- For large random keys, a candidate must make one partitioning step per bit cheaper than about 0.14 ns per key, or avoid the per-bit cost altogether. Rearranging the existing steps cannot reach 1.3× on the AVX-512 machine. [Bound](runs/2026-12-27-staged-partition/README.md#why-it-failed)
- Repeat the L2/L3 per-step split on the Ryzen before applying it there. [Roofline run](runs/2026-12-27-avx512-roofline/README.md)

- Measure the authors' P3 sort (or a faithful port) on nearly sorted arrays before building anything on this gap, and decide with the owner whether a library-quality nearly-sorted sort is wanted as a practical deliverable even though its algorithm is old. [Nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/README.md)
- For records, the known methods all pay three to four full passes over memory while a copy pays one. A useful new idea must remove passes (for example the key-reading pass before the move), not only make the random fetch cheaper. [Record references](runs/2026-12-28-avx512-record-references/README.md)

- Reproduce the batched lane sort on a second AVX-512 host, then extend it to float keys and to rows near 64 keys, where register spills limit it. [Run](runs/2026-12-29-batched-lane-sort/README.md)

- Keep both the sort-only and sort-plus-consumer comparisons when evaluating the width-32 mechanism on another machine. [Registered workloads](runs/2026-11-29-rolling-output-consumer/protocol.md)
- Use compact age tags with both store modes as references for full rolling argsort. [Age-tag audit](runs/2026-11-30-rolling-slot-audit/README.md)
- Screen mechanisms that save record movement. Use exact equal-key runs as the reference for repeated-key sorts, and branchless and SIMD streaming stores for cold two-way merges. [Idea backlog](notes/ideas.md) · [Repeated-key reference](prototypes/agents/exception-mask-sort/README.md) · [Merge reference](prototypes/agents/rank-window-merge/README.md)

## All experiments

Generated from the run logs by `scripts/build_progress.py`. Newest first.

<!-- RUNS:START -->
73 runs: 12 promising, 39 failed, 18 diagnostic, 4 setup.

| Date | Run | Verdict | Result | What we learned |
|---|---|---|---|---|
| 2026-12-30 08:40 | [Status review after seven weeks and session setup fix](runs/2026-12-30-status-review/) | ⚙️ setup | — | No experiment has reached the repository since 30 November: the 13 scheduled Claude sessions of 17-29 December published nothing to GitHub and no relevant finding has been confirmed. Every candidate that first cleared 1.3× fell below it once a stronger reference was measured. Cloud sessions now register the coordination merge driver automatically. |
| 2026-12-29 10:00 | [Sorting 16 short rows at once across AVX-512 lanes](runs/2026-12-29-batched-lane-sort/) | 🟡 promising | 1.59-2.38x on 64-bit rows of 8-32 keys, 1.70-1.83x on 32-bit rows of 32 keys, 1.29-1.49x on key-value rows, 1.36-1.94x in cache, 36/48 registered cells pass | Putting one row in each SIMD lane and running a sorting network between registers sorted 128 MiB of short rows 1.59-2.38x faster than per-row x86-simd-sort for 64-bit rows of 8-32 keys and 1.70-1.83x for 32-bit rows of 32 keys, on fresh seeds with every output verified. Rows of 64 keys and mixed lengths of 1-64 gain much less (1.08-1.31x). One cloud host only, and vertical sorting networks are known as a building block. |
| 2026-12-28 11:12 | [AVX-512 extraction of out-of-order keys for nearly sorted arrays](runs/2026-12-28-simd-nearly-sorted/) | ❌ failed | AVX-512 part 0.949–1.402× over scalar Cook-Kim (3/16 cells ≥1.3×); 2.13–4.24× over the best library sort (16/16) | For arrays that are sorted except for a few keys moved to random places, pulling out the misplaced keys, sorting them and merging them back was 2.1–4.2× faster than the best of eight library sorts, including the AVX-512 quicksorts. Almost all of that gain comes from a 1980 algorithm by Cook and Kim. Its plain scalar version was already 1.8–3.8× faster than the libraries, and the new AVX-512 part added only 0.95–1.40×, below the 1.3× goal in 13 of 16 cells. |
| 2026-12-28 09:55 | [Rolling argsort consumer benchmark reproduced on an AVX-512 Xeon](runs/2026-12-28-rolling-consumer-xeon/) | 🔎 diagnostic | sort 1.271–1.301×, scan 1.144–1.151×, fused 1.176–1.372× (1/2, 0/2, 1/2 primary passes) | The earlier rolling argsort benchmark, re-run unchanged on an Intel Xeon cloud machine, gave 1.27–1.30× for sorting alone and 1.18–1.37× when scoring while writing, against the original references. As on the earlier Linux machines, the 1.3× goal was met on only one of the two inputs, unlike the Ryzen. |
| 2026-12-28 09:51 | [Tag partition fused into the key-extraction pass](runs/2026-12-28-fused-tag-partition/) | ❌ failed | 0.89–1.04× on the dev pass (extract + full sort vs fused extract/partition + bucket sorts) | Splitting the sort tags of 64- and 128-byte records into small buckets while reading the keys did not come for free. The fused read cost 6–7 ms more than a plain read, and sorting the small buckets afterwards cost as much as the time saved, so the total ranged from 11% slower to 4% faster than reading the keys and sorting all tags at once, far from the 1.3× goal. |
| 2026-12-28 09:38 | [Key-only sorting references on an AVX-512 Xeon](runs/2026-12-28-avx512-key-references/) | 🔎 diagnostic | x86-simd-sort or vqsort fastest in 7/8 cells; one-pass MSD + x86-simd-sort ties at 2^26 uint64 | On a cloud Xeon with AVX-512, the vectorized quicksorts x86-simd-sort and vqsort were the fastest way to sort large arrays of random 32- and 64-bit numbers in seven of eight cells. Radix and sample sorts took 1.45–4.8× as long because every scattered store costs 3–4 ns per key on this machine. Only for 64-bit keys beyond the cache did a one-pass radix split followed by in-cache vectorized sorting catch up (1.00–1.19×). |
| 2026-12-28 09:17 | [Overlapping the in-cache tag sort with the record gather](runs/2026-12-28-sort-gather-overlap/) | ❌ failed | 51–61% of compute hidden at 64 B (dev seed), negative at 128 B; bound about 1.19–1.22× with perfect hiding | Mixing sorting work into the loop that gathers records did not hide it well enough. With 64-byte rows about half of the sorting work was hidden; with 128-byte rows the mixed loop was slower than doing the two jobs one after the other. Even perfect hiding would give at most about 1.2× on the full record sort. |
| 2026-12-28 09:16 | [IPS4o and IPS2Ra against AVX-512 tag sort plus gather for records](runs/2026-12-28-avx512-record-references/) | 🔎 diagnostic | tag sort + gather fastest or tied in 4/4 cells (one-pass row partition 1.02–1.04× at 64 B, 0.71× at 128 B); IPS2Ra rows 1.74–2.12×, IPS4o rows 2.17–2.60× its time | On an AVX-512 Xeon, sorting 64- and 128-byte records by sorting compact key-index tags with x86-simd-sort and then gathering the rows was the fastest method in all four cells of the main pass, and a later one-pass radix partition of the rows only tied it at 64 bytes (1.02–1.04×) and lost at 128 bytes (0.71×). IPS2Ra and IPS4o sorting the rows directly took 1.74–2.12× and 2.17–2.60× as long. About half of the winner's time is the tag sort and half the gather. |
| 2026-12-28 09:11 | [Full-line streaming scatter for record materialization](runs/2026-12-28-avx512-record-scatter/) | ❌ failed | 0.803–0.989× (0/6 cells reached 1.3×) | Writing each record straight to its sorted position with full-line streaming stores was not faster than gathering records with prefetch on an AVX-512 Xeon. The best scatter took 0.80–0.99× the speed of the best gather on six fresh cells, because random full-line writes cost about as much DRAM time as random reads. |
| 2026-12-27 10:15 | [Sorting nearly ordered arrays with a sorted window kept in vector registers](runs/2026-12-27-carry-window-sort/) | 🟡 promising | 2.892–4.689× on all 8 primary holdout cells (jitter16 and jitter256, 16M and 128M, two seeds) | For large uint32 arrays in which every key lies within 16–256 places of its sorted position, keeping a sorted window of 64 or 256 keys in AVX-512 registers and merging each new block into it sorted 2.89–4.69× faster than the fastest library on two fresh seeds at 16M and 128M keys. Every output was exactly sorted. The libraries tested do not exploit this kind of near-order at all. The method loses (0.38–0.95×) when the input is not locally ordered, including when 0.1% of keys arrive very far from their place. It loses beyond about 400 places of displacement, where it leaves its register window. It needs a second machine before it is claimed. |
| 2026-12-27 10:05 | [Which four-thread sort to beat on an AVX-512 machine](runs/2026-12-27-parallel-references/) | 🔎 diagnostic | x86-simd-sort OpenMP 1.59–1.92 ns/key; next best 2.23–2.45 (sample sort + vqsort); best other library 5.05–5.91 | With four threads on large random uint32 arrays, Intel's x86-simd-sort with its OpenMP option was fastest, at 1.59–1.92 ns per key, about three times single-threaded vqsort. A sample sort with vqsort leaves, the obvious combination, came second. The widely used parallel sorts IPS4o, IPS2Ra, GNU parallel mode and std::execution::par were all slower than one thread of vqsort. |
| 2026-12-27 09:50 | [Partition large arrays in L2-sized chunks before sorting them](runs/2026-12-27-staged-partition/) | ❌ failed | 0.920–0.967× on development seed 271 (uniform 64M and 128M); holdout not run | A sort that does all its work beyond the L2 cache in two passes, by splitting each L2-sized chunk with AVX-512 by global splitters and then sorting each bucket inside L2, ran at 0.92–0.97× of the fastest reference on development data at 64M and 128M random keys. It was killed before holdout. The splitting inside L2 cost as much as the slow passes it removed, about 0.14 ns per key for each binary level. |
| 2026-12-27 09:50 | [Compact age tags can score the window while writing it too](runs/2026-12-27-rolling-age-score/) | ❌ failed | fused cyclic slots 0.909–0.974× against fused age tags on three 131,072-window inputs | The promising 15a result, scoring each rolling window while writing its indices, does not hold up against a matched reference. Compact age tags hold the same 32 offset bytes and computed the same score in their emit step. With them the cyclic-slot method ran at 0.909–0.974× of the reference on three 16 MiB inputs. Its lead over the older full-index blend reproduced on a third host at 1.26–1.32×. |
| 2026-12-27 09:20 | [Where the time goes when an AVX-512 machine sorts large random arrays](runs/2026-12-27-avx512-roofline/) | 🔎 diagnostic | best reference 8.0–14.0× a copy round trip; partition levels about 0.12 ns/key inside L2 and 0.35–0.48 ns/key above it | On a 4-vCPU AVX-512 Xeon VM, the fastest sorters of large random uint32 and uint64 arrays (vqsort, x86-simd-sort) take 8–14 times as long as one streaming copy. Partition levels that run inside the 2 MiB L2 cost about 0.12 ns per key. Each level above it costs 0.35–0.48 ns, because one core reads and writes L3 at only 20–30 GB/s, no faster than DRAM. About half the time of a 128M-key sort is spent there. |
| 2026-12-26 10:00 | [Strongest references on an AVX-512 host](runs/2026-12-26-avx512-reference-landscape/) | 🔎 diagnostic | x86-simd-sort OpenMP 2.3–3.3× vs IPS2Ra parallel (4 threads, uint32); AMX bound ≤1.14× over LSD radix | On the project's first AVX-512 machine, x86-simd-sort with OpenMP on 4 threads sorted uint32 keys 2.3–3.3× faster than parallel IPS2Ra, which had been assumed to be the strongest parallel reference. Single-thread vqsort and x86-simd-sort also beat 4-thread IPS2Ra at 16M keys. For 128-byte records, sorting key tags and then gathering rows beat IPS4o and IPS2Ra on whole rows by 1.5–2.3×. A matrix unit (AMX) cannot help radix counting enough to matter, because counting was only 11–12% of the radix sort's time. |
| 2026-12-25 11:30 | [Bucket-local narrow tags for uint64-key argsort](runs/2026-12-25-narrow-tag-argsort64/) | 🟡 promising | 1.319–1.486× against the fastest of all references on six fresh primary cells (2^22–2^26); 1.223–1.406× on four validation cells; 1.442–1.997× against the fastest library | Returning the sorted order of random 64-bit keys ran 1.32–1.49× faster than every measured reference, including the same pipeline without the new tags, in all six preregistered fresh cells, and 1.44–2.00× faster than the best library. Four extra fresh cells gave 1.22–1.41×, so one of ten fell below 1.30×. Measured on one cloud host only; it needs a second host before it counts as a finding. |
| 2026-12-25 10:40 | [Bucket-local narrow tags for uint32 argsort](runs/2026-12-25-narrow-tag-argsort/) | ❌ failed | 1.103–1.404× against the fastest library reference on six fresh primary cells (1.309–1.404× at 2^24 and 2^26); 1.15–1.23× against the same MSD pipeline with 64-bit tags | Making each index local to its bucket lets key and index share one 32-bit tag, and the stable argsort ran 1.31–1.40× faster than the best library reference on fresh inputs of 16 and 64 million keys. It missed the preregistered gate at 4 million keys (1.10–1.13×), and against the same pipeline without narrow tags the mechanism itself contributed 1.15–1.23×. |
| 2026-12-25 10:10 | [Overlapping the record gather with the tag sort on one core](runs/2026-12-25-sort-gather-overlap/) | ❌ failed | hidden fraction of the smaller phase −1.57 to +0.01 (gate ≥0.25) | Interleaving row copies for 128-byte records with sorting work on the same core never hid any of the shorter phase. In 18 configurations the combined loop took 0–157% of the smaller phase longer than running the two phases back to back, so the idea is closed for one thread on this host. |
| 2026-12-25 09:40 | [Where the time goes when sorting random integers on an AVX-512 cloud host](runs/2026-12-25-avx512-core-headroom/) | 🔎 diagnostic | vqsort / x86-simd-sort 4.8–5.9 ns per uint32 key and 9.6–12.1 ns per uint64 key at 256 MiB–1 GiB, against 2.0–4.5 ns per key for two full copies with fresh scratch | On a 4-vCPU AVX-512 Xeon microVM the fastest sorters (vqsort and x86-simd-sort) spend most of their time computing, not moving memory. At 512 MiB of uint32 keys, memory transfer accounts for well under half of the sort time, and with four threads a full copy of the data takes about one eighth of the time the four threads spend sorting their own slices. |
| 2026-12-24 10:40 | [Stable vectorized quicksort for key-value pairs](runs/2026-12-24-stable-vector-quicksort/) | ❌ failed | 1.012-1.048× (uniform 16M), 0.759-0.844× (uniform 64M), 1.214-1.220× (1,000 distinct keys, 16M) on holdout seeds | A stable AVX-512 quicksort that keeps keys and values in separate arrays and partitions with order-preserving compress was correct on every input but missed 1.30×. It reached 1.01-1.05× on 16M uniform keys, 0.76-0.84× on 64M and 1.21-1.22× with 1,000 distinct keys, against a write-combined stable radix sort and a tuned distinct-key counting sort. |
| 2026-12-24 09:30 | [Narrowing keys to their unresolved bits after radix levels, and an AVX-512 headroom map](runs/2026-12-24-narrowed-residue-radix/) | ❌ failed | 0.632-0.661× (uint32) and 0.830-0.855× (uint64) on 16M uniform keys, dev seeds 271 and 1601 | Sorting only the still-unresolved low bits made the in-cache phase 10-22% cheaper. The full sort still reached only 0.63-0.66× (32-bit keys) and 0.83-0.86× (64-bit keys) of the speed of AVX-512 quicksort on 16M uniform keys, because each pass over main memory costs as much as several quicksort levels on this Xeon host. |
| 2026-12-23 10:00 | [AVX-512 reference frontier, KV headroom and lane-width descent](runs/2026-12-23-avx512-frontier/) | ❌ failed | lane-width descent 1.02–1.22× on fresh seeds; KV tile kill test projected 1.13–1.25×; KV composite reference 1.11–1.19× vs IPS2Ra | On a new AVX-512 cloud host, SIMD quicksorts (x86-simd-sort, vqsort) lead every integer class, and radix sorts are 3–5× slower. Two new ideas were screened, and both missed 1.3×. Narrowing 64-bit keys to 32-bit lanes gained 1.02–1.22×. Columnar tiles for 16-byte records were killed by transposition cost. |
| 2026-12-22 09:40 | [Four-thread sorting references on an AVX-512 host](runs/2026-12-22-avx512-parallel-refs/) | 🔎 diagnostic | best 4-thread sort 1.69-4.64 ns/key against 0.28-0.79 ns/key for allocation plus copy | With four threads on an AVX-512 cloud Xeon, the fastest sorts took 1.7-4.6 ns per key while copying the same data took only 0.3-0.8 ns per key, so sorting there is limited by computation, not memory bandwidth. x86-simd-sort with OpenMP and a simple parallel partition plus VQSort were the strongest references; IPS4o and IPS2Ra were 1.4-3.7× slower. |
| 2026-12-22 09:20 | [Bucket-prefix tags for uint64 keys](runs/2026-12-22-bucket-prefix-tags/) | ❌ failed | 1.104–1.192× (end to end, uniform uint64, fresh seeds) | After a partition pass, dropping each bucket's shared top bits let 64-bit keys sort as 32-bit tags, but the bucket sort only fell to 68-77% of 64-bit VQSort and the whole sort was 1.10-1.19× faster than the best reference, short of 1.30×. A plain partition pass followed by VQSort was itself 1.08-1.27× faster than VQSort on this AVX-512 host. |
| 2026-12-21 10:05 | [Reference matrix for mainstream sorts and local key narrowing for key-value pairs](runs/2026-12-21-mainstream-headroom/) | ❌ failed | rebasing 1.01-1.18× vs the same pipeline with 64-bit tags on 16 fresh kv cells; the known MSD + tag combination 1.48-1.94× vs best pinned library at 512 MiB | On an AVX-512 Xeon every best mainstream sort cost 11-28 memory passes, so the time goes to instructions. For 16-byte key-value pairs a known combination (MSD radix distribution plus per-bucket key-prefix tags) ran 1.48-1.94× faster than every pinned library at 512 MiB. The new step, rebasing each bucket's keys into 32-bit lanes, added only 1.01-1.18× and missed its 1.15× attribution gate in 7 of 8 large cells. |
| 2026-12-20 09:24 | [Four-thread uint32 sorting references on an AVX-512 host](runs/2026-12-20-parallel-partition-reference/) | 🔎 diagnostic | general known-parts pipeline 1.04-1.33×; uniform-only variant 1.14-1.73× and 0.29-0.62× on skewed controls | With four threads, x86-simd-sort's OpenMP mode was the fastest library reference by 2.3-3.5x over IPS4o and IPS2Ra. A plain parallel pipeline built from known parts reached 1.04-1.33x against it on fresh uniform keys. A variant without the counting pass reached 1.73x but only works when keys are spread evenly. |
| 2026-12-20 09:17 | [Headroom for one-pass partitioning before an in-cache AVX-512 sort](runs/2026-12-20-msd-wc-headroom/) | 🔎 diagnostic | 1.01-1.11× for the best known-parts hybrid on uniform uint32 at 16M and 64M keys (fresh seed) | On the AVX-512 cloud host one write-combined pass by the top bits followed by x86-simd-sort inside L2 ran at 1.01-1.11x of vqsort. The in-cache sort is about half of the time, so cutting memory passes cannot reach 1.30x on uniform uint32. |
| 2026-12-20 09:10 | [One-bit counting with a collision list for large uint32 arrays](runs/2026-12-20-bitmap-counting-sort/) | ❌ failed | 0.397-0.620× on uniform uint32 at 16M, 64M and 256M keys (development seeds) | Counting each key with one bit in an L2-sized table was correct but ran at 0.40-0.62x of the fastest AVX-512 sort on 16M-256M uniform uint32 keys. The work done inside the cache alone cost about two thirds of a complete vqsort. |
| 2026-12-19 11:20 | [Scattering records with non-temporal stores instead of gathering them](runs/2026-12-19-nt-row-scatter/) | ❌ failed | fixed candidate 0.792–0.998× with 4 KiB pages and 0.902–1.244× with THP; 0/64 cells at 1.3× | Writing each record straight to its sorted position with stores that skip the cache moved the rows about twice as fast as the usual prefetched gather, but inverting the order and providing fresh memory cost more than that saved. End to end it reached a median 1.05× with huge pages and 0.93× with ordinary pages, and no cell reached 1.3×. |
| 2026-12-19 10:35 | [How much of a merge must be mappable for huge-page remapping to win](runs/2026-12-19-remap-huge-sweep/) | 🟡 promising | 1.773–2.306× against the best existing-buffer merge (4 KiB or THP) at 93–98% mapped on fresh seeds 2718281 and 3141592, and 1.79–2.11× with streaming-store references on seeds 8191 and 131071; 4.12–5.36× against the best fresh output | Sweeping the width of the overlap between two sorted batches showed that mapping 2 MiB pages beats even merging into an already existing buffer once most of the output is mappable. With the second batch stored right after the first, it was 2.19–2.74× faster than the existing-buffer merge at 98% mapped and 1.77–2.10× at 93%, about even at 75% and slower at 50%. The result is synthetic, from one machine, and needs a non-default kernel setting. |
| 2026-12-19 10:20 | [Page-remapped merge from huge-page shared memory](runs/2026-12-19-remap-huge-shmem/) | 🟡 promising | edge overlap 1.339–1.754× on fresh seeds and 1.383–2.468× on the registered seeds against the best fresh output including huge pages | Keeping the sorted input batches in shared memory backed by 2 MiB pages, and mapping those pages into the merged output, restored the page-remapping gain against the strongest fresh output. With about a third of the output mappable it reached 1.34–1.75× on four fresh synthetic cases and 1.38–1.47× on the registered ones, all verified, but only on one host, with a non-default kernel setting, and never against a buffer that already exists. |
| 2026-12-19 10:10 | [Page-remapped merge against a huge-page fresh output](runs/2026-12-19-remap-thp-check/) | 🔎 diagnostic | edge overlap 0.759–0.926× (37.5% mapped) and 1.733× (75% mapped) against the best fresh output including huge pages | Re-running the page-remapped merge on a Linux cloud VM reproduced its gains against an ordinary new output (1.29–1.32× when 37.5% of the output could be mapped, 2.83× at 75%). When the new output was simply put on huge memory pages, the 37.5% cases dropped to 0.76–0.93× and only layouts with at least 75% mapped pages stayed above 1.3×. |
| 2026-12-19 09:55 | [Reference baseline on an AVX-512 cloud host, and IPS⁴o on records](runs/2026-12-19-avx512-host-baseline/) | 🔎 diagnostic | VQSort or x86-simd-sort fastest in 32/32 key cells and x86-simd-sort OpenMP in 13/13 four-thread cells; argsort + prefetched gather fastest in 16/16 records cells with 4 KiB and with THP output | On a new AVX-512 cloud host the two vectorized quicksorts (Highway VQSort and x86-simd-sort) were fastest in all 32 key-sorting cells, by 1.15–3.37× over every other library or radix sort tested, and x86-simd-sort with OpenMP won all 13 four-thread cells. For records, sorting a small index and then gathering rows stayed 1.34–1.93× faster than IPS⁴o or IPS²Ra sorting whole rows. Putting the fresh output on huge pages alone made that best reference 1.10–1.54× faster, so allocation policy must be controlled in any records claim on Linux. |
| 2026-12-18 09:30 | [Bitmap finishing of radix buckets on an AVX-512 host](runs/2026-12-18-bucket-bitmap-finish/) | ❌ failed | 0.46–0.47× at 2^24 on both development seeds (kill test) | Finishing each radix bucket with an L2-resident bitmap was correct but ran at 0.46–0.47× of vqsort on 16.8 million random 32-bit keys. The bitmap finish cost 3.98 ns per key, compared with 2.28 ns for vqsort on the same buckets. On this VM, scatter passes are also expensive, which makes every radix-type sort tested 3.2–4.5× slower than vqsort. |
| 2026-12-17 11:20 | [Block sort with boundary repair for jittered timestamps on an AVX-512 host](runs/2026-12-17-avx512-landscape/) | 🟡 promising | 1.77–3.24× (round 1, 8 cells), 1.46–3.44× (round 2, 16 cells), 1.47–1.95× on records (round 3, 16 cells), 1.75–4.59× with 4 threads (round 4, 16 cells) | On a cloud Xeon with AVX-512, sorting 2,048-key blocks and repairing only the block boundaries sorted jittered 64-bit timestamps 1.77–3.44× faster than the fastest of VQSort, x86-simd-sort, LearnedSort, pdqsort, IPS⁴o and Rust's sorts on 16 fresh cells, 1.46–2.03× when 1% of keys were displaced by up to 100,000 positions, 1.47–1.95× on 16 cells of 16-byte records, and 1.75–4.59× with four threads against parallel sorters. The adaptive principle is known, the large inputs are synthetic (one small real flight table gave 1.10–1.22×) and only one host was measured; inputs outside the class cost 0.64–0.89× (0.45× in the four-thread version). |
| 2026-12-16 16:05 | [One CSR row per AVX-512 lane for sorting many short rows](runs/2026-12-16-lane-batched-segments/) | 🟡 promising | vs strongest references incl. prefetch: random-length rows 0.86-1.00× keys, 1.19-1.33× pairs; fixed-length rows 1.84-3.64× (8), 2.06-2.37× (13), 1.28-1.66× (24-25), 0.97-1.03× keys at 16; R-MAT 0.89-0.97× | Giving each AVX-512 lane its own short sparse-matrix row first looked 1.4-2.1× faster than per-row sorters, but a known-technique reference that groups rows by exact length and prefetches each row matched it on random short rows (0.86-1.00× for column numbers, 1.19-1.33× with values). The gain survives on rows of one fixed length that does not fill a vector: 1.84-3.64× at 8 entries, 2.06-2.37× at 13, 1.33-1.66× at 24-25, but about 1.0× for keys at exactly 16. One thread, one host. |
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
