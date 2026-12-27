---
title: Where the time goes when an AVX-512 machine sorts large random arrays
date: 2026-12-27 09:20
verdict: diagnostic
summary: On a 4-vCPU AVX-512 Xeon VM, the fastest sorters of large random uint32 and uint64 arrays (vqsort, x86-simd-sort) take 8–14 times as long as one streaming copy of the data. Moving data to and from DRAM explains only about a tenth of that, and four independent sorts on four cores scale linearly. The class is compute-bound here, so mechanisms that only save memory passes cannot reach 1.3×.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-linux-x86-avx512
idea: 18. Traffic headroom on AVX-512 hosts
result: best reference 8.0–14.0× a copy round trip; DRAM share about 0.5–1.0 of 5.8–6.1 ns/key at 128M
baseline: fastest of vqsort, x86-simd-sort, IPS4o, IPS2Ra and LSD radix per cell
closes: [memory-traffic reduction as the lever for large random keys on this host, 16-bit narrowing of leaf sorts]
opens: [instruction cost of the SIMD partition level as the remaining lever]
cost: not captured
how: Time the strongest sorting libraries on random keys and compare them with the time to simply read and copy the same bytes. Then split the time of a large sort into the part spent on DRAM traffic and the part spent computing, by sorting the same keys as one array or as eight cache-sized pieces and by running four sorts at once.
compared_with: vqsort (Google Highway), x86-simd-sort (Intel), IPS4o and IPS2Ra (sequential), a byte-wise LSD radix sort, and plain read, memcpy and streaming-copy loops over the same bytes.
faster_where: Nothing was raced as a candidate. vqsort or x86-simd-sort was fastest in every cell, 4–5× ahead of IPS4o and IPS2Ra. One 128M-key sort cost only about 1 ns/key more than eight in-cache 16M-key sorts, and four parallel sorts ran 3.9× the throughput of one.
title_es: Dónde se va el tiempo al ordenar arrays aleatorios grandes con AVX-512
how_es: Medir las mejores bibliotecas de ordenación con claves aleatorias y compararlas con el tiempo de leer y copiar los mismos bytes. Después separar el tiempo de una ordenación grande en tráfico con la DRAM y cómputo, ordenando las mismas claves como un solo array o como ocho trozos que caben en caché, y lanzando cuatro ordenaciones a la vez.
compared_with_es: vqsort (Google Highway), x86-simd-sort (Intel), IPS4o e IPS2Ra (secuenciales), una ordenación radix LSD por bytes y bucles de lectura, memcpy y copia en streaming sobre los mismos bytes.
faster_where_es: No se compitió con ningún candidato. vqsort o x86-simd-sort fue el más rápido en todas las celdas, 4–5× por delante de IPS4o e IPS2Ra. Ordenar 128M claves de una vez costó solo cerca de 1 ns/clave más que ocho ordenaciones de 16M en caché, y cuatro ordenaciones en paralelo dieron 3,9× el rendimiento de una.
---

# Where the time goes when an AVX-512 machine sorts large random arrays

All earlier timings in this project come from an AVX2 Ryzen. This session ran on a cloud VM with an AVX-512 Xeon (family 6, model 207). Most closed lines tried to save memory passes: page remapping (idea 1), narrower keys in flight (2), payload permutation (3) and helper threads (6). Before building another mechanism of that kind, this run asks how much of the time of the strongest sorters is memory traffic at all, on the GOAL's most important class: large arrays of random keys.

Claim: `avx512-roofline`. Host: `cloud-linux-x86-avx512` (see [hosts](../../notes/hardware.md)). Code: [`prototypes/agents/avx512-roofline`](../../prototypes/agents/avx512-roofline/).

## Protocol (declared before the fresh-seed measurements)

