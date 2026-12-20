// Diagnostic reference: one write-combined MSD pass + in-cache AVX-512 sort.
// author: agent:claude-opus-5-5
// Known building blocks (software write-combining: Satish et al. 2010,
// Wassenberg & Sanders 2011; finisher: x86-simd-sort). Not a novel mechanism.
#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include "x86simdsort-static-incl.h"

namespace msdwc {

// in: n keys; out: n keys, 64-byte aligned. No scratch needed.
template <int B, int Stop = 3>
void sort_u32(const uint32_t* __restrict in, uint32_t* __restrict out, size_t n) {
  constexpr size_t NB = size_t(1) << B;
  constexpr int SH = 32 - B;
  static uint32_t hist[4][NB];
  std::memset(hist, 0, sizeof(hist));
  size_t i = 0;
  for (; i + 4 <= n; i += 4) {
    hist[0][in[i] >> SH]++;
    hist[1][in[i + 1] >> SH]++;
    hist[2][in[i + 2] >> SH]++;
    hist[3][in[i + 3] >> SH]++;
  }
  for (; i < n; ++i) hist[0][in[i] >> SH]++;
  if (Stop == 1) return;
  static size_t begin[NB + 1], pos[NB];
  size_t s = 0;
  for (size_t b = 0; b < NB; ++b) {
    begin[b] = s;
    pos[b] = s;
    s += hist[0][b] + hist[1][b] + hist[2][b] + hist[3][b];
  }
  begin[NB] = s;
  alignas(64) static uint32_t buf[NB][16];
  auto flush = [&](size_t b, size_t line_start, bool full) {
    // line_start: global index of first key of this 64-byte line
    if (full && line_start >= begin[b]) {
      _mm512_stream_si512((__m512i*)(out + line_start), _mm512_load_si512(buf[b]));
    } else {
      size_t lo = begin[b] > line_start ? begin[b] - line_start : 0;
      size_t hi = pos[b] - line_start;  // exclusive, keys written so far
      __mmask16 m = (__mmask16)(((1u << hi) - 1) & ~((1u << lo) - 1));
      if (hi == 16) m = (__mmask16)(0xFFFFu & ~((1u << lo) - 1));
      _mm512_mask_storeu_epi32(out + line_start, m, _mm512_load_si512(buf[b]));
    }
  };
  for (size_t j = 0; j < n; ++j) {
    uint32_t x = in[j];
    size_t b = x >> SH;
    size_t p = pos[b]++;
    buf[b][p & 15] = x;
    if ((p & 15) == 15) flush(b, p - 15, true);
  }
  for (size_t b = 0; b < NB; ++b) {
    if (pos[b] > begin[b] && (pos[b] & 15) != 0) flush(b, pos[b] & ~size_t(15), false);
  }
  _mm_sfence();
  if (Stop == 2) return;
  for (size_t b = 0; b < NB; ++b) {
    size_t c = begin[b + 1] - begin[b];
    if (c > 1) x86simdsortStatic::qsort(out + begin[b], c);
  }
}

}  // namespace msdwc

