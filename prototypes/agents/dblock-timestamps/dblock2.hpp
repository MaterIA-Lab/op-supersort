// Idea 23b: fused block sort + boundary repair with an exception list.
// Blocks are sorted and repaired one at a time (the block is still cache-hot).
// Keys that would travel more than `limit` positions are moved to an exception
// list instead of forcing a full fallback; the exceptions are sorted at the end
// and merged backwards into the array in place. If the exceptions exceed
// n / exc_div, the array is restored to a permutation of the input and sorted
// with the base sorter, so every input remains correct.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

struct DBlock2Stats { size_t merged = 0, early = 0, late = 0; bool fellback = false; size_t fallback_at = 0; };

template <class T, class SortF>
static void dblock2_sort(T* a, size_t n, size_t B, size_t limit, size_t exc_div, SortF sortf, T* buf,
                         std::vector<T>& exc, DBlock2Stats* st = nullptr) {
  exc.clear();
  const size_t exc_cap = n / exc_div;
  size_t w = std::min(B, n);
  sortf(a, w);
  auto fallback = [&](size_t gap) {
    // a[0..gap) holds kept keys, then exactly exc.size() moved-from slots, then the
    // untouched tail. Put the exceptions into the gap and sort everything.
    if (st) { st->fellback = true; st->fallback_at = gap; }
    std::copy(exc.begin(), exc.end(), a + gap);
    exc.clear();
    sortf(a, n);
  };
  for (size_t s = w; s < n; s += B) {
    size_t len = std::min(B, n - s);
    if (w != s) memmove(a + w, a + s, len * sizeof(T));
    size_t mid = w, end = w + len;
    sortf(a + mid, len);
    // Early outliers: tail of the prefix larger than every key of the new block.
    // Robust bound: the block's own early outliers sit at its top, so compare with
    // the key len/32 positions below the block maximum.
    const T bmax = a[end - 1 - len / 32];
    if (a[mid - 1] > bmax) {
      size_t k = mid;
      while (k > 0 && a[k - 1] > bmax && mid - k <= limit) k--;
      if (mid - k > limit) {  // too many to move this way
        fallback(end);
        return;
      }
      for (size_t t = k; t < mid; t++) exc.push_back(a[t]);
      if (st) st->early += mid - k;
      memmove(a + k, a + mid, len * sizeof(T));
      mid = k; end = k + len;
    }
    // Late outliers: keys of the block that would travel more than `limit` positions left.
    if (mid > limit) {
      T thr = a[mid - limit];
      size_t c = std::lower_bound(a + mid, a + end, thr) - (a + mid);
      if (c) {
        for (size_t t = 0; t < c; t++) exc.push_back(a[mid + t]);
        memmove(a + mid, a + mid + c, (len - c) * sizeof(T));
        end -= c;
        if (st) st->late += c;
      }
    }
    if (exc.size() > exc_cap) { fallback(end); return; }
    w = end;
    if (end == mid) continue;
    T first = a[mid], pmax = a[mid - 1];
    if (!(first < pmax)) continue;
    size_t lo = std::upper_bound(a + (mid > limit ? mid - limit : 0), a + mid, first) - a;
    size_t hi = std::lower_bound(a + mid, a + end, pmax) - a;
    size_t left = mid - lo;
    memcpy(buf, a + lo, left * sizeof(T));
    size_t i = 0, j = mid, k = lo;
    while (i < left && j < hi) {
      T x = buf[i], y = a[j];
      bool takey = y < x;
      a[k++] = takey ? y : x;
      i += !takey; j += takey;
    }
    while (i < left) a[k++] = buf[i++];
    if (st) st->merged += left + (hi - mid);
  }
  if (exc.empty()) return;
  // Merge exceptions back: a[0..w) sorted, exc sorted, w + exc.size() == n.
  sortf(exc.data(), exc.size());
  size_t i = w, j = exc.size(), k = n;
  while (j > 0 && i > 0) {
    T x = a[i - 1], y = exc[j - 1];
    bool takex = y < x;
    a[--k] = takex ? x : y;
    i -= takex; j -= !takex;
  }
  while (j > 0) a[--k] = exc[--j];
}
