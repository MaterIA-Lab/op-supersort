// Bucket-local narrow tags for stable uint32 argsort (idea 22).
// author: agent:claude-opus-5-5
// One write-combining MSD pass scatters (key - min) << 32 | i tags into ~N/TARGET buckets by the top
// significant key bits. Inside each bucket, key remainder and *local* position are packed into one
// uint32 tag and sorted with 16 lanes per vector; ties of the kept bits are repaired from the full key.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <sys/mman.h>
#include "hwy/contrib/sort/vqsort.h"

namespace nta {

static inline void* alloc64(size_t bytes) { return aligned_alloc(64, (bytes + 63) / 64 * 64); }
// Large scratch in transparent huge pages (fewer first-touch faults); falls back silently if THP is off.
static inline void* alloc_huge(size_t bytes) {
  const size_t H = 2u << 20; bytes = (bytes + H - 1) / H * H;
  void* p = aligned_alloc(H, bytes); if (p) madvise(p, bytes, MADV_HUGEPAGE); return p;
}

// Stable write-combining scatter of generated tags. off[] holds bucket starts; dst 64-byte aligned.
template <int DB>
static void scatter(const uint32_t* __restrict k, size_t n, uint32_t mn, int shift, uint64_t* __restrict dst, const size_t* off) {
  constexpr unsigned D = 1u << DB; constexpr int L = 8;
  uint64_t (*buf)[L] = (uint64_t(*)[L])aligned_alloc(64, sizeof(uint64_t) * L * D);
  size_t* pos = (size_t*)malloc(sizeof(size_t) * D);
  for (unsigned d = 0; d < D; d++) pos[d] = off[d];
  for (size_t i = 0; i < n; i++) {
    uint32_t kk = k[i] - mn; unsigned d = kk >> shift;
    uint64_t t = ((uint64_t)kk << 32) | (uint32_t)i;
    size_t p = pos[d]++; unsigned slot = (unsigned)(p & (L - 1));
    buf[d][slot] = t;
    if (slot == L - 1) {
      size_t base = p - (L - 1);
      __m512i v = _mm512_load_si512((const void*)buf[d]);
      if (base >= off[d]) _mm512_stream_si512((__m512i*)(dst + base), v);
      else _mm512_mask_storeu_epi64(dst + base, (__mmask8)(0xFFu << (off[d] - base)), v);
    }
  }
  for (unsigned d = 0; d < D; d++) {
    size_t p = pos[d], base = p & ~(size_t)(L - 1);
    if (p == base) continue;
    size_t lo = off[d] > base ? off[d] - base : 0, hi = p - base;
    if (lo >= hi) continue;
    __m512i v = _mm512_load_si512((const void*)buf[d]);
    _mm512_mask_storeu_epi64(dst + base, (__mmask8)(((1u << hi) - 1) & ~((1u << lo) - 1)), v);
  }
  _mm_sfence();
  free(pos); free(buf);
}

// Sort one bucket of 64-bit tags T[0..m) (remainder bits RB valid in the key half) into out[0..m).
// WIDE = true is the ablation: same scatter, but every bucket sorts its 64-bit tags (no narrowing).
template <bool WIDE = false>
static inline void bucket(const uint64_t* T, size_t m, int RB, uint32_t* B, uint32_t* out) {
  if (m == 1) { out[0] = (uint32_t)T[0]; return; }
  int L = 64 - __builtin_clzll((unsigned long long)(m - 1));
  if (WIDE || L > 20) {  // too large for a useful narrow tag: sort the 64-bit tags (stable by index)
    uint64_t* c = const_cast<uint64_t*>(T);  // T is this sorter's own scratch: sort it in place
    hwy::VQSort(c, m, hwy::SortAscending());
    for (size_t x = 0; x < m; x++) out[x] = (uint32_t)c[x];
    return;
  }
  const uint32_t rmask = RB >= 32 ? 0xFFFFFFFFu : ((1u << RB) - 1);
  int keep = 32 - L; int drop = RB > keep ? RB - keep : 0;
  for (size_t j = 0; j < m; j++) B[j] = ((((uint32_t)(T[j] >> 32) & rmask) >> drop) << L) | (uint32_t)j;
  hwy::VQSort(B, m, hwy::SortAscending());
  const uint32_t jm = (1u << L) - 1;
  if (drop) {  // repair runs that agree on the kept bits: stable insertion by full key
    size_t a = 0;
    while (a < m) {
      size_t c = a + 1; uint32_t pre = B[a] >> L;
      while (c < m && (B[c] >> L) == pre) c++;
      if (c - a > 1) {
        for (size_t x = a + 1; x < c; x++) {
          uint32_t v = B[x]; uint32_t kv = (uint32_t)(T[v & jm] >> 32); size_t y = x;
          while (y > a && (uint32_t)(T[B[y - 1] & jm] >> 32) > kv) { B[y] = B[y - 1]; y--; }
          B[y] = v;
        }
      }
      a = c;
    }
  }
  for (size_t x = 0; x < m; x++) out[x] = (uint32_t)T[B[x] & jm];
}

template <int DB, bool WIDE = false>
static void run(const uint32_t* k, uint32_t* out, size_t n, uint32_t mn, int rb) {
  constexpr unsigned D = 1u << DB;
  int shift = rb - DB;
  size_t* off = (size_t*)calloc(D + 1, sizeof(size_t));
  uint32_t* h = (uint32_t*)calloc(2 * D, sizeof(uint32_t));  // two interleaved counter sets, n < 2^32
  size_t i = 0;
  for (; i + 2 <= n; i += 2) { h[(k[i] - mn) >> shift]++; h[D + ((k[i + 1] - mn) >> shift)]++; }
  for (; i < n; i++) h[(k[i] - mn) >> shift]++;
  size_t acc = 0, mxb = 0;
  for (unsigned d = 0; d < D; d++) { size_t c = (size_t)h[d] + h[D + d]; off[d] = acc; acc += c; mxb = std::max(mxb, c); }
  free(h);
  off[D] = n;
  uint64_t* T = (uint64_t*)alloc_huge(n * 8);
  scatter<DB>(k, n, mn, shift, T, off);
  uint32_t* B = (uint32_t*)alloc64(mxb * 4 + 64);
  for (unsigned d = 0; d < D; d++) {
    size_t m = off[d + 1] - off[d];
    if (m) bucket<WIDE>(T + off[d], m, shift, B, out + off[d]);
  }
  free(B); free(T); free(off);
}

// target: desired mean bucket size (power of two).
template <bool WIDE = false>
inline void argsort(const uint32_t* k, uint32_t* out, size_t n, size_t target = 2048) {
  if (n == 0) return;
  uint32_t mn = 0xFFFFFFFFu, mx = 0;
  for (size_t i = 0; i < n; i++) { mn = std::min(mn, k[i]); mx = std::max(mx, k[i]); }
  uint32_t range = mx - mn;
  if (range == 0 || n <= 2 * target) {  // trivial or small: plain 64-bit tags
    uint64_t* t = (uint64_t*)alloc64(n * 8);
    for (size_t i = 0; i < n; i++) t[i] = ((uint64_t)k[i] << 32) | (uint32_t)i;
    hwy::VQSort(t, n, hwy::SortAscending());
    for (size_t i = 0; i < n; i++) out[i] = (uint32_t)t[i];
    free(t); return;
  }
  int rb = 32 - __builtin_clz(range);
  int want = 63 - __builtin_clzll((unsigned long long)(n / target)); // floor(log2(n/target))
  int db = std::max(1, std::min({want, rb, 14}));
  switch (db) {
#define C(x) case x: run<x, WIDE>(k, out, n, mn, rb); break;
    C(1) C(2) C(3) C(4) C(5) C(6) C(7) C(8) C(9) C(10) C(11) C(12) C(13) C(14)
#undef C
  }
}
}  // namespace nta
