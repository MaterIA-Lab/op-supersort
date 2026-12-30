---
title: Key-only sorting references on an AVX-512 Xeon
date: 2026-12-28 09:38
verdict: diagnostic
summary: On a cloud Xeon with AVX-512, the vectorized quicksorts x86-simd-sort and vqsort were the fastest way to sort large arrays of random 32- and 64-bit numbers in seven of eight cells. Radix and sample sorts took 1.45–4.8× as long because every scattered store costs 3–4 ns per key on this machine. Only for 64-bit keys beyond the cache did a one-pass radix split followed by in-cache vectorized sorting catch up (1.00–1.19×).
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-xeon-spr-4vcpu
idea: 41. Remove DRAM passes from the strongest AVX-512 key sort
result: x86-simd-sort or vqsort fastest in 7/8 cells; one-pass MSD + x86-simd-sort ties at 2^26 uint64
baseline: none (reference-only pass)
opens: [beyond-L3 uint64 regime, where pass count starts to matter on this host]
cost: not captured
how: Before designing a new sorter for plain arrays of random numbers, measure the strongest existing ones on a machine with AVX-512 - two vectorized quicksorts, two in-place sample/radix sorts, simple radix sorts and a known one-pass split followed by sorting each piece in cache - so that later candidates race against the right opponent.
compared_with: x86-simd-sort, Highway vqsort, IPS4o, IPS2Ra, byte-wise and 11/16-bit LSD radix sorts with and without write-combining buffers, and an MSD split into 2,048 or 4,096 buckets followed by x86-simd-sort, plus a memcpy of the same bytes.
faster_where: The two vectorized quicksorts were within about 8% of each other and fastest everywhere except 512 MiB of 64-bit keys, where the one-pass split tied them. Radix sorts took 1.7–5.2× as long, IPS2Ra 1.7–4.2× and IPS4o 2.0–4.8×. A scatter pass alone cost 2.9–4.3 ns per key at 64 to 4,096 buckets, against 0.66 ns per key for a copy.
title_es: Referencias de ordenación de claves en un Xeon con AVX-512
how_es: Antes de diseñar un ordenador nuevo para arrays de números aleatorios, medir los más fuertes que ya existen en una máquina con AVX-512 - dos quicksorts vectorizados, dos sample/radix sorts en sitio, radix sorts simples y un reparto conocido en una pasada seguido de ordenar cada trozo en caché - para que los candidatos futuros compitan con el rival correcto.
compared_with_es: x86-simd-sort, vqsort de Highway, IPS4o, IPS2Ra, radix LSD por bytes y de 11/16 bits con y sin buffers de combinación de escrituras, y un reparto MSD en 2.048 o 4.096 cubetas seguido de x86-simd-sort, más un memcpy de los mismos bytes.
faster_where_es: Los dos quicksorts vectorizados quedaron a menos de un 8% entre sí y fueron los más rápidos salvo con 512 MiB de claves de 64 bits, donde el reparto en una pasada empató. Los radix tardaron 1,7–5,2× más, IPS2Ra 1,7–4,2× e IPS4o 2,0–4,8×. Solo dispersar las claves costó 2,9–4,3 ns por clave con 64 a 4.096 cubetas, frente a 0,66 ns por clave de una copia.
---

# Key-only sorting references on an AVX-512 Xeon

