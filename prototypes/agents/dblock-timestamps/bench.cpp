// Reference landscape on an AVX-512 host: single-thread, in-place sorts.
// Build: see build.sh. Usage: ./bench <type u32|u64|kv> <n> <dist> <seed> <reps> [methods,comma]
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>

#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "pdqsort.h"
#ifndef PAR
#define IPS4O_DISABLE_PARALLEL 1
#define IPS2RA_DISABLE_PARALLEL 1
#endif
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include "radix.hpp"
#include "learned_sort.h"
#include "dblock.hpp"
#include "dblock2.hpp"
#include "dblock3.hpp"
#ifdef PAR
#include <thread>
#include <parallel/algorithm>
#include <execution>
static int g_threads = 4;
// Run fn(t) on g_threads threads.
template <class F> static void par_for(F fn) {
  std::vector<std::thread> th;
  for (int t = 0; t < g_threads; t++) th.emplace_back(fn, t);
  for (auto& x : th) x.join();
}
#endif
static DBlock3Stats g_st3;
static DBlock2Stats g_st2;
static size_t g_B = 2048, g_limit = 0; static DBlockStats g_st;

using KV = hwy::K64V64;  // {value, key}

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

template <class T> T* alloc(size_t n) {
  void* p = mmap(nullptr, n * sizeof(T), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  madvise(p, n * sizeof(T), MADV_HUGEPAGE);
  memset(p, 0, n * sizeof(T));
  return (T*)p;
}

static uint64_t gen(uint64_t& s, const std::string& dist, size_t i, size_t n) {
  uint64_t r = splitmix(s);
  if (dist == "uniform") return r;
  if (dist == "low20") return r & 0xFFFFF;           // ~1M distinct values
  if (dist == "dup256") return (r & 0xFF) * 0x0101010101010101ull;  // 256 distinct
  if (dist == "sorted95") return (r % 20 == 0) ? r : (uint64_t)i << 20;  // 95% sorted
  if (dist == "zipf") { double u = (double)(r >> 11) / 9007199254740992.0; return (uint64_t)(1.0 / (u + 1e-12)); }
  if (dist == "ts6") return (uint64_t)i * 1000 + (r % 1000000);
  if (dist == "tsheavy") { uint64_t r2 = splitmix(s); return (uint64_t)i * 1000 + ((r % 100 == 0) ? (r2 % 100000000) : (r2 % 100000)); }
  if (dist == "tslate") { uint64_t r2 = splitmix(s); uint64_t b = (uint64_t)i * 1000 + 100000000; return b - ((r % 100 == 0) ? (r2 % 100000000) : (r2 % 100000)); }
  if (dist.rfind("jit", 0) == 0) { uint64_t J = strtoull(dist.c_str() + 3, 0, 10); return (uint64_t)i * 1000 + r % J; }
  if (dist.rfind("late", 0) == 0) { uint64_t P = strtoull(dist.c_str() + 4, 0, 10); uint64_t r2 = splitmix(s); return (uint64_t)i * 1000 + 100000000 - (((r % 10000) < P) ? (r2 % 100000000) : (r2 % 100000)); }
  if (dist == "ts") return (uint64_t)i * 1000 + (r % 100000);  // timestamps with bounded jitter
  fprintf(stderr, "bad dist\n"); exit(1);
}

template <class T> static uint64_t keyof(const T& x) { return (uint64_t)x; }
template <> uint64_t keyof<KV>(const KV& x) { return x.key; }

template <class T>
static void make(T* a, size_t n, const std::string& dist, uint64_t seed) {
  if (dist.rfind("file:", 0) == 0) {  // real keys, value = row (n must match the file)
    FILE* f = fopen(dist.c_str() + 5, "rb"); std::vector<uint64_t> k(n);
    if (!f || fread(k.data(), 8, n, f) != n) { fprintf(stderr, "bad file\n"); exit(1); }
    fclose(f);
    for (size_t i = 0; i < n; i++) { if constexpr (std::is_same_v<T, KV>) { a[i].key = k[i]; a[i].value = i; } else a[i] = (T)k[i]; }
    return;
  }
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) {
    uint64_t k = gen(s, dist, i, n);
    if constexpr (std::is_same_v<T, KV>) { a[i].key = k; a[i].value = i; }
    else a[i] = (T)k;
  }
}

template <class T>
static bool verify(const T* in, const T* out, size_t n) {
  // sortedness + multiset of keys (via sum/xor hash) + payload hash
  uint64_t hi = 0, ho = 0, xi = 0, xo = 0;
  for (size_t i = 0; i < n; i++) {
    uint64_t a = keyof(in[i]), b = keyof(out[i]);
    if constexpr (std::is_same_v<T, KV>) { a = a * 31 + in[i].value * 0x9E3779B97F4A7C15ull; b = b * 31 + out[i].value * 0x9E3779B97F4A7C15ull; }
    uint64_t t = a; hi += t * t + t; xi ^= splitmix(t);
    t = b; ho += t * t + t; xo ^= splitmix(t);
    if (i && keyof(out[i - 1]) > keyof(out[i])) return false;
  }
  return hi == ho && xi == xo;
}

