// AVX2 port of the lane-batched CSR row sort: one row per 32-bit lane of a
// 256-bit register (8 rows per batch), branch-free length-class queues.
// Classes: <=4 (2 rows per ymm, 16 rows per batch), <=8, <=16 (2 ymm per row).
// Rows longer than 16 use x86-simd-sort's AVX2 sort (x86simdsortStatic built
// for AVX2 targets).
// author: agent:claude-opus-5-5
#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstddef>
#include "lanesort_net.hpp"
#include "x86simdsort-static-incl.h"

namespace lanesort2 {
using lanesort::Net;

static uint32_t dummy_row[64];

static inline __attribute__((always_inline)) void transpose8(__m256i *r) {
  __m256i t[8], u[8];
  for (int i = 0; i < 8; i += 2) { t[i] = _mm256_unpacklo_epi32(r[i], r[i + 1]); t[i + 1] = _mm256_unpackhi_epi32(r[i], r[i + 1]); }
  for (int i = 0; i < 8; i += 4) {
    u[i] = _mm256_unpacklo_epi64(t[i], t[i + 2]); u[i + 1] = _mm256_unpackhi_epi64(t[i], t[i + 2]);
    u[i + 2] = _mm256_unpacklo_epi64(t[i + 1], t[i + 3]); u[i + 3] = _mm256_unpackhi_epi64(t[i + 1], t[i + 3]);
  }
  for (int i = 0; i < 4; ++i) { r[i] = _mm256_permute2x128_si256(u[i], u[i + 4], 0x20); r[i + 4] = _mm256_permute2x128_si256(u[i], u[i + 4], 0x31); }
}

template <int L>
static inline __attribute__((always_inline)) void network_keys(__m256i *v) {
#pragma GCC unroll 1024
  for (int c = 0; c < Net<L>::C; ++c) {
    const int a = Net<L>::pairs[c].first, b = Net<L>::pairs[c].second;
    __m256i lo = _mm256_min_epu32(v[a], v[b]), hi = _mm256_max_epu32(v[a], v[b]);
    v[a] = lo; v[b] = hi;
  }
}
// Key/value: unsigned compare via sign flip, blend payloads.
template <int L>
static inline __attribute__((always_inline)) void network_kv(__m256i *k, __m256i *p) {
  const __m256i S = _mm256_set1_epi32((int)0x80000000u);
#pragma GCC unroll 1024
  for (int c = 0; c < Net<L>::C; ++c) {
    const int a = Net<L>::pairs[c].first, b = Net<L>::pairs[c].second;
    __m256i gt = _mm256_cmpgt_epi32(_mm256_xor_si256(k[a], S), _mm256_xor_si256(k[b], S));
    __m256i lo = _mm256_min_epu32(k[a], k[b]), hi = _mm256_max_epu32(k[a], k[b]);
    __m256i pa = _mm256_blendv_epi8(p[a], p[b], gt), pb = _mm256_blendv_epi8(p[b], p[a], gt);
    k[a] = lo; k[b] = hi; p[a] = pa; p[b] = pb;
  }
}

// Lane mask for `n` elements starting at lane `off` (n + off <= 8).
static inline __m256i lane_mask(uint32_t n, int off) {
  const __m256i idx = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
  __m256i lo = _mm256_set1_epi32(off - 1), hi = _mm256_set1_epi32(off + (int)n);
  return _mm256_and_si256(_mm256_cmpgt_epi32(idx, lo), _mm256_cmpgt_epi32(hi, idx));
}
static inline __m256i load_pad(const uint32_t *p, __m256i m, __m256i acc) {
  __m256i x = _mm256_maskload_epi32((const int *)p, m);
  return _mm256_blendv_epi8(acc, x, m);
}

template <int L> constexpr int batch_rows() { return L <= 8 ? 64 / L : 8; }

// R = rows per register (8/L for L<=8); for L=16 two registers per row.
template <bool KV, int L>
static inline void batch(uint32_t *const *PK, uint32_t *const *PV, const uint32_t *N) {
  const __m256i MAX = _mm256_set1_epi32(-1);
  if constexpr (L <= 8) {
    constexpr int R = 8 / L;
    __m256i k[8], v[8];
    for (int i = 0; i < 8; ++i) {
      __m256i a = MAX, b = MAX;
      for (int q = 0; q < R; ++q) {
        int row = i * R + q; __m256i m = lane_mask(N[row], q * L);
        a = load_pad(PK[row] - q * L, m, a);
        if constexpr (KV) b = load_pad(PV[row] - q * L, m, b);
      }
      k[i] = a; if constexpr (KV) v[i] = b;
    }
    transpose8(k); if constexpr (KV) transpose8(v);
    for (int g = 0; g < R; ++g) { if constexpr (KV) network_kv<L>(k + g * L, v + g * L); else network_keys<L>(k + g * L); }
    transpose8(k); if constexpr (KV) transpose8(v);
    for (int i = 0; i < 8; ++i)
      for (int q = 0; q < R; ++q) {
        int row = i * R + q; __m256i m = lane_mask(N[row], q * L);
        _mm256_maskstore_epi32((int *)(PK[row] - q * L), m, k[i]);
        if constexpr (KV) _mm256_maskstore_epi32((int *)(PV[row] - q * L), m, v[i]);
      }
  } else {
    static_assert(L == 16);
    __m256i k[16], v[16];
    for (int h = 0; h < 2; ++h) {
      __m256i a[8], b[8];
      for (int i = 0; i < 8; ++i) {
        uint32_t n = N[i]; uint32_t c = h ? (n > 8 ? n - 8 : 0) : (n < 8 ? n : 8);
        __m256i m = lane_mask(c, 0);
        a[i] = load_pad(PK[i] + 8 * h, m, MAX);
        if constexpr (KV) b[i] = load_pad(PV[i] + 8 * h, m, MAX);
      }
      transpose8(a); if constexpr (KV) transpose8(b);
      for (int i = 0; i < 8; ++i) { k[8 * h + i] = a[i]; if constexpr (KV) v[8 * h + i] = b[i]; }
    }
    if constexpr (KV) network_kv<16>(k, v); else network_keys<16>(k);
    for (int h = 0; h < 2; ++h) {
      __m256i a[8], b[8];
      for (int i = 0; i < 8; ++i) { a[i] = k[8 * h + i]; if constexpr (KV) b[i] = v[8 * h + i]; }
      transpose8(a); if constexpr (KV) transpose8(b);
      for (int i = 0; i < 8; ++i) {
        uint32_t n = N[i]; uint32_t c = h ? (n > 8 ? n - 8 : 0) : (n < 8 ? n : 8);
        __m256i m = lane_mask(c, 0);
        _mm256_maskstore_epi32((int *)(PK[i] + 8 * h), m, a[i]);
        if constexpr (KV) _mm256_maskstore_epi32((int *)(PV[i] + 8 * h), m, b[i]);
      }
    }
  }
}

template <bool KV>
struct Dispatch {
  static constexpr int NC = 5, CAP = 64;  // 0 skip, 1 <=4, 2 <=8, 3 <=16, 4 long
  uint32_t *PK[NC][CAP]; uint32_t *PV[NC][CAP]; uint32_t N[NC][CAP]; int cnt[NC] = {0}; int bsz[NC]; uint8_t tbl[17];
  Dispatch() {
    for (int n = 0; n <= 16; ++n) tbl[n] = n <= 1 ? 0 : n <= 4 ? 1 : n <= 8 ? 2 : 3;
    bsz[0] = CAP; bsz[1] = batch_rows<4>(); bsz[2] = batch_rows<8>(); bsz[3] = batch_rows<16>(); bsz[4] = CAP;
  }
  void run(int c) {
    if (c == 0) return;
    if (c == 4) {
      for (int i = 0; i < cnt[c]; ++i) {
        if constexpr (KV) x86simdsortStatic::keyvalue_qsort(PK[c][i], PV[c][i], (size_t)N[c][i]);
        else x86simdsortStatic::qsort(PK[c][i], (size_t)N[c][i]);
      }
      return;
    }
    for (int i = cnt[c]; i < bsz[c]; ++i) { PK[c][i] = PV[c][i] = dummy_row + 32; N[c][i] = 0; }
    switch (c) { case 1: batch<KV, 4>(PK[c], PV[c], N[c]); break; case 2: batch<KV, 8>(PK[c], PV[c], N[c]); break; case 3: batch<KV, 16>(PK[c], PV[c], N[c]); break; }
  }
  inline void push(uint32_t *k, uint32_t *v, size_t n) {
    int c = n <= 16 ? tbl[n] : 4; int i = cnt[c];
    PK[c][i] = k; if constexpr (KV) PV[c][i] = v; N[c][i] = (uint32_t)n;
    if (__builtin_expect(++i == bsz[c], 0)) { cnt[c] = i; run(c); i = 0; }
    cnt[c] = i;
  }
  void finish() { for (int c = 1; c < NC; ++c) if (cnt[c]) { run(c); cnt[c] = 0; } }
};

template <typename IdxT>
void sort_csr_keys(const IdxT *row_ptr, size_t nrows, uint32_t *cols) {
  static thread_local Dispatch<false> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, nullptr, row_ptr[r + 1] - b); }
  d.finish();
}
template <typename IdxT>
void sort_csr_kv(const IdxT *row_ptr, size_t nrows, uint32_t *cols, uint32_t *vals) {
  static thread_local Dispatch<true> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, vals + b, row_ptr[r + 1] - b); }
  d.finish();
}

}  // namespace lanesort2
