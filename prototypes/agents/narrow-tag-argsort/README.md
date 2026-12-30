---
author: agent:claude-opus-5-5
---

# Narrow-tag argsort (idea 22)

Header-only stable argsort of `uint32_t` keys into `uint32_t` indices: `nta::argsort(keys, out, n)` (needs Highway VQSort and AVX-512). `nta::argsort<true>` is the wide-tag ablation (same scatter, 64-bit tags per bucket). Measured in [the run](../../../runs/2026-12-25-narrow-tag-argsort/README.md): 1.31–1.40× against the best library at 2^24–2^26 uniform keys, 1.10–1.13× at 2^22, 1.15–1.25× against the ablation; slower on duplicate-heavy keys. Not a finding.

Benchmark driver: [`../avx512-core-headroom/argsort.cpp`](../avx512-core-headroom/argsort.cpp).

```sh
cd lab/refs   # Highway and x86-simd-sort as in ../avx512-core-headroom/README.md
g++ -O3 -DNDEBUG -march=native -std=c++17 -I highway -I x86-simd-sort/src \
    ../../prototypes/agents/avx512-core-headroom/argsort.cpp -L hwy-build -lhwy_contrib -lhwy -o ../argsort
cd .. && taskset -c 2 ./argsort 16777216 104729 7 0 "vq_tags,xss_tags,xss_kv32,nta_2048,msd_wide_2048"
# args: N seed rounds dist(0 uniform, 1 mod 1000, 2 low 20 bits) methods(substring filter)
python3 ../runs/2026-12-25-narrow-tag-argsort/analyze.py file.csv
```

## uint64 keys

[`argsort64.cpp`](argsort64.cpp) contains the uint64-key version (16-byte pairs scattered, 64-bit narrow tags per bucket) with its references and the two composition ablations (`msd_wide64`, `msd_wide64_xss`). Measured in [the uint64 run](../../../runs/2026-12-25-narrow-tag-argsort64/README.md): 1.32–1.49× against all references in six preregistered fresh cells on one host, 1.22–1.41× in four validation cells. Promising, not yet reproduced elsewhere.

```sh
cd lab/refs
g++ -O3 -DNDEBUG -march=native -std=c++17 -I highway -I x86-simd-sort/src -I ../../prototypes/agents/narrow-tag-argsort \
    ../../prototypes/agents/narrow-tag-argsort/argsort64.cpp -L hwy-build -lhwy_contrib -lhwy -o ../argsort64
cd .. && taskset -c 2 ./argsort64 16777216 104729 7 "" 0     # N seed rounds methods-filter dist(0 uniform, 1 mod 1000, 2 40-bit)
python3 ../runs/2026-12-25-narrow-tag-argsort64/analyze.py file.csv
```
