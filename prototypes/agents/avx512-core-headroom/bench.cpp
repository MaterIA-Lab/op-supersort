// Core-class reference benchmark for SuperSort on an AVX-512 host.
// author: agent:claude-opus-5-5
// In-place ascending sort of uint32/uint64 keys, one thread (or T threads where stated).
// Timer covers the sort call including any scratch allocation and first touch.
// Input copy and cache flush (CLFLUSHOPT over the array + MFENCE) happen outside the timer.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include "wc_radix.hpp"

static uint64_t splitmix(uint64_t& s) { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void* p, size_t bytes) { const char* c = (const char*)p; for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i)); _mm_mfence(); }

static void* scratch_alloc(size_t bytes, bool huge) {
  size_t al = huge ? (2u << 20) : 64; bytes = (bytes + al - 1) / al * al;
  void* p = aligned_alloc(al, bytes);
  if (huge) madvise(p, bytes, MADV_HUGEPAGE);
  return p;
}
template <class T, int BITS, bool HUGE = false>
static void lsd_radix(T* a, size_t n) {
  constexpr int D = 1 << BITS; constexpr int P = (sizeof(T) * 8 + BITS - 1) / BITS;
  T* tmp = (T*)scratch_alloc(n * sizeof(T), HUGE);
  std::vector<size_t> h((size_t)P * D, 0);
  for (size_t i = 0; i < n; i++) { T k = a[i]; for (int p = 0; p < P; p++) h[p * D + ((k >> (p * BITS)) & (D - 1))]++; }
  T* src = a; T* dst = tmp;
  for (int p = 0; p < P; p++) {
    size_t* hp = &h[p * D]; size_t s = 0; bool trivial = false;
    for (int d = 0; d < D; d++) { if (hp[d] == n) trivial = true; size_t c = hp[d]; hp[d] = s; s += c; }
    if (trivial) continue;
    for (size_t i = 0; i < n; i++) { T k = src[i]; dst[hp[(k >> (p * BITS)) & (D - 1)]++] = k; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
  free(tmp);
}

template <class T> struct Method { const char* name; std::function<void(T*, size_t)> f; };

template <class T> static std::vector<Method<T>> methods(int threads) {
  std::vector<Method<T>> m;
  m.push_back({"std_sort", [](T* a, size_t n) { std::sort(a, a + n); }});
  m.push_back({"vqsort", [](T* a, size_t n) { hwy::VQSort(a, n, hwy::SortAscending()); }});
  m.push_back({"xss_avx512", [](T* a, size_t n) { x86simdsortStatic::qsort(a, n); }});
  m.push_back({"ips4o_seq", [](T* a, size_t n) { ips4o::sort(a, a + n); }});
  m.push_back({"ips2ra_seq", [](T* a, size_t n) { ips2ra::sort(a, a + n); }});
  m.push_back({"lsd8", [](T* a, size_t n) { lsd_radix<T, 8>(a, n); }});
  m.push_back({"lsd11", [](T* a, size_t n) { lsd_radix<T, 11>(a, n); }});
  m.push_back({"wc_lsd8_nt", [](T* a, size_t n) { wcr::sort<T, true>(a, n); }});
  m.push_back({"wc_lsd8_cached", [](T* a, size_t n) { wcr::sort<T, false>(a, n); }});
  m.push_back({"lsd11_hugescratch", [](T* a, size_t n) { lsd_radix<T, 11, true>(a, n); }});
  m.push_back({"memcpy_hugescratch", [](T* a, size_t n) { T* t = (T*)scratch_alloc(n * sizeof(T), true); memcpy(t, a, n * sizeof(T)); memcpy(a, t, n * sizeof(T)); free(t); }});
  m.push_back({"memcpy_bound", [](T* a, size_t n) { T* t = (T*)aligned_alloc(64, (n * sizeof(T) + 63) / 64 * 64); memcpy(t, a, n * sizeof(T)); memcpy(a, t, n * sizeof(T)); free(t); }});
  (void)threads;
  return m;
}

template <class T> static int run(const char* type, size_t n, uint64_t seed, int reps, const std::string& only) {
  std::vector<T> in(n), ref;
  bool hw = getenv("WORK_HUGE") != nullptr;
  T* work = (T*)scratch_alloc(n * sizeof(T), hw);
  memset(work, 0, n * sizeof(T));
  uint64_t s = seed; for (auto& x : in) x = (T)splitmix(s);
  ref = in; std::sort(ref.begin(), ref.end());
  auto ms = methods<T>(1);
  int bad = 0;
  for (int r = -1; r < reps; r++) {
    for (size_t k = 0; k < ms.size(); k++) {
      auto& m = ms[(k + (r < 0 ? 0 : r)) % ms.size()];
      if (!only.empty() && only.find(m.name) == std::string::npos) continue;
      memcpy(work, in.data(), n * sizeof(T));
      flush(work, n * sizeof(T));
      double t0 = now(); m.f(work, n); double t1 = now();
      bool ok = strncmp(m.name, "memcpy", 6) == 0 ? memcmp(work, in.data(), n * sizeof(T)) == 0 : memcmp(work, ref.data(), n * sizeof(T)) == 0;
      if (!ok) bad++;
      if (r >= 0) printf("%s,%zu,%llu,%d,%s,%.6f,%s\n", type, n, (unsigned long long)seed, r, m.name, (t1 - t0) * 1e3, ok ? "ok" : "BAD");
      fflush(stdout);
    }
  }
  return bad;
}

int main(int argc, char** argv) {
  const char* type = argc > 1 ? argv[1] : "u32"; size_t n = argc > 2 ? strtoull(argv[2], 0, 0) : (1 << 24);
  uint64_t seed = argc > 3 ? strtoull(argv[3], 0, 0) : 104729; int reps = argc > 4 ? atoi(argv[4]) : 5;
  std::string only = argc > 5 ? argv[5] : "";
  int bad = strcmp(type, "u64") == 0 ? run<uint64_t>(type, n, seed, reps, only) : run<uint32_t>(type, n, seed, reps, only);
  if (bad) fprintf(stderr, "VERIFICATION FAILURES: %d\n", bad);
  return bad != 0;
}
