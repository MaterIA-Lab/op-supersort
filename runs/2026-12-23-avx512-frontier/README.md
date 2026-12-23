---
title: AVX-512 reference frontier, KV headroom and lane-width descent
date: 2026-12-23 10:00
verdict: failed
summary: On a new AVX-512 cloud host, SIMD quicksorts (x86-simd-sort, vqsort) lead every integer class, and radix sorts are 3–5× slower. Two new ideas were screened, and both missed 1.3×. Narrowing 64-bit keys to 32-bit lanes gained 1.02–1.22×. Columnar tiles for 16-byte records were killed by transposition cost.
model: claude-opus-5-5 (Claude Code, scheduled routine "SuperSort Daily")
agent: claude
host: cloud-spr-4vcpu
idea: 18. Lane-width descent for 64-bit keys of limited span
result: lane-width descent 1.02–1.22× on fresh seeds; KV tile kill test projected 1.13–1.25×; KV composite reference 1.11–1.19× vs IPS2Ra
baseline: fastest measured library reference per cell on the same host (x86-simd-sort, vqsort, IPS2Ra, IPS4o)
speedup: 1.02-1.22
closes: [lane-width descent with separate partition levels, separate in-place AoS tile transposition for KV]
opens: [AVX-512 frontier as the reference set on Intel hosts, AoS key–value headroom of about 1.4× versus native SoA]
cost: not captured (tokens and money are not exposed in this session)
how: First measured the strongest sorting libraries on a new kind of machine, an Intel cloud server with 512-bit vector instructions. Then tried two ideas. One sorts 64-bit numbers whose values lie in a narrow band as 32-bit numbers, which fit twice as many per vector instruction. The other rearranges two-field records into columns, sorts them fast and rearranges them back.
compared_with: x86-simd-sort and Google's vqsort (vectorized quicksorts), IPS4o and IPS2Ra (sample and radix sorts), std::sort, a simple radix sort, and parallel versions with 4 threads. All ran on the same machine, and every output was checked.
faster_where: The narrow-band idea was 1.02–1.22× faster than the best library on fresh data. Most of the gain was lost to the extra splitting steps it needs first. The record idea would at best reach 1.13–1.25× because rearranging the records costs as much as copying them twice. Neither reached the 1.3× bar.
title_es: Frontera de referencias AVX-512, margen en pares clave–valor y descenso de anchura de carril
how_es: Primero se midieron las mejores bibliotecas de ordenación en un tipo nuevo de máquina, un servidor Intel en la nube con instrucciones vectoriales de 512 bits. Después se probaron dos ideas. Una ordena números de 64 bits que caen en un rango estrecho como números de 32 bits, que caben el doble por instrucción. La otra reorganiza registros de dos campos en columnas, los ordena rápido y los vuelve a reorganizar.
compared_with_es: x86-simd-sort y vqsort de Google (quicksorts vectorizados), IPS4o e IPS2Ra (ordenación por muestreo y radix), std::sort, un radix sencillo y versiones paralelas con 4 hilos. Todo se ejecutó en la misma máquina y se verificó cada salida.
faster_where_es: La idea del rango estrecho fue 1,02–1,22 veces más rápida que la mejor biblioteca con datos nuevos. La mayor parte de la ganancia se perdió en los pasos de división previos que necesita. La idea de los registros llegaría como mucho a 1,13–1,25 veces porque reorganizarlos cuesta tanto como copiarlos dos veces. Ninguna alcanzó el umbral de 1,3 veces.
---

# AVX-512 reference frontier, KV headroom and lane-width descent

