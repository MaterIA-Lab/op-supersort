// Lane-batched sorting networks for many short independent segments.
// One AVX-512 lane per segment: 16 segments of equal length class are
// loaded, transposed so vector j holds element j of each segment, sorted
// with a vertical min/max network, transposed back and stored.
// author: agent:claude-opus-5-5
#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstddef>
#include <array>
#include <utility>

namespace lanesort {

// ---- Batcher odd-even merge sort network, generated at compile time ----
template <int N> struct Net {
  static constexpr int count() {
    int c = 0;
    for (int p = 1; p < N; p <<= 1)
      for (int k = p; k >= 1; k >>= 1)
        for (int j = k % p; j <= N - 1 - k; j += 2 * k)
          for (int i = 0; i <= k - 1 && i <= N - j - k - 1; ++i)
            if ((i + j) / (2 * p) == (i + j + k) / (2 * p)) ++c;
    return c;
  }
  static constexpr int C = count();
  static constexpr std::array<std::pair<int, int>, C> make() {
    std::array<std::pair<int, int>, C> a{};
    int c = 0;
    for (int p = 1; p < N; p <<= 1)
      for (int k = p; k >= 1; k >>= 1)
        for (int j = k % p; j <= N - 1 - k; j += 2 * k)
          for (int i = 0; i <= k - 1 && i <= N - j - k - 1; ++i)
            if ((i + j) / (2 * p) == (i + j + k) / (2 * p))
              a[c++] = {i + j, i + j + k};
    return a;
  }
  static constexpr auto pairs = make();
};

// ---- 16x16 dword transpose in registers ----
static inline __attribute__((always_inline)) void transpose16(__m512i *r) {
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
  for (int i = 0; i < 4; ++i) {
    t[i] = _mm512_shuffle_i32x4(r[i], r[i + 4], 0x88);
    t[i + 4] = _mm512_shuffle_i32x4(r[i], r[i + 4], 0xdd);
    t[i + 8] = _mm512_shuffle_i32x4(r[i + 8], r[i + 12], 0x88);
    t[i + 12] = _mm512_shuffle_i32x4(r[i + 8], r[i + 12], 0xdd);
  }
  for (int i = 0; i < 4; ++i) {
    r[i] = _mm512_shuffle_i32x4(t[i], t[i + 8], 0x88);
    r[i + 8] = _mm512_shuffle_i32x4(t[i], t[i + 8], 0xdd);
    r[i + 4] = _mm512_shuffle_i32x4(t[i + 4], t[i + 12], 0x88);
    r[i + 12] = _mm512_shuffle_i32x4(t[i + 4], t[i + 12], 0xdd);
  }
}

template <int L>
static inline __attribute__((always_inline)) void network_keys(__m512i *v) {
#pragma GCC unroll 1024
  for (int c = 0; c < Net<L>::C; ++c) {
    const int a = Net<L>::pairs[c].first, b = Net<L>::pairs[c].second;
    __m512i lo = _mm512_min_epu32(v[a], v[b]);
    __m512i hi = _mm512_max_epu32(v[a], v[b]);
    v[a] = lo; v[b] = hi;
  }
}

template <int L>
static inline __attribute__((always_inline)) void network_kv(__m512i *k, __m512i *p) {
#pragma GCC unroll 1024
  for (int c = 0; c < Net<L>::C; ++c) {
    const int a = Net<L>::pairs[c].first, b = Net<L>::pairs[c].second;
    __mmask16 m = _mm512_cmpgt_epu32_mask(k[a], k[b]);
    __m512i lo = _mm512_min_epu32(k[a], k[b]);
    __m512i hi = _mm512_max_epu32(k[a], k[b]);
    __m512i pa = _mm512_mask_blend_epi32(m, p[a], p[b]);
    __m512i pb = _mm512_mask_blend_epi32(m, p[b], p[a]);
    k[a] = lo; k[b] = hi; p[a] = pa; p[b] = pb;
  }
}

// Sort 16*(16/L) (L<=16) or 16 (L>=16) consecutive fixed-length rows.
// L in {4,8,16,32,64}. Block = 16 zmm = 256 keys for L<=16, 16*L keys otherwise.
template <int L>
static inline void block_keys(uint32_t *base) {
  if constexpr (L <= 16) {
    __m512i r[16];
    for (int i = 0; i < 16; ++i) r[i] = _mm512_loadu_si512(base + 16 * i);
    transpose16(r);
    // vector c holds element (c % L) of rows (c / L) + (16/L)*lane
    for (int g = 0; g < 16 / L; ++g) network_keys<L>(r + g * L);
    transpose16(r);
    for (int i = 0; i < 16; ++i) _mm512_storeu_si512(base + 16 * i, r[i]);
  } else {
    constexpr int H = L / 16;  // zmm per row
    __m512i v[L];
    for (int h = 0; h < H; ++h) {
      __m512i r[16];
      for (int i = 0; i < 16; ++i) r[i] = _mm512_loadu_si512(base + i * L + 16 * h);
      transpose16(r);
      for (int i = 0; i < 16; ++i) v[16 * h + i] = r[i];
    }
    network_keys<L>(v);
    for (int h = 0; h < H; ++h) {
      __m512i r[16];
      for (int i = 0; i < 16; ++i) r[i] = v[16 * h + i];
      transpose16(r);
      for (int i = 0; i < 16; ++i) _mm512_storeu_si512(base + i * L + 16 * h, r[i]);
    }
  }
}

template <int L>
static inline void block_kv(uint32_t *kb, uint32_t *pb) {
  if constexpr (L <= 16) {
    __m512i r[16], q[16];
    for (int i = 0; i < 16; ++i) { r[i] = _mm512_loadu_si512(kb + 16 * i); q[i] = _mm512_loadu_si512(pb + 16 * i); }
    transpose16(r); transpose16(q);
    for (int g = 0; g < 16 / L; ++g) network_kv<L>(r + g * L, q + g * L);
    transpose16(r); transpose16(q);
    for (int i = 0; i < 16; ++i) { _mm512_storeu_si512(kb + 16 * i, r[i]); _mm512_storeu_si512(pb + 16 * i, q[i]); }
  } else {
    constexpr int H = L / 16;
    __m512i v[L], w[L];
    for (int h = 0; h < H; ++h) {
      __m512i r[16], q[16];
      for (int i = 0; i < 16; ++i) { r[i] = _mm512_loadu_si512(kb + i * L + 16 * h); q[i] = _mm512_loadu_si512(pb + i * L + 16 * h); }
      transpose16(r); transpose16(q);
      for (int i = 0; i < 16; ++i) { v[16 * h + i] = r[i]; w[16 * h + i] = q[i]; }
    }
    network_kv<L>(v, w);
    for (int h = 0; h < H; ++h) {
      __m512i r[16], q[16];
      for (int i = 0; i < 16; ++i) { r[i] = v[16 * h + i]; q[i] = w[16 * h + i]; }
      transpose16(r); transpose16(q);
      for (int i = 0; i < 16; ++i) { _mm512_storeu_si512(kb + i * L + 16 * h, r[i]); _mm512_storeu_si512(pb + i * L + 16 * h, q[i]); }
    }
  }
}

template <int L> constexpr size_t block_elems() { return L <= 16 ? 256 : 16 * L; }

// Fixed-length CSR: nrows rows of exactly L keys, contiguous. Tail rows (< one block)
// are padded into a stack buffer with UINT32_MAX.
template <int L>
void sort_fixed_keys(uint32_t *keys, size_t nrows) {
  constexpr size_t B = block_elems<L>();
  size_t n = nrows * L, i = 0;
  for (; i + B <= n; i += B) block_keys<L>(keys + i);
  if (i < n) {
    alignas(64) uint32_t tmp[B];
    for (size_t j = 0; j < B; ++j) tmp[j] = (i + j < n) ? keys[i + j] : UINT32_MAX;
    block_keys<L>(tmp);
    for (size_t j = 0; i + j < n; ++j) keys[i + j] = tmp[j];
  }
}
template <int L>
void sort_fixed_kv(uint32_t *keys, uint32_t *vals, size_t nrows) {
  constexpr size_t B = block_elems<L>();
  size_t n = nrows * L, i = 0;
  for (; i + B <= n; i += B) block_kv<L>(keys + i, vals + i);
  if (i < n) {
    alignas(64) uint32_t tk[B], tv[B];
    for (size_t j = 0; j < B; ++j) { tk[j] = (i + j < n) ? keys[i + j] : UINT32_MAX; tv[j] = (i + j < n) ? vals[i + j] : 0; }
    block_kv<L>(tk, tv);
    for (size_t j = 0; i + j < n; ++j) { keys[i + j] = tk[j]; vals[i + j] = tv[j]; }
  }
}

// ---- Packed 64-bit key/value variant: u64 = key<<32 | value, 8 lanes = 8 segments ----
static inline __attribute__((always_inline)) void transpose8x8_64(__m512i *r) {
  __m512i a[4], b[4], c[4], d[4];
  for (int i = 0; i < 4; ++i) { a[i] = _mm512_unpacklo_epi64(r[2 * i], r[2 * i + 1]); b[i] = _mm512_unpackhi_epi64(r[2 * i], r[2 * i + 1]); }
  c[0] = _mm512_shuffle_i64x2(a[0], a[1], 0x88); c[1] = _mm512_shuffle_i64x2(a[0], a[1], 0xdd);
  c[2] = _mm512_shuffle_i64x2(a[2], a[3], 0x88); c[3] = _mm512_shuffle_i64x2(a[2], a[3], 0xdd);
  d[0] = _mm512_shuffle_i64x2(b[0], b[1], 0x88); d[1] = _mm512_shuffle_i64x2(b[0], b[1], 0xdd);
  d[2] = _mm512_shuffle_i64x2(b[2], b[3], 0x88); d[3] = _mm512_shuffle_i64x2(b[2], b[3], 0xdd);
  r[0] = _mm512_shuffle_i64x2(c[0], c[2], 0x88); r[4] = _mm512_shuffle_i64x2(c[0], c[2], 0xdd);
  r[2] = _mm512_shuffle_i64x2(c[1], c[3], 0x88); r[6] = _mm512_shuffle_i64x2(c[1], c[3], 0xdd);
  r[1] = _mm512_shuffle_i64x2(d[0], d[2], 0x88); r[5] = _mm512_shuffle_i64x2(d[0], d[2], 0xdd);
  r[3] = _mm512_shuffle_i64x2(d[1], d[3], 0x88); r[7] = _mm512_shuffle_i64x2(d[1], d[3], 0xdd);
}
template <int L>
static inline __attribute__((always_inline)) void network_u64(__m512i *v) {
#pragma GCC unroll 1024
  for (int c = 0; c < Net<L>::C; ++c) {
    const int a = Net<L>::pairs[c].first, b = Net<L>::pairs[c].second;
    __m512i lo = _mm512_min_epu64(v[a], v[b]);
    __m512i hi = _mm512_max_epu64(v[a], v[b]);
    v[a] = lo; v[b] = hi;
  }
}
// Load 8 u64 (key,val pairs) from separate key/value arrays at position p.
static inline __attribute__((always_inline)) __m512i load_pair8(const uint32_t *k, const uint32_t *v) {
  __m512i kk = _mm512_castsi256_si512(_mm256_loadu_si256((const __m256i *)k));
  __m512i vv = _mm512_castsi256_si512(_mm256_loadu_si256((const __m256i *)v));
  const __m512i idx = _mm512_set_epi32(23, 7, 22, 6, 21, 5, 20, 4, 19, 3, 18, 2, 17, 1, 16, 0);
  return _mm512_permutex2var_epi32(vv, idx, kk);  // lane j: low=v[j], high=k[j]
}
static inline __attribute__((always_inline)) void store_pair8(uint32_t *k, uint32_t *v, __m512i x) {
  const __m512i ik = _mm512_set_epi32(0,0,0,0,0,0,0,0, 15, 13, 11, 9, 7, 5, 3, 1);
  const __m512i iv = _mm512_set_epi32(0,0,0,0,0,0,0,0, 14, 12, 10, 8, 6, 4, 2, 0);
  _mm256_storeu_si256((__m256i *)k, _mm512_castsi512_si256(_mm512_permutexvar_epi32(ik, x)));
  _mm256_storeu_si256((__m256i *)v, _mm512_castsi512_si256(_mm512_permutexvar_epi32(iv, x)));
}
// Block: L<=8 -> 8 zmm hold 64 pairs = 64/L rows; L>=8 -> 8 rows of L pairs.
template <int L>
static inline void block_kv64(uint32_t *kb, uint32_t *vb) {
  if constexpr (L <= 8) {
    __m512i r[8];
    for (int i = 0; i < 8; ++i) r[i] = load_pair8(kb + 8 * i, vb + 8 * i);
    transpose8x8_64(r);
    for (int g = 0; g < 8 / L; ++g) network_u64<L>(r + g * L);
    transpose8x8_64(r);
    for (int i = 0; i < 8; ++i) store_pair8(kb + 8 * i, vb + 8 * i, r[i]);
  } else {
    constexpr int H = L / 8;
    __m512i v[L];
    for (int h = 0; h < H; ++h) {
      __m512i r[8];
      for (int i = 0; i < 8; ++i) r[i] = load_pair8(kb + i * L + 8 * h, vb + i * L + 8 * h);
      transpose8x8_64(r);
      for (int i = 0; i < 8; ++i) v[8 * h + i] = r[i];
    }
    network_u64<L>(v);
    for (int h = 0; h < H; ++h) {
      __m512i r[8];
      for (int i = 0; i < 8; ++i) r[i] = v[8 * h + i];
      transpose8x8_64(r);
      for (int i = 0; i < 8; ++i) store_pair8(kb + i * L + 8 * h, vb + i * L + 8 * h, r[i]);
    }
  }
}
template <int L> constexpr size_t block64_elems() { return L <= 8 ? 64 : 8 * L; }
template <int L>
void sort_fixed_kv64(uint32_t *keys, uint32_t *vals, size_t nrows) {
  constexpr size_t B = block64_elems<L>();
  size_t n = nrows * L, i = 0;
  for (; i + B <= n; i += B) block_kv64<L>(keys + i, vals + i);
  if (i < n) {
    alignas(64) uint32_t tk[B], tv[B];
    for (size_t j = 0; j < B; ++j) { tk[j] = (i + j < n) ? keys[i + j] : UINT32_MAX; tv[j] = (i + j < n) ? vals[i + j] : UINT32_MAX; }
    block_kv64<L>(tk, tv);
    for (size_t j = 0; i + j < n; ++j) { keys[i + j] = tk[j]; vals[i + j] = tv[j]; }
  }
}

}  // namespace lanesort
