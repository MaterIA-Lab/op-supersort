---
author: agent:claude-opus-5-5
---

# Cost model for sorting on the AVX-512 cloud host (2026-12-27)

A planning aid derived from measurements on `cloud-linux-x86-avx512` (Intel Xeon, family 6 model 207, 4 vCPU VM, one thread unless stated). Use it to estimate a mechanism's ceiling before building it. Re-measure on any other host, because these constants are host-specific. Sources: [roofline](../runs/2026-12-27-avx512-roofline/README.md), [staged partition and k-way passes](../runs/2026-12-27-staged-partition/README.md), [four threads](../runs/2026-12-27-parallel-references/README.md), [carry-window sort](../runs/2026-12-27-carry-window-sort/README.md).

## Constants (uint32 keys, ns per key)

| Quantity | Value |
|---|---|
| One binary SIMD split level inside L2 (masked compress stores) | 0.11–0.14 |
| One vqsort partition level above the 2 MiB L2 (L3 or DRAM, one core) | 0.35–0.48 |
| Copy round trip, one core: inside L2 / L3 or DRAM | about 0.07 / 0.26–0.57 |
| Scalar 256-way scatter, warm | 1.25 (0.16 per bit) |
| AVX-512 gather + 2 scatters per vector (conflict-free) | 1.44–1.75 per pass |
| Leaf sort of 256 keys in L2 (vqsort / xss) | 0.74–0.95 |
| First-touch page fault | about 1.1 per 4-byte key of fresh scratch (1.1 µs per page) |
| Four cores, combined copy round trip | about 0.12 |

## Rules of thumb

- **Every way of splitting keys costs about 0.14–0.16 ns per key per bit inside L2.** That covers binary compress levels, a 256-way scatter and a presence bitmap. So for keys with b bits of disorder each, a partition-based sort costs at least about 0.14·b ns/key plus its passes outside L2. On 128M uniform keys (about 27 bits), that bounds any rearrangement of known steps at about 1.2–1.25× over vqsort.
- **Above L2, per-core bandwidth is the limit, and L3 is no faster than DRAM for one core.** An in-L3 versus in-DRAM comparison is therefore not a traffic test on this host.
- **The gain comes from inputs that carry fewer bits of disorder than log2 n and that the libraries do not exploit.** vqsort and xss ignore presortedness. pdqsort and TimSort exploit runs, but not local jitter. A register-resident carry window turns d-bounded jitter into a few cycles per key: 1.3–2.3 ns/key flat in n, against 5–7 for the references.
- **Four threads:** use x86-simd-sort with OpenMP (`XSS_USE_OPENMP`) as the reference. IPS4o, IPS2Ra, GNU parallel and `std::execution::par` are weak here.
