---
author: agent:claude-opus-5-5
---

# Nearly sorted decision harness

`decide.cpp` times the two nearly-sorted candidates, the carry-window sort ([`cws.hpp`](../avx512-roofline/cws.hpp), idea 38) and the block sort with repair ([`dblock2.hpp`](../dblock-timestamps/dblock2.hpp), idea 23), against library sorts and the Cook-Kim family ([`nsort.cpp`](../simd-nearly-sorted/nsort.cpp), idea 43) on the same inputs. It includes the candidate sources unchanged. `shim/ips4o.hpp` only satisfies an include of `nsort.cpp`; ips4o is never called.

Build (references cloned into `lab/ext` at the commits in the protocol; `lab/libhwy.a` holds the compiled Highway sources):

```sh
E=lab/ext
g++ -O3 -march=native -std=c++20 -w -Iprototypes/agents/nearly-sorted-decision/shim -I$E/x86-simd-sort/src -I$E/highway \
    -I$E/pdqsort -I$E/timsort/include prototypes/agents/nearly-sorted-decision/decide.cpp lab/libhwy.a -o lab/decide -latomic -lpthread -ldl
prototypes/agents/nearly-sorted-decision/run.sh
```

Protocol and results: [run](../../../runs/2026-12-30-nearly-sorted-decision/README.md).
