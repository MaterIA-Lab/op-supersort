// Batched sorting of many equal-length uint32 segments across AVX-512 lanes.
// Each of the 16 lanes of a zmm register holds one segment; a sorting network
// is applied "vertically" (min/max between registers, no intra-register
// shuffles), and 16x16 transposes convert between the row-major CSR layout
// and the lane layout.  author: agent:claude-opus-5-5
#pragma once
#include <immintrin.h>
#include <cstddef>
#include <cstdint>
#include "networks.h"

namespace lanesort {
inline int g_pf_hint = 0;  // 0: T0 (L1), 1: T1 (L2), 2: T2
static inline __attribute__((always_inline)) void pf(const char* q) {
  if (g_pf_hint == 0) _mm_prefetch(q, _MM_HINT_T0);
  else if (g_pf_hint == 1) _mm_prefetch(q, _MM_HINT_T1);
  else _mm_prefetch(q, _MM_HINT_T2);
}

static inline __attribute__((always_inline)) void transpose16(__m512i r[16]) {
  __m512i t[16];
  for (int i = 0; i < 16; i += 2) {
    t[i] = _mm512_unpacklo_epi32(r[i], r[i + 1]);
    t[i + 1] = _mm512_unpackhi_epi32(r[i], r[i + 1]);
  }
  for (int i = 0; i < 16; i += 4) {
    r[i] = _mm512_unpacklo_epi64(t[i], t[i + 2]);
    r[i + 1] = _mm512_unpackhi_epi64(t[i], t[i + 2]);
    r[i + 2] = _mm512_unpacklo_epi64(t[i + 1], t[i + 3]);
    r[i + 3] = _mm512_unpackhi_epi64(t[i + 1], t[i + 3]);
  }
  // now each 128-bit lane k of r[i] holds a 4x4 block; shuffle 128-bit lanes
  for (int i = 0; i < 4; i++) {
    t[i] = _mm512_shuffle_i32x4(r[i], r[i + 4], 0x88);      // lanes 0,2 of a ; 0,2 of b
    t[i + 4] = _mm512_shuffle_i32x4(r[i], r[i + 4], 0xdd);  // lanes 1,3
    t[i + 8] = _mm512_shuffle_i32x4(r[i + 8], r[i + 12], 0x88);
    t[i + 12] = _mm512_shuffle_i32x4(r[i + 8], r[i + 12], 0xdd);
  }
  for (int i = 0; i < 4; i++) {
    r[i] = _mm512_shuffle_i32x4(t[i], t[i + 8], 0x88);
    r[i + 8] = _mm512_shuffle_i32x4(t[i], t[i + 8], 0xdd);
    r[i + 4] = _mm512_shuffle_i32x4(t[i + 4], t[i + 12], 0x88);
    r[i + 12] = _mm512_shuffle_i32x4(t[i + 4], t[i + 12], 0xdd);
  }
}

#define LS_CE(i, j)                              \
  {                                              \
    __m512i a_ = v[i], b_ = v[j];                \
    v[i] = _mm512_min_epu32(a_, b_);             \
    v[j] = _mm512_max_epu32(a_, b_);             \
  }

// Sort 16 consecutive segments of length N (N = 16, 32 or 64) starting at p.
template <int N>
static inline __attribute__((always_inline)) void sort16_segments(uint32_t* p) {
  constexpr int B = N / 16;  // 16x16 blocks per segment
  __m512i v[N];
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int s = 0; s < 16; s++)
      r[s] = _mm512_loadu_si512(p + (size_t)s * N + b * 16);
    transpose16(r);
    for (int e = 0; e < 16; e++) v[b * 16 + e] = r[e];
  }
  if constexpr (N == 16) { NET_16(LS_CE) }
  else if constexpr (N == 32) { NET_32(LS_CE) }
  else { NET_64(LS_CE) }
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++)
      _mm512_storeu_si512(p + (size_t)s * N + b * 16, r[s]);
  }
}

// Bitonic merge of a bitonic 32-vector sequence held in v[0..31].
static inline __attribute__((always_inline)) void bitonic_merge32(__m512i v[32]) {
  for (int d = 16; d >= 1; d >>= 1)
    for (int i = 0; i < 32; i++)
      if ((i & d) == 0) LS_CE(i, i + d)
}

