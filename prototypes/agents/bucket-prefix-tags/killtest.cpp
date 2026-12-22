// Kill test for idea 18: sort a resident bucket of uint64 keys that share their top S bits.
// (a) VQSort uint64 in place; (b) xss avx512 uint64 in place;
// (c) prefix-dropped uint32 tags (19 key bits + 13-bit index), VQSort uint32, gather, tie repair, copy back.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include <immintrin.h>

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

constexpr int IDXB = 13, KEYB = 32 - IDXB;  // 19 key bits

// Sort bucket a[0..m) (m <= 8192) whose keys share their top S bits. t32/t64 are scratch.
static void tag_sort_bucket(uint64_t* a, size_t m, int S, uint32_t* t32, uint64_t* t64) {
  const int sh = 64 - KEYB;
  size_t i = 0;
#ifdef __AVX512F__
  __m512i idx = _mm512_setr_epi64(0, 1, 2, 3, 4, 5, 6, 7);
  const __m512i eight = _mm512_set1_epi64(8);
  for (; i + 8 <= m; i += 8) {
    __m512i k = _mm512_loadu_si512(a + i);
    k = _mm512_srli_epi64(_mm512_slli_epi64(k, S), sh);
    k = _mm512_or_si512(_mm512_slli_epi64(k, IDXB), idx);
    _mm256_storeu_si256((__m256i*)(t32 + i), _mm512_cvtepi64_epi32(k));
    idx = _mm512_add_epi64(idx, eight);
  }
#endif
  for (; i < m; i++) t32[i] = (uint32_t)((((a[i] << S) >> sh) << IDXB) | i);
  hwy::VQSort(t32, m, hwy::SortAscending());
  // gather
  i = 0;
#ifdef __AVX512F__
  const __m256i mask = _mm256_set1_epi32((1 << IDXB) - 1);
  for (; i + 8 <= m; i += 8) {
    __m256i t = _mm256_and_si256(_mm256_loadu_si256((const __m256i*)(t32 + i)), mask);
    _mm512_storeu_si512(t64 + i, _mm512_i32gather_epi64(t, (const long long*)a, 8));
  }
#endif
  for (; i < m; i++) t64[i] = a[t32[i] & ((1u << IDXB) - 1)];
  // tie repair: runs of equal key bits -> sort full keys of the run
  i = 0;
  while (i + 1 < m) {
#ifdef __AVX512F__
    if (i + 17 <= m) {
      __m512i x = _mm512_srli_epi32(_mm512_loadu_si512(t32 + i), IDXB);
      __m512i y = _mm512_srli_epi32(_mm512_loadu_si512(t32 + i + 1), IDXB);
      uint32_t mk = _mm512_cmpeq_epi32_mask(x, y);
      if (!mk) { i += 16; continue; }
      i += __builtin_ctz(mk);
    } else
#endif
    if ((t32[i] >> IDXB) != (t32[i + 1] >> IDXB)) { i++; continue; }
    size_t j = i + 1;
    while (j + 1 < m && (t32[j + 1] >> IDXB) == (t32[i] >> IDXB)) j++;
    std::sort(t64 + i, t64 + j + 1);
    i = j + 1;
  }
  memcpy(a, t64, m * 8);
}

int main(int argc, char** argv) {
  size_t m = argc > 1 ? strtoull(argv[1], 0, 10) : 4096;
  int S = argc > 2 ? atoi(argv[2]) : 12;
  size_t nb = argc > 3 ? strtoull(argv[3], 0, 10) : 256;  // buckets per trial (each resident when sorted)
  uint64_t seed = argc > 4 ? strtoull(argv[4], 0, 10) : 1;
  int reps = 5;
  std::vector<uint64_t> src(m * nb), work(m * nb), ref;
  uint64_t s = seed;
  for (size_t b = 0; b < nb; b++) {
    uint64_t pre = (splitmix(s) >> (64 - S)) << (64 - S);
    for (size_t i = 0; i < m; i++) src[b * m + i] = pre | (splitmix(s) >> S);
  }
  ref = src;
  for (size_t b = 0; b < nb; b++) std::sort(ref.begin() + b * m, ref.begin() + (b + 1) * m);
  std::vector<uint32_t> t32(8192); std::vector<uint64_t> t64(8192);
  const char* names[3] = {"vqsort64", "xss64", "prefix_tag32"};
  for (int rep = -1; rep < reps; rep++)
    for (int k = 0; k < 3; k++) {
      int mth = (k + (rep < 0 ? 0 : rep)) % 3;
      memcpy(work.data(), src.data(), m * nb * 8);
      double t0 = now();
      for (size_t b = 0; b < nb; b++) {
        uint64_t* a = work.data() + b * m;
        if (mth == 0) hwy::VQSort(a, m, hwy::SortAscending());
        else if (mth == 1) avx512_qsort<uint64_t>(a, m);
        else tag_sort_bucket(a, m, S, t32.data(), t64.data());
      }
      double t1 = now();
      bool ok = memcmp(work.data(), ref.data(), m * nb * 8) == 0;
      if (rep >= 0) printf("%zu,%d,%s,%.3f,%d\n", m, rep, names[mth], (t1 - t0) * 1e9 / (m * nb), ok);
    }
}
