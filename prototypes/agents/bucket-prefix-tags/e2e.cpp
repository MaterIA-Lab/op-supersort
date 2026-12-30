// End-to-end out-of-place sort of uint64 keys: immutable input, output allocated inside the timer.
//  vqsort_copy : aligned_alloc + memcpy + VQSort
//  xss_copy    : aligned_alloc + memcpy + x86-simd-sort avx512_qsort
//  part_vq64   : histogram of top S bits, write-combined scatter into output, VQSort uint64 per bucket
//  part_tag32  : same partition, then idea-18 prefix-dropped uint32 tags per bucket (fallback to VQSort64 if > 8192)
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include <immintrin.h>
#include <sys/mman.h>
static bool g_thp = getenv("THP") != nullptr;
static uint64_t* alloc_out(size_t n){ size_t by=((n*8+(2<<20)-1)>>21)<<21; uint64_t* p=(uint64_t*)aligned_alloc(2<<20, by); if(g_thp) madvise(p, by, MADV_HUGEPAGE); return p; }

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
constexpr int IDXB = 13, KEYB = 32 - IDXB;

static void tag_sort_bucket(uint64_t* a, size_t m, int S, uint32_t* t32, uint64_t* t64) {
  const int sh = 64 - KEYB;
  size_t i = 0;
  __m512i idx = _mm512_setr_epi64(0, 1, 2, 3, 4, 5, 6, 7);
  const __m512i eight = _mm512_set1_epi64(8);
  for (; i + 8 <= m; i += 8) {
    __m512i k = _mm512_loadu_si512(a + i);
    k = _mm512_srli_epi64(_mm512_slli_epi64(k, S), sh);
    k = _mm512_or_si512(_mm512_slli_epi64(k, IDXB), idx);
    _mm256_storeu_si256((__m256i*)(t32 + i), _mm512_cvtepi64_epi32(k));
    idx = _mm512_add_epi64(idx, eight);
  }
  for (; i < m; i++) t32[i] = (uint32_t)((((a[i] << S) >> sh) << IDXB) | i);
  hwy::VQSort(t32, m, hwy::SortAscending());
  i = 0;
  const __m256i mask = _mm256_set1_epi32((1 << IDXB) - 1);
  for (; i + 8 <= m; i += 8) {
    __m256i t = _mm256_and_si256(_mm256_loadu_si256((const __m256i*)(t32 + i)), mask);
    _mm512_storeu_si512(t64 + i, _mm512_i32gather_epi64(t, (const long long*)a, 8));
  }
  for (; i < m; i++) t64[i] = a[t32[i] & ((1u << IDXB) - 1)];
  i = 0;
  while (i + 1 < m) {
    if (i + 17 <= m) {
      __m512i x = _mm512_srli_epi32(_mm512_loadu_si512(t32 + i), IDXB);
      __m512i y = _mm512_srli_epi32(_mm512_loadu_si512(t32 + i + 1), IDXB);
      uint32_t mk = _mm512_cmpeq_epi32_mask(x, y);
      if (!mk) { i += 16; continue; }
      i += __builtin_ctz(mk);
    } else if ((t32[i] >> IDXB) != (t32[i + 1] >> IDXB)) { i++; continue; }
    size_t j = i + 1;
    while (j + 1 < m && (t32[j + 1] >> IDXB) == (t32[i] >> IDXB)) j++;
    std::sort(t64 + i, t64 + j + 1);
    i = j + 1;
  }
  memcpy(a, t64, m * 8);
}

