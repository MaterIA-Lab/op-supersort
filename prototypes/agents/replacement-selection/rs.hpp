// Replacement selection for bounded-disorder inputs, as a reference for the carry-window sort.
// Protocol: runs/2026-12-30-replacement-selection/protocol.md
// Algorithm: a window of W keys in a min-heap; each new key replaces the emitted minimum
// (Knuth TAOCP vol. 3, 5.4.1; used for logs with bounded disorder by Chandramouli and
// Goldstein, SIGMOD 2014). Keys that arrive after a larger key was already emitted go to an
// exception list, which is sorted and merged at the end, so every input is sorted correctly.
// author: agent:claude-opus-5-5
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rs {

// D-ary min-heap sift-down of value v from the root of h[0, m).
template <int D, class T>
static inline void sift_down_root(T* h, size_t m, T v) {
  size_t i = 0;
  for (;;) {
    size_t c = D * i + 1;
    if (c >= m) break;
    size_t best = c;
    T bv = h[c];
    size_t end = std::min(c + D, m);
    for (size_t j = c + 1; j < end; j++)
      if (h[j] < bv) { bv = h[j]; best = j; }
    if (!(bv < v)) break;
    h[i] = bv;
    i = best;
  }
  h[i] = v;
}


// Branchless replace-top (Floyd's bottom-up variant): move the hole from the root to a leaf
// along the smallest children, chosen without branches, then sift v up from that leaf.
// h must have readable slack after m (callers allocate D extra slots).
template <int D, class T>
static inline void replace_top_bu(T* h, size_t m, T v) {
  size_t i = 0;
  for (;;) {
    size_t c = D * i + 1;
    if (c >= m) break;
    size_t best = c;
    T bv = h[c];
    for (int j = 1; j < D; j++) {
      size_t cj = c + j;
      T x = h[cj];
      bool take = (cj < m) & (x < bv);
      bv = take ? x : bv;
      best = take ? cj : best;
    }
    h[i] = bv;
    i = best;
  }
  while (i > 0) {
    size_t p = (i - 1) / D;
    if (!(v < h[p])) break;
    h[i] = h[p];
    i = p;
  }
  h[i] = v;
}

template <int D, class T>
static inline void heapify(T* h, size_t m) {
  if (m < 2) return;
  for (size_t k = (m - 2) / D + 1; k-- > 0;) {
    T v = h[k];
    size_t i = k;
    for (;;) {
      size_t c = D * i + 1;
      if (c >= m) break;
      size_t best = c;
      T bv = h[c];
      size_t end = std::min(c + D, m);
      for (size_t j = c + 1; j < end; j++)
        if (h[j] < bv) { bv = h[j]; best = j; }
      if (!(bv < v)) break;
      h[i] = bv;
      i = best;
    }
    h[i] = v;
  }
}

// Sorts a[0, n) in place. heap must hold W keys; exc is reused between calls.
// SortF sorts the exception list (vqsort in the harness).
template <int D, class T, class SortF, bool BU = false>
static void sort(T* a, size_t n, size_t W, T* heap, std::vector<T>& exc, SortF sortf) {
  exc.clear();
  if (n <= W) { sortf(a, n); return; }
  std::copy(a, a + W, heap);
  heapify<D>(heap, W);
  size_t wr = 0;
  bool emitted = false;
  T last = 0;
  for (size_t i = W; i < n; i++) {
    T x = a[i];
    T t = heap[0];
    if (!(x < t)) {
      a[wr++] = t; last = t; emitted = true;
      if constexpr (BU) replace_top_bu<D>(heap, W, x); else sift_down_root<D>(heap, W, x);
    } else if (!emitted || !(x < last)) {
      a[wr++] = x; last = x; emitted = true;
    } else {
      exc.push_back(x);
    }
  }
  // Drain the heap in order.
  size_t m = W;
  while (m > 0) {
    T t = heap[0];
    a[wr++] = t;
    m--;
    if (m) sift_down_root<D>(heap, m, heap[m]);
  }
  if (exc.empty()) return;
  // a[0, wr) is sorted; merge the sorted exceptions backwards into the free tail a[wr, n).
  sortf(exc.data(), exc.size());
  size_t ia = wr, ie = exc.size(), k = n;
  while (ie > 0) {
    if (ia > 0 && exc[ie - 1] < a[ia - 1]) a[--k] = a[--ia];
    else a[--k] = exc[--ie];
  }
}

}  // namespace rs
