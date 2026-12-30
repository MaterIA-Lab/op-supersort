# Adversarial review: cws.hpp / bitonic512.hpp / presort.cpp

All runs single-core (`taskset -c 0`). Test sources are in /tmp/rev.

## 1. cws::sort correctness: no failure found

- **Existing fuzz:** 1,512 cases pass.
- **/tmp/rev/fz.cpp:** 17 shapes with 64-word canaries on both sides. Sizes near 1024, 8192±64, powers of two ±16, or random up to 1.1M. Shapes include a single 0 or 0xFFFFFFFF key, two runs, swapped 64/256-key blocks, small-key bursts, a final 0, extremes only, heavy duplicates and far-late arrivals. 44k cases at -O2 (4 seeds) plus 7k under ASan+UBSan: all correct, canaries intact, no sanitizer reports.
- **/tmp/rev/sweep.cpp:** 197,612 cases. A single displaced key (0, max, p/2, p+700) at every position for n = 1024, 1025, 1087, 2048, 4111, 8192, 8193, 8257 and 9000, and every 7th position for 16400 and 20000. This crosses the n/16 hand-off and the restart. Also small-key bursts of 1–700 keys. All pass.
- **gcov:** every branch was executed: both fast paths, resume, fresh, the small-n shortcut, budget fallback, W growth, emit==0, final-carry repair and tail repair. The only line never run is `while (i)` in the backward merge, which is unreachable because q = upper_bound forces T[0] > S[0].
- **By reading the code:** wr + nc == rd holds at hand-off, consumed slots are refilled before each vqsort fallback, and the C/X/M buffer bounds hold.

## 2. Bitonic networks: proven correct (/tmp/rev/net.cpp)

- **sort16:** exhaustive over all 2^16 0-1 inputs.
- **sort_regs<2,4,8,16>:** exhaustive over all pairs of sorted 0-1 halves. Together with sort16, this proves each level by induction.
- **merge_carry<1..16>:** exhaustive over all (16V+1)^2 pairs of sorted 0-1 inputs.
- **Random:** 330k inputs including 0, 0xFFFFFFFF and values near 2^31. epu32 min/max is correct.

## 3. Harness fairness: no inflation found

- Every method is timed the same way: memcpy, clflush, then the sort call. Verification is outside the timed region, the order rotates and there is an untimed warm-up round. The candidate never sees `ref`. The Highway library is a Release -O3 build with runtime dispatch.
- cws's own allocations are timed, which counts against it.
- The `CWS_STATS` fprintf (presort.cpp, the `cws` branch) is inside the timed region. It can only slow cws down.
- `analyze.py` REFS leaves out the three Rust sorts. Recomputed from the CSVs, they are 4× or more slower than vqsort/xss, so the ratios stand. The script would be silently wrong if a Rust sort ever won.

## 4. Claim and process issues (not correctness)

- **Window sizes match the gate parameters.** The 256-key restart and the n/16 threshold are not in the protocol's steps. At 1M keys (min of 7 runs, vs vqsort): jitter16 2.76×, jitter128–300 1.70×, jitter512 0.69×, jitter1024 0.61×. The cliff between d≈300 and 512 is unreported, and gate cell jitter256 sits just inside a hard-coded window.
- **"O(W) scratch" is false.** The tail and final-carry repairs have no budget. `a[i]=i+1, a[n-1]=0` at n=1M allocates 4.19 MB and moves 1,048,448 keys. It is still correct and 1.47× faster. Budgeted repairs can allocate up to n/8.
- **Cheap adversarial input:** ascending keys, a 0 at n/16−300 and a small key at n−2000. This forces both fast passes, a full general pass and then the vqsort fallback: 7.42 vs 3.08 ns/key (0.42×). This is a bounded constant factor.
- **Pre-registration can't be verified.** protocol.md was first committed in the same commit as the frozen code and dev-v1-scalar.csv (4e0cc90).
- **delayexp keys wrap:** for n > ~67M they wrap past 2^32. This is harmless at the registered 16M.
