// Software write-combining LSD radix sort (known technique: Satish et al. 2010,
// Wassenberg & Sanders 2011, Polychroniou & Ross 2014). Reference control, not a candidate.
// author: agent:claude-opus-5-5
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <sys/mman.h>

namespace wcr {
// One scatter pass: keys src[0..n) -> dst by digit (k >> shift) & 255, using 64-byte
// per-bucket staging lines in L1. Full aligned lines go out with one 64-byte store
// (streaming if NT), partial head/tail lines with masked stores.
template <class T, bool NT, int DB = 8>
static inline void pass(const T* __restrict src, T* __restrict dst, size_t n, const size_t* off, int shift) {
  constexpr int L = 64 / sizeof(T); constexpr unsigned D = 1u << DB;
  alignas(64) static thread_local T buf[D][L];
  static thread_local size_t pos[D];
  for (unsigned d = 0; d < D; d++) pos[d] = off[d];
  for (size_t i = 0; i < n; i++) {
    T k = src[i]; unsigned d = (unsigned)(k >> shift) & (D - 1);
    size_t p = pos[d]++;
    unsigned slot = (unsigned)(p & (L - 1));
    buf[d][slot] = k;
    if (slot == L - 1) {
      T* line = dst + (p - (L - 1));
      size_t start = off[d];
      __m512i v = _mm512_load_si512((const void*)buf[d]);
      if (p - (L - 1) >= start) {
        if (NT) _mm512_stream_si512((__m512i*)line, v); else _mm512_store_si512((void*)line, v);
      } else {  // first partial line of the bucket
        unsigned lo = (unsigned)(start - (p - (L - 1)));
        if (sizeof(T) == 4) _mm512_mask_store_epi32(line, (__mmask16)(0xFFFFu << lo), v);
        else _mm512_mask_store_epi64(line, (__mmask8)(0xFFu << lo), v);
      }
    }
  }
  for (unsigned d = 0; d < D; d++) {  // drain partial tail lines
    size_t p = pos[d]; size_t base = p & ~(size_t)(L - 1);
    if (p == base) continue;
    size_t lo = off[d] > base ? off[d] - base : 0, hi = p - base;
    if (lo >= hi) continue;
    __m512i v = _mm512_load_si512((const void*)buf[d]);
    unsigned m = ((1u << hi) - 1) & ~((1u << lo) - 1);
    if (sizeof(T) == 4) _mm512_mask_store_epi32(dst + base, (__mmask16)m, v);
    else _mm512_mask_store_epi64(dst + base, (__mmask8)m, v);
  }
  if (NT) _mm_sfence();
}

// dst must be 64-byte aligned (lines computed from dst base).
template <class T, bool NT = true>
void sort(T* a, size_t n) {
  constexpr int P = sizeof(T);
  size_t bytes = (n * sizeof(T) + (2u << 20) - 1) / (2u << 20) * (2u << 20);
  T* tmp = (T*)aligned_alloc(2u << 20, bytes);
  madvise(tmp, bytes, MADV_HUGEPAGE);
  size_t (*h)[256] = (size_t(*)[256])calloc(P * 256, sizeof(size_t));
  for (size_t i = 0; i < n; i++) { T k = a[i]; for (int p = 0; p < P; p++) h[p][(k >> (8 * p)) & 255]++; }
  T* s = a; T* d = tmp;
  for (int p = 0; p < P; p++) {
    size_t acc = 0; bool triv = false;
    for (int b = 0; b < 256; b++) { size_t c = h[p][b]; if (c == n) triv = true; h[p][b] = acc; acc += c; }
    if (triv) continue;
    if (((uintptr_t)d & 63) == 0) pass<T, NT>(s, d, n, h[p], 8 * p);
    else { abort(); }
    T* t = s; s = d; d = t;
  }
  if (s != a) memcpy(a, s, n * sizeof(T));
  free(h); free(tmp);
}
}  // namespace wcr
