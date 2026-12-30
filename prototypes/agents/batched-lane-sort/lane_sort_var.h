// Variable-length rows (CSR): bin rows by padded length class 16/32/64,
// sort 16 rows of one class at once with vertical networks; rows are loaded
// with masked loads (pad = UINT32_MAX) so they may start anywhere.
// author: agent:claude-opus-5-5
#pragma once
#include <vector>
#include "lane_sort.h"

namespace lanesort {

template <int N>
static inline __attribute__((always_inline)) void sort16_rows(uint32_t* const* ptr, const uint32_t* len,
                                                              uint32_t* const* nptr) {
  constexpr int B = N / 16;
  const __m512i inf = _mm512_set1_epi32(-1);
  __m512i v[N];
  __mmask16 mk[16][B];
  for (int s = 0; s < 16; s++)
    for (int b = 0; b < B; b++) {
      int rem = (int)len[s] - b * 16;
      mk[s][b] = rem >= 16 ? (__mmask16)0xffff : rem <= 0 ? (__mmask16)0 : (__mmask16)((1u << rem) - 1);
    }
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int s = 0; s < 16; s++) r[s] = _mm512_mask_loadu_epi32(inf, mk[s][b], ptr[s] + b * 16);
    transpose16(r);
    for (int e = 0; e < 16; e++) v[b * 16 + e] = r[e];
  }
#define LS_PF(k) pf((const char*)(nptr[(k) & 15] + ((k) >> 4) * 16));
  if constexpr (N == 16) { NET_16_PF(LS_CE, LS_PF) }
  else if constexpr (N == 32) { NET_32_PF(LS_CE, LS_PF) }
  else { NET_64_PF(LS_CE, LS_PF) }
#undef LS_PF
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++) _mm512_mask_storeu_epi32(ptr[s] + b * 16, mk[s][b], r[s]);
  }
}

// Rows of length <= K (K in 8..64, multiple of 8) with a truncated network.
template <int K>
static inline __attribute__((always_inline)) void sort16_rows_t(uint32_t* const* ptr, const uint32_t* len,
                                                                uint32_t* const* nptr) {
  constexpr int B = (K + 15) / 16;
  const __m512i inf = _mm512_set1_epi32(-1);
  __m512i v[B * 16];
  __mmask16 mk[16][B];
  for (int s = 0; s < 16; s++)
    for (int b = 0; b < B; b++) {
      int rem = (int)len[s] - b * 16;
      mk[s][b] = rem >= 16 ? (__mmask16)0xffff : rem <= 0 ? (__mmask16)0 : (__mmask16)((1u << rem) - 1);
    }
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int s = 0; s < 16; s++) r[s] = _mm512_mask_loadu_epi32(inf, mk[s][b], ptr[s] + b * 16);
    transpose16(r);
    for (int e = 0; e < 16; e++) v[b * 16 + e] = r[e];
  }
#define LS_PF(k) pf((const char*)(nptr[(k) & 15] + ((k) >> 4) * 16));
  if constexpr (K == 8) { NETT_8_PF(LS_CE, LS_PF) }
  else if constexpr (K == 16) { NETT_16_PF(LS_CE, LS_PF) }
  else if constexpr (K == 24) { NETT_24_PF(LS_CE, LS_PF) }
  else if constexpr (K == 32) { NETT_32_PF(LS_CE, LS_PF) }
  else if constexpr (K == 40) { NETT_40_PF(LS_CE, LS_PF) }
  else if constexpr (K == 48) { NETT_48_PF(LS_CE, LS_PF) }
  else if constexpr (K == 56) { NETT_56_PF(LS_CE, LS_PF) }
  else { NETT_64_PF(LS_CE, LS_PF) }
#undef LS_PF
  for (int b = 0; b < B; b++) {
    __m512i r[16];
    for (int e = 0; e < 16; e++) r[e] = v[b * 16 + e];
    transpose16(r);
    for (int s = 0; s < 16; s++) _mm512_mask_storeu_epi32(ptr[s] + b * 16, mk[s][b], r[s]);
  }
}

