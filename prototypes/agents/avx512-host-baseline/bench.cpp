// AVX-512 host baseline for in-place uint32/uint64 key sorting, single thread.
// Contract: caller-owned resident array, sorted ascending in place. Scratch that a
// method needs is allocated and released inside the timer ("alloc" variants) or
// supplied pre-touched ("reuse" variants, a different contract, reported separately).
// Every output is compared with std::sort's result outside the timer.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <sched.h>
#include <sys/mman.h>

#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"

static uint64_t sm_state;
static inline uint64_t splitmix() {
  uint64_t z = (sm_state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

template <class T> static void gen(std::vector<T>& v, const std::string& dist, uint64_t seed) {
  sm_state = seed;
  size_t n = v.size();
  if (dist == "uniform") { for (auto& x : v) x = (T)splitmix(); }
  else if (dist == "low12") { for (auto& x : v) x = (T)(splitmix() & 0xFFF); }
  else if (dist == "dense") { for (auto& x : v) x = (T)(splitmix() % (n / 4 + 1)); }  // ~4 copies per value
  else if (dist == "sorted1pct") {
    for (auto& x : v) x = (T)splitmix();
    std::sort(v.begin(), v.end());
    for (size_t i = 0; i < n / 100; i++) std::swap(v[splitmix() % n], v[splitmix() % n]);
  } else if (dist == "exp") {  // skewed: roughly exponential magnitudes
    for (auto& x : v) { uint64_t r = splitmix(); int s = (int)(r & 31); x = (T)((r >> 32) >> s); }
  } else { fprintf(stderr, "bad dist\n"); exit(1); }
}

// LSD radix, scalar scatter, histograms for all passes computed in one read.
template <class T, int BITS>
static void lsd_radix(T* a, size_t n, T* tmp) {
  constexpr int P = (int)((sizeof(T) * 8 + BITS - 1) / BITS);
  constexpr size_t B = size_t(1) << BITS;
  static thread_local std::vector<size_t> hist;
  hist.assign(P * B, 0);
  size_t* h = hist.data();
  for (size_t i = 0; i < n; i++) {
    T k = a[i];
    for (int p = 0; p < P; p++) h[p * B + ((k >> (p * BITS)) & (B - 1))]++;
  }
  T* src = a; T* dst = tmp;
  for (int p = 0; p < P; p++) {
    size_t* hp = h + p * B;
    // skip a pass when all keys share the digit
    bool trivial = false;
    for (size_t b = 0; b < B; b++) if (hp[b] == n) { trivial = true; break; }
    if (trivial) continue;
    size_t s = 0;
    for (size_t b = 0; b < B; b++) { size_t c = hp[b]; hp[b] = s; s += c; }
    const int sh = p * BITS;
    for (size_t i = 0; i < n; i++) { T k = src[i]; dst[hp[(k >> sh) & (B - 1)]++] = k; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
}

// LSD radix with software write-combining buffers: one 64-byte line buffer per bucket,
// flushed with a full-line store (non-temporal if NT) once complete; masked stores at
// the unaligned bucket edges. Known technique (Satish et al. 2010; Polychroniou & Ross 2014),
// included as the "obvious strong radix" reference for uint32/uint64 keys.
#include <immintrin.h>
template <class T, int BITS, bool NT>
static void lsd_wc(T* a, size_t n, T* tmp) {
  constexpr int P = (int)((sizeof(T) * 8 + BITS - 1) / BITS);
  constexpr size_t B = size_t(1) << BITS;
  constexpr int L = 64 / sizeof(T);  // elements per line
  static thread_local std::vector<size_t> hist;
  hist.assign(P * B, 0);
  size_t* h = hist.data();
  for (size_t i = 0; i < n; i++) {
    T k = a[i];
    for (int p = 0; p < P; p++) h[p * B + ((k >> (p * BITS)) & (B - 1))]++;
  }
  alignas(64) static thread_local T buf[B][L];
  static thread_local size_t line[B];   // element index of the line start in dst
  static thread_local uint32_t fill[B], first[B];
  T* src = a; T* dst = tmp;
  for (int p = 0; p < P; p++) {
    size_t* hp = h + p * B;
    bool trivial = false;
    for (size_t b = 0; b < B; b++) if (hp[b] == n) { trivial = true; break; }
    if (trivial) continue;
    size_t s = 0;
    for (size_t b = 0; b < B; b++) {
      line[b] = s & ~size_t(L - 1); fill[b] = first[b] = (uint32_t)(s & (L - 1)); s += hp[b];
    }
    const int sh = p * BITS;
    for (size_t i = 0; i < n; i++) {
      T k = src[i]; size_t d = (k >> sh) & (B - 1);
      uint32_t f = fill[d]; buf[d][f] = k; f++;
      if (f == L) {
        T* out = dst + line[d];
        __m512i v = _mm512_load_si512((const void*)buf[d]);
        if (first[d] == 0) {
          if (NT) _mm512_stream_si512((__m512i*)out, v); else _mm512_store_si512((void*)out, v);
        } else {
          if constexpr (sizeof(T) == 4) _mm512_mask_storeu_epi32(out, (__mmask16)(0xFFFFu << first[d]), v);
          else _mm512_mask_storeu_epi64(out, (__mmask8)(0xFFu << first[d]), v);
          first[d] = 0;
        }
        line[d] += L; f = 0;
      }
      fill[d] = f;
    }
    for (size_t b = 0; b < B; b++) {  // partial tails
      for (uint32_t j = first[b]; j < fill[b]; j++) dst[line[b] + j] = buf[b][j];
    }
    if (NT) _mm_sfence();
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
}

static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::vector<char> evict_buf;
static void evict() {
  // write+read sweep larger than the reported L3
  for (size_t i = 0; i < evict_buf.size(); i += 64) evict_buf[i]++;
  volatile char s = 0; for (size_t i = 0; i < evict_buf.size(); i += 4096) s += evict_buf[i];
}

// HUGE=1: caller arrays and allocated scratch are 2 MiB aligned and advised for THP.
static bool g_huge = false;
static void* big_alloc(size_t bytes) {
  if (!g_huge) return aligned_alloc(64, ((bytes + 63) / 64) * 64);
  size_t sz = ((bytes + (2u << 20) - 1) >> 21) << 21;
  void* p = aligned_alloc(size_t(2) << 20, sz);
  madvise(p, sz, MADV_HUGEPAGE);
  return p;
}
template <class T> struct Buf {
  T* p; size_t n;
  explicit Buf(size_t n_) : p((T*)big_alloc(n_ * sizeof(T))), n(n_) {}
  ~Buf() { free(p); }
  T* data() { return p; }
};

template <class T> struct Method { std::string name; std::function<void(T*, size_t, T*)> f; };

template <class T> static std::vector<Method<T>> methods() {
  std::vector<Method<T>> m;
  if (!getenv("NO_STD")) m.push_back({"std_sort", [](T* a, size_t n, T*) { std::sort(a, a + n); }});
  m.push_back({"vqsort", [](T* a, size_t n, T*) { hwy::VQSort(a, n, hwy::SortAscending()); }});
  m.push_back({"xss_avx512", [](T* a, size_t n, T*) { x86simdsortStatic::qsort(a, n); }});
  m.push_back({"ips4o_seq", [](T* a, size_t n, T*) { ips4o::sort(a, a + n); }});
  m.push_back({"ips2ra_seq", [](T* a, size_t n, T*) { ips2ra::sort(a, a + n); }});
  if constexpr (sizeof(T) == 4) {
    m.push_back({"lsd11_alloc", [](T* a, size_t n, T*) {
      T* t = (T*)big_alloc(n * sizeof(T)); lsd_radix<T, 11>(a, n, t); free(t); }});
    m.push_back({"lsd11_reuse", [](T* a, size_t n, T* s) { lsd_radix<T, 11>(a, n, s); }});
    m.push_back({"lsd8_reuse", [](T* a, size_t n, T* s) { lsd_radix<T, 8>(a, n, s); }});
    m.push_back({"wc11_alloc", [](T* a, size_t n, T*) {
      T* t = (T*)big_alloc(n * sizeof(T)); lsd_wc<T, 11, false>(a, n, t); free(t); }});
    m.push_back({"wc11_reuse", [](T* a, size_t n, T* s) { lsd_wc<T, 11, false>(a, n, s); }});
    m.push_back({"wc11nt_reuse", [](T* a, size_t n, T* s) { lsd_wc<T, 11, true>(a, n, s); }});
    m.push_back({"wc8_reuse", [](T* a, size_t n, T* s) { lsd_wc<T, 8, false>(a, n, s); }});
  } else {
    m.push_back({"lsd11_alloc", [](T* a, size_t n, T*) {
      T* t = (T*)big_alloc(n * sizeof(T)); lsd_radix<T, 11>(a, n, t); free(t); }});
    m.push_back({"lsd11_reuse", [](T* a, size_t n, T* s) { lsd_radix<T, 11>(a, n, s); }});
    m.push_back({"wc11_reuse", [](T* a, size_t n, T* s) { lsd_wc<T, 11, false>(a, n, s); }});
    m.push_back({"wc8_reuse", [](T* a, size_t n, T* s) { lsd_wc<T, 8, false>(a, n, s); }});
  }
  if (const char* only = getenv("ONLY")) {
    std::string o = std::string(",") + only + ",";
    std::vector<Method<T>> f;
    for (auto& x : m) if (o.find("," + x.name + ",") != std::string::npos) f.push_back(x);
    m = f;
  }
  return m;
}

template <class T>
static void run(const char* type, const std::string& dist, size_t n, uint64_t seed, int reps, FILE* out) {
  std::vector<T> inv(n), ref;
  gen(inv, dist, seed);
  ref = inv; std::sort(ref.begin(), ref.end());
  Buf<T> in(n), work(n), scratch(n);
  memcpy(in.data(), inv.data(), n * sizeof(T));
  memset(work.data(), 1, n * sizeof(T));
  memset(scratch.data(), 1, n * sizeof(T));
  auto ms = methods<T>();
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < ms.size(); j++) {
      auto& m = ms[(j + (size_t)(r + 1)) % ms.size()];
      memcpy(work.data(), in.data(), n * sizeof(T));
      evict();
      double t0 = now_ms();
      m.f(work.data(), n, scratch.data());
      double t1 = now_ms();
      bool ok = memcmp(work.data(), ref.data(), n * sizeof(T)) == 0;
      if (!ok) { fprintf(stderr, "VERIFY FAIL %s %s %zu %s\n", type, dist.c_str(), n, m.name.c_str()); exit(2); }
      if (r >= 0) fprintf(out, "%s,%s,%zu,%llu,%s,%d,%.4f,%d,%d\n", type, dist.c_str(), n,
                          (unsigned long long)seed, m.name.c_str(), r, t1 - t0, ok ? 1 : 0, g_huge ? 1 : 0);
    }
    fflush(out);
  }
}

int main(int argc, char** argv) {
  // usage: bench <u32|u64> <dist> <log2n> <seed> <reps>
  if (argc < 6) { fprintf(stderr, "usage\n"); return 1; }
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(3, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  g_huge = getenv("HUGE") && atoi(getenv("HUGE")) == 1;
  evict_buf.assign(size_t(512) << 20, 1);
  std::string type = argv[1], dist = argv[2];
  size_t n = size_t(1) << atoi(argv[3]);
  uint64_t seed = strtoull(argv[4], 0, 10);
  int reps = atoi(argv[5]);
  if (type == "u32") run<uint32_t>("u32", dist, n, seed, reps, stdout);
  else run<uint64_t>("u64", dist, n, seed, reps, stdout);
}