namespace msdwc {
// Second level: scatter one L2-resident bucket by the next B2 bits into an
// L2 scratch with L1 write-combining buffers, sort each small sub-bucket with
// x86-simd-sort (bitonic networks at this size), copy back.
template <int B2>
inline void finish_bucket(uint32_t* __restrict a, size_t c, int shift, uint32_t* __restrict tmp) {
  constexpr size_t NB = size_t(1) << B2;
  constexpr uint32_t M = NB - 1;
  uint32_t cnt[NB + 1] = {0};
  for (size_t i = 0; i < c; ++i) cnt[(a[i] >> shift) & M]++;
  uint32_t pos[NB], beg[NB + 1];
  uint32_t s = 0;
  for (size_t b = 0; b < NB; ++b) { beg[b] = pos[b] = s; s += cnt[b]; }
  beg[NB] = s;
  for (size_t i = 0; i < c; ++i) { uint32_t x = a[i]; tmp[pos[(x >> shift) & M]++] = x; }
  for (size_t b = 0; b < NB; ++b) {
    uint32_t k = beg[b + 1] - beg[b];
    if (k > 1) x86simdsortStatic::qsort(tmp + beg[b], k);
  }
  std::memcpy(a, tmp, c * 4);
}

template <int B, int B2>
void sort2_u32(const uint32_t* __restrict in, uint32_t* __restrict out, size_t n) {
  sort_u32<B, 2>(in, out, n);  // histogram + write-combined scatter only
  // recompute bucket bounds (cheap: histogram table kept static inside is not shared)
  constexpr size_t NB = size_t(1) << B;
  constexpr int SH = 32 - B;
  static std::vector<uint32_t> tmp;
  // bucket boundaries from a scan of out (sorted by top bits after scatter)
  size_t start = 0;
  for (size_t b = 0; b < NB && start < n; ++b) {
    // find end of bucket b by binary search on top bits
    size_t lo = start, hi = n;
    while (lo < hi) { size_t mid = (lo + hi) / 2; if ((out[mid] >> SH) <= b) lo = mid + 1; else hi = mid; }
    size_t c = lo - start;
    if (tmp.size() < c) tmp.resize(c + 16);
    if (c > 1) finish_bucket<B2>(out + start, c, SH - B2, tmp.data());
    start = lo;
  }
}
}  // namespace msdwc

namespace msdwc {
// No counting pass: scatter into fixed-capacity bucket regions of `scratch`
// (capacity = mean + 8 sd + 64, rounded to 16 keys); if any bucket overflows,
// fall back to the counted version (time of the failed attempt stays charged).
// scratch must hold NB * cap keys (about n * 1.03 for n = 64M, B = 10).
template <int B>
size_t fixed_cap(size_t n) {
  double mean = double(n) / double(size_t(1) << B);
  size_t cap = size_t(mean + 8.0 * __builtin_sqrt(mean) + 64.0);
  return (cap + 15) & ~size_t(15);
}

template <int B>
bool sort_nohist_u32(const uint32_t* __restrict in, uint32_t* __restrict out, size_t n,
                     uint32_t* __restrict scratch) {
  constexpr size_t NB = size_t(1) << B;
  constexpr int SH = 32 - B;
  const size_t cap = fixed_cap<B>(n);
  static size_t pos[NB];
  for (size_t b = 0; b < NB; ++b) pos[b] = b * cap;
  alignas(64) static uint32_t buf[NB][16];
  bool overflow = false;
  for (size_t j = 0; j < n; ++j) {
    uint32_t x = in[j];
    size_t b = x >> SH;
    size_t p = pos[b]++;
    buf[b][p & 15] = x;
    if ((p & 15) == 15) {
      if (__builtin_expect(p >= (b + 1) * cap, 0)) { overflow = true; break; }
      _mm512_stream_si512((__m512i*)(scratch + p - 15), _mm512_load_si512(buf[b]));
    }
  }
  if (overflow) { sort_u32<B>(in, out, n); return false; }
  for (size_t b = 0; b < NB; ++b) {
    size_t p = pos[b];
    if ((p & 15) != 0) {
      size_t ls = p & ~size_t(15);
      _mm512_mask_storeu_epi32(scratch + ls, (__mmask16)((1u << (p - ls)) - 1), _mm512_load_si512(buf[b]));
    }
  }
  _mm_sfence();
  size_t o = 0;
  for (size_t b = 0; b < NB; ++b) {
    size_t c = pos[b] - b * cap;
    uint32_t* src = scratch + b * cap;
    if (c > 1) x86simdsortStatic::qsort(src, c);
    std::memcpy(out + o, src, c * 4);
    o += c;
  }
  return true;
}
}  // namespace msdwc