// n = 64 without register spills inside the networks: sort each 32-element
// half of the 16 segments vertically in registers, apply the bitonic
// half-cleaner against the first half kept in an L1 scratch, then finish each
// 32-element bitonic half in registers and transpose it straight to memory.
static inline __attribute__((always_inline)) void sort16_segments64(uint32_t* p) {
  constexpr int N = 64;
  alignas(64) __m512i S[32];
  __m512i v[32];
  for (int h = 0; h < 2; h++) {
    for (int b = 0; b < 2; b++) {
      __m512i r[16];
      for (int s = 0; s < 16; s++)
        r[s] = _mm512_loadu_si512(p + (size_t)s * N + (h * 2 + b) * 16);
      transpose16(r);
      for (int e = 0; e < 16; e++) v[b * 16 + e] = r[e];
    }
    NET_32(LS_CE)
    if (h == 0)
      for (int i = 0; i < 32; i++) S[i] = v[i];
  }
  // half-cleaner: first half ascending S[0..31], second half ascending v[0..31]
  for (int i = 0; i < 32; i++) {
    __m512i a = S[i], b = v[31 - i];
    S[i] = _mm512_min_epu32(a, b);
    v[31 - i] = _mm512_max_epu32(a, b);
  }
  // upper half: v[31-i] = max(S_i, v_{31-i}); as indexed 0..31 it is bitonic
  bitonic_merge32(v);
  for (int b = 0; b < 2; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++)
      _mm512_storeu_si512(p + (size_t)s * N + (2 + b) * 16, r[s]);
  }
  for (int i = 0; i < 32; i++) v[i] = S[i];
  bitonic_merge32(v);
  for (int b = 0; b < 2; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++)
      _mm512_storeu_si512(p + (size_t)s * N + b * 16, r[s]);
  }
}

template <class Tail>
void sort_fixed64_v2_pf(uint32_t* a, size_t nseg, Tail tail, size_t pf_bytes) {
  size_t g = nseg / 16;
  constexpr size_t GB = 16 * 64;
  size_t PFD = (pf_bytes + GB * 4 - 1) / (GB * 4);
  for (size_t i = 0; i < g; i++) {
    if (i + PFD < g) {
      const char* q = (const char*)(a + (i + PFD) * GB);
      for (size_t o = 0; o < GB * 4; o += 64) lanesort::pf(q + o);
    }
    sort16_segments64(a + i * GB);
  }
  for (size_t s = g * 16; s < nseg; s++) tail(a + s * 64, (size_t)64);
}

// Like sort16_segments, but the prefetches for the group at `next` (or null)
// are spread evenly through the comparator network.
template <int N>
static inline __attribute__((always_inline)) void sort16_segments_ipf(uint32_t* p, const char* next) {
  constexpr int B = N / 16;
  __m512i v[N];
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int s = 0; s < 16; s++)
      r[s] = _mm512_loadu_si512(p + (size_t)s * N + b * 16);
    transpose16(r);
    for (int e = 0; e < 16; e++) v[b * 16 + e] = r[e];
  }
#define LS_PF(k) pf(next + 64 * (k));
  if constexpr (N == 16) { NET_16_PF(LS_CE, LS_PF) }
  else if constexpr (N == 32) { NET_32_PF(LS_CE, LS_PF) }
  else { NET_64_PF(LS_CE, LS_PF) }
#undef LS_PF
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++)
      _mm512_storeu_si512(p + (size_t)s * N + b * 16, r[s]);
  }
}

template <int N, class Tail>
void sort_fixed_ipf(uint32_t* a, size_t nseg, Tail tail, size_t pf_bytes) {
  size_t g = nseg / 16;
  constexpr size_t GB = 16 * N;
  size_t PFD = (pf_bytes + GB * 4 - 1) / (GB * 4);
  if (PFD == 0) PFD = 1;
  size_t i = 0;
  for (; i + PFD < g; i++) sort16_segments_ipf<N>(a + i * GB, (const char*)(a + (i + PFD) * GB));
  for (; i < g; i++) sort16_segments<N>(a + i * GB);
  for (size_t s = g * 16; s < nseg; s++) tail(a + s * N, (size_t)N);
}

// Sort `nseg` consecutive segments of length N; leftover segments use `tail`.
template <int N, class Tail>
void sort_fixed(uint32_t* a, size_t nseg, Tail tail) {
  size_t g = nseg / 16;
  for (size_t i = 0; i < g; i++) sort16_segments<N>(a + i * 16 * N);
  for (size_t s = g * 16; s < nseg; s++) tail(a + s * N, (size_t)N);
}

// Same, with software prefetch of the group PFD groups ahead (RFO-free read prefetch).
template <int N, class Tail>
void sort_fixed_pf(uint32_t* a, size_t nseg, Tail tail, size_t pf_bytes) {
  size_t g = nseg / 16;
  constexpr size_t GB = 16 * N;  // elements per group
  size_t PFD = (pf_bytes + GB * 4 - 1) / (GB * 4);
  for (size_t i = 0; i < g; i++) {
    if (i + PFD < g) {
      const char* q = (const char*)(a + (i + PFD) * GB);
      for (size_t o = 0; o < GB * 4; o += 64) lanesort::pf(q + o);
    }
    sort16_segments<N>(a + i * GB);
  }
  for (size_t s = g * 16; s < nseg; s++) tail(a + s * N, (size_t)N);
}

}  // namespace lanesort
