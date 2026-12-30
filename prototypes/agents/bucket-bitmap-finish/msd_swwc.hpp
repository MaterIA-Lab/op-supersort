// Known-technique headroom control: one MSD pass by the top B bits with software
// write-combining (64-byte streaming stores) into scratch, then vqsort on each bucket,
// written back into the caller's array. agent:claude-opus-5-5, 2026-12-18.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
namespace bbf {
template <int B = 12>
inline void msd_swwc_vqsort(uint32_t* a, size_t n, uint32_t* ws = nullptr) {
  constexpr int R = 32 - B; constexpr size_t NB = size_t(1) << B;
  if (n < (size_t(1) << 16)) { hwy::VQSort(a, n, hwy::SortAscending()); return; }
  std::vector<size_t> h(NB + 1, 0);
  for (size_t i = 0; i < n; ++i) h[a[i] >> R]++;
  // padded layout: each bucket starts on a 64-byte boundary
  std::vector<size_t> start(NB + 1), pos(NB), off(NB + 1);
  size_t pacc = 0, acc = 0;
  for (size_t b = 0; b < NB; ++b) { start[b] = pacc; pos[b] = pacc; off[b] = acc; acc += h[b]; pacc += (h[b] + 15) / 16 * 16; }
  start[NB] = pacc; off[NB] = acc;
  uint32_t* t = ws ? ws : static_cast<uint32_t*>(std::aligned_alloc(64, pacc * 4 + 64));
  uint32_t* buf = static_cast<uint32_t*>(std::aligned_alloc(64, NB * 64));
  std::vector<uint8_t> fill(NB, 0);
  for (size_t i = 0; i < n; ++i) {
    uint32_t k = a[i]; uint32_t b = k >> R; uint32_t f = fill[b];
    buf[b * 16 + f] = k; ++f;
    if (f == 16) { _mm512_stream_si512(reinterpret_cast<__m512i*>(t + pos[b]), _mm512_load_si512(buf + b * 16)); pos[b] += 16; f = 0; }
    fill[b] = uint8_t(f);
  }
  _mm_sfence();
  for (size_t b = 0; b < NB; ++b) for (uint32_t j = 0; j < fill[b]; ++j) t[pos[b] + j] = buf[b * 16 + j];
  for (size_t b = 0; b < NB; ++b) {
    size_t m = h[b]; if (!m) continue;
    hwy::VQSort(t + start[b], m, hwy::SortAscending());
    std::memcpy(a + off[b], t + start[b], m * 4);
  }
  std::free(buf); if (!ws) std::free(t);
}
}  // namespace bbf