// Partition input into out by the top S bits. Each bucket owns a 64-byte buffer whose slot j holds the key
// destined to an output index congruent to j mod 8; full lines go out with one streaming store, and the
// first and last partial lines of each bucket go out with masked stores. Histogram is a separate read pass.
static void partition(const uint64_t* in, uint64_t* out, size_t n, int S, std::vector<size_t>& start) {
  const size_t B = size_t(1) << S;
  const int sh = 64 - S;
  std::vector<uint32_t> c4(4 * B, 0);  // four histograms to break store-to-load chains
  size_t i = 0;
  for (; i + 4 <= n; i += 4) {
    c4[in[i] >> sh]++; c4[B + (in[i + 1] >> sh)]++; c4[2 * B + (in[i + 2] >> sh)]++; c4[3 * B + (in[i + 3] >> sh)]++;
  }
  for (; i < n; i++) c4[in[i] >> sh]++;
  start.assign(B + 1, 0);
  for (size_t b = 0; b < B; b++) start[b + 1] = start[b] + c4[b] + c4[B + b] + c4[2 * B + b] + c4[3 * B + b];
  uint64_t* pos = (uint64_t*)aligned_alloc(64, B * 8);
  for (size_t b = 0; b < B; b++) pos[b] = start[b];
  uint64_t* buf = (uint64_t*)aligned_alloc(64, B * 64);
  for (i = 0; i < n; i++) {
    uint64_t k = in[i];
    size_t b = k >> sh;
    uint64_t p = pos[b];
    buf[b * 8 + (p & 7)] = k;
    pos[b] = ++p;
    if ((p & 7) == 0) {
      uint64_t line = p - 8;
      __m512i v = _mm512_load_si512(buf + b * 8);
      if (line >= start[b]) _mm512_stream_si512((__m512i*)(out + line), v);
      else _mm512_mask_storeu_epi64(out + line, (__mmask8)(0xFF << (start[b] - line)), v);
    }
  }
  for (size_t b = 0; b < B; b++) {
    uint64_t p = pos[b];
    if (p & 7) {
      uint64_t line = p & ~7ull;
      unsigned lo = line >= start[b] ? 0 : (unsigned)(start[b] - line);
      unsigned hi = (unsigned)(p - line);
      __mmask8 m = (__mmask8)(((1u << hi) - 1) & ~((1u << lo) - 1));
      _mm512_mask_storeu_epi64(out + line, m, _mm512_load_si512(buf + b * 8));
    }
  }
  _mm_sfence();
  free(buf); free(pos);
}

int main(int argc, char** argv) {
  size_t n = strtoull(argv[1], 0, 10);
  uint64_t seed = strtoull(argv[2], 0, 10);
  int reps = atoi(argv[3]);
  int S = argc > 4 ? atoi(argv[4]) : 12;
  std::string dist = argc > 5 ? argv[5] : "uniform";
  std::vector<uint64_t> in(n), ref;
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) {
    uint64_t r = splitmix(s);
    if (dist == "uniform") in[i] = r;
    else if (dist == "low40") in[i] = r >> 24;                   // narrow range: all keys in few top buckets
    else if (dist == "gauss") { uint64_t r2 = splitmix(s); in[i] = (r >> 2) + (r2 >> 2); }  // triangular-ish sum
    else in[i] = r;
  }
  ref = in; hwy::VQSort(ref.data(), n, hwy::SortAscending());
  const char* names[5] = {"vqsort_copy", "xss_copy", "part_vq64", "part_tag32", "part_only"};
  for (int rep = -1; rep < reps; rep++)
    for (int k = 0; k < 5; k++) {
      int mth = (k + (rep < 0 ? 0 : rep)) % 5;
      double t0 = now();
      uint64_t* out = alloc_out(n);
      if (mth == 0) { memcpy(out, in.data(), n * 8); hwy::VQSort(out, n, hwy::SortAscending()); }
      else if (mth == 1) { memcpy(out, in.data(), n * 8); avx512_qsort<uint64_t>(out, n); }
      else {
        std::vector<size_t> st;
        partition(in.data(), out, n, S, st);
        std::vector<uint32_t> t32(8192); std::vector<uint64_t> t64(8192);
        size_t B = size_t(1) << S;
        for (size_t b = 0; b < B; b++) {
          size_t m = st[b + 1] - st[b];
          if (m < 2 || mth == 4) continue;
          if (mth == 3 && m <= 8192) tag_sort_bucket(out + st[b], m, S, t32.data(), t64.data());
          else hwy::VQSort(out + st[b], m, hwy::SortAscending());
        }
      }
      double t1 = now();
      bool ok = mth == 4 ? true : memcmp(out, ref.data(), n * 8) == 0;
      free(out);
      if (rep >= 0) printf("%zu,%s,%llu,%d,%d,%s,%.3f,%.3f,%d\n", n, dist.c_str(), (unsigned long long)seed, S, rep,
                           names[mth], (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n, ok);
      fflush(stdout);
    }
}
