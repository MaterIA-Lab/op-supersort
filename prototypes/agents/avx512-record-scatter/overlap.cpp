// Premise probe for idea 40: does one thread overlap L1-resident AVX-512 sorting work
// with a latency-bound prefetched gather of records?
// author: agent:claude-opus-5-5
// Build: g++ -O3 -march=native -std=c++20 overlap.cpp -o overlap
// Usage: ./overlap <row bytes 64|128> <rows> <seed> <reps>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void* big(size_t b) {
  void* p = mmap(nullptr, b, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  memset(p, 0, b);
  return p;
}
static void flush(const void* p, size_t b) {
  for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void*)((const char*)p + i));
  _mm_mfence();
}
static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 19-comparator, 6-layer network for 8 uint64 lanes in one zmm.
struct Layer { __m512i idx; __mmask8 hi; };
static Layer L[6];
static void init_layers() {
  int pairs[6][4][2] = {{{0, 2}, {1, 3}, {4, 6}, {5, 7}}, {{0, 4}, {1, 5}, {2, 6}, {3, 7}},
                        {{0, 1}, {2, 3}, {4, 5}, {6, 7}}, {{2, 4}, {3, 5}, {-1, -1}, {-1, -1}},
                        {{1, 4}, {3, 6}, {-1, -1}, {-1, -1}}, {{1, 2}, {3, 4}, {5, 6}, {-1, -1}}};
  for (int l = 0; l < 6; ++l) {
    int64_t id[8]; for (int i = 0; i < 8; ++i) id[i] = i;
    unsigned m = 0;
    for (int c = 0; c < 4; ++c) {
      int a = pairs[l][c][0], b = pairs[l][c][1];
      if (a < 0) continue;
      id[a] = b; id[b] = a; m |= 1u << b;
    }
    L[l].idx = _mm512_loadu_si512(id); L[l].hi = (__mmask8)m;
  }
}
static inline __m512i sort8(__m512i v) {
#pragma GCC unroll 6
  for (int l = 0; l < 6; ++l) {
    __m512i p = _mm512_permutexvar_epi64(L[l].idx, v);
    v = _mm512_mask_max_epu64(_mm512_min_epu64(v, p), L[l].hi, v, p);
  }
  return v;
}

constexpr size_t WB = 4096;  // compute buffer: 32 KiB of tags (L1)

template <int R, int D, int U>
static void fused(const char* src, const uint32_t* p, char* out, size_t n, uint64_t* wb) {
  size_t w = 0;
  for (size_t k = 0; k < n; ++k) {
    if (k + D < n) {
      const char* a = src + (size_t)p[k + D] * R;
      _mm_prefetch(a, _MM_HINT_T0);
      if (R > 64) _mm_prefetch(a + 64, _MM_HINT_T0);
    }
    for (int u = 0; u < U; ++u) {
      __m512i v = _mm512_load_si512(wb + w);
      _mm512_store_si512(wb + w, sort8(v));
      w = (w + 8) & (WB - 1);
    }
    const __m512i* s = (const __m512i*)(src + (size_t)p[k] * R);
    __m512i* d = (__m512i*)(out + k * R);
    for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
  }
  _mm_sfence();
}
template <int U>
static void compute_only(size_t n, uint64_t* wb) {
  size_t w = 0;
  for (size_t k = 0; k < n; ++k)
    for (int u = 0; u < U; ++u) {
      __m512i v = _mm512_load_si512(wb + w);
      _mm512_store_si512(wb + w, sort8(v));
      w = (w + 8) & (WB - 1);
    }
}

template <int R>
static void run(size_t n, uint64_t seed, int reps) {
  char* src = (char*)big(n * R); char* out = (char*)big(n * R);
  uint32_t* p = (uint32_t*)big(n * 4);
  uint64_t* wb = (uint64_t*)aligned_alloc(64, WB * 8);
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) { ((uint64_t*)(src + i * R))[0] = i; for (int w = 1; w < R / 8; ++w) ((uint64_t*)(src + i * R))[w] = splitmix(s); }
  { std::vector<uint64_t> t(n); for (size_t i = 0; i < n; ++i) t[i] = ((uint64_t)(uint32_t)splitmix(s) << 32) | i;
    std::sort(t.begin(), t.end()); for (size_t k = 0; k < n; ++k) p[k] = (uint32_t)t[k]; }
  for (size_t i = 0; i < WB; ++i) wb[i] = splitmix(s);
  struct M { const char* name; void (*f)(const char*, const uint32_t*, char*, size_t, uint64_t*); bool g; };
  auto c1 = [](const char*, const uint32_t*, char*, size_t n, uint64_t* wb) { compute_only<1>(n, wb); };
  auto c2 = [](const char*, const uint32_t*, char*, size_t n, uint64_t* wb) { compute_only<2>(n, wb); };
  auto c4 = [](const char*, const uint32_t*, char*, size_t n, uint64_t* wb) { compute_only<4>(n, wb); };
  std::vector<M> ms = {{"gather_d16", fused<R, 16, 0>, true}, {"gather_d32", fused<R, 32, 0>, true},
                       {"compute_u1", c1, false}, {"compute_u2", c2, false}, {"compute_u4", c4, false},
                       {"fused_u1_d16", fused<R, 16, 1>, true}, {"fused_u2_d16", fused<R, 16, 2>, true},
                       {"fused_u4_d16", fused<R, 16, 4>, true}, {"fused_u2_d32", fused<R, 32, 2>, true},
                       {"fused_u4_d32", fused<R, 32, 4>, true}};
  std::vector<std::vector<double>> t(ms.size());
  for (int rep = 0; rep <= reps; ++rep)
    for (size_t j0 = 0; j0 < ms.size(); ++j0) {
      size_t j = (j0 + rep) % ms.size();
      flush(src, n * R); flush(out, n * R); flush(p, n * 4);
      double t0 = now_ms(); ms[j].f(src, p, out, n, wb); double t1 = now_ms();
      if (ms[j].g) for (size_t k = 0; k < n; ++k) if (((uint64_t*)(out + k * R))[0] != p[k] ||
            memcmp(out + k * R, src + (size_t)p[k] * R, R)) { fprintf(stderr, "VERIFY FAILED %s\n", ms[j].name); exit(1); }
      if (strncmp(ms[j].name, "gather", 6)) for (size_t i = 0; i < WB; i += 8) for (int a = 1; a < 8; ++a) if (wb[i + a - 1] > wb[i + a]) { fprintf(stderr, "NET FAILED\n"); exit(1); }
      if (rep > 0) { t[j].push_back(t1 - t0); printf("raw,%d,%zu,%llu,%d,%s,%.4f\n", R, n, (unsigned long long)seed, rep, ms[j].name, t1 - t0); }
    }
  for (size_t j = 0; j < ms.size(); ++j) { auto v = t[j]; std::sort(v.begin(), v.end());
    printf("median,%d,%zu,%llu,%s,%.3f,min,%.3f\n", R, n, (unsigned long long)seed, ms[j].name, v[v.size() / 2], v[0]); }
}
int main(int argc, char** argv) {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  init_layers();
  int R = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10); int reps = atoi(argv[4]);
  if (R == 64) run<64>(n, seed, reps); else run<128>(n, seed, reps);
}