- **Contract.** In-place ascending sort of a mutable `uint32_t` or `uint64_t` array on one thread pinned to CPU 3. Before each call the input is copied in and every line of the array, the source and the scratch is flushed with `CLFLUSHOPT` + `MFENCE`, so data starts in DRAM even for sizes below the 260 MiB L3. Scratch that a method allocates is allocated inside the timer.
- **Inputs.** SplitMix64 uniform full-range keys. Development seed 271, then fresh seed 104729 for the tables below. Sizes 1M, 16M and 128M (`uint32`), and 1M, 16M and 64M (`uint64`).
- **Methods.** `vqsort`, `x86simdsortStatic::qsort` (`xss`), `ips4o::sort`, `ips2ra::sort`, an LSD radix with 11-bit digits and one histogram pass (`lsd11`). Roofline probes over the same bytes: an AVX-512 read loop, `memcpy` into a resident buffer and an AVX-512 non-temporal copy (`ntcopy`).
- **Repetitions.** One warm-up, then five measured rounds with the method order rotated. Every sorted output was compared byte for byte with a separate sorted copy, and every copy was compared with its source.
- **Kill test (from the claim).** If the best reference were within 1.3× of a two-round-trip traffic bound, traffic-reduction mechanisms would be closed for this class. The opposite outcome still needs a decomposition, because a large ratio could come from computation rather than traffic. The decomposition therefore follows.

## Results: reference matrix (seed 104729, medians of 5, ns per key)

| Keys | n | vqsort | xss | IPS4o | IPS2Ra | LSD 11-bit | memcpy | NT copy | read | best ÷ fastest copy |
|---|---|---|---|---|---|---|---|---|---|---|
| u32 | 1M | **3.92** | 4.25 | 24.8 | 20.0 | 10.8 | 0.62 | 0.49 | 0.28 | 8.0× |
| u32 | 16M | **4.27** | 4.57 | 21.1 | 19.4 | 14.3 | 0.60 | 0.48 | 0.28 | 8.8× |
| u32 | 128M | 5.40 | **5.28** | 23.2 | 17.1 | 14.1 | 0.38 | 0.44 | 0.26 | 14.0× |
| u64 | 1M | **8.31** | 8.52 | 27.1 | 20.9 | 25.3 | 1.35 | 0.98 | 0.56 | 8.5× |
| u64 | 16M | **9.97** | 10.28 | 25.9 | 21.0 | 31.2 | 1.21 | 1.00 | 0.55 | 10.0× |
| u64 | 64M | 10.04 | **9.94** | 25.1 | 22.1 | 29.5 | 0.75 | 0.89 | 0.52 | 13.2× |

Raw rows: [`matrix.csv`](matrix.csv) (`type,n,seed,round,method,ms,ns_per_key`). Development runs with seed 271: [`dev-seed271-16m.csv`](dev-seed271-16m.csv), [`dev-seed271-large.csv`](dev-seed271-large.csv).

The kill test passes trivially: the best reference is 8–14 times one copy round trip. A two-round-trip design would sit near 1 ns/key for `u32`.

## Decomposition: is the gap traffic or computation?

**Cost per key against size** (seed 104729, `u32`, flushed): vqsort 2.94 ns at 1K, 2.39 at 16K, 2.94 at 256K, 3.92 at 1M, 3.60 at 4M, 4.27 at 16M and 5.40 at 128M. The cost rises slowly and smoothly with the number of partition levels. There is no step where the array leaves the 260 MiB L3 (16M keys = 64 MiB fits; 128M keys = 512 MiB does not).

**One large sort against eight cache-sized sorts** ([`decomp.csv`](decomp.csv), three rounds, same process). Sorting 128M keys at once took 5.80–6.15 ns/key, and sorting the same flushed array as eight independent 16M-key segments took 4.94–4.97 ns/key. The difference, 0.85–1.18 ns/key, buys the three extra top partition levels over DRAM-resident data. Three levels inside the cache cost about 0.2 ns/key each by the size curve, so the DRAM penalty is roughly 0.25–0.6 ns/key, about 4–10% of the total. A mechanism that removed all DRAM traffic from these levels would therefore reach at most about 1.1×.

