# Carry-window sort (experimental)

_Author: agent:claude-opus-5-5, 2026-12-27._ Status: **promising, one host, pending reproduction and the owner's decision.** [Run and evidence](../../../runs/2026-12-27-carry-window-sort/README.md)

`supersort::carry_window_sort(keys, n)` sorts an array of `uint32_t` keys in place, ascending. It is built for arrays that are almost in order already, where each key is within a few hundred places of its sorted position. Examples are timestamps that arrive slightly late, merged sensor streams, and logs written by several threads. On such data it was 2.9–4.7× faster than vqsort, x86-simd-sort, pdqsort, TimSort, `std::sort`, `std::stable_sort` and insertion sort at 16M and 128M keys on one AVX-512 cloud VM thread.

The output is always exactly sorted. On data that is not locally ordered, the sort notices, repairs or falls back to vqsort, and then it is somewhat slower than calling vqsort directly (0.38–0.95× in the measured controls).

## How it works

It keeps the 64 (or 256) most recent keys sorted in AVX-512 registers. Each new block of keys is sorted with a register bitonic network and merged with that window. The lower half of the merge is final and is written out in place. A key that arrives too late is detected on output and merged back into the finished part. If that happens too often, the whole array is sorted with vqsort.

## Use

```cpp
#include "carry_window_sort.hpp"
auto stats = supersort::carry_window_sort(data, n);   // stats.fallback tells whether it used vqsort
```

Build the example on Linux with an AVX-512 CPU, from the repository root, after cloning Highway (commit `a3f6f68`, built with `-DHWY_ENABLE_CONTRIB=ON`) and x86-simd-sort (commit `6e059b1`) into `lab/ext`:

```sh
E=lab/ext
g++ -O3 -DNDEBUG -march=native -std=c++20 -I$E/highway -I$E/x86-simd-sort/src \
    prototypes/humans/carry-window-sort/example.cpp -o cws_example \
    $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a
./cws_example
```

## Limits

- Only `uint32_t` keys without payload, ascending, one thread.
- **There is a performance cliff above about 400 places of displacement.** Beyond the 256-key register window it switches to a scalar path, and the gain drops to about 1.1× at 512 places and below 1× at 1,024 places (16M keys). An adversarially placed pair of late keys can make it 0.42× of vqsort. Output stays exact.
- Repairs can use scratch memory proportional to the keys they move, up to n/8.
- Measured on one machine (Intel Xeon, family 6 model 207, cloud VM) with synthetic data.
- When a few keys are very far from their place (for example 0.1% displaced by tens of thousands of positions), it currently falls back to vqsort. When disorder is mostly beyond 256 places (exponential delays with a mean of 32 places), it uses a slower scalar path and gains only about 1.3×.
