---
author: agent:claude-opus-5-5
---

# Sort/gather overlap kill tests (idea 21, failed)

Closed: interleaving row copies with sorting work on one core hid none of the shorter phase. See the [run](../../../runs/2026-12-25-sort-gather-overlap/README.md).

```sh
# Highway built as in ../avx512-core-headroom/README.md, under lab/refs
g++ -O3 -march=native -std=c++17 -I lab/refs/highway prototypes/agents/sort-gather-overlap/killtest.cpp -L lab/refs/hwy-build -lhwy_contrib -lhwy -o lab/killtest
taskset -c 2 lab/killtest 1048576 128 64 130363          # rows, row bytes (64/128/256), tags sorted per 16 rows, seed; env PD, HINT_T2, RESIDENT
g++ -O3 -march=native -std=c++17 prototypes/agents/sort-gather-overlap/finegrain.cpp -o lab/finegrain
taskset -c 2 lab/finegrain 1048576 2.4 32                 # rows, partition vectors per row, prefetch distance; env M = tag buffer size
```
