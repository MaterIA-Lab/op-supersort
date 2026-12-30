// Lane-width descent sort for uint64 keys (agent: claude, 2026-12-23).
// Partition in place on the high bits of (key - min) with an AVX-512 compress partition
// until every subarray spans < 2^32, then repack it in place as uint32 offsets, sort those
// with 16-lane x86-simd-sort and expand back. Full-span inputs fall back to 64-bit sorting
// at the leaves (no narrowing possible).
#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include "x86simdsort-static-incl.h"

namespace lanedesc {

// Move keys whose bit `bit` of (k - mn) is 0 to the left; returns the count of such keys.
template <bool FAST = false, int U = 4>
static size_t partition_bit(uint64_t* a, size_t n, uint64_t mn, int bit) {
  const __m512i vmn = _mm512_set1_epi64((long long)mn), vb = _mm512_set1_epi64(1ll << bit);
  auto rightmask = [&](__m512i v) { return _mm512_test_epi64_mask(_mm512_sub_epi64(v, vmn), vb); };
  constexpr size_t W = 8 * U;
  if (n < 2 * W + 8) {
    size_t i = 0, j = n;
    while (i < j) { if (((a[i] - mn) >> bit) & 1) std::swap(a[i], a[--j]); else i++; }
    return i;
  }
  size_t lw = 0, rw = n, lr = W, rr = n - W;
  __m512i sl[U], sr[U];
  for (int u = 0; u < U; u++) { sl[u] = _mm512_loadu_si512(a + 8 * u); sr[u] = _mm512_loadu_si512(a + n - W + 8 * u); }
  auto emit = [&](__m512i v, __mmask8 valid) {
    __mmask8 m = rightmask(v) & valid, l = (~m) & valid;
    _mm512_mask_compressstoreu_epi64(a + lw, l, v); lw += __builtin_popcount(l);
    rw -= __builtin_popcount(m); _mm512_mask_compressstoreu_epi64(a + rw, m, v);
  };
  const __m512i iota = _mm512_setr_epi64(0, 1, 2, 3, 4, 5, 6, 7), seven = _mm512_set1_epi64(7);
  auto emit_fast = [&](__m512i v) {  // needs >= 8 free slots on both sides
    __mmask8 m = rightmask(v); int cr = __builtin_popcount(m);
    _mm512_storeu_si512(a + lw, _mm512_maskz_compress_epi64((__mmask8)~m, v)); lw += 8 - cr;
    __m512i c = _mm512_maskz_compress_epi64(m, v);
    __m512i rot = _mm512_permutexvar_epi64(_mm512_and_si512(_mm512_add_epi64(iota, _mm512_set1_epi64(cr)), seven), c);
    _mm512_storeu_si512(a + rw - 8, rot); rw -= cr;
  };
  while (rr - lr >= W) {
    __m512i v[U];
    if (lr - lw <= rw - rr) { for (int u = 0; u < U; u++) v[u] = _mm512_loadu_si512(a + lr + 8 * u); lr += W; }
    else { rr -= W; for (int u = 0; u < U; u++) v[u] = _mm512_loadu_si512(a + rr + 8 * u); }
    for (int u = 0; u < U; u++) { if (FAST) emit_fast(v[u]); else emit(v[u], 0xFF); }
  }
  // tail (< W unread) and stash: everything is loaded into registers before any write
  size_t t = rr - lr; __m512i tv[U]; __mmask8 tm[U];
  for (int u = 0; u < U; u++) { size_t c = t > 8 * (size_t)u ? std::min<size_t>(8, t - 8 * u) : 0; tm[u] = (__mmask8)((1u << c) - 1); tv[u] = _mm512_maskz_loadu_epi64(tm[u], a + lr + 8 * u); }
  for (int u = 0; u < U; u++) emit(tv[u], tm[u]);
  for (int u = 0; u < U; u++) { emit(sl[u], 0xFF); emit(sr[u], 0xFF); }
  return lw;
}

static void narrow_sort(uint64_t* a, size_t n, uint64_t base) {
  uint32_t* b = reinterpret_cast<uint32_t*>(a);
  size_t i = 0;
  const __m512i vb = _mm512_set1_epi64((long long)base);
  for (; i + 8 <= n; i += 8) {  // forward pack: writes at 4i never pass unread input at 8i
    __m512i v = _mm512_loadu_si512(a + i);
    _mm256_storeu_si256((__m256i*)(b + i), _mm512_cvtepi64_epi32(_mm512_sub_epi64(v, vb)));
  }
  for (; i < n; i++) b[i] = (uint32_t)(a[i] - base);
  x86simdsortStatic::qsort(b, n);
  size_t j = n;
  for (; j % 8; ) { j--; a[j] = base + b[j]; }   // backward expand: reads at 4j stay ahead of writes at 8j
  while (j) {
    j -= 8;
    __m256i v = _mm256_loadu_si256((const __m256i*)(b + j));
    _mm512_storeu_si512(a + j, _mm512_add_epi64(_mm512_cvtepu32_epi64(v), vb));
  }
}

// keys in a[0..n) all satisfy (k - mn) < 2^(bit+1) and share bits above `bit` with `prefix`.
static void rec(uint64_t* a, size_t n, uint64_t mn, int bit, uint64_t prefix) {
  if (n < 2) return;
  if (bit < 32) { narrow_sort(a, n, mn + prefix); return; }
  if (n <= 64) { x86simdsortStatic::qsort(a, n); return; }
  size_t l = partition_bit(a, n, mn, bit);
  rec(a, l, mn, bit - 1, prefix);
  rec(a + l, n - l, mn, bit - 1, prefix | (1ull << bit));
}

inline void sort(uint64_t* a, size_t n) {
  if (n < 2) return;
  __m512i vmin = _mm512_set1_epi64(-1), vmax = _mm512_setzero_si512();
  size_t i = 0;
  for (; i + 8 <= n; i += 8) { __m512i v = _mm512_loadu_si512(a + i); vmin = _mm512_min_epu64(vmin, v); vmax = _mm512_max_epu64(vmax, v); }
  uint64_t mn = _mm512_reduce_min_epu64(vmin), mx = _mm512_reduce_max_epu64(vmax);
  for (; i < n; i++) { mn = std::min(mn, a[i]); mx = std::max(mx, a[i]); }
  uint64_t span = mx - mn;
  if (span == 0) return;
  int top = 63 - __builtin_clzll(span);
  if (top >= 48) { x86simdsortStatic::qsort(a, n); return; }  // too wide: descent would need >16 levels
  rec(a, n, mn, top, 0);
}

}  // namespace lanedesc
