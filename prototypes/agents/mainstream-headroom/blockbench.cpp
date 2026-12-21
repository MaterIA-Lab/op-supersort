// Kill test for local key narrowing (idea 19), protocol addendum C.
// Author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "hwy/base.h"
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
using hwy::K64V64;
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static uint64_t sm(uint64_t& s) { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
static inline uint64_t key(uint64_t x) { return x; }
static inline uint64_t key(const K64V64& x) { return x.key; }
static inline uint64_t fp(uint64_t x) { uint64_t s = x; return sm(s); }
static inline uint64_t fp(const K64V64& x) { uint64_t s = x.key ^ (x.value * 0x9E3779B97F4A7C15ull); return sm(s); }

template <class T> static void narrow_sort(T* blk, size_t n, uint32_t* tags, T* out) {
  uint64_t mn = ~0ull, mx = 0;
  for (size_t i = 0; i < n; i++) { uint64_t k = key(blk[i]); mn = k < mn ? k : mn; mx = k > mx ? k : mx; }
  int b = 0; while (((size_t)1 << b) < n) b++;
  uint64_t range = mx - mn;
  int bits = range ? 64 - __builtin_clzll(range) : 0;
  int shift = std::max(0, bits - (32 - b));
  for (size_t i = 0; i < n; i++) tags[i] = (uint32_t)(((key(blk[i]) - mn) >> shift) << b) | (uint32_t)i;
  hwy::VQSort(tags, n, hwy::SortAscending());
  const uint32_t lowm = (1u << b) - 1;
  if (shift > 0) {  // ties in the key field are possible only if bits were dropped
    for (size_t i = 1; i < n; i++) {
      if ((tags[i] ^ tags[i - 1]) > lowm) continue;
      size_t s0 = i - 1, j = i + 1;
      while (j < n && (tags[j] ^ tags[s0]) <= lowm) j++;
      std::sort(tags + s0, tags + j, [&](uint32_t x, uint32_t y) { return key(blk[x & lowm]) < key(blk[y & lowm]); });
      i = j - 1;
    }
  }
  for (size_t i = 0; i < n; i++) out[i] = blk[tags[i] & lowm];
  memcpy(blk, out, n * sizeof(T));
}

template <class T> static void tag64_sort(T* blk, size_t n, uint64_t* tags, T* out) {
  int b = 0; while (((size_t)1 << b) < n) b++;
  const uint64_t lowm = ((uint64_t)1 << b) - 1;
  for (size_t i = 0; i < n; i++) tags[i] = (key(blk[i]) & ~lowm) | i;
  hwy::VQSort(tags, n, hwy::SortAscending());
  for (size_t i = 1; i < n; i++) {
    if ((tags[i] ^ tags[i - 1]) > lowm) continue;
    size_t s0 = i - 1, j = i + 1;
    while (j < n && (tags[j] ^ tags[s0]) <= lowm) j++;
    std::sort(tags + s0, tags + j, [&](uint64_t x, uint64_t y) { return key(blk[x & lowm]) < key(blk[y & lowm]); });
    i = j - 1;
  }
  for (size_t i = 0; i < n; i++) out[i] = blk[tags[i] & lowm];
  memcpy(blk, out, n * sizeof(T));
}
template <class T> static void run(const char* name, size_t B, int nblocks, uint64_t seed) {
  std::vector<T> pristine(B * nblocks), work(B), out(B);
  std::vector<uint32_t> tags(B); std::vector<uint64_t> tags64(B);
  std::vector<uint64_t> want(nblocks);
  uint64_t s = seed;
  for (int k = 0; k < nblocks; k++) {
    uint64_t lo = sm(s) & ~((~0ull) >> 14);  // bucket of width 2^50
    uint64_t lo2 = lo | (sm(s) & (((~0ull) >> 14) >> 1));  // random start inside the top half-width
    (void)lo2;
    uint64_t w = 0;
    for (size_t i = 0; i < B; i++) {
      T& e = pristine[k * B + i];
      uint64_t kk = lo + (sm(s) >> 14);
      if constexpr (std::is_same<T, K64V64>::value) { e.key = kk; e.value = sm(s); } else e = kk;
      w += fp(e);
    }
    want[k] = w;
  }
  auto check = [&](const T* a, int k) {
    uint64_t w = 0;
    for (size_t i = 0; i < B; i++) { w += fp(a[i]); if (i && key(a[i]) < key(a[i - 1])) return false; }
    return w == want[k];
  };
  const char* names[] = {"copy_only", "vqsort", "xss", "narrow", "tag64"};
  for (int m = 0; m < 5; m++) {
    if (m == 2 && std::is_same<T, K64V64>::value) continue;
    std::vector<double> ts;
    for (int r = 0; r < 8; r++) {
      double t0 = now();
      for (int k = 0; k < nblocks; k++) {
        memcpy(work.data(), &pristine[k * B], B * sizeof(T));
        if (m == 1) hwy::VQSort(work.data(), B, hwy::SortAscending());
        if (m == 2) { if constexpr (!std::is_same<T, K64V64>::value) x86simdsortStatic::qsort(work.data(), B); }
        if (m == 3) narrow_sort(work.data(), B, tags.data(), out.data());
        if (m == 4) tag64_sort(work.data(), B, tags64.data(), out.data());
        if (r == 0 && m && !check(work.data(), k)) { printf("VERIFY_FAIL %s %s block %d\n", name, names[m], k); exit(1); }
      }
      double t1 = now();
      if (r) ts.push_back(t1 - t0);
    }
    std::sort(ts.begin(), ts.end());
    printf("%s,%zu,%d,%llu,%s,%.3f,%.3f,%.3f\n", name, B, nblocks, (unsigned long long)seed, names[m],
           ts[ts.size() / 2] / (B * (double)nblocks) * 1e9, ts.front() / (B * (double)nblocks) * 1e9, ts.back() / (B * (double)nblocks) * 1e9);
    fflush(stdout);
  }
}
int main(int argc, char** argv) {
  uint64_t seed = argc > 1 ? strtoull(argv[1], 0, 10) : 4242;
  int nb = argc > 2 ? atoi(argv[2]) : 2000;
  printf("class,B,blocks,seed,method,median_ns_per_row,min,max\n");
  for (size_t B : {4096, 16384}) {
    run<uint64_t>("u64", B, nb * 4096 / (int)B, seed);
    run<K64V64>("kv", B, nb * 4096 / (int)B, seed);
  }
}
