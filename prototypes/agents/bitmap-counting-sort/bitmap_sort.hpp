// 1-bit saturating counting sort with a collision list (idea 18).
// author: agent:claude-opus-5-5
//
// Sorts uint32 keys ascending from `in` into `out`, using `scratch` (N keys)
// and an internal bitmap of 2^(32-B) bits that should fit in L2.
//   pass 1: histogram + scatter by the top B bits into scratch (MSD bucketing)
//   pass 2: per bucket, set one bit per key in the bitmap; a key whose bit is
//           already set is appended (branchless) to a collision list
//   emit:   decode the bitmap with AVX-512 VPCOMPRESSB into sorted keys,
//           clearing it as it goes; then splice the sorted collisions in
//           with backward memmove of the unique segments.
#pragma once
#include <immintrin.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace bcs {

struct Workspace {
  uint64_t* bitmap = nullptr;  // 2^(32-B) bits
  uint32_t* dups = nullptr;    // collision list, capacity = max bucket size
  size_t dup_cap = 0;
  int B = 0;
  ~Workspace() { std::free(bitmap); std::free(dups); }
  void ensure(int b, size_t cap) {
    if (B != b) {
      std::free(bitmap);
      size_t bytes = (size_t(1) << (32 - b)) / 8;
      bitmap = (uint64_t*)std::aligned_alloc(64, bytes);
      std::memset(bitmap, 0, bytes);
      B = b;
    }
    if (dup_cap < cap) {
      std::free(dups);
      dups = (uint32_t*)std::aligned_alloc(64, ((cap + 64) * 4 + 63) / 64 * 64);
      dup_cap = cap;
    }
  }
};

// Decode `nwords` 64-bit words of the bitmap into ascending keys at `o`,
// zeroing the words. Returns number of keys written. Writes up to 64 keys
// past the returned count (caller must provide slack).
static inline size_t decode_clear(uint64_t* __restrict bm, size_t nwords, uint32_t base,
                                  uint32_t* __restrict o) {
  const __m512i iota8 = _mm512_set_epi8(
      63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 50, 49, 48, 47, 46, 45, 44, 43, 42,
      41, 40, 39, 38, 37, 36, 35, 34, 33, 32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20,
      19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0);
  uint32_t* start = o;
  __m512i vbase = _mm512_set1_epi32((int)base);
  const __m512i sixtyfour = _mm512_set1_epi32(64);
  const __m512i zero = _mm512_setzero_si512();
  for (size_t w = 0; w < nwords; w += 8) {
    __m512i v = _mm512_load_si512((const void*)(bm + w));
    __mmask8 nz = _mm512_test_epi64_mask(v, v);
    if (nz) {
      _mm512_store_si512((void*)(bm + w), zero);
      alignas(64) uint64_t tmp[8];
      _mm512_store_si512((void*)tmp, v);
      for (int j = 0; j < 8; ++j) {
        uint64_t word = tmp[j];
        __m512i idx = _mm512_maskz_compress_epi8((__mmask64)word, iota8);
        __m512i lo = _mm512_add_epi32(_mm512_cvtepu8_epi32(_mm512_castsi512_si128(idx)),
                                      vbase);
        _mm512_storeu_si512((void*)o, lo);
        int p = _mm_popcnt_u64(word);
        if (__builtin_expect(p > 16, 0)) {
          for (int c = 1; c * 16 < p; ++c) {
            __m128i part = _mm512_extracti32x4_epi32(idx, 0);
            switch (c) {
              case 1: part = _mm512_extracti32x4_epi32(idx, 1); break;
              case 2: part = _mm512_extracti32x4_epi32(idx, 2); break;
              default: part = _mm512_extracti32x4_epi32(idx, 3); break;
            }
            _mm512_storeu_si512((void*)(o + 16 * c),
                                _mm512_add_epi32(_mm512_cvtepu8_epi32(part), vbase));
          }
        }
        o += p;
        vbase = _mm512_add_epi32(vbase, sixtyfour);
      }
    } else {
      vbase = _mm512_add_epi32(vbase, _mm512_set1_epi32(512));
    }
  }
  return size_t(o - start);
}

// Splice sorted dups[0..nd) into the unique ascending run u[0..nu), in place,
// using a region of size nu+nd starting at u.
static inline void splice(uint32_t* u, size_t nu, uint32_t* dups, size_t nd) {
  std::sort(dups, dups + nd);
  size_t hi = nu;  // end of unmoved unique part
  size_t dst = nu + nd;
  for (size_t i = nd; i-- > 0;) {
    uint32_t d = dups[i];
    // position after last element <= d in u[0..hi)
    size_t pos = std::upper_bound(u, u + hi, d) - u;
    size_t len = hi - pos;
    dst -= len;
    std::memmove(u + dst, u + pos, len * 4);
    u[--dst] = d;
    hi = pos;
  }
}

// Sort in[0..n) into out[0..n). scratch must hold n + 64 keys, out n + 64 keys.
template <int B = 10>
void sort_u32(const uint32_t* __restrict in, uint32_t* __restrict out, size_t n,
              uint32_t* __restrict scratch, Workspace& ws) {
  constexpr size_t NB = size_t(1) << B;
  constexpr int SH = 32 - B;
  constexpr size_t WORDS = (size_t(1) << SH) / 64;
  std::vector<size_t> cnt(NB + 1, 0), pos(NB);
  for (size_t i = 0; i < n; ++i) cnt[in[i] >> SH]++;
  size_t maxb = 0, s = 0;
  for (size_t b = 0; b < NB; ++b) {
    pos[b] = s;
    s += cnt[b];
    maxb = std::max(maxb, cnt[b]);
  }
  ws.ensure(B, maxb);
  for (size_t i = 0; i < n; ++i) {
    uint32_t x = in[i];
    scratch[pos[x >> SH]++] = x;
  }
  uint64_t* __restrict bm = ws.bitmap;
  uint32_t* __restrict dups = ws.dups;
  size_t begin = 0;
  for (size_t b = 0; b < NB; ++b) {
    size_t c = cnt[b];
    if (c == 0) continue;
    const uint32_t* src = scratch + begin;
    size_t nd = 0;
    for (size_t i = 0; i < c; ++i) {
      uint32_t x = src[i];
      uint32_t lo = x & ((1u << SH) - 1);
      uint64_t bit = uint64_t(1) << (lo & 63);
      uint64_t old = bm[lo >> 6];
      dups[nd] = x;
      nd += (old & bit) != 0;
      bm[lo >> 6] = old | bit;
    }
    size_t nu = decode_clear(bm, WORDS, uint32_t(b) << SH, out + begin);
    if (nd) splice(out + begin, nu, dups, nd);
    begin += c;
  }
}

}  // namespace bcs
