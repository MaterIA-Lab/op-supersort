// Exact correctness fuzz for dblock, dblock2, dblock3 against std::sort.
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <random>
#include "hwy/contrib/sort/vqsort.h"
#include "dblock.hpp"
#include "dblock2.hpp"
#include "dblock3.hpp"
int main() {
  std::mt19937_64 rng(12345);
  auto vq = [](uint64_t* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); };
  size_t calls = 0, fails = 0;
  for (int it = 0; it < 6000; it++) {
    size_t n = (it < 300) ? it : rng() % 70000;
    int kind = rng() % 8;
    size_t B = std::vector<size_t>{16, 64, 256, 2048}[rng() % 4];
    std::vector<uint64_t> a(n);
    uint64_t J = 1 + rng() % 100000;
    for (size_t i = 0; i < n; i++) {
      uint64_t r = rng();
      switch (kind) {
        case 0: a[i] = r; break;
        case 1: a[i] = i * 1000 + r % J; break;
        case 2: a[i] = (n - i) * 7; break;                 // descending
        case 3: a[i] = 42; break;                          // all equal
        case 4: a[i] = r % 3; break;                       // few values
        case 5: a[i] = i * 1000 + ((r % 50 == 0) ? (r >> 8) % (J * 1000) : r % J); break;
        case 6: a[i] = (r % 20 == 0) ? r : i; break;       // sorted + 5% random
        default: a[i] = i * 1000 + 10000000 - ((r % 100 == 0) ? (r >> 8) % 10000000 : r % J); break;
      }
    }
    std::vector<uint64_t> ref = a; std::sort(ref.begin(), ref.end());
    for (int v = 0; v < 3; v++) {
      std::vector<uint64_t> b = a, buf(B), vb, exc;
      if (v == 0) dblock_sort(b.data(), n, B, B, vq, buf.data());
      else if (v == 1) dblock2_sort(b.data(), n, B, B, 16, vq, buf.data(), exc);
      else dblock3_sort(b.data(), n, B, B, 4, vq, vb, exc);
      calls++;
      if (b != ref) { fails++; if (fails < 10) printf("FAIL v=%d n=%zu kind=%d B=%zu\n", v, n, kind, B); }
    }
  }
  printf("calls=%zu fails=%zu\n", calls, fails);
  return fails != 0;
}
