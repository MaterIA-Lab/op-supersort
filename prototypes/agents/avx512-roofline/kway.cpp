// Kill test (idea 37): when a partition pass is bound by per-core memory bandwidth, does a k-way
// SIMD compress partition resolve log2(k) bits for about the cost of one round trip?
// One out-of-place pass over a flushed array; bucket sizes precomputed outside the timer.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <sys/mman.h>
#include <immintrin.h>
static uint64_t sm(uint64_t &s) { uint64_t z = (s += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void *p, size_t b) { const char *c = (const char *)p; for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void *)(c + i)); _mm_mfence(); }

template <int K>
__attribute__((noinline)) void kway(const uint32_t *__restrict src, uint32_t *__restrict dst, size_t n, const uint32_t *spl /* K-1 */, const size_t *start /* K */) {
  __m512i S[K]; for (int j = 1; j < K; j++) S[j] = _mm512_set1_epi32((int)spl[j - 1]);
  uint32_t *p[K]; for (int j = 0; j < K; j++) p[j] = dst + start[j];
  size_t i = 0;
  for (; i + 16 <= n; i += 16) {
    __m512i v = _mm512_loadu_si512(src + i);
    __mmask16 ge[K + 1]; ge[0] = 0xffff; ge[K] = 0;
    for (int j = 1; j < K; j++) ge[j] = _mm512_cmpge_epu32_mask(v, S[j]);  // monotone: ge[j] subset of ge[j-1]
    for (int j = 0; j < K; j++) {
      __mmask16 m = ge[j] & (__mmask16)~ge[j + 1];
      _mm512_mask_compressstoreu_epi32(p[j], m, v); p[j] += _mm_popcnt_u32(m);
    }
  }
  for (; i < n; i++) { uint32_t v = src[i]; int j = 0; while (j < K - 1 && v >= spl[j]) j++; *p[j]++ = v; }
}
__attribute__((noinline)) void twoway_nt_level(const uint32_t *__restrict src, uint32_t *__restrict dst, size_t n, uint32_t piv, size_t cl) {
  uint32_t spl[1] = {piv}; size_t st[2] = {0, cl}; kway<2>(src, dst, n, spl, st);
}

int main(int argc, char **argv) {
  size_t n = argc > 1 ? strtoull(argv[1], 0, 10) : (size_t(1) << 27);
  size_t bytes = n * 4;
  auto mp = [](size_t b) { return (uint32_t *)mmap(0, b, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0); };
  uint32_t *a = mp(bytes), *d = mp(bytes);
  uint64_t s = 104729; for (size_t i = 0; i < n; i++) a[i] = (uint32_t)sm(s);
  auto test = [&](auto kk, const char *name) {
    constexpr int K = decltype(kk)::value;
    uint32_t spl[K]; for (int j = 1; j < K; j++) spl[j - 1] = (uint32_t)((uint64_t(1) << 32) * j / K);
    size_t cnt[K] = {0}; for (size_t i = 0; i < n; i++) { int j = 0; while (j < K - 1 && a[i] >= spl[j]) j++; cnt[j]++; }
    size_t st[K]; size_t acc = 0; for (int j = 0; j < K; j++) { st[j] = acc; acc += cnt[j]; }
    double best = 1e9;
    for (int r = 0; r < 5; r++) { flush(a, bytes); flush(d, bytes); double t0 = now(); kway<K>(a, d, n, spl, st); best = std::min(best, now() - t0); }
    // verify: every element in its bucket, multiset preserved (checked by bucket counts and sums)
    for (int j = 0; j < K; j++) { uint64_t lo = j ? spl[j - 1] : 0, hi = j < K - 1 ? spl[j] : (uint64_t(1) << 32);
      for (size_t i = st[j]; i < st[j] + cnt[j]; i++) if (d[i] < lo || d[i] >= hi) { printf("FAIL %s\n", name); exit(2); } }
    uint64_t sa = 0, sd = 0; for (size_t i = 0; i < n; i++) { sa += a[i]; sd += d[i]; } if (sa != sd) { printf("FAIL sum %s\n", name); exit(2); }
    double ns = best * 1e9 / n; int bits = 0; while ((1 << bits) < K) bits++;
    printf("n=%zu %-6s one pass %.3f ns/key = %.3f ns per resolved bit\n", n, name, ns, ns / bits);
  };
  test(std::integral_constant<int, 2>{}, "2-way");
  test(std::integral_constant<int, 4>{}, "4-way");
  test(std::integral_constant<int, 8>{}, "8-way");
  test(std::integral_constant<int, 16>{}, "16-way");
  // round-trip probe on the same buffers
  double best = 1e9; for (int r = 0; r < 5; r++) { flush(a, bytes); flush(d, bytes); double t0 = now(); memcpy(d, a, bytes); best = std::min(best, now() - t0); }
  printf("n=%zu memcpy round trip %.3f ns/key\n", n, best * 1e9 / n);
}
