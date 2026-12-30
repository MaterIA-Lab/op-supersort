// AoS-native KV sort diagnostic (agent: claude, 2026-12-23): in-place AVX-512 pivot partition of
// 16-byte {key,value} records (pair-expanded key masks), recursion to L2-sized chunks, then per chunk
// transpose to SoA in a reused buffer, x86-simd-sort keyvalue_qsort, transpose back.
#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <vector>
#include "x86simdsort-static-incl.h"

namespace kvaos {
struct Rec { uint64_t k, v; };

// partition records with key > piv to the right; returns number of left records.
static size_t partition(Rec* r, size_t n, uint64_t piv) {
  uint64_t* a = reinterpret_cast<uint64_t*>(r); size_t N = 2 * n;  // u64 words
  constexpr int U = 4; constexpr size_t W = 8 * U;
  if (N < 2 * W + 8) {
    size_t i = 0, j = n;
    while (i < j) { if (r[i].k > piv) std::swap(r[i], r[--j]); else i++; }
    return i;
  }
  const __m512i vp = _mm512_set1_epi64((long long)piv);
  auto rmask = [&](__m512i v) { __mmask8 m = _mm512_cmpgt_epu64_mask(v, vp) & 0x55; return (__mmask8)(m | (m << 1)); };
  size_t lw = 0, rw = N, lr = W, rr = N - W;
  __m512i sl[U], sr[U];
  for (int u = 0; u < U; u++) { sl[u] = _mm512_loadu_si512(a + 8 * u); sr[u] = _mm512_loadu_si512(a + N - W + 8 * u); }
  auto emit = [&](__m512i v, __mmask8 valid) {
    __mmask8 m = rmask(v) & valid, l = (~m) & valid;
    _mm512_mask_compressstoreu_epi64(a + lw, l, v); lw += __builtin_popcount(l);
    rw -= __builtin_popcount(m); _mm512_mask_compressstoreu_epi64(a + rw, m, v);
  };
  while (rr - lr >= W) {
    __m512i v[U];
    if (lr - lw <= rw - rr) { for (int u = 0; u < U; u++) v[u] = _mm512_loadu_si512(a + lr + 8 * u); lr += W; }
    else { rr -= W; for (int u = 0; u < U; u++) v[u] = _mm512_loadu_si512(a + rr + 8 * u); }
    for (int u = 0; u < U; u++) emit(v[u], 0xFF);
  }
  size_t t = rr - lr; __m512i tv[U]; __mmask8 tm[U];   // t is even (whole records)
  for (int u = 0; u < U; u++) { size_t c = t > 8 * (size_t)u ? std::min<size_t>(8, t - 8 * u) : 0; tm[u] = (__mmask8)((1u << c) - 1); tv[u] = _mm512_maskz_loadu_epi64(tm[u], a + lr + 8 * u); }
  for (int u = 0; u < U; u++) emit(tv[u], tm[u]);
  for (int u = 0; u < U; u++) { emit(sl[u], 0xFF); emit(sr[u], 0xFF); }
  return lw / 2;
}

struct Ctx { std::vector<uint64_t> k, v; };

static void leaf(Rec* r, size_t n, Ctx& c) {
  if (c.k.size() < n) { c.k.resize(n); c.v.resize(n); }
  uint64_t* K = c.k.data(); uint64_t* V = c.v.data();
  const uint64_t* a = reinterpret_cast<const uint64_t*>(r); uint64_t* w = reinterpret_cast<uint64_t*>(r);
  const __m512i ik = _mm512_setr_epi64(0, 2, 4, 6, 8, 10, 12, 14), iv = _mm512_setr_epi64(1, 3, 5, 7, 9, 11, 13, 15);
  const __m512i lo = _mm512_setr_epi64(0, 8, 1, 9, 2, 10, 3, 11), hi = _mm512_setr_epi64(4, 12, 5, 13, 6, 14, 7, 15);
  size_t i = 0;
  for (; i + 8 <= n; i += 8) { __m512i x = _mm512_loadu_si512(a + 2 * i), y = _mm512_loadu_si512(a + 2 * i + 8);
    _mm512_storeu_si512(K + i, _mm512_permutex2var_epi64(x, ik, y)); _mm512_storeu_si512(V + i, _mm512_permutex2var_epi64(x, iv, y)); }
  for (; i < n; i++) { K[i] = r[i].k; V[i] = r[i].v; }
  x86simdsortStatic::keyvalue_qsort(K, V, n);
  for (i = 0; i + 8 <= n; i += 8) { __m512i k = _mm512_loadu_si512(K + i), v = _mm512_loadu_si512(V + i);
    _mm512_storeu_si512(w + 2 * i, _mm512_permutex2var_epi64(k, lo, v)); _mm512_storeu_si512(w + 2 * i + 8, _mm512_permutex2var_epi64(k, hi, v)); }
  for (; i < n; i++) { r[i].k = K[i]; r[i].v = V[i]; }
}

static uint64_t pick_pivot(Rec* r, size_t n) {
  uint64_t s[31]; for (int i = 0; i < 31; i++) s[i] = r[(n / 31) * i + (n / 62)].k;
  std::nth_element(s, s + 15, s + 31); return s[15];
}

static void rec(Rec* r, size_t n, Ctx& c, size_t leafn, int depth) {
  while (n > leafn) {
    if (depth-- <= 0) { std::sort(r, r + n, [](const Rec& x, const Rec& y) { return x.k < y.k; }); return; }
    uint64_t p = pick_pivot(r, n);
    size_t l = partition(r, n, p);
    if (l == n) {  // all <= p: split off keys == p (they are final once the rest is sorted to their left)
      // move keys < p left
      size_t m = partition(r, n, p - 1);  // p >= 1 here unless all keys are 0
      if (p == 0 || m == 0) return;       // every key equals p
      n = m; continue;
    }
    if (l < n - l) { rec(r, l, c, leafn, depth); r += l; n -= l; }
    else { rec(r + l, n - l, c, leafn, depth); n = l; }
  }
  if (n > 1) leaf(r, n, c);
}

template <class R> void sort(R* a, size_t n, size_t leafn = 32768) {
  static_assert(sizeof(R) == 16);
  Ctx c; c.k.resize(std::min(n, leafn)); c.v.resize(std::min(n, leafn));
  rec(reinterpret_cast<Rec*>(a), n, c, leafn, 2 * 64);
}
}  // namespace kvaos
