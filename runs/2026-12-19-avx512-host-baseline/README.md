---
title: Reference baseline on an AVX-512 cloud host, and IPS⁴o on records
date: 2026-12-19 09:55
verdict: diagnostic
summary: On a new AVX-512 cloud host the two vectorized quicksorts (Highway VQSort and x86-simd-sort) were fastest in all 32 key-sorting cells, by 1.15–3.37× over every other library or radix sort tested, and x86-simd-sort with OpenMP won all 13 four-thread cells. For records, sorting a small index and then gathering rows stayed 1.34–1.93× faster than IPS⁴o or IPS²Ra sorting whole rows. Putting the fresh output on huge pages alone made that best reference 1.10–1.54× faster, so allocation policy must be controlled in any records claim on Linux.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-avx512-kvm
result: VQSort or x86-simd-sort fastest in 32/32 key cells and x86-simd-sort OpenMP in 13/13 four-thread cells; argsort + prefetched gather fastest in 16/16 records cells with 4 KiB and with THP output
baseline: IPS⁴o, IPS²Ra, std::sort, scalar and write-combining LSD radix; for records IPS⁴o and IPS²Ra on whole rows
opens: [allocation policy as a controlled variable for fresh-output contracts on Linux hosts]
cost: not captured
how: Measure the strongest available sorting libraries on a new kind of machine, an Intel Xeon cloud virtual machine with 512-bit vector instructions (AVX-512), so later candidates know what they must beat there. Also time IPS⁴o, a leading general-purpose sorter, on whole records, which the project had not measured yet.
compared_with: Highway VQSort, x86-simd-sort, IPS⁴o, IPS²Ra, the C++ standard sort and three radix sorts written for this run, on 32- and 64-bit keys from 65 thousand to 67 million values. For 64- and 128-byte records, the index-sort-then-gather method used as the project's reference against IPS⁴o and IPS²Ra sorting the rows themselves.
faster_where: The vectorized quicksorts won every key cell. The best other method needed 1.15–3.37× their time, and a radix sort with write-combining buffers still needed about 1.5–1.7× at 16 million keys. For records, index sort plus gather beat whole-row IPS⁴o and IPS²Ra by 1.29–1.87× with ordinary pages and 1.34–1.93× with huge pages. Huge pages for the new output made that reference itself 1.10–1.54× faster.
title_es: Referencias en un servidor en la nube con AVX-512, e IPS⁴o sobre registros
how_es: Medir las bibliotecas de ordenación más fuertes en un tipo de máquina nuevo para el proyecto, una máquina virtual Intel Xeon en la nube con instrucciones vectoriales de 512 bits (AVX-512), para que los candidatos futuros sepan qué deben batir allí. También se mide IPS⁴o, un ordenador general de primer nivel, sobre registros completos, algo que el proyecto aún no había medido.
compared_with_es: Highway VQSort, x86-simd-sort, IPS⁴o, IPS²Ra, la ordenación estándar de C++ y tres ordenaciones radix escritas para esta prueba, con claves de 32 y 64 bits desde 65 mil hasta 67 millones de valores. Para registros de 64 y 128 bytes, el método de referencia del proyecto (ordenar un índice y luego copiar las filas) frente a IPS⁴o e IPS²Ra ordenando las filas.
faster_where_es: Los quicksort vectorizados ganaron en todas las celdas de claves. El mejor método distinto necesitó entre 1,15 y 3,37 veces su tiempo, y un radix con búferes de escritura combinada aún necesitó 1,5–1,7 veces con 16 millones de claves. En registros, ordenar el índice y copiar fue 1,29–1,87 veces más rápido que IPS⁴o o IPS²Ra con páginas normales y 1,34–1,93 veces con páginas grandes. Usar páginas grandes para la salida aceleró esa misma referencia entre 1,10 y 1,54 veces.
---

# Reference baseline on an AVX-512 cloud host, and IPS⁴o on records

Until now every timed run used AVX2 machines (the Ryzen 7 5800X and GitHub runners). This run measures the project's references on the first AVX-512 host and fills one gap the brief listed as open: **IPS⁴o on whole records was never measured** against the index-sort-then-gather reference. It is a diagnostic. No candidate was timed, and nothing here is a finding.

