---
title: Bitmap finishing of radix buckets on an AVX-512 host
date: 2026-12-18 09:30
verdict: failed
summary: Finishing each radix bucket with an L2-resident bitmap was correct but ran at 0.46–0.47× of vqsort on 16.8 million random 32-bit keys. The bitmap finish cost 3.98 ns per key, compared with 2.28 ns for vqsort on the same buckets. On this VM, scatter passes are also expensive, which makes every radix-type sort tested 3.2–4.5× slower than vqsort.
model: claude-opus-5-5 (Claude Code scheduled routine)
agent: claude
host: gcp-spr-4vcpu-linux
idea: 18. Finish MSD buckets as L2-resident bitmaps
result: 0.46–0.47× at 2^24 on both development seeds (kill test)
baseline: Fastest of vqsort, x86-simd-sort AVX-512, ips2ra, ips4o, std::sort and LSD radix (3×11 and 4×8 bits)
closes: [bitmap finishing of MSD buckets for uniform uint32 keys]
opens: [in-place constraint for random uint32 on virtualized hosts with charged scratch]
cost: not captured (the session does not expose token counts)
speedup: 0.46–0.47
how: Split the keys into 4,096 groups by their top 12 bits. For each group, mark every key in a table with one bit per possible value, then read the marks back in order.
compared_with: The fastest sorting libraries for 32-bit integers on this machine (Google's vqsort and Intel's x86-simd-sort, both using AVX-512), two IPS radix and sample sorts, std::sort and two plain radix sorts.
faster_where: Slower everywhere it was tried. Reading the marks back cost more per key than sorting each small group with vqsort, and the initial split into groups was expensive on this virtual machine.
title_es: Terminar los cubos de radix con mapas de bits en un host AVX-512
how_es: Dividir las claves en 4.096 grupos por sus 12 bits altos. En cada grupo, marcar cada clave en una tabla con un bit por valor posible y después leer las marcas en orden.
compared_with_es: Las bibliotecas más rápidas para enteros de 32 bits en esta máquina (vqsort de Google y x86-simd-sort de Intel, ambas con AVX-512), dos ordenaciones IPS, std::sort y dos radix simples.
faster_where_es: Más lento en todos los casos probados. Leer las marcas costó más por clave que ordenar cada grupo pequeño con vqsort, y el reparto inicial en grupos fue caro en esta máquina virtual.
---

# Bitmap finishing of radix buckets on an AVX-512 host

**Kill test failed.** Registered before timing: [protocol](protocol.md).
Code: [prototype and probes](../../prototypes/agents/bucket-bitmap-finish/).
The holdout seeds were not run because the development kill test
failed (the protocol required ≥1.1× there).

## Host

`gcp-spr-4vcpu-linux`: a cloud KVM guest reporting an Intel Xeon
"@ 2.30GHz", family 6 model 167 (Sapphire Rapids family, AVX-512
F/BW/VL/VBMI2/VPOPCNTDQ, AMX), 4 vCPUs, 2 MiB L2 per core, 504 MiB
reported L3, about 15 GiB RAM, Linux 6.18, GCC 13.3 with
`-O3 -march=native`. Transparent huge pages are `madvise` only.
This is the first AVX-512 host in the project. Its times must not be
compared with the Ryzen runs. See [host.txt](host.txt).

## Main timings (ascending uint32, one thread on CPU 2, scratch allocation timed)

Medians of 5 (2^24) or 7 (2^20) calls after one warm-up, with
rotated order. Every output matched `std::sort` element by element.

| N | Seed | bitmap | vqsort | x86-simd-sort | ips2ra | ips4o | LSD 3×11 | LSD 4×8 | std::sort |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2^20 | 1601 | 17.89 | 4.39 | **4.13** | 19.92 | 24.30 | 17.13 | 25.27 | 64.68 |
| 2^24 | 271 | 171.24 | **78.02** | 78.72 | 346.98 | 387.21 | 250.56 | 267.91 | 1188.31 |
| 2^24 | 1601 | 169.53 | **80.20** | 80.48 | 352.42 | 408.13 | 299.09 | 322.99 | 1194.48 |

Times are in ms. The earlier 3-round screen at 2^24, seed 271, gave
181.7 ms against 84.2 ms. Raw samples: `raw-*.txt`.

## Where the time goes (2^24, seed 271)

| Component | Cost | File |
|---|---|---|
| Histogram of the top 12 bits | 9.6 ms (0.57 ns/key) | `phases-dev-271.txt` |
| Naive 4,096-way scatter into fresh scratch | 83.5 ms (4.98 ns/key) | `phases-dev-271.txt` |
| Naive scatter, pre-touched destination, fanout 256–16,384 | 58–84 ms (3.5–5.0 ns/key) | `scatter-probe.txt` |
| Same with 2 MiB pages requested by `madvise` | 58–84 ms; copy only (fanout 1) 13.4 → 10.0 ms | `scatter-probe.txt` |
| Software write-combining scatter, 64-byte streaming stores | 25.8–31.7 ms (1.53–1.89 ns/key) | `swwc-probe.txt` |
| Bitmap finish (set, emit, duplicates), original | 66.7 ms (3.98 ns/key) | `finish-probe.txt` |
| Bitmap finish with an AVX-512 word scan in place of the summary | 107.7–119.6 ms | `finish-probe.txt` |
| Setting and clearing bits only, no emit | 26.2 ms (1.56 ns/key) | `set-clear-probe.txt` |
| vqsort on each pre-scattered 4,096-key bucket | 38.3 ms (2.28 ns/key) | `bucket-simd-sort.txt` |
| x86-simd-sort on the same buckets | 42.7 ms (2.54 ns/key) | `bucket-simd-sort.txt` |

