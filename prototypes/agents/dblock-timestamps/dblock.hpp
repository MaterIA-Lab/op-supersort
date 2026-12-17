// Displacement-bounded block sort (candidate, idea 18).
// 1. Sort fixed blocks of B keys in place with an AVX-512 sorter (cache resident).
// 2. Left-to-right boundary repair: keep a[0..end_i) sorted; merge the part of the
//    sorted prefix greater than first(block i+1) with the part of block i+1 smaller
//    than the prefix maximum. Cost is proportional to the local disorder.
// 3. If any repair window exceeds `limit` elements, give up and sort the whole
//    array with the base sorter (correct for every input).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

struct DBlockStats { size_t merged = 0; size_t repairs = 0; bool fellback = false; };

template <class T, class SortF>
static void dblock_sort(T* a, size_t n, size_t B, size_t limit, SortF sortf, T* buf, DBlockStats* st = nullptr) {
  for (size_t s = 0; s < n; s += B) sortf(a + s, std::min(B, n - s));
  for (size_t mid = B; mid < n; mid += B) {
    size_t end = std::min(mid + B, n);
    T first = a[mid];
    T pmax = a[mid - 1];
    if (!(first < pmax)) continue;  // already ordered at this boundary
    // lo = upper_bound(a[0..mid), first): gallop backwards from mid.
    size_t step = 1, hi_i = mid, lo_i;
    while (true) {
      if (step > mid) { lo_i = 0; break; }
      if (!(first < a[mid - step])) { lo_i = mid - step + 1; break; }
      hi_i = mid - step;
      step <<= 1;
      if (step > limit * 2) { lo_i = 0; break; }
    }
    size_t lo = std::upper_bound(a + lo_i, a + hi_i, first) - a;
    // hi = lower_bound(a[mid..end), pmax)
    size_t hi = std::lower_bound(a + mid, a + end, pmax) - a;
    size_t left = mid - lo, right = hi - mid;
    if (left + right > limit) {
      if (st) st->fellback = true;
      sortf(a, n);
      return;
    }
    // merge a[lo..mid) (copied to buf) with a[mid..hi) into a[lo..hi)
    memcpy(buf, a + lo, left * sizeof(T));
    size_t i = 0, j = mid, k = lo;
    while (i < left && j < hi) {
      T x = buf[i], y = a[j];
      bool takey = y < x;
      a[k++] = takey ? y : x;
      i += !takey; j += takey;
    }
    while (i < left) a[k++] = buf[i++];
    if (st) { st->merged += left + right; st->repairs++; }
  }
}
