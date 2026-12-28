// Record materialization kill test: prefetched gather vs full-line scatter.
// author: agent:claude-opus-5-5
//
// Given immutable source rows and a permutation p (p[k] = source row placed at
// output k, as produced by an argsort), write the rows in sorted order into a
// reused, pre-touched output buffer. Gather methods read p sequentially and
// sources randomly. Scatter methods first compute the inverse q (charged
// inside the timer), then read sources sequentially and write each row to
// out[q[i]] with full-line stores.
//
// Build: g++ -O3 -march=native -std=c++20 bench.cpp -o bench
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

static void* huge_alloc(size_t bytes) {
  void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) { perror("mmap"); exit(1); }
  return p;
}

static void flush(const void* p, size_t bytes) {
  const char* c = (const char*)p;
  for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i));
  _mm_mfence();
}

template <int R>
struct alignas(64) Row { uint64_t w[R / 8]; };

static inline double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------- methods -----------------
template <int R, int D>
static void gather_cached(const Row<R>* src, const uint32_t* p, Row<R>* out, size_t n) {
  for (size_t k = 0; k < n; ++k) {
    if (k + D < n) {
      const char* a = (const char*)&src[p[k + D]];
      _mm_prefetch(a, _MM_HINT_T0);
      if (R > 64) _mm_prefetch(a + 64, _MM_HINT_T0);
    }
    out[k] = src[p[k]];
  }
}

template <int R, int D>
static void gather_nt(const Row<R>* src, const uint32_t* p, Row<R>* out, size_t n) {
  for (size_t k = 0; k < n; ++k) {
    if (k + D < n) {
      const char* a = (const char*)&src[p[k + D]];
      _mm_prefetch(a, _MM_HINT_T0);
      if (R > 64) _mm_prefetch(a + 64, _MM_HINT_T0);
    }
    const __m512i* s = (const __m512i*)&src[p[k]];
    __m512i* d = (__m512i*)&out[k];
    for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
  }
  _mm_sfence();
}


// Gather with prefetch into L2 at distance D2 and into L1 at distance D1 (two-stage).
template <int R, int D1, int D2, int H>
static void gather_nt2(const Row<R>* src, const uint32_t* p, Row<R>* out, size_t n) {
  for (size_t k = 0; k < n; ++k) {
    if (k + D2 < n) {
      const char* a = (const char*)&src[p[k + D2]];
      _mm_prefetch(a, (_mm_hint)H);
      if (R > 64) _mm_prefetch(a + 64, (_mm_hint)H);
    }
    if (D1 > 0 && k + D1 < n) {
      const char* a = (const char*)&src[p[k + D1]];
      _mm_prefetch(a, _MM_HINT_T0);
      if (R > 64) _mm_prefetch(a + 64, _MM_HINT_T0);
    }
    const __m512i* s = (const __m512i*)&src[p[k]];
    __m512i* d = (__m512i*)&out[k];
    for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
  }
  _mm_sfence();
}

static void invert(const uint32_t* p, uint32_t* q, size_t n) {
  for (size_t k = 0; k < n; ++k) q[p[k]] = (uint32_t)k;
}

template <int R>
static void scatter_nt(const Row<R>* src, const uint32_t* p, uint32_t* q, Row<R>* out, size_t n) {
  invert(p, q, n);
  for (size_t i = 0; i < n; ++i) {
    const __m512i* s = (const __m512i*)&src[i];
    __m512i* d = (__m512i*)&out[q[i]];
    for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
  }
  _mm_sfence();
}

template <int R>
static void scatter_movdir(const Row<R>* src, const uint32_t* p, uint32_t* q, Row<R>* out, size_t n) {
  invert(p, q, n);
  for (size_t i = 0; i < n; ++i) {
    const char* s = (const char*)&src[i];
    char* d = (char*)&out[q[i]];
    for (int l = 0; l < R / 64; ++l) _movdir64b(d + 64 * l, (void*)(s + 64 * l));
  }
  _mm_sfence();
}

template <int R>
static void scatter_cached(const Row<R>* src, const uint32_t* p, uint32_t* q, Row<R>* out, size_t n) {
  invert(p, q, n);
  for (size_t i = 0; i < n; ++i) out[q[i]] = src[i];
}

template <int R>
static void copy_nt(const Row<R>* src, const uint32_t*, Row<R>* out, size_t n) {
  const __m512i* s = (const __m512i*)src;
  __m512i* d = (__m512i*)out;
  size_t L = n * (R / 64);
  for (size_t i = 0; i < L; ++i) _mm512_stream_si512(d + i, _mm512_load_si512(s + i));
  _mm_sfence();
}

