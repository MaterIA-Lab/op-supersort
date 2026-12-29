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