template <class T>
static void run_method(const std::string& m, T* a, size_t n, uint64_t* sk, uint64_t* sv) {
  if (m == "std") { std::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "pdq") { pdqsort_branchless(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "ips4o") { ips4o::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "ips2ra") { ips2ra::sort(a, a + n, [](const T& x) { return keyof(x); }); return; }
  if (m == "lsd8") { lsd_radix<8>(a, n, sizeof(T) == 4 ? 32 : 64, [](const T& x) { return keyof(x); }); return; }
  if (m == "lsd11") { lsd_radix<11>(a, n, sizeof(T) == 4 ? 32 : 64, [](const T& x) { return keyof(x); }); return; }
  if (m == "stable") { std::stable_sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if constexpr (std::is_same_v<T, KV>) {
    if (m == "dblock2") {  // K64V64 compares by key only (hwy/base.h)
      g_st2 = DBlock2Stats();
      size_t lim = g_limit ? g_limit : g_B;
      T* buf = (T*)malloc(lim * sizeof(T));
      std::vector<T> exc;
      dblock2_sort(a, n, g_B, lim, 16, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, buf, exc, &g_st2);
      free(buf);
      return;
    }
  }
  if (m == "dblock3") {
    g_st3 = DBlock3Stats();
    std::vector<T> vbuf, exc;
    dblock3_sort(a, n, g_B, g_B, 4, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, vbuf, exc, &g_st3);
    return;
  }
  if constexpr (!std::is_same_v<T, KV>) {
    if (m == "dblock2" || m == "dblock2_x") {
      g_st2 = DBlock2Stats();
      size_t lim = g_limit ? g_limit : g_B;
      T* buf = (T*)malloc(lim * sizeof(T));
      std::vector<T> exc;
      if (m == "dblock2") dblock2_sort(a, n, g_B, lim, 16, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, buf, exc, &g_st2);
      else dblock2_sort(a, n, g_B, lim, 16, [](T* p, size_t k) { x86simdsortStatic::qsort(p, k); }, buf, exc, &g_st2);
      free(buf);
      return;
    }
    if (m == "dblock" || m == "dblock_x" || m == "blockonly") {
      g_st = DBlockStats();
      size_t lim = g_limit ? g_limit : g_B;
      T* buf = (T*)malloc(lim * sizeof(T));
      if (m == "blockonly") { for (size_t s = 0; s < n; s += g_B) hwy::VQSort(a + s, std::min(g_B, n - s), hwy::SortAscending()); }
      else if (m == "dblock") dblock_sort(a, n, g_B, lim, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, buf, &g_st);
      else dblock_sort(a, n, g_B, lim, [](T* p, size_t k) { x86simdsortStatic::qsort(p, k); }, buf, &g_st);
      free(buf);
      return;
    }
  }
  if (m == "learned") { if constexpr (!std::is_same_v<T, KV>) { using It = typename std::vector<T>::iterator; learned_sort::sort(It(a), It(a + n)); } return; }

#ifdef PAR
  if (m == "ips4o_par") { ips4o::parallel::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "ips2ra_par") { ips2ra::parallel::sort(a, a + n, [](const T& x) { return keyof(x); }); return; }
  if (m == "gnu_par") { __gnu_parallel::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "pstl_par") { std::sort(std::execution::par_unseq, a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); return; }
  if (m == "vq4merge") {
    // Obvious strong parallel AVX-512 solution: VQSort each quarter in parallel,
    // parallel multiway merge into scratch, parallel copy back.
    size_t c = (n + g_threads - 1) / g_threads;
    par_for([&](int t) { size_t b = t * c, e = std::min(n, b + c); if (b < e) hwy::VQSort(a + b, e - b, hwy::SortAscending()); });
    T* out = (T*)malloc(n * sizeof(T));
    std::vector<std::pair<T*, T*>> runs;
    for (int t = 0; t < g_threads; t++) { size_t b = t * c, e = std::min(n, b + c); if (b < e) runs.push_back({a + b, a + e}); }
    __gnu_parallel::multiway_merge(runs.begin(), runs.end(), out, n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }, __gnu_parallel::parallel_tag(g_threads));
    par_for([&](int t) { size_t b = t * c, e = std::min(n, b + c); if (b < e) memcpy(a + b, out + b, (e - b) * sizeof(T)); });
    free(out);
    return;
  }
  if (m == "pdblock") {
    // Candidate: dblock2 on each contiguous chunk in parallel, then repair each chunk
    // boundary left to right with an in-place merge of the overlap (correct for any input).
    size_t c = (n + g_threads - 1) / g_threads;
    par_for([&](int t) {
      size_t b = t * c, e = std::min(n, b + c); if (b >= e) return;
      std::vector<T> vb(g_B), exc;
      dblock2_sort(a + b, e - b, g_B, g_B, 16, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, vb.data(), exc);
    });
    for (int t = 1; t < g_threads; t++) {
      size_t mid = t * c, end = std::min(n, mid + c); if (mid >= n) break;
      if (!(a[mid] < a[mid - 1])) continue;
      size_t lo = std::upper_bound(a, a + mid, a[mid]) - a;
      size_t hi = std::lower_bound(a + mid, a + end, a[mid - 1]) - a;
      std::inplace_merge(a + lo, a + mid, a + hi);
    }
    return;
  }
#endif
  if (m == "vqsort") { hwy::VQSort(a, n, hwy::SortAscending()); return; }
  if (m == "xss") {
    if constexpr (std::is_same_v<T, KV>) {
      // SoA contract: include AoS->SoA->AoS conversion so the caller gets the same result.
      for (size_t i = 0; i < n; i++) { sk[i] = a[i].key; sv[i] = a[i].value; }
      x86simdsortStatic::keyvalue_qsort(sk, sv, n);
      for (size_t i = 0; i < n; i++) { a[i].key = sk[i]; a[i].value = sv[i]; }
    } else {
      x86simdsortStatic::qsort(a, n);
    }
    return;
  }
  if (m == "xss_soa") {  // KV only: SoA sort excluding conversions (lower bound for that layout)
    if constexpr (std::is_same_v<T, KV>) { x86simdsortStatic::keyvalue_qsort(sk, sv, n); }
    return;
  }
  fprintf(stderr, "bad method %s\n", m.c_str()); exit(1);
}

template <class T>
static void bench(size_t n, const std::string& dist, uint64_t seed, int reps, std::vector<std::string> methods) {
  T* in = alloc<T>(n);
  T* a = alloc<T>(n);
  uint64_t* sk = alloc<uint64_t>(std::is_same_v<T, KV> ? n : 1);
  uint64_t* sv = alloc<uint64_t>(std::is_same_v<T, KV> ? n : 1);
  make(in, n, dist, seed);
  // warm-up + reps; rotate method order each rep
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < methods.size(); j++) {
      const std::string& m = methods[(j + (r < 0 ? 0 : r)) % methods.size()];
      memcpy(a, in, n * sizeof(T));
      if (m == "xss_soa") { if constexpr (std::is_same_v<T, KV>) for (size_t i = 0; i < n; i++) { sk[i] = in[i].key; sv[i] = in[i].value; } }
      double t0 = now();
      run_method<T>(m, a, n, sk, sv);
      double t1 = now();
      bool ok;
      if (m == "xss_soa") {
        if constexpr (std::is_same_v<T, KV>) { for (size_t i = 0; i < n; i++) { a[i].key = sk[i]; a[i].value = sv[i]; } }
        ok = verify(in, a, n);
      } else ok = (m == "blockonly") ? true : verify(in, a, n);
      if (m == "dblock3" && r>=0) fprintf(stderr, "%s merged=%zu early=%zu late=%zu fallback=%d finalB=%zu\n", m.c_str(), g_st3.merged, g_st3.early, g_st3.late, (int)g_st3.fellback, g_st3.finalB);
      else if (m.rfind("dblock2",0)==0 && r>=0) fprintf(stderr, "%s merged=%zu early=%zu late=%zu fallback=%d at=%zu\n", m.c_str(), g_st2.merged, g_st2.early, g_st2.late, (int)g_st2.fellback, g_st2.fallback_at);
      else if (m.rfind("dblock",0)==0 && r>=0) fprintf(stderr, "%s merged=%zu repairs=%zu fallback=%d\n", m.c_str(), g_st.merged, g_st.repairs, (int)g_st.fellback);
      if (r >= 0) printf("%s,%zu,%s,%llu,%d,%s,%.6f,%.3f,%s\n", sizeof(T) == 16 ? "kv" : (sizeof(T) == 8 ? "u64" : "u32"), n, dist.c_str(),
                         (unsigned long long)seed, r, m.c_str(), (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n, ok ? "ok" : "FAIL");
      if (!ok) { fprintf(stderr, "VERIFY FAIL %s\n", m.c_str()); }
      fflush(stdout);
    }
  }
}

int main(int argc, char** argv) {
  if (argc < 6) { fprintf(stderr, "usage\n"); return 1; }
  if (getenv("DB_B")) g_B = strtoull(getenv("DB_B"),0,10);
  if (getenv("DB_LIMIT")) g_limit = strtoull(getenv("DB_LIMIT"),0,10);
#ifdef PAR
  if (getenv("THREADS")) g_threads = atoi(getenv("THREADS"));
#endif
  std::string type = argv[1];
  size_t n = strtoull(argv[2], 0, 10);
  std::string dist = argv[3];
  uint64_t seed = strtoull(argv[4], 0, 10);
  int reps = atoi(argv[5]);
  std::string ms = argc > 6 ? argv[6] : "std,pdq,ips4o,ips2ra,vqsort,xss";
  std::vector<std::string> methods;
  size_t p = 0;
  while (p <= ms.size()) { size_t q = ms.find(',', p); if (q == std::string::npos) q = ms.size(); methods.push_back(ms.substr(p, q - p)); p = q + 1; }
  if (type == "u32") bench<uint32_t>(n, dist, seed, reps, methods);
  else if (type == "u64") bench<uint64_t>(n, dist, seed, reps, methods);
  else bench<KV>(n, dist, seed, reps, methods);
}
