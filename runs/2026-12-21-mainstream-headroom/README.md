---
title: Reference matrix for mainstream sorts and local key narrowing for key-value pairs
date: 2026-12-21 10:05
verdict: failed
summary: On an AVX-512 Xeon every best mainstream sort cost 11-28 memory passes, so the time goes to instructions. For 16-byte key-value pairs a known combination (MSD radix distribution plus per-bucket key-prefix tags) ran 1.48-1.57× faster than every pinned library at 512 MiB. The new step, rebasing each bucket's keys into 32-bit lanes, added only 1.01-1.12× and missed its attribution gate.
model: claude-opus-5-5 (Claude Code, scheduled run)
agent: claude
host: cloud-xeon-avx512-4c
cost: not captured
idea: 19. Local key narrowing inside partition buckets
result: msd_narrow 1.01-1.12× vs msd_tag64 (known combination) on 8 fresh kv cells; msd_tag64 1.48-1.57× vs best pinned library at 512 MiB
baseline: Fastest of std::sort, pdqsort, VQSort, IPS4o, IPS2Ra, LSD radix, x86-simd-sort (keys) or its key-value sort through a structure-of-arrays split, and global prefix-index tags with gather, same thread count and invocation
closes: [local key narrowing as a finding for uniform 16-byte key-value pairs, MSD distribution plus VQSort for uint32 and uint64 keys]
opens: [MSD distribution plus per-bucket prefix-index tags as the key-value reference, vectorized or multi-pass distribution of 16-byte rows]
speedup: 1.01-1.12
how: Sort 16-byte key-value pairs by first spreading them into buckets of about 8,000 rows by the top key bits. Inside each bucket, replace each key by a 32-bit label made of the key's position within the bucket's range plus the row number, sort the labels with vector instructions, and copy rows in label order.
compared_with: The fastest pinned libraries on the same host and threads (VQSort, IPS4o, IPS2Ra, x86-simd-sort, pdqsort, std::sort, a radix sort), two known tag-based methods, and the same bucket method with ordinary 64-bit labels instead of rebased 32-bit ones.
faster_where: At 512 MiB the bucket method ran 1.45-1.62× faster than the best library on all eight cells, but the plain 64-bit label version was almost as fast (the new step added 1-12%). For 64-bit keys alone the rebased labels gave 1.06-1.17× on cache-sized blocks.
title_es: Matriz de referencias para ordenaciones habituales y estrechamiento local de claves en pares clave-valor
how_es: Ordenar pares clave-valor de 16 bytes repartiéndolos primero en cubetas de unas 8.000 filas según los bits altos de la clave. Dentro de cada cubeta, sustituir cada clave por una etiqueta de 32 bits formada por su posición dentro del rango de la cubeta y el número de fila, ordenar las etiquetas con instrucciones vectoriales y copiar las filas en ese orden.
compared_with_es: Las bibliotecas fijadas más rápidas en la misma máquina y con los mismos hilos (VQSort, IPS4o, IPS2Ra, x86-simd-sort, pdqsort, std::sort, un radix sort), dos métodos conocidos con etiquetas y el mismo método por cubetas con etiquetas normales de 64 bits.
faster_where_es: Con 512 MiB el método por cubetas fue 1,45-1,62 veces más rápido que la mejor biblioteca en las ocho celdas, pero la versión con etiquetas de 64 bits fue casi igual de rápida (el paso nuevo aportó un 1-12%). Para claves de 64 bits solas, las etiquetas rebasadas dieron 1,06-1,17 veces en bloques del tamaño de la caché.
---

# Reference matrix for mainstream sorts and local key narrowing for key-value pairs

Three results, in the order they were registered:

1. **Mainstream sorts are compute-bound on this host.** The fastest existing sort for uniform u32, u64 and 16-byte key-value arrays cost 11–28 in-place memory passes at one and four threads. Mechanisms that only save memory traffic cannot reach 1.30× on these classes here.
2. **The key-value reference bar was too low.** A known combination, an MSD radix distribution into ~8 Ki-row buckets followed by AlphaSort-style key-prefix/row-index tags sorted with VQSort per bucket (`msd_tag64`), ran **1.48–1.57×** faster than the fastest pinned library on all four fresh 512 MiB cells, at one and four threads.
3. **The new step did not carry the gain.** Rebasing each bucket's keys on its own min/max, so that the tags fit 32-bit lanes (`msd_narrow`, idea 19), added **1.01–1.12×** over `msd_tag64` on the eight fresh cells, below the registered 1.15× attribution gate. The ~1.5× over the libraries belongs to the known combination, so it is not a finding under GOAL.md.

