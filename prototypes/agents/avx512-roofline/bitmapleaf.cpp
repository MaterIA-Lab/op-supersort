// Kill test for idea 21: presence-bitmap leaf sort over a key range of R = 2^k values.
// Keys in [lo, lo + R). Set one bit per key in an R-bit bitmap, record repeated values in an
// exception list, then emit set bits in increasing order with AVX-512 VBMI2 vpcompressb and
// merge the (sorted) exceptions. Compared with vqsort on the same keys.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t &s) { uint64_t z = (s += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void *p, size_t b) { const char *c = (const char *)p; for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void *)(c + i)); _mm_mfence(); }

double g_t[3];
// Returns number of keys written (== m). bm must be zeroed (R/64 words); it is left zeroed on return.
static size_t bitmap_leaf(const uint32_t *keys, size_t m, uint32_t lo, size_t R, uint64_t *bm, uint32_t *out, std::vector<uint32_t> &dups) {
  dups.clear();
  double t0 = now();
  for (size_t i = 0; i < m; i++) {
    uint32_t r = keys[i] - lo;
    uint64_t w = bm[r >> 6], bit = 1ull << (r & 63);
    if (__builtin_expect(w & bit, 0)) dups.push_back(keys[i]);
    bm[r >> 6] = w | bit;
  }
  double t1 = now();
  std::sort(dups.begin(), dups.end());
  dups.push_back(0xffffffffu);  // sentinel (a real key equal to it is handled by the tail check below)
  const __m512i iota = _mm512_set_epi8(63,62,61,60,59,58,57,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,32,
                                       31,30,29,28,27,26,25,24,23,22,21,20,19,18,17,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);
  size_t o = 0, di = 0; size_t W = R / 64;
  for (size_t wi = 0; wi < W; wi++) {
    uint64_t w = bm[wi];
    if (!w) continue;
    bm[wi] = 0;
    uint32_t base = lo + (uint32_t)(wi * 64);
    if (__builtin_expect(dups[di] - base < 64 && di + 1 < dups.size(), 0)) {
      // slow path: merge repeated values of this word
      while (w) { uint32_t v = base + (uint32_t)__builtin_ctzll(w); w &= w - 1; out[o++] = v; while (di + 1 < dups.size() && dups[di] == v) { out[o++] = v; di++; } }
      continue;
    }
    __m512i pos = _mm512_maskz_compress_epi8((__mmask64)w, iota);  // byte positions of set bits, ascending
    unsigned c = (unsigned)_mm_popcnt_u64(w);
    __m512i b = _mm512_set1_epi32((int)base);
    _mm512_storeu_si512(out + o, _mm512_add_epi32(b, _mm512_cvtepu8_epi32(_mm512_castsi512_si128(pos))));
    if (c > 16) {
      _mm512_storeu_si512(out + o + 16, _mm512_add_epi32(b, _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(pos, 1))));
      if (c > 32) {
        _mm512_storeu_si512(out + o + 32, _mm512_add_epi32(b, _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(pos, 2))));
        _mm512_storeu_si512(out + o + 48, _mm512_add_epi32(b, _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(pos, 3))));
      }
    }
    o += c;
  }
  while (di + 1 < dups.size()) out[o++] = dups[di++];  // repeated 0xffffffff values only
  double t2 = now();
  g_t[0] += t1 - t0; g_t[1] += t2 - t1;
  return o;
}

int main(int argc, char **argv) {
  int k = argc > 1 ? atoi(argv[1]) : 23;     // range bits
  int dens = argc > 2 ? atoi(argv[2]) : 32;  // values per key
  int flushit = argc > 3 ? atoi(argv[3]) : 1;
  size_t R = size_t(1) << k, m = R / dens;
  uint32_t lo = 0x40000000u;
  std::vector<uint32_t> keys(m), w(m + 64), ref(m), out(m + 64);
  std::vector<uint64_t> bm(R / 64, 0); std::vector<uint32_t> dups; dups.reserve(m);
  uint64_t s = 99 + k;
  for (auto &x : keys) x = lo + (uint32_t)(sm(s) & (R - 1));
  ref = keys; std::sort(ref.begin(), ref.end());
  double bv = 1e9, bb = 1e9;
  for (int r = 0; r < 7; r++) {
    memcpy(w.data(), keys.data(), m * 4);
    if (flushit) { flush(w.data(), m * 4); flush(out.data(), m * 4); }
    double t0 = now(); hwy::VQSort(w.data(), m, hwy::SortAscending()); double t1 = now();
    if (memcmp(w.data(), ref.data(), m * 4)) { puts("FAIL vq"); return 2; }
    if (flushit) { flush(keys.data(), m * 4); flush(out.data(), m * 4); flush(bm.data(), R / 8); }
    g_t[0] = g_t[1] = 0;
    double t2 = now(); size_t o = bitmap_leaf(keys.data(), m, lo, R, bm.data(), out.data(), dups); double t3 = now();
    if (o != m || memcmp(out.data(), ref.data(), m * 4)) { printf("FAIL bitmap o=%zu m=%zu\n", o, m); return 2; }
    bv = std::min(bv, t1 - t0); bb = std::min(bb, t3 - t2);
    if (r == 6) printf("k=%d R=%zu (%zu KiB bitmap) m=%zu density 1/%d flush=%d: vqsort %.3f ns/key, bitmap %.3f ns/key (set %.3f emit %.3f, dups %zu) ratio %.2f\n",
                       k, R, R / 8192, m, dens, flushit, bv * 1e9 / m, bb * 1e9 / m, g_t[0] * 1e9 / m, g_t[1] * 1e9 / m, dups.size() - 1, bv / bb);
  }
}
