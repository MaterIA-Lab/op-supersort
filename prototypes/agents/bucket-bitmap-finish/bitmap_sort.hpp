// Bucket bitmap finishing for uint32 keys (idea 24, agent:claude-opus-5-5, 2026-12-18).
//
// One MSD scatter by the top B bits into scratch, then each bucket is finished by
// setting bits of its low (32-B) bits in an L2-resident bitmap with a one-bit-per-word
// summary. Keys whose bit is already set go to a duplicate list, which is sorted and
// interleaved during emission. Emission walks the summary and words with tzcnt and
// zeroes them, so the bitmap is clean for the next bucket without a clearing pass.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include <chrono>

namespace bbf {

struct PhaseTimes { double hist = 0, scatter = 0, finish = 0; };

template <int B = 12>
inline void bitmap_sort(uint32_t* a, size_t n, PhaseTimes* pt = nullptr) {
  constexpr int R = 32 - B;
  constexpr size_t NB = size_t(1) << B;
  constexpr size_t NW = (size_t(1) << R) / 64;   // bitmap words
  constexpr size_t NS = (NW + 63) / 64;          // summary words
  constexpr uint32_t LOMASK = (R == 32) ? 0xffffffffu : ((1u << R) - 1);
  if (n < 2) return;
  uint32_t* tmp = static_cast<uint32_t*>(std::aligned_alloc(64, ((n * 4 + 63) / 64) * 64));
  uint64_t* bm = static_cast<uint64_t*>(std::aligned_alloc(64, NW * 8));
  uint64_t* sm = static_cast<uint64_t*>(std::aligned_alloc(64, NS * 8 < 64 ? 64 : NS * 8));
  std::memset(bm, 0, NW * 8);
  std::memset(sm, 0, NS * 8);
  std::vector<size_t> off(NB + 1, 0);
  auto c0 = std::chrono::steady_clock::now();
  // histogram
  {
    std::vector<uint32_t> h(NB * 4, 0);
    size_t i = 0;
    for (; i + 4 <= n; i += 4) {
      h[(a[i] >> R)]++;
      h[NB + (a[i + 1] >> R)]++;
      h[2 * NB + (a[i + 2] >> R)]++;
      h[3 * NB + (a[i + 3] >> R)]++;
    }
    for (; i < n; ++i) h[a[i] >> R]++;
    size_t s = 0;
    for (size_t b = 0; b < NB; ++b) {
      off[b] = s;
      s += size_t(h[b]) + h[NB + b] + h[2 * NB + b] + h[3 * NB + b];
    }
    off[NB] = s;
  }
  auto c1 = std::chrono::steady_clock::now();
  // scatter
  {
    std::vector<size_t> pos(off.begin(), off.end() - 1);
    for (size_t i = 0; i < n; ++i) {
      uint32_t k = a[i];
      tmp[pos[k >> R]++] = k;
    }
  }
  auto c2 = std::chrono::steady_clock::now();
  // finish each bucket
  std::vector<uint32_t> dup;
  dup.resize(1024);
  for (size_t b = 0; b < NB; ++b) {
    const size_t s = off[b], e = off[b + 1];
    if (s == e) continue;
    if (dup.size() < e - s) dup.resize(e - s);
    uint32_t* d = dup.data();
    size_t dn = 0;
    const uint32_t* src = tmp + s;
    const size_t m = e - s;
    for (size_t i = 0; i < m; ++i) {
      uint32_t lo = src[i] & LOMASK;
      size_t w = lo >> 6;
      uint64_t bit = uint64_t(1) << (lo & 63);
      uint64_t old = bm[w];
      d[dn] = src[i];
      dn += (old & bit) != 0;
      bm[w] = old | bit;
      sm[w >> 6] |= uint64_t(1) << (w & 63);
    }
    if (dn > 1) std::sort(d, d + dn);
    d[dn] = 0xffffffffu;  // sentinel never equal... handled by di < dn check
    size_t di = 0;
    uint32_t* out = a + s;
    const uint32_t hi = uint32_t(b) << R;
    for (size_t sw = 0; sw < NS; ++sw) {
      uint64_t sv = sm[sw];
      if (!sv) continue;
      sm[sw] = 0;
      do {
        size_t w = sw * 64 + _tzcnt_u64(sv);
        sv &= sv - 1;
        uint64_t wv = bm[w];
        bm[w] = 0;
        uint32_t base = hi | uint32_t(w * 64);
        do {
          uint32_t v = base | uint32_t(_tzcnt_u64(wv));
          wv &= wv - 1;
          *out++ = v;
          while (di < dn && d[di] == v) { *out++ = v; ++di; }
        } while (wv);
      } while (sv);
    }
  }
  auto c3 = std::chrono::steady_clock::now();
  if (pt) { pt->hist += std::chrono::duration<double, std::milli>(c1 - c0).count(); pt->scatter += std::chrono::duration<double, std::milli>(c2 - c1).count(); pt->finish += std::chrono::duration<double, std::milli>(c3 - c2).count(); }
  std::free(sm);
  std::free(bm);
  std::free(tmp);
  (void)pt;
}

}  // namespace bbf
