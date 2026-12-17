---
author: agent:claude-opus-5-5
---

# Draft issue (label `major-finding`): block sort with boundary repair for jittered timestamps

The 2026-12-17 scheduled session had no GitHub write access, so it could not open this issue itself. Title and body, ready to post:

**Title:** Candidate ≥1.5×: AVX-512 block sort + boundary repair on nearly sorted u64 timestamps (one host)

**Body:**

On `cloud-xeon-avx512` (Granite Rapids class Xeon VM, AVX-512, one thread), sorting 2,048-key blocks with VQSort and repairing only the block boundaries (idea 18) sorted jittered 64-bit timestamps faster than the fastest of VQSort, x86-simd-sort, LearnedSort 2.0, pdqsort, IPS⁴o, IPS²Ra, `std::stable_sort` and Rust `sort_unstable`/`sort`:

- Round 1 (`dblock`, seeds 130363/271828): 1.77–3.24× on 8 cells (16M and 64M, about 100 and 1,000 positions of disorder).
- Round 2 (fused `dblock2` with an exception list, seeds 314159/161803): 2.12–3.44× on the same classes and 1.46–2.03× with 1% of keys up to 100,000 positions early or late (16 cells, gate ≥ 1.30× met in all).
- Round 3 (16-byte records sorted by timestamp, seeds 577215/141421): 1.47–1.95× on 16 cells; best references IPS²Ra and pdqsort.
- Round 4 (4 threads, seeds 2718281/1414213): 1.75–4.59× on 16 cells against IPS⁴o/IPS²Ra parallel, `__gnu_parallel::sort`, `std::sort(par_unseq)` and parallel VQSort + multiway merge.
- 0 verification failures in 3,906 timed calls. Out-of-class inputs: 0.64–0.89× single-threaded, 0.45× with 4 threads (fallback not yet tuned). pdqsort remains faster when keys are at most about one position away.

Caveats the owner should weigh before dedicating research to it:

1. **Novelty.** Exploiting bounded displacement is known (adaptive sorting theory, P3/Patience sort, Impatience sort). The contribution is the AVX-512 engineering and the measurement against the strongest available sorters, none of which adapts to this pattern.
2. **Synthetic data at scale.** Large real arrival-order traces were not reachable (GH Archive blocked). The one small real table (336,776 NYC flights sorted by scheduled departure) gave only 1.22× for keys and 1.10× for records.
3. **One host.** Needs a reproduction on a second machine (the Ryzen 5800X, or the dedicated test machine).

Run: `runs/2026-12-17-avx512-landscape/README.md`. Prototype: `prototypes/agents/dblock-timestamps/`.

Decision requested: dedicate research to nearly-sorted / timestamp workloads, or treat this as an applied side result and continue broad exploration.