// Memory-order driver with 8 classes of width 8, 16, ..., 64.
template <class Big>
void sort_rows_stream8(uint32_t* vals, const uint64_t* off, size_t nrows, Big big, size_t pf_rows = 16) {
  uint32_t* ptr[8][16]; uint32_t len[8][16]; int cnt[8] = {0};
  for (size_t i = 0; i < nrows; i++) {
    if (i + pf_rows < nrows) {
      const char* q = (const char*)(vals + off[i + pf_rows]);
      const char* e = (const char*)(vals + off[i + pf_rows + 1]);
      for (; q < e; q += 64) pf(q);
    }
    uint64_t L = off[i + 1] - off[i];
    if (L <= 1) continue;
    if (L > 64) { big(vals + off[i], (size_t)L); continue; }
    int c = (int)((L - 1) >> 3);
    ptr[c][cnt[c]] = vals + off[i]; len[c][cnt[c]] = (uint32_t)L;
    if (++cnt[c] == 16) {
      switch (c) {
        case 0: sort16_rows_t<8>(ptr[c], len[c], ptr[c]); break;
        case 1: sort16_rows_t<16>(ptr[c], len[c], ptr[c]); break;
        case 2: sort16_rows_t<24>(ptr[c], len[c], ptr[c]); break;
        case 3: sort16_rows_t<32>(ptr[c], len[c], ptr[c]); break;
        case 4: sort16_rows_t<40>(ptr[c], len[c], ptr[c]); break;
        case 5: sort16_rows_t<48>(ptr[c], len[c], ptr[c]); break;
        case 6: sort16_rows_t<56>(ptr[c], len[c], ptr[c]); break;
        default: sort16_rows_t<64>(ptr[c], len[c], ptr[c]); break;
      }
      cnt[c] = 0;
    }
  }
  for (int c = 0; c < 8; c++)
    for (int k = 0; k < cnt[c]; k++) big(ptr[c][k], (size_t)len[c][k]);
}

// Sort each row [off[i], off[i+1]) of vals. Rows longer than 64 or left over
// in a class use `big(ptr, len)`.
template <class Big>
void sort_rows(uint32_t* vals, const uint64_t* off, size_t nrows, Big big) {
  std::vector<uint32_t> cls[3];
  for (int c = 0; c < 3; c++) cls[c].reserve(nrows / 2 + 16);
  for (size_t i = 0; i < nrows; i++) {
    uint64_t L = off[i + 1] - off[i];
    if (L <= 1) continue;
    if (L <= 16) cls[0].push_back((uint32_t)i);
    else if (L <= 32) cls[1].push_back((uint32_t)i);
    else if (L <= 64) cls[2].push_back((uint32_t)i);
    else big(vals + off[i], (size_t)L);
  }
  auto run = [&](auto NC, std::vector<uint32_t>& ids) {
    constexpr int N = decltype(NC)::value;
    size_t g = ids.size() / 16;
    uint32_t* ptr[2][16]; uint32_t len[2][16];
    auto fill = [&](size_t gi, int slot) {
      for (int s = 0; s < 16; s++) {
        uint32_t r = ids[gi * 16 + s];
        ptr[slot][s] = vals + off[r]; len[slot][s] = (uint32_t)(off[r + 1] - off[r]);
      }
    };
    if (g) fill(0, 0);
    for (size_t gi = 0; gi < g; gi++) {
      int cur = gi & 1, nx = cur ^ 1;
      if (gi + 1 < g) fill(gi + 1, nx); else for (int s = 0; s < 16; s++) ptr[nx][s] = ptr[cur][s];
      sort16_rows<N>(ptr[cur], len[cur], ptr[nx]);
    }
    for (size_t k = g * 16; k < ids.size(); k++) {
      uint32_t r = ids[k];
      big(vals + off[r], (size_t)(off[r + 1] - off[r]));
    }
  };
  run(std::integral_constant<int, 16>{}, cls[0]);
  run(std::integral_constant<int, 32>{}, cls[1]);
  run(std::integral_constant<int, 64>{}, cls[2]);
}

// Memory-order variant: one pending buffer of 16 rows per class; a buffer is
// sorted as soon as it fills, so rows are visited roughly in address order.
// Rows `pf_rows` ahead are prefetched while binning.
template <class Big>
void sort_rows_stream(uint32_t* vals, const uint64_t* off, size_t nrows, Big big, size_t pf_rows = 16) {
  uint32_t* ptr[3][16]; uint32_t len[3][16]; int cnt[3] = {0, 0, 0};
  for (size_t i = 0; i < nrows; i++) {
    if (i + pf_rows < nrows) {
      const char* q = (const char*)(vals + off[i + pf_rows]);
      const char* e = (const char*)(vals + off[i + pf_rows + 1]);
      for (; q < e; q += 64) pf(q);
    }
    uint64_t L = off[i + 1] - off[i];
    if (L <= 1) continue;
    int c = L <= 16 ? 0 : L <= 32 ? 1 : L <= 64 ? 2 : 3;
    if (c == 3) { big(vals + off[i], (size_t)L); continue; }
    ptr[c][cnt[c]] = vals + off[i]; len[c][cnt[c]] = (uint32_t)L;
    if (++cnt[c] == 16) {
      if (c == 0) sort16_rows<16>(ptr[c], len[c], ptr[c]);
      else if (c == 1) sort16_rows<32>(ptr[c], len[c], ptr[c]);
      else sort16_rows<64>(ptr[c], len[c], ptr[c]);
      cnt[c] = 0;
    }
  }
  for (int c = 0; c < 3; c++)
    for (int k = 0; k < cnt[c]; k++) big(ptr[c][k], (size_t)len[c][k]);
}

}  // namespace lanesort