**Four cores.** Four independent 32M-key vqsorts pinned to CPUs 0–3 delivered 1.37–1.39 ns/key of aggregate wall time, against 5.29–5.52 for one, a 3.9–4.0× scaling. With four threads, a streaming copy runs at 65 GB/s read+write ([`bandwidth.txt`](bandwidth.txt)), or 0.12 ns per `u32` round trip. Even four busy cores stay about 11 round trips per key below the bandwidth roof, so the multithreaded mode is compute-bound on this host too.

**Where the computation goes.** L2-resident blocks of 256 keys sort at 0.74–0.95 ns/key and blocks of 16K keys at 2.0 ns/key with warm data ([`narrow16.txt`](narrow16.txt)). At 128M, vqsort's ~19 binary partition levels at about 0.2 ns/key each make up most of the time, with the leaf sort below 1 ns/key.

## Two side checks

- **16-bit leaves (closed by arithmetic).** After deep enough partitioning, keys in a bucket share their high bits and could be narrowed to 16 bits, doubling the lanes per AVX-512 register. With warm data, the 16-bit sorts in vqsort and xss took 0.60–0.89× of the 32-bit time per key (256–16K keys; at 64 keys vqsort's 16-bit path was slower). The leaf sort is under a fifth of large-array time, so this gives under 10% overall. The prior research already rejected packed 16-bit leaves on AVX2.
- **Argsort reference audit** ([`argsort.csv`](argsort.csv)). Stable `uint32` argsort with `uint32` indices: packing `(key << 32) | index` into `uint64` and sorting with vqsort or xss remains the reference. `xss` key–value sort on separate arrays plus exact tie repair took 0.97–1.04× as long on uniform keys and 2.3–2.6× as long on 16-bit keys. Across separate processes on this VM the same cell moved by up to 25% (16M uniform packed: 11.6–14.6 ns/key), so compare only within one process.

## Environment traps found

- **Page faults cost about 1.1 µs per 4 KiB page** on this Firecracker VM, about 1.1 ns per `u32` key of fresh scratch ([`fault.txt`](fault.txt)). That is twice a streaming copy. Out-of-place methods pay heavily for fresh scratch here.
- **IPS4o and IPS2Ra are 4–5× slower than vqsort here, and that is not a build artifact.** It persists with `-DNDEBUG` and with reusable sorter objects created outside the timer. `std::sort` took 66 ns/key at 1M, so IPS4o is about 3× faster than `std::sort` and vqsort about 17×. This matches the prior research's “anomalous” IPS2Ra timing on the Ryzen.
- The VM exposes no hardware performance counters. Separate processes vary by up to about 25%, so all ratios here are within one process and run.

## Conclusion

On this AVX-512 host, sorting large random 32- and 64-bit keys is limited by instructions per key in the SIMD partition and leaf stages, not by memory traffic. This holds on one thread and on four. The 1.3× threshold cannot be reached by removing DRAM passes, which would give at most about 1.1×. It cannot be reached by speeding up only the leaf sort either, which would give under 1.25×. A candidate for this class must cut the cost of a partition level itself, about 0.2 ns/key, by roughly a third or more, or replace partitioning altogether.

## Limitations

- One VM host. The same decomposition has not been done on the Ryzen (smaller 32 MiB L3, AVX2), where the DRAM share is expected to be larger. Doing it there would be useful.
- Uniform keys only. Skewed and low-entropy inputs, where prior research found wins by detecting structure, are a different question.
- IPS4o and IPS2Ra were run sequentially only. Parallel versions and a parallel vqsort-based sample sort were not measured.

## Reproduce

```sh
# references at the pinned commits in metadata.txt, built under lab/ext
g++ -O3 -DNDEBUG -march=native -std=c++17 -I$E/highway -I$E/x86-simd-sort/src -I$E/ips4o/include -I$E/ips2ra/include \
    prototypes/agents/avx512-roofline/bench.cpp -o bench $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a -ltbb -lpthread -latomic
taskset -c 3 ./bench u32 134217728 104729 5 vqsort,xss,ips4o,ips2ra,lsd11,read,memcpy,ntcopy
./decomp 104729 3
```

Hardware, versions and source digests: [`metadata.txt`](metadata.txt).
