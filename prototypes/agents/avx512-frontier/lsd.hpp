// Plain LSD radix sort with 8-bit digits, one histogram pass, trivial-pass skipping.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <sys/mman.h>
#include <cstdlib>
template <class T> T* huge_alloc(size_t n){ size_t b=(n*sizeof(T)+(2u<<20)-1)&~size_t((2u<<20)-1); void*p=aligned_alloc(2u<<20,b); if(getenv("LSD_HUGE")) madvise(p,b,MADV_HUGEPAGE); return (T*)p; }
struct FreeDel { void operator()(void*p) const { free(p);} };

template <class T, class GetKey, int KB>
void lsd_generic(T* a, size_t n, GetKey key) {
  constexpr int P = KB;  // number of 8-bit digits
  std::unique_ptr<T, FreeDel> tmp(huge_alloc<T>(n));
  static thread_local size_t cnt[P][256];
  memset(cnt, 0, sizeof(cnt));
  for (size_t i = 0; i < n; i++) { auto k = key(a[i]); for (int p = 0; p < P; p++) cnt[p][(k >> (8 * p)) & 255]++; }
  T* src = a; T* dst = tmp.get();
  for (int p = 0; p < P; p++) {
    bool trivial = false;
    for (int d = 0; d < 256; d++) if (cnt[p][d] == n) { trivial = true; break; }
    if (trivial) continue;
    size_t off[256], s = 0;
    for (int d = 0; d < 256; d++) { off[d] = s; s += cnt[p][d]; }
    for (size_t i = 0; i < n; i++) { T x = src[i]; dst[off[(key(x) >> (8 * p)) & 255]++] = x; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
}

struct IdKey { template <class K> K operator()(K x) const { return x; } };
struct KKey { template <class R> uint64_t operator()(const R& x) const { return x.k; } };
template <class K> void lsd_sort(K* a, size_t n) { lsd_generic<K, IdKey, sizeof(K)>(a, n, IdKey{}); }
template <class R> void lsd_sort_kv(R* a, size_t n) { lsd_generic<R, KKey, 8>(a, n, KKey{}); }