[Registered protocol and addenda](protocol.md) · [Code and build](../../prototypes/agents/mainstream-headroom/README.md) · [Raw CSVs](data/)

## Host and method

`cloud-xeon-avx512-4c` ([hardware](../../notes/hardware.md#cloud-xeon-avx512-4c)): KVM guest, Intel Xeon @ 2.30 GHz with AVX-512 (Sapphire Rapids-class flags), 4 vCPUs, 15.7 GiB, Ubuntu 24.04.5, GCC 13.3.0, `-O3 -march=native -fopenmp -pthread`. All arrays 4 KiB-aligned with `MADV_HUGEPAGE` and pre-touched. One warm-up and 5 measured reps per method (3 for 512 MiB single-thread cells), method order rotated, the pristine input copied into the work array outside the timer. In-place contract: data starts and ends in the caller's array, and every scratch buffer is preallocated and reused by all methods (allocation is not timed for anyone). Every timed output was verified: non-decreasing keys and an equal 64-bit multiset fingerprint that includes the value. No verification failed in any CSV. Other tenants may share the node; the two seeds per cell agree within about 10%.

## 1. Reference matrix and memory-pass headroom

Fastest method per cell from the consolidated matrix ([`data/matrix_v2.csv`](data/matrix_v2.csv), [summary](data/matrix_v2_summary.md)). "Passes" = best time ÷ one in-place read-modify-write pass at the same thread count.

| Class | Size | 1 thread: best (ns/key, passes) | 4 threads: best (ns/key, passes) |
|---|---|---|---|
| u32 | 4 MiB | VQSort 3.0–3.1 ns, 23 | x86-simd-sort OpenMP 1.1–1.2 ns, 14–16 |
| u32 | 512 MiB | VQSort 5.5–5.8 ns, 18 | x86-simd-sort OpenMP 2.2–2.3 ns, 20–22 |
| u64 | 8 MiB | VQSort / x86-simd-sort 6.6–6.7 ns, 16–17 | x86-simd-sort OpenMP 2.3–2.4 ns, 23–24 |
| u64 | 512 MiB | VQSort 11.0–11.3 ns, 18–22 | x86-simd-sort OpenMP 4.0–4.2 ns, 17–18 |
| kv | 8 MiB | global tags + gather 15–19 ns, 17–18 | global tags + gather 5.6–5.7 ns, 26–28 |
| kv | 512 MiB | IPS²Ra 26–29 ns, 19–21 | IPS²Ra parallel 7.6–8.3 ns, 16 |

- On keys, the AVX-512 quicksorts beat the fastest radix or samplesort (IPS²Ra) by 1.5–4.5× at four threads and by 1.8–3.3× at one thread at 512 MiB. IPS²Ra and IPS⁴o are not competitive references for keys on AVX-512 hosts.
- x86-simd-sort with OpenMP scaled only 2.5–2.8× from one thread to four.
- A one-pass scalar MSD distribution followed by VQSort per bucket (`msd_vqsort`, Addendum B) lost for keys in every cell: 0.57–0.80× at one thread at 512 MiB and 0.35–0.97× at four threads. The phase split ([`phase.cpp`](../../prototypes/agents/mainstream-headroom/phase.cpp), [`scat.cpp`](../../prototypes/agents/mainstream-headroom/scat.cpp)) explains why. VQSort of all 512 L2-sized buckets took 0.41–0.46 s, compared with 0.78–0.80 s for the whole array, so the top nine partition levels cost about 0.37 s, or 0.3 ns/key per level. A scalar histogram alone took 0.11–0.20 s (about 1 ns/key) and a scalar scatter 0.39–0.50 s. **On this host any scalar per-key pass costs more than three VQSort levels.** A distribution step has to be vectorized end to end to compete on keys.

## 2. Key-value pairs: the known combination

16-byte `hwy::K64V64` rows (uint64 key, uint64 value) sorted by key, unstable, uniform keys. VQSort pays 29 ns/row at 512 MiB, compared with 11 ns/key for u64 alone. On L2-resident 4,096-row blocks it took 13.9–14.4 ns/row once the copy is subtracted ([`data/block.csv`](data/block.csv)). Sorting 8-byte prefix+index tags and gathering rows took 5.3–5.4 ns/row on the same blocks. So the in-cache cost of 128-bit lanes is the weak point, and AlphaSort-style tags (Nyberg et al., 1994) remove most of it.

`msd_tag64` combines that with one MSD distribution (scalar, 64-byte software write-combining buffers, 4,096 buckets at 512 MiB), then tags + VQSort + tie repair + gather per bucket into the caller's array. On the four fresh holdout cells at 512 MiB it ran 1.48–1.57× faster than the fastest other method ([`data/kv_summary.md`](data/kv_summary.md)). At 8 MiB it ran 1.11–1.33×.

## 3. Idea 19: rebase keys inside each bucket (the candidate)

After the distribution, a bucket's keys span a narrow range. `msd_narrow` builds `((key − min) >> shift) << b | row` in 32 bits (with `b = ceil(log2 rows)`), sorts 16 lanes per vector instead of 8, repairs ties by full key and gathers. The block kill test (Addendum C) passed its gate: 3.66–3.76× against VQSort on kv blocks after subtracting the copy. The attribution control (Addendum D) showed most of that comes from tags: rebasing beat the 64-bit tag form by 1.29–1.41× on blocks.

Full pipeline, uniform kv, fastest pinned/known reference in the same invocation (`ref`):

| Seeds | Size | Threads | ref / msd_narrow | ref / msd_tag64 | msd_tag64 / msd_narrow |
|---|---|---|---|---|---|
| 20261221, 9001 | 8 MiB | 1 | 1.24, 1.24 | not run | – |
| 20261221, 9001 | 8 MiB | 4 | 1.72, 1.57 | not run | – |
| 20261221, 9001 | 512 MiB | 1 | 1.55, 1.45 | not run | – |
| 20261221, 9001 | 512 MiB | 4 | 1.53, 1.51 | not run | – |
| 271828, 31337 (fresh) | 8 MiB | 1 | 1.25, 1.23 | 1.13, 1.11 | 1.11, 1.11 |
| 271828, 31337 (fresh) | 8 MiB | 4 | 1.30, 1.49 | 1.20, 1.33 | 1.09, 1.12 |
| 271828, 31337 (fresh) | 512 MiB | 1 | 1.62, 1.60 | 1.48, 1.50 | 1.10, 1.07 |
| 271828, 31337 (fresh) | 512 MiB | 4 | 1.62, 1.58 | 1.54, 1.57 | 1.05, 1.01 |

The registered attribution gate (≥1.15× over `msd_tag64` at 512 MiB) failed in every cell: 1.01–1.10× at 512 MiB and 1.09–1.12× at 8 MiB. A phase split at 512 MiB (one thread, seed 555, diagnostic only) shows why: the scalar distribution of 16-byte rows took about 0.33–0.35 s of 0.56 s, roughly 10 ns/row against a pass floor near 1.5 ns/row. Rebasing shortened the bucket phase from about 272 to 222 ms (1.22×), but the distribution dilutes it.

## Conclusions

- **Idea 19 (local key narrowing) is closed as a finding** for uniform 16-byte key-value pairs: +1–12% over the known tag form, below 1.15× and far below 1.30×. For u64 keys alone it gave 1.06–1.17× on cache-resident blocks.
- **New reference for key-value pairs:** any kv candidate must beat MSD distribution + per-bucket prefix+index tags (`msd_tag64`, or `msd_narrow`, whichever is faster). That is about 1.5× faster than IPS²Ra and VQSort at 512 MiB on this host. Earlier comparisons of kv or record sorts against the pinned libraries alone may overstate gains by that factor.
- **For keys on AVX-512 hosts**, VQSort and x86-simd-sort are the references. IPS²Ra and IPS⁴o are 1.5–4.5× slower. Mainstream sorts are 11–28 passes above the memory floor, so the open direction is fewer instructions per key, not less traffic.

## Limitations

- One host, one VM, uniform keys only. The 2.30 GHz guest exposes AVX-512. Ratios between AVX-512 SIMD sorts and scalar radix sorts will differ on AVX2-only machines such as the project's Ryzen.
- `msd_tag64` and `msd_narrow` speeds depend on uniform top bits. Skewed or heavily repeated keys give uneven buckets and long tie runs (correct, slower). They were not measured.
- The scalar distribution step was not optimized (single pass, 4,096-way, software write-combining that exceeds L1). The known combination probably has more headroom, which would raise the kv reference further.
- Development smoke tests used seeds 1–7 at 2^16–2^21 rows. The registered 20261221/9001 seeds were first used by the references, and the 31337/271828 holdouts were used only in Addendum E.
- Tokens and cost: not captured. The scheduled session could not push to GitHub. See the session report.

## Next steps

1. Reproduce `msd_tag64` vs IPS²Ra/VQSort for kv on a second host (the Ryzen, AVX2 only) before using it as the reference there.
2. Measure a vectorized or two-pass (64-way) distribution of 16-byte rows. If it cuts the ~10 ns/row scatter substantially, the kv reference rises again, and rebasing's share of the remaining time grows. Re-test idea 19 only then.
3. For keys, try mechanisms that cut instructions in the cache-resident base case, which takes most of the time at every size measured here.