Reference-first pass for the important classes in [GOAL.md](../../GOAL.md) (random keys, large arrays) on [`cloud-xeon-spr-4vcpu`](../../notes/hardware.md#cloud-xeon-spr-4vcpu). The project had no AVX-512 key references: every earlier host was an AVX2 Ryzen or a GitHub runner. A candidate (idea 41) is only worth registering where a mechanism could remove a whole memory pass from the best reference.

## Protocol

- In-place ascending sort of n uniform uint32 or uint64 keys (SplitMix64), n = 2^24 and 2^26 (64 MiB to 512 MiB). The input is restored from a pristine copy before each call (untimed). Then the array, the pristine copy and an n-element scratch buffer are flushed with `CLFLUSHOPT` + `MFENCE`. Scratch is reused and pre-touched for the radix and MSD methods; IPS4o and IPS2Ra allocate internally inside the timer.
- One thread pinned to vCPU 2, one warm-up and 3 measured rounds with rotated order, holdout seeds 2027 and 4049 (development seed 11). Every output is compared with `std::sort`.
- Methods ([`keysort.cpp`](../../prototypes/agents/avx512-key-references/keysort.cpp)): `xss_avx512` (x86-simd-sort `6e059b1`, static AVX-512 dispatch), `vqsort_static` (Highway `a3f6f68`, `VQSortStatic`, AVX-512 target), `ips4o` (`1ceaeda`), `ips2ra` (`dc3ddd5`), `lsd8`, `lsd11`/`lsd16` (all histograms in one pre-pass, plain scatter), `lsd8_wc` (aligned 64-byte write-combining buffers and streaming stores), `msd11_xss`/`msd12_xss` (one counted MSD pass into scratch, then x86-simd-sort per bucket while copying back), `copy` (memcpy control).

## Results

Medians in ms, ratio to the fastest sort in the cell ([raw.csv](raw.csv), [summary.txt](summary.txt), `python runs/2026-12-28-avx512-key-references/analyze.py runs/2026-12-28-avx512-key-references/raw.csv`):

| Cell | Fastest | Second | MSD11 + xss | LSD8 WC | IPS2Ra | IPS4o | Copy |
|---|---|---|---|---|---|---|---|
| u32 2^24, 2027 | xss 85.4 | vqsort 1.08 | 1.81 | 2.05 | 4.24 | 4.79 | 10.8 |
| u32 2^24, 4049 | vqsort 89.3 | xss 1.06 | 1.82 | 2.27 | 3.98 | 4.41 | 15.3 |
| u32 2^26, 2027 | xss 450.6 | vqsort 1.07 | 1.66 | 1.68 | 3.30 | 4.72 | 28.9 |
| u32 2^26, 4049 | vqsort 405.2 | xss 1.03 | 1.45 | 1.80 | 3.14 | 4.04 | 32.9 |
| u64 2^24, 2027 | vqsort 183.3 | xss 1.06 | 1.14 | 2.73 | 1.98 | 2.33 | 23.4 |
| u64 2^24, 4049 | vqsort 173.3 | xss 1.04 | 1.19 | 2.88 | 2.14 | 2.48 | 25.3 |
| u64 2^26, 2027 | xss 956.0 | vqsort 1.08 | 1.19 | 2.29 | 1.73 | 1.95 | 61.6 |
| u64 2^26, 4049 | MSD11 + xss 858.3 | vqsort 1.01 | 1.00 | 2.45 | 1.76 | 2.13 | 60.2 |

All 240 measured calls (and warm-ups) verified. Copy-control variation between cells (10.8 vs 15.3 ms for the same bytes) shows interference from other tenants; ratios within a cell are what matter.

### Why radix codes are slow here

A separate fanout probe ([`fanout.cpp`](../../prototypes/agents/avx512-key-references/fanout.cpp), [fanout.txt](fanout.txt), 2^24 uint32, best of 3) measured a single plain scatter pass at 1.28–1.61 ns per key for 2–16 buckets, 2.9–3.6 ns for 64–1,024 buckets and 4.3–6.0 ns for 4,096–65,536 buckets. A sequential copy costs about 0.66 ns per key. Huge pages (`MADV_HUGEPAGE`, confirmed in `smaps`) did not change an 8-bit scatter pass (62 vs 67 ms). Aligned write-combining buffers cut it to about 28 ms, but `lsd8_wc` still needs five passes. The vectorized quicksorts partition in registers with compress stores into a few sequential streams, and avoid the cost entirely.

### Cost model of the reference

[`scale.cpp`](../../prototypes/agents/avx512-key-references/scale.cpp) sorts many independent warm arrays of each size with x86-simd-sort (best of 3, [scale.txt](scale.txt)): 0.79 ns per key at 2^8, 1.88 at 2^12, 2.49 at 2^16, 2.93 at 2^18, 3.44 at 2^22, 4.26 at 2^24 and 4.94 at 2^26. Each doubling inside L2 adds about 0.18 ns per key (one partition level), and each doubling beyond L2 about 0.22 ns. The levels are therefore mostly compute-bound, not bandwidth-bound. At about 2.3–2.4 GHz that is roughly 0.45 cycles per key per level, close to the cost of two AVX-512 compress operations per 16 keys on one shuffle port.

Consequences, by arithmetic (not built):

- A k-way SIMD partition needs about k compresses per log2(k) levels: 2 per level for k = 2 and 4, 2.67 for k = 8. Multi-pivot vector partitions cannot lower the per-level compute below the binary one.
- A radix or sample-sort scatter costs at least 0.32 ns per bit here (16 buckets, 1.28 ns per 4 bits) and 0.45 ns per bit at 256 buckets, against about 0.2 ns per bit for the quicksort level. Replacing quicksort levels with scatter passes loses on this host.
- Narrowing lanes to 16 bits once a partition's key range drops below 2^16 halves the work only for the last levels. For uniform keys that happens when partitions hold n/65,536 keys: about 256 keys at n = 2^24, saving an estimated 8%.

### Where the scatter time goes

[`alias.cpp`](../../prototypes/agents/avx512-key-references/alias.cpp), 2^24 uint32, 256 buckets. In the saved repeat ([alias.txt](alias.txt)) the plain scatter took 3.55–4.19 ns per key with 8- or 4-byte counters. Counter increments with sequential stores instead of scattered ones took 1.65–1.67 ns per key. A first unsaved pass suggested that placing each counter on its own cache line cut the scatter to 3.16–3.35 ns. The saved repeat did not reproduce that (3.50–3.99 ns), so no address-aliasing effect is claimed. What holds in both passes is that the counter loop alone is slow (about 4 cycles per key) and the scattered stores add about 2–2.5 ns per key. Even simple scalar loops run slowly on this vCPU. A busy hyperthread sibling on the physical core would explain it but cannot be verified from the guest. Radix-heavy references may therefore be relatively weaker here than on bare-metal hosts. Do not generalize the radix ratios beyond this host.

### Four threads

[`parsort.cpp`](../../prototypes/agents/avx512-key-references/parsort.cpp), 2^26 keys, four threads pinned to vCPUs 0–3, same restore-and-flush protocol, 3 measured rounds ([parallel.csv](parallel.csv)). Medians in ms:

| Cell | x86-simd-sort, 1 thread | IPS4o, 4 | IPS2Ra, 4 | Parallel MSD 8 bits + xss, 4 | Parallel MSD 11 bits + xss, 4 |
|---|---|---|---|---|---|
| u32, 2027 | 357.5 | 510.2 | 393.5 | 206.7 | 231.8 |
| u32, 4049 | 372.2 | 581.2 | 361.1 | 204.4 | 226.4 |
| u64, 2027 | 955.3 | 618.3 | 440.6 | 371.8 | 350.5 |
| u64, 4049 | 776.6 | 640.5 | 453.0 | 357.9 | 388.1 |

The parallel MSD hybrid is a known design written for this run: a per-thread histogram, a stable per-thread scatter into scratch, then buckets handed out dynamically and sorted with x86-simd-sort. It was the fastest four-thread method in every cell, by 1.18–1.77× over IPS2Ra. Four threads gave it only 1.6–2.7× over one thread. Four concurrent single-thread x86-simd-sort instances also slowed down by 1.4–1.75× (dev check, not saved), so the four vCPUs share some resource (memory bandwidth, L3, or physical cores). The guest cannot tell which. Minima were often 10–25% below medians, so treat these as rough.

## What it means

- On this host the reference for random-key sorting is x86-simd-sort or vqsort at about 5.1–5.7 ns per key for uint32 at 2^24 and 10.3–11.5 ns per key for uint64. A candidate must beat the faster of the two in each cell.
- Scatter-based passes start from a 3–4 ns per key handicap here. A mechanism that needs a high-fanout scatter must remove several partition levels to pay for each pass.
- The only cell where pass count visibly matters is uint64 beyond the 504 MiB L3: a counted one-pass split plus in-cache sorting tied the quicksorts. That regime, and larger arrays, is where a pass-reducing mechanism could have room on this machine. A plain improvement of the split (write-combining, no count) would still be a known technique and is estimated at about 1.1–1.2×, so it is not registered as a candidate.

## Limitations

One shared cloud host with visible interference; three rounds per cell; uniform keys only; single thread. IPS4o and IPS2Ra are much slower here than in their published results on other machines, consistent with the scatter penalty above but not otherwise diagnosed.

## Reproduce

```sh
g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/ips2ra/include -Ilab/ext/x86-simd-sort/src \
    -Ilab/ext/highway prototypes/agents/avx512-key-references/keysort.cpp lab/ext/highway/hwy/os_rng.cc -o keysort -ltbb -latomic
for seed in 2027 4049; do for bits in 32 64; do for n in 16777216 67108864; do ./keysort $bits $n $seed 3 holdout; done; done; done
```
