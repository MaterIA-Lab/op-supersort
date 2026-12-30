// 64-bit keys (e.g. packed (distance << 32 | id)): 8 rows per zmm, 8x8 transposes.
// author: agent:claude-opus-5-5
#pragma once
#include "lane_sort.h"

namespace lanesort {

static inline __attribute__((always_inline)) void transpose8x64(__m512i r[8]) {
  __m512i t[8];
  for (int i = 0; i < 8; i += 2) {
    t[i] = _mm512_unpacklo_epi64(r[i], r[i + 1]);
    t[i + 1] = _mm512_unpackhi_epi64(r[i], r[i + 1]);
  }
  __m512i u[8];
  for (int i = 0; i < 8; i += 4)
    for (int k = 0; k < 2; k++) {
      u[i + k] = _mm512_shuffle_i64x2(t[i + k], t[i + 2 + k], 0x88);
      u[i + 2 + k] = _mm512_shuffle_i64x2(t[i + k], t[i + 2 + k], 0xdd);
    }
  for (int k = 0; k < 4; k++) {
    r[k] = _mm512_shuffle_i64x2(u[k], u[4 + k], 0x88);
    r[4 + k] = _mm512_shuffle_i64x2(u[k], u[4 + k], 0xdd);
  }
}

#define LS_CE64(i, j)                            \
  {                                              \
    __m512i a_ = v[i], b_ = v[j];                \
    v[i] = _mm512_min_epu64(a_, b_);             \
    v[j] = _mm512_max_epu64(a_, b_);             \
  }

// 8 rows of N uint64 keys (N = 8, 16, 32).  Prefetch slots: N lines of next group.
template <int N>
static inline __attribute__((always_inline)) void sort8_rows64(uint64_t* p, const char* next) {
  constexpr int B = N / 8;
  __m512i v[N];
  for (int b = 0; b < B; b++) {
    __m512i r[8];
    for (int s = 0; s < 8; s++) r[s] = _mm512_loadu_si512(p + (size_t)s * N + b * 8);
    transpose8x64(r);
    for (int e = 0; e < 8; e++) v[b * 8 + e] = r[e];
  }
#define LS_PF(k) if (next) pf(next + 64 * (k));
  if constexpr (N == 8) { NET_8(LS_CE64) for (int k = 0; k < 8; k++) LS_PF(k) }
  else if constexpr (N == 16) { NET_16_PF(LS_CE64, LS_PF) }
  else { NET_32_PF(LS_CE64, LS_PF) }
#undef LS_PF
  for (int b = 0; b < B; b++) {
    __m512i r[8];
    for (int e = 0; e < 8; e++) r[e] = v[b * 8 + e];
    transpose8x64(r);
    for (int s = 0; s < 8; s++) _mm512_storeu_si512(p + (size_t)s * N + b * 8, r[s]);
  }
}

template <int N, class Tail>
void sort_fixed64_ipf(uint64_t* a, size_t nseg, Tail tail) {
  size_t g = nseg / 8;
  constexpr size_t GB = 8 * N;  // elements per group = N cache lines
  size_t i = 0;
  for (; i + 1 < g; i++) sort8_rows64<N>(a + i * GB, (const char*)(a + (i + 1) * GB));
  for (; i < g; i++) sort8_rows64<N>(a + i * GB, nullptr);
  for (size_t s = g * 8; s < nseg; s++) tail(a + s * N, (size_t)N);
}

}  // namespace lanesort

namespace lanesort {
// Key-value rows in separate arrays (uint32 keys, uint32 values): pack each
// (key, value) into one 64-bit lane inside the load step (unpack lo/hi), sort
// 8 rows with the 64-bit vertical network, and split keys and values again in
// the store step. Rows end ordered by (key, value). author: agent:claude-opus-5-5
template <int N>  // N = 16 or 32 keys per row
static inline __attribute__((always_inline)) void sort8_kv(uint32_t* K, uint32_t* V, const char* nk, const char* nv) {
  constexpr int C = N / 8;  // packed vectors per row
  __m512i v[N];
  for (int c2 = 0; c2 < C / 2; c2++) {
    __m512i lo[8], hi[8];
    for (int s = 0; s < 8; s++) {
      __m512i k = _mm512_loadu_si512(K + (size_t)s * N + c2 * 16);
      __m512i x = _mm512_loadu_si512(V + (size_t)s * N + c2 * 16);
      lo[s] = _mm512_unpacklo_epi32(x, k);  // value in low half, key in high half
      hi[s] = _mm512_unpackhi_epi32(x, k);
    }
    transpose8x64(lo); transpose8x64(hi);
    for (int e = 0; e < 8; e++) { v[(2 * c2) * 8 + e] = lo[e]; v[(2 * c2 + 1) * 8 + e] = hi[e]; }
  }
#define LS_PF(k) if (nk) { pf(nk + 64 * ((k) >> 1)); pf(nv + 64 * ((k) >> 1)); }
  if constexpr (N == 16) { NET_16_PF(LS_CE64, LS_PF) }
  else { NET_32_PF(LS_CE64, LS_PF) }
#undef LS_PF
  const __m512i iodd = _mm512_setr_epi32(1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31);
  const __m512i ievn = _mm512_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30);
  for (int c2 = 0; c2 < C / 2; c2++) {
    __m512i a[8], b[8];
    for (int e = 0; e < 8; e++) { a[e] = v[(2 * c2) * 8 + e]; b[e] = v[(2 * c2 + 1) * 8 + e]; }
    transpose8x64(a); transpose8x64(b);
    for (int s = 0; s < 8; s++) {
      _mm512_storeu_si512(K + (size_t)s * N + c2 * 16, _mm512_permutex2var_epi32(a[s], iodd, b[s]));
      _mm512_storeu_si512(V + (size_t)s * N + c2 * 16, _mm512_permutex2var_epi32(a[s], ievn, b[s]));
    }
  }
}
template <int N, class Tail>
void sort_kv_fixed(uint32_t* K, uint32_t* V, size_t nrows, Tail tail) {
  size_t g = nrows / 8; constexpr size_t GB = 8 * N;
  size_t i = 0;
  for (; i + 1 < g; i++) sort8_kv<N>(K + i * GB, V + i * GB, (const char*)(K + (i + 1) * GB), (const char*)(V + (i + 1) * GB));
  for (; i < g; i++) sort8_kv<N>(K + i * GB, V + i * GB, nullptr, nullptr);
  for (size_t r = g * 8; r < nrows; r++) tail(K + r * N, V + r * N, (size_t)N);
}
}  // namespace lanesort
