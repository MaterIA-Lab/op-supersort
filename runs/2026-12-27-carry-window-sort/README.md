---
title: Sorting nearly ordered arrays with a sorted window kept in vector registers
date: 2026-12-27 10:15
verdict: promising
summary: For large uint32 arrays in which every key lies within 16–256 places of its sorted position, keeping a sorted window of 64 or 256 keys in AVX-512 registers and merging each new block into it sorted 2.89–4.69× faster than the fastest library on two fresh seeds at 16M and 128M keys. Every output was exactly sorted. The libraries tested do not exploit this kind of near-order at all. The method loses (0.38–0.95×) when the input is not locally ordered, including when 0.1% of keys arrive very far from their place. It loses beyond about 400 places of displacement, where it leaves its register window. It needs a second machine before it is claimed.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web, scheduled routine)
agent: claude
host: cloud-linux-x86-avx512
idea: 38. Carry-window sort for locally disordered keys
result: 2.892–4.689× on all 8 primary holdout cells (jitter16 and jitter256, 16M and 128M, two seeds)
baseline: fastest verified median of vqsort, x86-simd-sort, pdqsort, std::sort, std::stable_sort, TimSort and insertion sort per cell
opens: [carry-window sort for locally disordered keys, exception lists for far-displaced keys, SIMD merge for windows of 1,024–4,096 keys]
cost: not captured
speedup: 2.892-4.689
how: Keys that are only slightly out of order can be sorted in one pass. Keep the 64 or 256 most recent unsorted keys sorted inside the processor's vector registers. Sort each new block of keys there and merge it with that window, then write out the smaller half, which is already final. If a key turns out to be too far from its place, it is merged back into the finished part, and the method falls back to an ordinary sort when that happens too often.
compared_with: The fastest general sorters (Google's vqsort and Intel's x86-simd-sort), and sorters known to exploit order already present in the input (pdqsort, TimSort, std::stable_sort, insertion sort, and in a follow-up Rust's driftsort, ipnsort and glidesort), plus std::sort.
faster_where: 3.95–4.69× faster when every key is within about 16 places of its final position, and 2.89–3.38× within about 256 places, at 16 and 128 million keys. Around 512 places the gain falls to 1.10×, and it was slower at 1,024–4,096 places (0.90–0.97×), on random, reversed, run-structured, swapped and appended inputs (0.38–0.95×), and when 0.1% of keys were far from their place (0.92–0.95×).
title_es: Ordenar arrays casi ordenados con una ventana ordenada en registros vectoriales
how_es: Las claves que solo están un poco desordenadas se pueden ordenar en una sola pasada. Se mantienen ordenadas, dentro de los registros vectoriales del procesador, las 64 o 256 claves más recientes que aún no están en su sitio. Cada bloque nuevo se ordena ahí y se fusiona con esa ventana, y se escribe la mitad menor, que ya es definitiva. Si una clave resulta estar demasiado lejos de su sitio, se fusiona de nuevo con la parte terminada, y el método recurre a una ordenación normal cuando eso ocurre demasiado.
compared_with_es: Las ordenaciones generales más rápidas (vqsort de Google y x86-simd-sort de Intel), ordenaciones que aprovechan el orden previo de los datos (pdqsort, TimSort, std::stable_sort, ordenación por inserción) y std::sort.
faster_where_es: 3,95–4,69× más rápido cuando cada clave está a unas 16 posiciones de su sitio final, y 2,89–3,38× a unas 256 posiciones, con 16 y 128 millones de claves. Fue más lento con claves hasta 4.096 posiciones lejos (0,90–0,96×), con entradas aleatorias, invertidas, por tramos, con intercambios o con datos añadidos (0,38–0,95×), y cuando un 0,1% de las claves estaba muy lejos de su sitio (0,92–0,95×).
---

# Sorting nearly ordered arrays with a sorted window kept in vector registers

[Protocol](protocol.md) (registered before the code, with an addendum registered before the validation results). Source: [`cws.hpp`](../../prototypes/agents/avx512-roofline/cws.hpp), [`bitonic512.hpp`](../../prototypes/agents/avx512-roofline/bitonic512.hpp) and harness [`presort.cpp`](../../prototypes/agents/avx512-roofline/presort.cpp). Frozen source digests: [`frozen-sha256.txt`](frozen-sha256.txt). Host: `cloud-linux-x86-avx512`, one thread on CPU 3, GCC 13.3 with `-O3 -DNDEBUG -march=native -std=c++20`. Reference commits are in the [roofline metadata](../2026-12-27-avx512-roofline/metadata.txt), plus pdqsort `b1ef26a` and cpp-TimSort `3f5ebd0`.

**Owner notified.** This meets the GOAL.md 1.5× level on a declared class. The project owner was sent a direct report on 2026-12-27, because the session could not open GitHub issues (403). Broad exploration is paused until the owner decides.

## Diagnostic: presortedness on this host

16M `uint32`, development seed 104729, medians in ns/key. Two diagnostic runs are pooled: [`diagnostic-presort.csv`](diagnostic-presort.csv) and [`diagnostic-insertion.csv`](diagnostic-insertion.csv). `jitterD` is `a[i] = 4i + U[0, 4D)`, so each key ends within about D ranks of its position.

| Input | vqsort | xss | pdqsort | std::sort | stable_sort | TimSort | insertion |
|---|---|---|---|---|---|---|---|
| `uniform` | 4.14 | 5.19 | 27.92 | 69.52 | 95.25 | 94.94 | — |
| `sorted` | 5.25 | 5.67 | 1.13 | 9.51 | 13.74 | 0.77 | 1.79 |
| `reverse` | 4.78 | 4.75 | 1.84 | 7.35 | 13.75 | 4.81 | — |
| `swaps1pct` | 5.45 | 5.26 | 8.28 | 10.83 | 16.70 | 8.11 | — |
| `append1pct` | 5.23 | 4.81 | 21.27 | 39.32 | 13.83 | 2.15 | — |
| `jitter16` | 5.28 | 4.82 | 15.79 | 18.27 | 20.50 | 17.70 | 8.87 |
| `jitter256` | 5.64 | 5.80 | 18.82 | 28.47 | 34.05 | 40.78 | 26.71 |
| `jitter4096` | 5.17 | 4.70 | 19.95 | 37.11 | 48.47 | 52.01 | — |
| `runs16` | 4.69 | 6.01 | 25.74 | 29.16 | 24.42 | 17.16 | — |

- The SIMD sorters do not use order already present in the input: a sorted array costs them more than random keys.
- pdqsort and TimSort exploit sorted, reversed and appended inputs.
- On local jitter nothing adapts, and the fastest method is a SIMD sort at random-key cost. Such input holds only about log2(D) bits of disorder per key.

## The mechanism

1. Keep a sorted carry of W keys in V AVX-512 registers: V = 4 for W = 64, V = 16 for W = 256.
2. Load the next W keys and sort them with a register bitonic network. Merge them with the carry in one bitonic merge over 2V registers.
3. Store the lower V registers in place behind the read cursor and keep the upper V as the new carry.
4. Check each emission: if its first key is below the last emitted key, the window was too small.
   - An early violation (in the first 1/16 of the array) restarts with the wider window.
   - A later one hands the exact state (sorted prefix, carry and read cursor) to a general path. That path sorts blocks of up to 4,096 keys with x86-simd-sort and merges with a branchless scalar merge.
   - Each violation there is repaired by a backward merge into the sorted prefix.
   - When repairs would move more than n/8 keys, the carry is put back and the whole array is sorted with vqsort.
5. The output is therefore exactly sorted for any input. The candidate is not told D.

The algorithmic idea, sorting by exploiting bounded displacement, is classical in the adaptive-sorting literature ([Estivill-Castro and Wood, 1992](https://doi.org/10.1145/146370.146381)). SIMD merging networks are established (Chhugani et al. 2008; [Origami, VLDB 2022](https://s1.irl.cse.tamu.edu/people/arif/papers/vldb2022.pdf); [FLiMS](https://arxiv.org/pdf/2112.05607)). A search found no SIMD sort that exploits a displacement bound. The contribution claimed is the mechanism: a register-resident streaming carry merge with exact emission checks, a state hand-off and a fallback.

## Holdout results (seeds 130363 and 524287; medians of 5 rounds at 16M and 3 rounds at 128M, ns/key)

| n | Input | Seed | Best reference | Ref ns/key | cws ns/key | Speedup |
|---|---|---|---|---|---|---|
| 16M | `jitter16` | 130363 | xss | 5.941 | 1.506 | **3.946×** |
| 16M | `jitter16` | 524287 | vqsort | 5.515 | 1.291 | **4.272×** |
| 16M | `jitter256` | 130363 | xss | 5.157 | 1.779 | **2.898×** |
| 16M | `jitter256` | 524287 | vqsort | 5.130 | 1.774 | **2.892×** |
| 128M | `jitter16` | 130363 | xss | 6.517 | 1.390 | **4.689×** |
| 128M | `jitter16` | 524287 | xss | 6.578 | 1.462 | **4.500×** |
| 128M | `jitter256` | 130363 | xss | 7.133 | 2.108 | **3.384×** |
| 128M | `jitter256` | 524287 | xss | 6.704 | 2.228 | **3.009×** |

Gate (≥1.30 in all eight primary cells): **passed**. No repairs were needed on any primary input ([`holdout-stats.txt`](holdout-stats.txt)).

**Controls** at 16M, both seeds (best reference ÷ cws):
- `sorted` 0.755–0.769 (TimSort is faster);
- `reverse` 0.376–0.386 (pdqsort);
- `append1pct` 0.388–0.434 (TimSort);
- `uniform` 0.937–0.954;
- `swaps1pct` 0.919–0.939;
- `runs16` 0.859–0.890;
- `jitter4096` 0.900–0.955.

All 1,000+ timed calls matched `std::sort` output byte for byte. Raw rows: `holdout-*.csv` (`n,seed,dist,round,method,ms,ns_per_key`). Summary: [`holdout-summary.csv`](holdout-summary.csv), produced by `python3 analyze.py "holdout-*.csv"`.

## Validation (registered in the addendum)

| Seed | Input | Best reference | `cws_scalar` | `cws` | cws speedup |
|---|---|---|---|---|---|
| 130363 | `jitter16` | 5.991 (xss) | 4.170 | 1.768 | 3.388× |
| 524287 | `jitter16` | 6.368 (xss) | 4.499 | 1.823 | 3.494× |
| 130363 | `jitter256` | 6.335 (xss) | 5.442 | 2.441 | 2.595× |
| 524287 | `jitter256` | 5.206 (xss) | 4.829 | 2.137 | 2.437× |
| 130363 | `tail01` | 5.383 (xss) | 6.148 | 5.689 | 0.946× |
| 524287 | `tail01` | 6.187 (vqsort) | 6.348 | 6.732 | 0.919× |

16M keys, five rounds ([`validation-*.csv`](.), [`validation-stats.txt`](validation-stats.txt)). In this separate process all methods ran 10–30% slower than in the holdout, and the ratios stayed in the same range.

- **Ablation.** The classical carry merge with library block sorts and a scalar merge (`cws_scalar`) beat the best reference by only 1.08–1.44×. The register network made it 2.23–2.47× faster again. The mechanism, not the classical algorithm, produces most of the gain.
- **Heavy tail (negative).** With 0.1% of keys displaced by up to 65,536 ranks, the repairs exceeded the n/8 budget after 58–61 repairs. The fallback then made `cws` 0.919–0.946× of the best reference. Real late-arrival data often has such tails, so this is the main limitation of the current design.

## Correctness fuzz, post-fix timing, arrival delays and compiler (addendum 2)

- **Fuzz** ([`fuzz.txt`](fuzz.txt), [`cws_fuzz.cpp`](../../prototypes/agents/avx512-roofline/cws_fuzz.cpp)): 1,512 cases with 36 sizes from 0 to 1,000,003 and 14 shapes (duplicates, extreme values, late violations, appended tails, sawtooth and others) against `std::sort`. All pass, also under ASan and UBSan, and all four code paths are exercised. **The fuzz first found a bug.** When the state was handed to the general path, its shortcut for n ≤ 8,192 sorted the array with vqsort before putting the carry back, which lost keys. It was fixed after the holdout. That path cannot run at 16M or 128M, and every timed output above had already been verified byte for byte. Re-timed with the fix ([`postfix-*.csv`](.)): `jitter16` 3.910–3.987× and `jitter256` 2.545–2.696× at 16M.
- **Arrival delays** ([`delay-*.csv`](.), [`delay-stats.txt`](delay-stats.txt)). Event times are `64i + 2^26 − floor(64·X)` with `X ~ Exp(mean)` ranks, in arrival order, at 16M:

  | Input | Seed | Best reference | cws | Speedup | Window used |
  |---|---|---|---|---|---|
  | `delayexp8` | 130363 | 5.520 (vqsort) | 2.268 | 2.434× | 256 (registers) |
  | `delayexp8` | 524287 | 4.982 (xss) | 1.836 | 2.713× | 256 (registers) |
  | `delayexp32` | 130363 | 5.113 (vqsort) | 3.965 | 1.290× | 1,024 (scalar general path) |
  | `delayexp32` | 524287 | 5.280 (xss) | 4.142 | 1.275× | 1,024 (scalar general path) |

  No repairs were needed. At mean 32 the exponential tail exceeds 256 ranks often enough that the method leaves the register window, and the scalar merge path is then only 1.28–1.29×. A SIMD merge for windows of 1,024–4,096 keys is the clearest engineering step.
- **Clang 18** (`-O3 -march=native`, Highway library built with GCC; [`clang-*.csv`](.)): `jitter16` 3.656–3.747× and `jitter256` 2.326–2.859× at 16M. The result does not depend on the compiler.

- **Size sweep** (seed 130363, five rounds, [`size-*.csv`](.)). cws costs a nearly constant 1.5–2.3 ns/key, while the references grow with log n:

  | n | `jitter16` | `jitter256` |
  |---|---|---|
  | 64K | 2.079× | 1.270× |
  | 1M | 2.758× | 1.862× |
  | 4M | 3.232× | 2.174× |
  | 16M | 3.946× | 2.898× |
  | 64M | 4.187× | 3.112× |
  | 128M | 4.689× | 3.384× |

  The 16M and 128M rows are holdout values, the others come from the sweep.

- **Rust references** (addendum 3, same process through a static library, rustc 1.100.1, [`rust-16m-*.csv`](.), [`rustsorts/`](../../prototypes/agents/avx512-roofline/rustsorts/)). `slice::sort` (driftsort), `slice::sort_unstable` (ipnsort) and `glidesort` 0.1.2 took 20.9–37.2 ns/key on `jitter16`, `jitter256` and `delayexp8` at 16M. The best reference stayed vqsort or xss, and cws reached 3.830–4.095× (`jitter16`), 2.534–2.794× (`jitter256`) and 2.641–2.848× (`delayexp8`).

## Internal adversarial review (independent subagent, 2026-12-27)

A separate reviewer got the code and protocol but not these conclusions. Its report is in [`internal-review.md`](internal-review.md).

**Confirmed:**
- No input produced a wrong result, a crash or out-of-bounds access: about 44,000 targeted fuzz cases with canaries (7,000 more under ASan and UBSan) and a 197,612-case position sweep across the hand-off and restart thresholds.
- gcov shows every reachable branch was run.
- `sort16`, `sort_regs` and `merge_carry` were proven to be correct networks by exhaustive 0-1 tests.
- The harness times every method the same way and does not favor cws.

**Problems found and corrected here:**
- **There is a cliff above the 256-key register window.** It was not reported before the review. At 16M, seed 130363 ([`cliff-16m-130363.csv`](cliff-16m-130363.csv)):
  - `jitter128` 2.521×;
  - `jitter300` 2.515×;
  - `jitter384` 2.656×;
  - `jitter512` 1.101×;
  - `jitter1024` 0.966×.

  Seed 524287 ([`cliff-16m-524287.csv`](cliff-16m-524287.csv)) gave `jitter384` 2.604×, `jitter512` 0.997× and `jitter1024` 0.923×. At 1M the reviewer measured 0.61–0.69× for d = 512–1024. The gain holds only while displacement stays inside the hard-coded 64- or 256-key register windows. The 256-key restart window and the n/16 hand-off threshold are design choices of the frozen code and are not written in the protocol's step list. The gate inputs (D = 16 and 256) fall inside those windows.
- **The protocol's "O(W) scratch" is wrong.** Repairs allocate scratch proportional to the keys they move: up to n/8 under the budget, and without a cap for the final tail repair. An example is ascending keys with a 0 in the last slot, which moved about n keys and allocated 4.19 MB at n = 1M. The output was still correct and 1.47× faster than vqsort.
- **A cheap adversarial input costs 0.42×.** Ascending keys with a 0 at position n/16 − 300 and a small key near the end force both fast passes, the general pass and the fallback. The loss is a constant factor.
- **Pre-registration cannot be verified from git.** `protocol.md` was written before the code, but it was first committed together with the frozen code and the development CSV, because this session could not push and committed only at checkpoints. The holdout seeds were fixed in it, and holdout results were read only after the code was frozen. Readers have only this statement for that.
- `delayexp` keys wrap past 2^32 for n above about 67M. They were only used at 16M. `analyze.py` now includes the Rust references (they are 4× or more slower, so no ratio changes).

## Limitations and next steps

- One host, synthetic inputs, one key type (`uint32`) and one thread. A reproduction on another machine (for example the Ryzen, AVX2 only, would need a 256-bit network) and on real nearly-ordered data, such as event logs sorted by event time, is needed before claiming the result.
- The references are general and adaptive library sorters. A user who knows the displacement bound could write a block sort with merge. The ablation shows that the textbook version of that idea reaches only 1.08–1.44×.
- **Proposed extension for the owner's decision.** Far-displaced keys should go to an exception list instead of being merged into the prefix. Late keys would be pulled out at emission, and early keys detected by their age in the carry. A final merge would combine the sorted exceptions with the output (as in Rem-adaptive splitsort). That would turn the `tail01` fallback into one extra merge pass. It is not implemented, and it needs new holdout seeds.
- The fallback costs one wasted partial pass. That cost shows on `append1pct` and `reverse`, where TimSort and pdqsort win by detecting runs. A dispatcher that tries run detection first would be a combination of known algorithms and is not part of this mechanism.