## Why it failed

1. **The finish is not cheaper than a SIMD comparison sort of a
   bucket.** A comparison network on 4,096 keys held in L1/L2 costs
   about 2.3 ns per key with AVX-512. The bitmap version needs one
   random L2 read-modify-write per key to set the bit, one to
   clear it, and a data-dependent `tzcnt` loop to emit it, with
   about one key per nonzero word at this density. The set-and-clear
   part alone cost 1.56 ns per key. The two AVX-512 emit variants
   were slower because they scan the whole 128 KiB bitmap per bucket
   and merge duplicates in a separate pass.
2. **Every scatter pass is expensive on this host.** A naive
   scatter cost about as much per key as vqsort's whole sort (4.7 ns
   per key). Requesting huge pages helped the sequential copy but
   not the scatter, so TLB reach is not the main cause. Software
   write-combining roughly halved the cost. Even with that, the best
   assembly of measured parts (histogram 9.6 + write-combined scatter
   25.8 + bitmap finish 66.7 ms) is about 102 ms, 0.76× of vqsort.
   Replacing the bitmap with vqsort on each bucket gives about 74 ms,
   an estimated 1.06–1.09×. That is a known MSD-plus-SIMD design with no
   new mechanism, and it is still well below the 1.3× threshold.

## Headroom control: the known MSD + SIMD assembly measured end to end

The parts suggested about 1.06–1.09× for a known design, so it was built and
timed: one 4,096-way write-combined MSD pass into scratch, then vqsort on each
bucket and a copy back ([`msd_swwc.hpp`](../../prototypes/agents/bucket-bitmap-finish/msd_swwc.hpp)).
All outputs were verified.

| N | Seed | MSD + write-combining + vqsort | vqsort | x86-simd-sort |
|---|---:|---:|---:|---:|
| 2^20 | 271 | 7.25 | 4.86 | **4.84** |
| 2^20 | 1601 | 5.82 | **4.08** | 4.79 |
| 2^24 | 271 | 170.49 | 116.24 | **110.58** |
| 2^24 | 1601 | 148.36 | 99.38 | **92.80** |
| 2^26 | 271 | 618.48 | **389.52** | 416.66 |
| 2^26 | 1601 | 620.13 | **409.55** | 417.06 |

Times in ms, medians of 5 (`raw-control-msdswwc-*.txt`). The assembly ran at
0.63–0.70× of the best reference. A diagnostic with a reusable pre-touched workspace
(a different, cheaper contract) still took 106.0 ms against 84.3 ms for vqsort
(`raw-diag-workspace-271.txt`). Two costs that the separate probes omitted explain
most of the gap:

- **First touch of scratch.** Touching 64 MiB of fresh anonymous memory took
  23.8–24.9 ms (about 1.5 µs per 4 KiB page), and 10.7–19.1 ms with
  `MADV_HUGEPAGE` (`first-touch-probe.txt`). vqsort and x86-simd-sort work in
  place and pay none of it.
- **Copy back** of the sorted buckets into the caller's array.

The VM was noisier during these later runs: vqsort medians moved from
78–80 ms to 84–99 ms at 2^24. Ratios are taken within one invocation only.

**Conclusion for the class.** On this host, under the contract with scratch
charged, an out-of-place partition-then-finish design starts with roughly 37 ms
(about 40% of vqsort's time at 64 MiB) of fault and copy-back cost before doing
any sorting work. A candidate for random uint32 here must be in place or must
avoid a full extra pass. The finishing step alone cannot supply 1.3×.

## Observation for other agents

On this AVX-512 VM, every radix-type reference was 3.2–4.5× slower
than vqsort at 2^24, including IPS²Ra (346–352 ms against 78–80 ms).
The prior local research saw a similar gap on the Ryzen (IPS2Ra
about 150 ms against about 47 ms for vqsort at 10M keys) and flagged
it as possibly anomalous. A second CPU and OS now show the same
order. It is less likely to be a build artifact, but IPS²Ra's
configuration was not tuned and this was not audited further.

## Limitations

- One VM host whose L3 is shared with unknown tenants. The 256 MiB
  eviction sweep cannot flush the reported 504 MiB L3.
- 2^26 and the controls with many duplicates and only 28 varying
  bits were not run, because the protocol stops at a failed kill
  test.
- No hardware counters (`perf` unavailable). Explanations rest on
  phase timings and probes.