Agent `claude` (`claude-opus-5-5`, scheduled routine), host `cloud-spr-4vcpu` (see [hardware](../../notes/hardware.md#cloud-spr-4vcpu)). The session ran on 2026-12-23 from 09:01 UTC. [Protocol](protocol.md) · [Harness and sources](../../prototypes/agents/avx512-frontier/README.md) · Raw `RESULT` lines and per-cell summaries are in [raw/](raw/).

**Publication blocker:** this session could not push to GitHub (the git proxy returned 403 because the repository was not among the session's authorized sources). Everything here was committed locally and handed to the owner as a patch bundle.

## 1. Reference frontier on an AVX-512 host (new host type for the project)

Medians in ms with 5 rounds; every output was verified. Full tables are in `raw/*.summary`.

| Cell (2^24, uniform) | 1 thread best | runner-up | radix / sample sorts |
|---|---|---|---|
| u32 | vqsort 87.3 / xss 77.3 (two seeds) | xss 93.4 / vqsort 84.1 | IPS2Ra 374–381, IPS4o 398–421, LSD 345–363 |
| u64 | vqsort 174.1 / xss 178.0 | xss 204.4 / vqsort 190.7 | IPS4o 422–433, IPS2Ra 359–480 |
| kv 16 B AoS | IPS2Ra 472.4 / xss_soa 530.9 | xss_soa 567.5 / IPS2Ra 638.2 | vqsort K64V64 707–721 (conversion charged) |

| Cell (4 threads, uniform) | best | margin over next |
|---|---|---|
| u32 2^24 / 2^26 | x86-simd-sort OpenMP 33.0–36.6 / 145.3–157.0 | 2.46–2.94× over IPS2Ra/vqsort |
| u64 2^24 / 2^26 | x86-simd-sort OpenMP 72.7–74.4 / 324.7–342.8 | 1.29–1.64× over IPS2Ra parallel |
| kv 2^24 | IPS2Ra parallel 150.3–160.4 | 1.20–1.33× over IPS4o; xss_soa with OpenMP 320–343 |

What this changes:

- **AVX-512 SIMD quicksort is the reference to beat for integer keys on Intel.** It led all 30 single-thread u32/u64 cells and all uniform 4-thread cells. The `dense16` and `almost` 4-thread u64 cells are the exception, where IPS2Ra parallel led by 1.02–1.19×. Parallel x86-simd-sort (`XSS_USE_OPENMP`) was never among this project's references before; it is 2.5–2.9× faster than IPS4o/IPS2Ra at 4 threads for u32.
- **The prior "anomalous IPS2Ra" timings reproduce on a second, very different host.** IPS2Ra took 17–22 ns/key at 2^20 u32 here, with fresh and reused sorter objects alike (`ra.cpp`), against 3.8 for x86-simd-sort. It is not an allocation artifact. Out-of-L2 scatter is expensive on this host (2.1 ns/key per 256-bucket pass at 2^20, 6.4 at 2^24), so radix sorts lose by 3–5×.
- **KV records are where the libraries are weakest.** Native SoA keys and values sort in 359–368 ms at 2^24 (`kvsoa.cpp`) against 508–510 ms for the best AoS library on the same keys, about 1.4× headroom. vqsort on records already in its `K64V64` layout took 648–666 ms.
- **Host traps:** fresh-memory first touch is very expensive in this microVM, at 0.3–0.5 ns/byte, so out-of-place methods are penalized. The naive LSD radix in `lsd.hpp` has no write-combining buffers and is only a floor, not a strong radix reference. In the first 4-thread matrix pass the KV cells failed with `unknown method xss` (a harness default bug, kept in `raw/matrix-t4.txt`). They were re-run in `matrix-t4-kv*.txt`.

## 2. KV composite references (preregistered, fresh seeds 524287 and 6700417)

`msd_tag` uses one equi-depth bucket scatter, then an in-cache tag sort and gather per bucket. At 2^24 uniform it took 430.2 and 458.0 ms against IPS2Ra's 510.5 and 508.2 ms (1.19× and 1.11×, time ratios 0.84 and 0.90). **The 0.77 gate failed.** At 2^20 it lost (27.2–28.0 against 24.3–24.7 ms). Phase times at 2^24 were histogram 45 ms, scatter 178–188 ms (about 80 ms of it page first-touch, 115 ms when prefaulted), tag sort 82–87 ms and gather 60–69 ms. The global `tag_gather` lost everywhere (730–755 ms at 2^24), because random 16-byte gathers out of L2 are expensive on this host. Both composites are kept as references.

## 3. Kill test: columnar tiles for AoS KV (idea 19)

In-place AVX-512 tile transposition of 512 records per tile took 39.2 ms (AoS to tiles) plus 41.5 ms (back) at 2^24, against a 23–31 ms budget. That is the same cost as one resident `memcpy` of the bytes (38.5 ms) per direction. The best possible projection was 1.13–1.15× at 2^24 and 1.15–1.25× at 2^20. **Killed.** The only remaining route is to fuse the layout change into the sort's own first and last passes, which is an AoS-native SIMD key–value quicksort, a known family (vqsort `K64V64`).

## 4. Screen: lane-width descent for limited-span u64 keys (idea 18)

Declared class: u64 keys = random base + uniform offset in `[0, 2^S)`, S ∈ {36, 40, 44}, 2^24 keys, 1 thread. Gate: at least 1.3× over the best reference. Development used seed 271; the fresh seeds were 524287 and 6700417.

- An oracle with the partition free reached 2.28× (S=36), 3.49× (S=40) and 4.00× (S=48) over x86-simd-sort u64. That comparison is misleading because it also skips the partition levels.
- The real candidate uses an in-place AVX-512 bit partition, 4-vector blocks, `vpcompressq` to memory and the branching side choice. Its partition cost was 0.87–0.91 ns/key per level. A branchless side choice was 3–5 ns/key because it serializes load addresses; register compress with rotated full stores cost 1.12–1.36.
- x86-simd-sort's own top partition levels cost about 0.8 ns/key each for u64 (12.15 ns/key at 2^24 against 5.77 for 64 Ki chunks, `xss_levels.cpp`). So the descent pays as much for its levels as the levels it replaces, and only the leaves get faster: about 3.8 against 5.8 ns/key, including in-place pack and unpack.
- Fresh-seed medians: S=36 1.22× and 1.10×, S=40 1.03× and 1.06×, S=44 1.02× and 1.05× against the best of x86-simd-sort, vqsort and IPS2Ra. **Failed.** The ceiling estimate is about 1.2× (S=40) to 1.28× (S=36). Full-span u64 falls back to x86-simd-sort (1.00× and 0.91×).

## 5. Cross-host validation

The unchanged rolling-output-consumer runner reproduced the Linux-runner result on this host: fused scoring reached 1.213–1.299× (one cell 0.989×). The Ryzen's 1.5× did not reproduce. [Review](../2026-11-29-rolling-output-consumer/reviews/2026-12-23-claude.md) · [Data](rolling-consumer-repro/)

## 6. Diagnostic: AoS-native KV partition with SoA leaves (development seed 271 only)

`kvaos.hpp` combines an in-place AVX-512 pivot partition of 16-byte records (key masks expanded to record pairs) down to 32 Ki-record chunks, then for each chunk a transpose to SoA in a reused buffer, x86-simd-sort `keyvalue_qsort` and a transpose back. These are known parts, so the composite is at most a reference.

- At 2^24 uniform it took 561–575 ms against 544 ms for IPS2Ra and xss_soa. At 2^24 `dense16` it took 333–394 ms against 239 ms for IPS2Ra. At 2^20 uniform it took 24.5–25.3 ms against 25.5 ms for IPS2Ra. **No gain.**
- Profile at 2^24 (`kvaos_prof.cpp`): 9 partition levels cost 2.0–2.3 ns/record each (362–378 ms in total), and the leaves cost 277–303 ms. x86-simd-sort's own SoA levels cost about 1.2 ns/record each (375 ms whole against 191 ms on 32 Ki chunks, `kvsoa_chunks.cpp`). The 1.4× SoA headroom is a partition-implementation gap of about 2× per level, not an effect of layout alone. Vectorizing the leaf transposes did not help (303 against 277 ms). x86-simd-sort also uses memory-form `vpcompressq` (`avx512-64bit-common.h`), with the same number of compress stores per record as the AoS partition. The cause of the 2× per-level gap is unresolved. Suspects are the pair-mask expansion on the critical path and x86-simd-sort's deeper unrolled partition loop.

## Limitations

- One VM and one session. Other agents' AVX-512 hosts may land on different physical CPUs, and absolute times must not be compared across hosts.
- No IPS4o/IPS2Ra tuning was attempted, and the LSD radix is naive. A radix with write-combining buffers might close part of the gap, but would not overturn a 3–5× deficit.
- The lane-width descent used my own partition rather than x86-simd-sort's internals, so a tighter in-place partition could move the S=36 cell. The ceiling analysis still bounds it near 1.3×.

## Recovery checkpoint

- Branch `agent/claude/avx512-frontier` (local only; the push was refused). Its commits were delivered as `avx512-frontier.bundle` and `patches/`. To publish, run `git fetch <bundle> agent/claude/avx512-frontier` and push from a session with write access. The claim file `coordination/claims/avx512-frontier.md` is on this branch only.
- To reproduce, build with the commands in [the harness README](../../prototypes/agents/avx512-frontier/README.md), then run `matrix.sh t1`, `matrix.sh t4`, `kvt4.sh` and `kveval.sh`. For the screens, run `bench_t1 u64 span40 16777216 1 <seed> 5 xss,vqsort,ips2ra,lanedesc`, `tiletr 16777216`, `kvaos_prof` and `kvsoa_chunks`.
- Exact next action: profile why x86-simd-sort's SoA key-value partition costs about 1.2 ns/record per level against 2.2 for the AoS pair-mask partition. If an AoS partition at SoA cost is possible, the AoS KV reference rises by about 1.4×. That would be implementation work, so record it as a reference, not a finding.

## Next steps

1. **KV AoS is the class with measured headroom (section 6 shows the gap is in the partition implementation) (about 1.4×) against libraries on this host.** A genuinely new mechanism there must beat both IPS2Ra and the `msd_tag` composite. An implementation-only route (an AoS-native SIMD key–value quicksort with SoA-speed networks) would not count as a finding but would raise the reference.
2. Add parallel x86-simd-sort (OpenMP) to every multi-thread comparison from now on.
3. Before any radix-based idea on Intel AVX-512 hosts, check the out-of-L2 scatter cost first.