Host: [`cloud-xeon-avx512-kvm`](../../notes/hardware.md#cloud-xeon-avx512-kvm), 4 vCPUs of an Intel Xeon (family 6 model 207, AVX-512 with VBMI2, FP16, AMX), Firecracker-style kernel `6.18.44-fc-v3140`, GCC 13.3.0 `-O3 -march=native`. One thread pinned to vCPU 3. Code and build: [prototypes/agents/avx512-host-baseline](../../prototypes/agents/avx512-host-baseline/README.md).

## 1. Keys: in-place sort of a resident array

**Contract.** Ascending sort in place of a resident `uint32_t` or `uint64_t` array; scratch allocated inside the timer (`_alloc`) or supplied pre-touched (`_reuse`, a weaker contract, reported for information). Inputs: SplitMix64 seed 104729; `uniform`, `low12` (4,096 distinct values), `sorted1pct` (sorted, then n/100 random swaps) and `exp` (random 32-bit value shifted right by 0–31 bits). Sizes 2^16, 2^20, 2^24, 2^26. Before each call the input is copied into the work array and a 512 MiB buffer is swept. One warm-up and five measured rounds with rotated method order; `std::sort` only up to 2^20. Every output compared with `std::sort`'s.

**References.** Highway VQSort `a3f6f68`, x86-simd-sort `6e059b1` (AVX-512 path), IPS⁴o `1ceaeda` and IPS²Ra `dc3ddd5` sequential, `std::sort`, and LSD radix with 8- or 11-bit digits and all histograms in one read.

Medians in ms (raw: [keys-raw.csv](keys-raw.csv); all medians: [keys-medians.txt](keys-medians.txt)):

| Type | Input | n | VQSort | x86-simd-sort | Best other method | Other ÷ best SIMD |
|---|---|---|---:|---:|---|---:|
| u32 | uniform | 2^16 | 0.23 | 0.22 | lsd11_alloc 0.46 | 2.13× |
| u32 | uniform | 2^20 | 4.27 | 4.54 | lsd11_alloc 11.78 | 2.76× |
| u32 | uniform | 2^24 | 85.27 | 98.99 | lsd11_alloc 271.23 | 3.18× |
| u32 | uniform | 2^26 | 442.60 | 431.74 | lsd11_reuse 1141.13 | 2.64× |
| u32 | low12 | 2^26 | 240.13 | 218.99 | ips2ra_seq 420.45 | 1.92× |
| u32 | sorted1pct | 2^26 | 493.56 | 434.63 | ips2ra_seq 1191.85 | 2.74× |
| u32 | exp | 2^26 | 331.60 | 333.37 | lsd11_reuse 973.96 | 2.94× |
| u64 | uniform | 2^20 | 8.31 | 8.18 | lsd11_alloc 20.05 | 2.45× |
| u64 | uniform | 2^26 | 901.54 | 824.93 | ips2ra_seq 1760.24 | 2.13× |
| u64 | low12 | 2^26 | 486.39 | 434.74 | ips2ra_seq 590.59 | 1.36× |
| u64 | sorted1pct | 2^20 | 10.04 | 9.17 | ips2ra_seq 10.58 | 1.15× |

Across all 32 cells x86-simd-sort had the best median in 22 and VQSort in 10; the best non-SIMD method needed 1.15–3.37× the best SIMD time. Neither SIMD sorter dominates the other: VQSort led uniform u32 at 2^20 and 2^24 by 6–16%, x86-simd-sort led `sorted1pct` and `low12` at large sizes by 7–13%. **Use both as references on AVX-512.**

**Was the radix reference too weak?** The scalar LSD radix spent 3–5 ns per key and pass, far above memory bandwidth. A [memory probe](memprobe.txt) shows why: a scalar scatter into 64 streams cost 3.4–4.5 ns/key versus about 0.6 ns/key for a cold `memcpy`, and 1,024–4,096 streams cost 10.6–16 ns/key. Partial-line writes pay a read-for-ownership miss for every line. A radix with one 64-byte software write-combining buffer per bucket and non-temporal full-line stores (a known technique) reduced 16 Mi uniform u32 from 286 to 139 ms with 4 KiB pages and to 128 ms with huge pages, against 82–85 ms for VQSort in the same run ([keys-wc-radix-raw.csv](keys-wc-radix-raw.csv), dev seed 271, three rounds). Write-combining with cached stores did not help (301–319 ms). So the radix family remains about 1.5–1.7× behind VQSort here; the vectorized quicksorts are the bar.

## 2. Records: IPS⁴o on whole rows versus index sort and gather

**Contract** (as in [the record-permutation pilot](../2026-11-12-record-permutation/README.md)): immutable 64- or 128-byte rows aligned to 64 bytes, `uint32` key and unique `uint32` id, a fresh contiguous output allocated, filled and returned inside the timer, unstable ascending order by key. 2^20 and 2^22 rows, `uniform` and `low12` keys, seeds 104729 and 130363, one warm-up and five rounds, 512 MiB sweep before each call. Every output checked for key order, unique ids and byte equality with the source row.

**Methods.** Pack `(key << 32) | index`, sort with VQSort or x86-simd-sort, allocate the output and gather rows with 32-row software prefetch, with cached or non-temporal stores (`*_gather_pf`, `*_gather_pf_nt`). IPS⁴o and IPS²Ra: allocate, copy, sort the rows by key. Diagnostic: allocate and `memcpy`.

Medians in ms, best of each family. Left: ordinary 4 KiB pages. Right: every allocation inside the timer advised `MADV_HUGEPAGE` (all methods alike). Raw: [records-4k-raw.csv](records-4k-raw.csv), [records-thp-raw.csv](records-thp-raw.csv); table: [records-medians.txt](records-medians.txt).

| Row | Keys | Rows | Seed | Index+gather 4K | Rows IPS 4K | Copy 4K | Index+gather THP | Rows IPS THP | Copy THP | IPS ÷ gather, THP | Gather 4K ÷ THP |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 64 | uniform | 2^20 | 104729 | 48.0 | 71.0 | 32.7 | 36.0 | 54.1 | 17.8 | 1.50× | 1.33× |
| 64 | uniform | 2^22 | 104729 | 225.9 | 359.2 | 157.4 | 166.5 | 321.8 | 84.0 | 1.93× | 1.36× |
| 64 | uniform | 2^22 | 130363 | 235.3 | 364.3 | 157.0 | 152.4 | 291.5 | 80.2 | 1.91× | 1.54× |
| 64 | low12 | 2^22 | 104729 | 219.6 | 297.4 | 163.0 | 147.3 | 222.5 | 73.5 | 1.51× | 1.49× |
| 128 | uniform | 2^20 | 130363 | 88.2 | 131.6 | 66.3 | 70.5 | 95.6 | 37.9 | 1.36× | 1.25× |
| 128 | uniform | 2^22 | 104729 | 372.1 | 695.1 | 316.5 | 286.5 | 523.0 | 160.6 | 1.83× | 1.30× |
| 128 | uniform | 2^22 | 130363 | 407.2 | 696.0 | 333.5 | 292.7 | 495.6 | 158.6 | 1.69× | 1.39× |
| 128 | low12 | 2^20 | 130363 | 81.8 | 130.7 | 62.4 | 74.3 | 101.6 | 36.0 | 1.37× | 1.10× |
| 128 | low12 | 2^22 | 130363 | 436.1 | 680.5 | 324.4 | 297.3 | 410.2 | 158.6 | 1.38× | 1.47× |

Over all 16 cells: whole-row IPS⁴o/IPS²Ra needed 1.29–1.87× the index-and-gather time with 4 KiB pages and 1.34–1.93× with huge pages. **The gap in the brief is closed on this host: index sort plus prefetched gather with cached stores remains the records reference.** With 4 KiB pages, cached stores beat non-temporal stores in all 16 cells (the best NT variant took 1.13–1.31× as long). With huge pages the best NT variant took 0.95–1.14× the cached time, so keep both store modes in the reference set.

## 2b. Four threads: in-place sort of a resident array

The project had never timed a multithreaded contract. Same key contract as section 1, but four threads on the four vCPUs (the whole VM), and the 512 MiB sweep run by four threads. Seed 104729, one warm-up and five rounds (three at 2^28). Build adds `-pthread -fopenmp -DXSS_USE_OPENMP`.

**References.** x86-simd-sort with its OpenMP task path (`xss_omp4`), IPS⁴o parallel with a per-call and a reused `std::thread` pool, IPS²Ra parallel, single-thread VQSort for scale, and an obvious composition written for this run (`samplevq`): 255 sampled splitters, branchless tree classification, a write-combined non-temporal scatter into scratch, VQSort of each bucket while it is in cache and a non-temporal copy back; scratch allocated inside the timer (`_alloc`) or supplied (`_reuse`). Source: [`par.cpp`](../../prototypes/agents/avx512-host-baseline/par.cpp).

| Type | Input | n | xss_omp4 | Next best | VQSort 1 thread | Next ÷ xss |
|---|---|---|---:|---|---:|---:|
| u32 | uniform | 2^20 | 1.87 | samplevq_reuse 2.98 | 3.75 | 1.59× |
| u32 | uniform | 2^24 | 26.48 | samplevq_reuse 50.06 | 82.76 | 1.89× |
| u32 | uniform | 2^26 | 120.12 | samplevq_reuse 203.31 | 358.89 | 1.69× |
| u32 | uniform | 2^28 | 555.04 | samplevq_reuse 845.86 | 1724.18 | 1.52× |
| u32 | low12 | 2^26 | 75.42 | ips2ra_par4 120.99 | 203.87 | 1.60× |
| u64 | uniform | 2^24 | 55.29 | samplevq_reuse 75.29 | 174.93 | 1.36× |
| u64 | uniform | 2^26 | 254.88 | samplevq_reuse 308.93 | 783.98 | 1.21× |
| u64 | low12 | 2^26 | 163.96 | ips2ra_par4 174.66 | 407.99 | 1.07× |

x86-simd-sort with OpenMP had the best median in all 13 cells ([threads4-raw.csv](threads4-raw.csv), [threads4-medians.txt](threads4-medians.txt)), 3.0–3.3× faster than one-thread VQSort for uniform u32 from 2^24 to 2^28. IPS⁴o parallel was 2.1–4.3× slower than it on uniform keys. The expectation that an in-place quicksort would lose to a one-pass sample sort at 1 GiB because of repeated memory passes was wrong here: at 2^28 the one-pass composition needed 1.52× the time even with its scratch supplied. **The 4-thread bar on this host is x86-simd-sort with OpenMP.**

## 3. What this changes for later runs

- **Allocation policy is a hidden variable larger than the project's threshold.** With 4 KiB pages, allocating and copying the output was 66–85% of the best records time; allocation and first touch cost roughly 1.8 µs per 4 KiB page beyond a resident copy in this microVM (316–334 ms versus about 80 ms to copy 512 MiB into resident pages). Advising huge pages for the allocations inside the timer made the *reference* 1.10–1.54× faster with no algorithmic change. A records candidate on a Linux host that allocates differently from its references could cross 1.3× for this reason alone. State the page policy and apply it to every method; prefer reporting both.
- **Scatter-heavy mechanisms pay read-for-ownership misses on this host.** Partial-line random writes are latency bound (64 streams already cost 6× a copy per key). Any candidate that writes to many destinations needs full-line non-temporal or write-combined stores to be competitive.
- **With four threads, use x86-simd-sort's OpenMP build as the reference.** IPS⁴o and IPS²Ra parallel were 1.07–4.3× slower on this host.
- **The SIMD quicksorts are hard to beat on raw keys here.** VQSort costs about 3.5 ns/key at 2^16 (in L2) and 6.6 ns/key at 2^26; the in-cache base case dominates the cost.

## Limitations

- One host, one session. The container may land on different hardware next time, and the guest's L3 is shared with other tenants. Times are comparable only within this run.
- Keys: one seed (104729) per cell; the write-combining radix used dev seed 271 and three rounds at one size. The four-thread matrix used one seed and the whole VM, so background activity in the container can add noise.
- IPS⁴o and IPS²Ra used their default configurations; they include the TBB headers but ran sequentially. The record-oriented SIMD merge of Inoue and Taura remains unmeasured.
- The THP results depend on the kernel granting huge pages; the speedup itself shows they were granted, but `AnonHugePages` was not sampled during the calls.
- Tokens and cost: not captured.

## Reproduce

See the [prototype README](../../prototypes/agents/avx512-host-baseline/README.md). Exact loops:

```sh
for t in u32 u64; do for d in uniform low12 sorted1pct exp; do for L in 16 20 24 26; do
  [ $L -ge 24 ] && export NO_STD=1 || unset NO_STD; ./bench $t $d $L 104729 5; done; done; done
for h in 0 1; do HUGE=$h NO_STD=1 ONLY=vqsort,xss_avx512,lsd11_reuse,wc11_reuse,wc11nt_reuse,wc8_reuse,wc11_alloc ./bench u32 uniform 24 271 3; done
for L in 20 24 26; do for t in u32 u64; do for d in uniform low12; do ./par $t $d $L 104729 5; done; done; done; ./par u32 uniform 28 104729 3
for s in 104729 130363; do for w in 64 128; do for d in uniform low12; do for L in 20 22; do
  ./records $w $d $L $s 5; HUGEOUT=1 ./records $w $d $L $s 5; done; done; done; done
./memprobe
```

`keys-raw.csv` was produced before the `HUGE`, `ONLY` and write-combining additions to `bench.cpp`; the methods it contains are unchanged. Source digests (SHA-256) when these CSVs were produced: `bench.cpp` 56cf4778…, `records.cpp` ccf1ddd3…, `memprobe.cpp` 993e6509…, `par.cpp` d3716e77…. `records.cpp` later gained the scatter methods of the [NT scatter run](../2026-12-19-nt-row-scatter/README.md); the methods timed here are unchanged.

## Publication note

This session could not push: the git proxy refused `MaterIA-Lab/op-supersort` as outside the session's authorized repositories. The commit was left on the local branch `agent/claude/avx512-host-baseline` and a bundle was offered to the owner.