// ---------------- harness -----------------
template <int R>
static int run(size_t n, uint64_t seed, int reps, const char* tag) {
  Row<R>* src = (Row<R>*)huge_alloc(n * sizeof(Row<R>));
  Row<R>* out = (Row<R>*)huge_alloc(n * sizeof(Row<R>));
  uint32_t* p = (uint32_t*)huge_alloc(n * 4);
  uint32_t* q = (uint32_t*)huge_alloc(n * 4);
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) {
    for (int w = 0; w < R / 8; ++w) src[i].w[w] = (w == 0) ? i : splitmix(s);
  }
  // permutation = stable argsort of uniform uint32 keys (what an argsort returns)
  {
    std::vector<uint64_t> t(n);
    for (size_t i = 0; i < n; ++i) t[i] = ((uint64_t)(uint32_t)splitmix(s) << 32) | i;
    std::sort(t.begin(), t.end());
    for (size_t k = 0; k < n; ++k) p[k] = (uint32_t)t[k];
  }
  memset(out, 0, n * sizeof(Row<R>));
  memset(q, 0, n * 4);

  struct M { const char* name; int kind; };
  std::vector<M> ms = {{"gather_cached_d16", 0}, {"gather_cached_d32", 1}, {"gather_nt_d16", 2},
                       {"gather_nt_d32", 3},     {"gather_nt_d64", 4},     {"scatter_nt", 5},
                       {"scatter_movdir64b", 6}, {"scatter_cached", 7},    {"copy_nt", 8},
                       {"gather_t1_d64", 9}, {"gather_t1_d128", 10}, {"gather_t2_d128_t0_d16", 11}, {"gather_t1_d256_t0_d32", 12}};
  std::vector<std::vector<double>> t(ms.size());
  // checksum of a row for verification
  auto rowsum = [&](const Row<R>& r) { uint64_t h = 0; for (int w = 0; w < R / 8; ++w) h = h * 31 + r.w[w]; return h; };
  for (int rep = 0; rep <= reps; ++rep) {
    for (size_t j0 = 0; j0 < ms.size(); ++j0) {
      size_t j = (j0 + rep) % ms.size();
      memset(out, 0xEE, 64);  // poison first row
      flush(src, n * sizeof(Row<R>));
      flush(out, n * sizeof(Row<R>));
      flush(p, n * 4);
      flush(q, n * 4);
      double t0 = now_ms();
      switch (ms[j].kind) {
        case 0: gather_cached<R, 16>(src, p, out, n); break;
        case 1: gather_cached<R, 32>(src, p, out, n); break;
        case 2: gather_nt<R, 16>(src, p, out, n); break;
        case 3: gather_nt<R, 32>(src, p, out, n); break;
        case 4: gather_nt<R, 64>(src, p, out, n); break;
        case 5: scatter_nt<R>(src, p, q, out, n); break;
        case 6: scatter_movdir<R>(src, p, q, out, n); break;
        case 7: scatter_cached<R>(src, p, q, out, n); break;
        case 8: copy_nt<R>(src, p, out, n); break;
        case 9: gather_nt2<R, 0, 64, _MM_HINT_T1>(src, p, out, n); break;
        case 10: gather_nt2<R, 0, 128, _MM_HINT_T1>(src, p, out, n); break;
        case 11: gather_nt2<R, 16, 128, _MM_HINT_T2>(src, p, out, n); break;
        case 12: gather_nt2<R, 32, 256, _MM_HINT_T1>(src, p, out, n); break;
      }
      double t1 = now_ms();
      // verify every row
      bool ok = true;
      if (ms[j].kind != 8) {
        for (size_t k = 0; k < n; ++k)
          if (out[k].w[0] != p[k] || rowsum(out[k]) != rowsum(src[p[k]])) { ok = false; break; }
      } else {
        ok = memcmp(out, src, n * sizeof(Row<R>)) == 0;
      }
      if (!ok) { fprintf(stderr, "VERIFY FAILED %s\n", ms[j].name); return 1; }
      if (rep > 0) t[j].push_back(t1 - t0);
      if (rep > 0) printf("raw,%s,%d,%zu,%llu,%d,%s,%.4f\n", tag, R, n, (unsigned long long)seed, rep, ms[j].name, t1 - t0);
    }
  }
  for (size_t j = 0; j < ms.size(); ++j) {
    auto v = t[j]; std::sort(v.begin(), v.end());
    printf("median,%s,%d,%zu,%llu,%s,%.3f,min,%.3f,max,%.3f\n", tag, R, n, (unsigned long long)seed, ms[j].name,
           v[v.size() / 2], v.front(), v.back());
  }
  munmap(src, n * sizeof(Row<R>)); munmap(out, n * sizeof(Row<R>)); munmap(p, n * 4); munmap(q, n * 4);
  return 0;
}

int main(int argc, char** argv) {
  int cpu = 2;
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(cpu, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  int R = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = argc > 4 ? atoi(argv[4]) : 7; const char* tag = argc > 5 ? argv[5] : "dev";
  if (R == 64) return run<64>(n, seed, reps, tag);
  if (R == 128) return run<128>(n, seed, reps, tag);
  if (R == 256) return run<256>(n, seed, reps, tag);
  return 2;
}
