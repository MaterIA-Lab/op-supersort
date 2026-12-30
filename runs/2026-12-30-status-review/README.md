---
title: Recovery of the December scheduled sessions and status review
date: 2026-12-30 08:40
verdict: setup
summary: The 14 daily Claude sessions of 16-29 December could not push, so 164 of their commits were recovered from patches the sessions saved and merged on 30 December. Four candidates now stand above 1.3× in narrow classes, and none is confirmed on a second kind of machine.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web)
agent: claude
host: none
cost: not captured
title_es: Recuperación de las sesiones programadas de diciembre y revisión del estado
---

# Recovery of the December scheduled sessions and status review

The project owner asked for everything pending since 16 December to be committed and published. They also asked for the setup to be ready for further work, for the website to show the progress correctly, and for an assessment of whether the project is worth continuing. This run measures nothing about sorting.

## What had happened

The scheduled routine "SuperSort Daily" ran a Claude session every day from 16 to 29 December. Each session researched for 15 minutes to 2 hours and committed its work locally. Every push was refused with HTTP 403, because `MaterIA-Lab/op-supersort` was not among the routine's authorized repositories and `GH_TOKEN` was invalid. GitHub therefore received nothing from these sessions, and their containers were deleted after each session.

An earlier version of this run, written before the recovery, said that no experiment had been done since 30 November. That was wrong: the work existed but had never been published.

## How the work was recovered

1. Three sessions (24, 25 and 29 December) had already saved a `git format-patch` series in a private artifact of the owner's account.
2. On 30 December the owner asked each of the other sessions to do the same. Every session from 16 to 29 December then published a private artifact named "SuperSort patch <date>", with a report and its patch. The patches of 24, 28 and 29 December match the earlier copies byte for byte.
3. Each patch applies with `git am -3` on `ea1e560`, the `main` every session started from. All passed `build_progress.py --check` and `coord.py check` on their own, except 28 December, which needed the views rebuilt.
4. Sessions 24 and 25 December were merged first, through their own branches. The other twelve were merged in date order on `agent/claude/recover-dec-sessions`, with the merge driver. The only conflicts were host sections added at the same place in `notes/hardware.md`, and every section was kept.
5. Each session had numbered its new ideas from 18. They were renumbered to unique numbers by date, without changing data or results. The mapping is in [notes/agent-brief.md](../../notes/agent-brief.md).
6. The six claims left open by the sessions were released: no agent is working on those lines now.
7. `notes/hardware.md` now explains that the 13 cloud host ids describe different CPUs. Each section is marked with the session that wrote it.

| Session | Commits | Runs |
|---|---|---|
| 16 Dec | 15 | lane-batched-segments |
| 17 Dec | 13 | avx512-landscape |
| 18 Dec | 4 | bucket-bitmap-finish |
| 19 Dec | 13 | avx512-host-baseline, nt-row-scatter, remap-thp-check, remap-huge-shmem, remap-huge-sweep |
| 20 Dec | 7 | bitmap-counting-sort, msd-wc-headroom, parallel-partition-reference, review of the rolling-slot audit |
| 21 Dec | 9 | mainstream-headroom |
| 22 Dec | 6 | bucket-prefix-tags, avx512-parallel-refs |
| 23 Dec | 7 | avx512-frontier, review of the rolling output consumer |
| 24 Dec | 7 | narrowed-residue-radix, stable-vector-quicksort |
| 25 Dec | 15 | avx512-core-headroom, sort-gather-overlap, narrow-tag-argsort, narrow-tag-argsort64 |
| 26 Dec | 5 | avx512-reference-landscape |
| 27 Dec | 24 | avx512-roofline, staged-partition, parallel-references, rolling-age-score, carry-window-sort |
| 28 Dec | 28 | avx512-record-scatter, avx512-record-references, sort-gather-overlap, fused-tag-partition, avx512-key-references, rolling-consumer-xeon, simd-nearly-sorted |
| 29 Dec | 11 | batched-lane-sort |

The 28 December count is 28 patches: the session reported 30 commits, two of which were merges that a patch series does not carry.

## Setup changes

- `.claude/settings.json`: the SessionStart hook now registers the merge driver and sets the agent name `claude` when a fresh clone has none.
- **Not fixable from the repository:** the routine needs `MaterIA-Lab/op-supersort` added to its sources with push access. Until then every scheduled session will fail to publish again.

## Website

The OpenPrototypes root repository reads `projects.json` and the `projects/op-supersort` submodule, which a daily job moves to the latest `main` at 04:00 UTC. Before this recovery the submodule pointed at `ea1e560` with 37 runs. After this merge `main` holds 73 runs, which the site will show after the next daily sync. The site itself (`openprototypes.materiacore.com`) could not be opened from the cloud session, because it is outside the network allowlist.

## Assessment for the owner

**What the two weeks produced.** 35 new runs on AVX-512 cloud machines, the project's first hosts with 512-bit vectors: 16 failed, 12 diagnostic and 7 promising. There were also five cross-reviews of earlier runs. On the important classes the answer is now clear for these machines: vqsort and x86-simd-sort win random 32-bit and 64-bit keys with one and four threads. Radix, sample and bitmap designs lost by 1.5–5×. Several sessions showed that these sorts are limited by processor work per key, not by memory traffic, so ideas that only save memory passes cannot reach 1.3× there.

**Candidates above 1.3×, all unconfirmed:**

| Class | Best result | Caveat |
|---|---|---|
| Nearly sorted arrays | 2.89–4.69× ([carry window](../2026-12-27-carry-window-sort/README.md)), 1.46–4.59× ([block repair](../2026-12-17-avx512-landscape/README.md)) against library sorts | A 1980 algorithm, Cook-Kim, already gives 1.8–3.8× over libraries ([28 Dec](../2026-12-28-simd-nearly-sorted/README.md)). Neither candidate was timed against it. |
| Many short rows of one length | up to 2.38–3.64× ([16 Dec](../2026-12-16-lane-batched-segments/README.md), [29 Dec](../2026-12-29-batched-lane-sort/README.md)) | Parity on random-length rows against a length-grouping reference. Vertical networks are known (2007–2008). |
| 64-bit key argsort with narrow tags | 1.32–1.49× ([25 Dec](../2026-12-25-narrow-tag-argsort64/README.md)) | One host, thin margins. |
| Merge by remapping 2 MiB pages | 1.77–2.31× against an existing buffer ([19 Dec](../2026-12-19-remap-huge-sweep/README.md)) | Synthetic batches that line up at 93–98% of pages. |

Several sessions told the owner of a possible major finding (≥1.5×). None could open the `major-finding` issue that `GOAL.md` asks for, because they had no GitHub access. This run reports all of them to the owner together.

**Closed:** the rolling-window lead (idea 15a). Two AVX-512 reproductions and a matched age-tag reference show that its 1.5× was specific to the Ryzen.

**Recommendation.** The project is worth continuing for a short, focused period, but the evidence for a new mechanism is not there yet. The next run should time the nearly-sorted candidates against scalar Cook-Kim on the same inputs. If the register-window version keeps ≥1.5× over Cook-Kim, that is the project's first plausible finding, and it needs a second machine. If not, the remaining value is practical (a fast library for nearly sorted arrays) rather than a new mechanism, and the owner should decide whether that is wanted. Spending has not been recorded in any run (`cost: not captured`), so the cost of continuing cannot be estimated from the repository.
